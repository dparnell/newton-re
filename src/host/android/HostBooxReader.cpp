/*
	File:		host/android/HostBooxReader.cpp

	Contains:	The Boox's handwriting service asked from C++
				(HostBooxReader.h; tools/android/hwrprobe is the program
				this was tried out with, docs/recognition/boox-reader.md says
				how the interface was established).

				The service is an ordinary bound one, com.onyx.android.ksync's
				KHwrService, exported with no permission.  bindService wants a
				ServiceConnection, which only Java can implement; under it is
				the binder interface android.app.IServiceConnection, which is
				implemented here (libbinder_ndk) and given to the activity
				manager itself.  Both that and the service are private
				interfaces: whatever of them is missing or has changed leaves
				the reader without an answer, and Rosetta's reading stands.

				The calls used, all one-way:
				  IHWRService 3, batchRecognize(in ParcelFileDescriptor, callback)
					the file a protobuf HWRInputProto (InputProto below)
				  HWROutputCallback 1, read(in HWROutputArgs)
					the answer, JSON, in a file or a string

				Each question has a callback object of its own, so an answer
				that comes after the writer stopped waiting goes to nobody.
				libbinder_ndk is looked up as the program runs: it came with
				Android 10, and one call needed here with 12.
*/

#include <algorithm>			// (the C++ headers before anything else: AndroidMain.cpp)
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include <dlfcn.h>
#include <fcntl.h>
#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <android/sharedmem.h>

#include "HostBooxReader.h"
#include "HostAndroid.h"
#include "recognition/WordReader.h"

#define LOG(...)	(fprintf(stderr, "[boox] " __VA_ARGS__), fputc('\n', stderr))

static const char*	kPackage = "com.onyx.android.ksync";
static const char*	kService = "com.onyx.android.ksync.service.KHwrService";
static const unsigned	kBatchRecognize = 3, kConnected = 1, kRead = 1;
static const size_t		kMaxAnswer = 1 << 20;

// --- libbinder_ndk, by name -------------------------------------------------

struct AIBinder;
struct AIBinder_Class;
struct AParcel;
typedef int32_t	Status;			// binder_status_t
static const Status		kOK = 0, kUnknownTransaction = -74 /* -EBADMSG */;
static const uint32_t	kOneWay = 1;
typedef void*	(*OnCreateProc)(void*);
typedef void	(*OnDestroyProc)(void*);
typedef Status	(*OnTransactProc)(AIBinder*, uint32_t, const AParcel*, AParcel*);
typedef bool	(*StringProc)(void*, int32_t, char**);

struct BinderCalls
{
	AIBinder_Class*	(*defineClass)(const char*, OnCreateProc, OnDestroyProc, OnTransactProc);
	AIBinder*		(*newBinder)(const AIBinder_Class*, void*);
	void*			(*userData)(AIBinder*);
	bool			(*associate)(AIBinder*, const AIBinder_Class*);
	void			(*decStrong)(AIBinder*);
	bool			(*isAlive)(const AIBinder*);
	Status			(*prepare)(AIBinder*, AParcel**);
	Status			(*transact)(AIBinder*, uint32_t, AParcel**, AParcel**, uint32_t);
	jobject			(*toJava)(JNIEnv*, AIBinder*);
	AParcel*		(*newParcel)(void);
	void			(*deleteParcel)(AParcel*);
	Status			(*appendFrom)(const AParcel*, AParcel*, int32_t, int32_t);
	int32_t			(*position)(const AParcel*);
	Status			(*setPosition)(const AParcel*, int32_t);
	Status			(*writeInt)(AParcel*, int32_t);
	Status			(*writeFile)(AParcel*, int);
	Status			(*writeBinder)(AParcel*, AIBinder*);
	Status			(*readInt)(const AParcel*, int32_t*);
	Status			(*readByte)(const AParcel*, int8_t*);
	Status			(*readFile)(const AParcel*, int*);
	Status			(*readBinder)(const AParcel*, AIBinder**);
	Status			(*readString)(const AParcel*, void*, StringProc);
};
static BinderCalls	B;

static bool
LoadBinder(void)
{
	void* lib = dlopen("libbinder_ndk.so", RTLD_NOW);
	if (lib == nullptr)
		return false;
	bool all = true;
	#define CALL(field, name)	all = ((*(void**) &B.field = dlsym(lib, name)) != nullptr) && all
	CALL(defineClass, "AIBinder_Class_define");
	CALL(newBinder, "AIBinder_new");
	CALL(userData, "AIBinder_getUserData");
	CALL(associate, "AIBinder_associateClass");
	CALL(decStrong, "AIBinder_decStrong");
	CALL(isAlive, "AIBinder_isAlive");
	CALL(prepare, "AIBinder_prepareTransaction");
	CALL(transact, "AIBinder_transact");
	CALL(toJava, "AIBinder_toJavaBinder");
	CALL(newParcel, "AParcel_create");
	CALL(deleteParcel, "AParcel_delete");
	CALL(appendFrom, "AParcel_appendFrom");
	CALL(position, "AParcel_getDataPosition");
	CALL(setPosition, "AParcel_setDataPosition");
	CALL(writeInt, "AParcel_writeInt32");
	CALL(writeFile, "AParcel_writeParcelFileDescriptor");
	CALL(writeBinder, "AParcel_writeStrongBinder");
	CALL(readInt, "AParcel_readInt32");
	CALL(readByte, "AParcel_readByte");
	CALL(readFile, "AParcel_readParcelFileDescriptor");
	CALL(readBinder, "AParcel_readStrongBinder");
	CALL(readString, "AParcel_readString");
	#undef CALL
	return all;
}

static bool
StringRoom(void* data, int32_t length, char** buffer)
{
	std::string* s = (std::string*) data;
	s->clear();
	if (length < 0)
		return true;				// null
	if ((size_t) length > kMaxAnswer)
		return false;
	s->resize((size_t) length);
	*buffer = &(*s)[0];
	return true;
}

// ==> false for null or an unreadable one
static bool
ReadString(const AParcel* in, std::string* s)
{
	s->clear();
	if (B.readString(in, s, StringRoom) != kOK || s->empty())
		return false;
	s->resize(strlen(s->c_str()));	// (its terminator is counted)
	return true;
}

// --- the connection ----------------------------------------------------------

static std::mutex				gLock;
static std::condition_variable	gChanged;
static AIBinder*				gService = nullptr;		// under gLock, as the rest
static bool						gWanted = false;		// the writer has the reader on
static bool						gBound = false;			// bindService has been asked, and not undone
static bool						gBinding = false;		// ... or is being
static long long				gRestUntil = 0;			// not asked again before
static int						gSilent = 0;			// questions in a row with no answer
static AIBinder*				gConnection = nullptr;
static AIBinder_Class*			gConnectionClass = nullptr;
static AIBinder_Class*			gCallbackClass = nullptr;
static AIBinder_Class*			gServiceClass = nullptr;

static long long
Now(void)
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static void*	Same(void* args)	{ return args; }
static void		Nothing(void*)		{}
static Status	NoTransact(AIBinder*, uint32_t, const AParcel*, AParcel*)	{ return kUnknownTransaction; }

// IServiceConnection.connected(in ComponentName, IBinder, boolean dead): the
// service is there - or, with no binder, gone
static Status
ConnectionTransact(AIBinder*, uint32_t code, const AParcel* in, AParcel*)
{
	if (code != kConnected)
		return kUnknownTransaction;
	int32_t there = 0;
	std::string text;
	B.readInt(in, &there);
	if (there)
	{
		ReadString(in, &text);
		ReadString(in, &text);
	}
	AIBinder* service = nullptr;
	if (B.readBinder(in, &service) != kOK)
		service = nullptr;
	if (service != nullptr && !B.associate(service, gServiceClass))
	{
		LOG("the handwriting service is not the one known");
		B.decStrong(service);
		service = nullptr;
	}
	LOG("the handwriting service is %s", service != nullptr ? "connected" : "gone");
	std::lock_guard<std::mutex> hold(gLock);
	if (gService != nullptr)
		B.decStrong(gService);
	gService = service;
	gSilent = 0;
	gRestUntil = 0;
	gChanged.notify_all();
	return kOK;
}

static bool
Threw(JNIEnv* env, const char* where)
{
	if (!env->ExceptionCheck())
		return false;
	env->ExceptionClear();
	LOG("no handwriting service: Android refused %s", where);
	return true;
}

struct JavaFrame			// this thread in the VM, and the references it makes
{
	JavaVM*		vm = nullptr;
	jobject		activity = nullptr;
	JNIEnv*		env = nullptr;
	bool		attached = false;
	bool		pushed = false;
	JavaFrame()
	{
		HostAndroidJava(&vm, &activity);
		if (vm == nullptr)
			return;
		if (vm->GetEnv((void**) &env, JNI_VERSION_1_6) != JNI_OK)
		{
			char name[16] = "";
			pthread_getname_np(pthread_self(), name, sizeof(name));
			JavaVMAttachArgs args = { JNI_VERSION_1_6, name[0] != 0 ? name : nullptr, nullptr };
			attached = vm->AttachCurrentThread(&env, &args) == JNI_OK;
			if (!attached)
				env = nullptr;
		}
		pushed = env != nullptr && env->PushLocalFrame(64) == 0;
	}
	~JavaFrame()
	{
		if (pushed) env->PopLocalFrame(nullptr);
		if (attached) vm->DetachCurrentThread();
	}
};

// the activity manager, and the connection as it wants it
static jobject
ActivityManager(JNIEnv* env)
{
	jclass c = env->FindClass("android/app/ActivityManager");
	if (Threw(env, "ActivityManager")) return nullptr;
	jmethodID get = env->GetStaticMethodID(c, "getService", "()Landroid/app/IActivityManager;");
	if (Threw(env, "ActivityManager.getService")) return nullptr;
	jobject manager = env->CallStaticObjectMethod(c, get);
	return Threw(env, "the activity manager") ? nullptr : manager;
}

static jobject
Connection(JNIEnv* env)
{
	jclass stub = env->FindClass("android/app/IServiceConnection$Stub");
	if (Threw(env, "IServiceConnection")) return nullptr;
	jmethodID as = env->GetStaticMethodID(stub, "asInterface", "(Landroid/os/IBinder;)Landroid/app/IServiceConnection;");
	if (Threw(env, "IServiceConnection.asInterface")) return nullptr;
	jobject connection = env->CallStaticObjectMethod(stub, as, B.toJava(env, gConnection));
	return Threw(env, "the connection") ? nullptr : connection;
}

static bool
Bind(void)
{
	JavaFrame java;
	JNIEnv* env = java.env;
	if (env == nullptr || !java.pushed)
		return false;

	jclass threadClass = env->FindClass("android/app/ActivityThread");
	if (Threw(env, "ActivityThread")) return false;
	jmethodID current = env->GetStaticMethodID(threadClass, "currentActivityThread", "()Landroid/app/ActivityThread;");
	if (Threw(env, "currentActivityThread")) return false;
	jmethodID getCaller = env->GetMethodID(threadClass, "getApplicationThread", "()Landroid/app/ActivityThread$ApplicationThread;");
	if (Threw(env, "getApplicationThread")) return false;
	jobject thread = env->CallStaticObjectMethod(threadClass, current);
	if (Threw(env, "the activity thread") || thread == nullptr) return false;
	jobject caller = env->CallObjectMethod(thread, getCaller);
	if (Threw(env, "the application thread")) return false;

	jobject manager = ActivityManager(env);
	jobject connection = manager != nullptr ? Connection(env) : nullptr;
	if (connection == nullptr)
		return false;

	jclass intentClass = env->FindClass("android/content/Intent");
	jobject intent = env->NewObject(intentClass, env->GetMethodID(intentClass, "<init>", "()V"));
	jmethodID setClassName = env->GetMethodID(intentClass, "setClassName", "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;");
	env->CallObjectMethod(intent, setClassName, env->NewStringUTF(kPackage), env->NewStringUTF(kService));
	if (Threw(env, "the intent")) return false;
	jmethodID getName = env->GetMethodID(env->GetObjectClass(java.activity), "getPackageName", "()Ljava/lang/String;");
	jobject name = env->CallObjectMethod(java.activity, getName);
	if (Threw(env, "getPackageName")) return false;

	jclass managerClass = env->FindClass("android/app/IActivityManager");
	if (Threw(env, "IActivityManager")) return false;
	jmethodID bind = env->GetMethodID(managerClass, "bindService",
		"(Landroid/app/IApplicationThread;Landroid/os/IBinder;Landroid/content/Intent;Ljava/lang/String;"
		"Landroid/app/IServiceConnection;JLjava/lang/String;I)I");
	if (Threw(env, "IActivityManager.bindService")) return false;
	jint bound = env->CallIntMethod(manager, bind, caller, (jobject) nullptr, intent, (jobject) nullptr, connection,
		(jlong) 1 /* BIND_AUTO_CREATE */, name, (jint) (getuid() / 100000) /* the user */);
	if (Threw(env, "bindService")) return false;
	if (bound <= 0)
		LOG("no handwriting service: bindService answered %d", (int) bound);
	return bound > 0;
}

static void
Unbind(void)
{
	JavaFrame java;
	JNIEnv* env = java.env;
	if (env == nullptr || !java.pushed)
		return;
	jobject manager = ActivityManager(env);
	jobject connection = manager != nullptr ? Connection(env) : nullptr;
	if (connection == nullptr)
		return;
	jclass managerClass = env->FindClass("android/app/IActivityManager");
	jmethodID unbind = env->GetMethodID(managerClass, "unbindService", "(Landroid/app/IServiceConnection;)Z");
	if (Threw(env, "IActivityManager.unbindService")) return;
	env->CallBooleanMethod(manager, unbind, connection);
	Threw(env, "unbindService");
}

// --- a question ---------------------------------------------------------------

struct Question
{
	std::mutex				lock;
	std::condition_variable	changed;
	bool					answered = false;
	std::string				json;
};
typedef std::shared_ptr<Question>	QuestionRef;

static void
DropQuestion(void* data)
{
	delete (QuestionRef*) data;
}

// HWROutputCallback.read(in HWROutputArgs): a file or null, three flags, the JSON
static Status
CallbackTransact(AIBinder* binder, uint32_t code, const AParcel* in, AParcel*)
{
	if (code != kRead)
		return kUnknownTransaction;
	QuestionRef question = *(QuestionRef*) B.userData(binder);
	std::string json, text;
	int32_t there = 0;
	B.readInt(in, &there);
	if (there && ReadString(in, &text))		// writeParcelable: the class's name, null for none
	{
		// Java's ParcelFileDescriptor.writeToParcel: [has a status channel: 0]
		// [the file, a binder object of 24 bytes].  libbinder_ndk reads only
		// AIDL's form of it, with a "not null" 1 in front, so that is made.
		int fd = -1;
		AParcel* copy = B.newParcel();
		B.writeInt(copy, 1);
		if (B.appendFrom(in, copy, B.position(in), 28) == kOK && B.setPosition(copy, 0) == kOK)
			B.readFile(copy, &fd);
		B.deleteParcel(copy);
		if (fd >= 0)
		{
			size_t size = ASharedMemory_getSize(fd);
			void* p = size > 0 && size <= kMaxAnswer ? mmap(nullptr, size, PROT_READ, MAP_SHARED, fd, 0) : MAP_FAILED;
			if (p != MAP_FAILED)
			{
				json.assign((const char*) p, size);
				munmap(p, size);
			}
			close(fd);
		}
	}
	else if (there)
	{
		int8_t flag;
		for (int i = 0; i < 3; i++)
			B.readByte(in, &flag);
		ReadString(in, &json);
	}
	std::lock_guard<std::mutex> hold(question->lock);
	question->json.swap(json);
	question->answered = true;
	question->changed.notify_all();
	return kOK;
}

// protobuf, as much as is needed
static void
Varint(std::string& out, unsigned long long v)
{
	for (; v >= 0x80; v >>= 7)
		out += (char) (v | 0x80);
	out += (char) v;
}
static void Key(std::string& out, int field, int wire)	{ Varint(out, (unsigned long long) (field << 3 | wire)); }
static void Text(std::string& out, int field, const std::string& s)	{ Key(out, field, 2); Varint(out, s.size()); out += s; }
static void Float(std::string& out, int field, float f)	{ Key(out, field, 5); out.append((const char*) &f, 4); }

// HWRInputProto: the page the size of the tablet's, the strokes where they
// are on it (the engine reckons sizes from the tablet's resolution)
static std::string
InputProto(const WordReaderPoint* points, const long* counts, long strokes, float scale, long width, long height)
{
	std::string out;
	Text(out, 1, "en_US");				// lang
	Text(out, 2, "Text");				// contentType
	Text(out, 4, "MS_ON_SCREEN");		// recognizerType: MyScript, on the tablet
	Float(out, 5, (float) width);		// viewWidth, viewHeight
	Float(out, 6, (float) height);
	Key(out, 10, 0);					// recognizeText
	out += (char) 1;
	for (long i = 0; i < strokes; i++)
	{
		// (a stroke of one point is sent twice: it needs a down and an up)
		long n = counts[i], sent = n > 1 ? n : 2;
		for (long j = 0; j < sent && n > 0; j++)
		{
			const WordReaderPoint& p = points[j < n ? j : n - 1];
			std::string e;
			Float(e, 1, p.fX * scale);
			Float(e, 2, p.fY * scale);
			Key(e, 3, 0);
			Varint(e, (unsigned long long) (p.fMs > 0 ? p.fMs : 0) << 1);	// sint64
			Float(e, 4, 0.5f);			// the pressure
			int kind = j == 0 ? 0 : j == sent - 1 ? 2 : 1;		// eventType DOWN, MOVE, UP
			if (kind != 0)
			{
				Key(e, 6, 0);
				Varint(e, (unsigned long long) kind);
			}
			Text(out, 15, e);
		}
		points += n;
	}
	return out;
}

static bool
Send(AIBinder* service, AIBinder* callback, const std::string& proto)
{
	int fd = ASharedMemory_create("newton-word", proto.size());
	if (fd < 0)
		return false;
	void* p = mmap(nullptr, proto.size(), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED)
	{
		close(fd);
		return false;
	}
	memcpy(p, proto.data(), proto.size());
	munmap(p, proto.size());
	AParcel* in = nullptr;
	AParcel* out = nullptr;
	Status err = B.prepare(service, &in);
	if (err == kOK) err = B.writeFile(in, fd);
	if (err == kOK) err = B.writeBinder(in, callback);
	if (err == kOK)
		err = B.transact(service, kBatchRecognize, &in, &out, kOneWay);		// (takes `in`)
	else if (in != nullptr)
		B.deleteParcel(in);
	if (out != nullptr)
		B.deleteParcel(out);
	close(fd);
	return err == kOK;
}

static QuestionRef
Ask(const WordReaderPoint* points, const long* counts, long strokes)
{
	long width = 0, height = 0;
	float scale = HostAndroidDisplayScale(&width, &height);
	QuestionRef question = std::make_shared<Question>();
	AIBinder* callback = B.newBinder(gCallbackClass, new QuestionRef(question));
	bool sent = false;
	{
		std::lock_guard<std::mutex> hold(gLock);
		if (gService != nullptr)
			sent = Send(gService, callback, InputProto(points, counts, strokes, scale, width, height));
	}
	B.decStrong(callback);			// (the service has it, while it needs it)
	return sent ? question : nullptr;
}

// On a thread of its own: the service bound, and the engine started by a
// first question (a dash), which takes it most of a second.
static void
Connect(void)
{
	std::thread([] {
		pthread_setname_np(pthread_self(), "nt-boox");
		bool bound = Bind();
		{
			std::unique_lock<std::mutex> hold(gLock);
			gBinding = false;
			gBound = bound;
			if (!bound)
			{
				gRestUntil = Now() + 60000;
				return;
			}
			if (!gWanted)			// (turned off again meanwhile)
			{
				gBound = false;
				hold.unlock();
				Unbind();
				return;
			}
			gChanged.wait_for(hold, std::chrono::seconds(20), [] { return gService != nullptr; });
			if (gService == nullptr)
				return;
		}
		static const WordReaderPoint dash[] = { { 100, 100, 0 }, { 105, 100, 40 }, { 110, 100, 80 } };
		static const long counts[] = { 3 };
		long long start = Now();
		QuestionRef question = Ask(dash, counts, 1);
		if (question == nullptr)
			return;
		std::unique_lock<std::mutex> hold(question->lock);
		if (question->changed.wait_for(hold, std::chrono::seconds(10), [&] { return question->answered; }))
			LOG("the handwriting engine started: %lld ms", Now() - start);
	}).detach();
}

static void
BooxUse(bool on)
{
	bool unbind = false;
	{
		std::lock_guard<std::mutex> hold(gLock);
		gWanted = on;
		if (on && !gBound && !gBinding)
		{
			gBinding = true;
			gRestUntil = 0;
			Connect();
		}
		if (!on && gBound)
		{
			unbind = true;
			gBound = false;
			if (gService != nullptr)
				B.decStrong(gService);
			gService = nullptr;
		}
	}
	if (unbind)
		Unbind();
}

// (the machine's thread alone asks, and looks for the answer)
static QuestionRef		gQuestion;

static bool
BooxAsk(const WordReaderPoint* points, const long* counts, long strokes)
{
	{
		std::lock_guard<std::mutex> hold(gLock);
		if (!gWanted || Now() < gRestUntil)
			return false;
		if (gService != nullptr && !B.isAlive(gService))
		{
			// (Android starts it again, and says so to the connection)
			B.decStrong(gService);
			gService = nullptr;
		}
		if (gService == nullptr)
		{
			if (!gBound && !gBinding)
			{
				gBinding = true;
				Connect();
			}
			return false;
		}
	}
	gQuestion = Ask(points, counts, strokes);
	return gQuestion != nullptr;
}

static int
BooxAnswer(WordReaderAnswer* answer)
{
	std::string json;
	{
		std::lock_guard<std::mutex> hold(gQuestion->lock);
		if (!gQuestion->answered)
			return kWordReaderWaiting;
		json.swap(gQuestion->json);
	}
	gQuestion = nullptr;
	{
		std::lock_guard<std::mutex> hold(gLock);
		gSilent = 0;
	}
	return ParseMyScriptWord(json.c_str(), answer) ? kWordReaderAnswered : kWordReaderNothing;
}

// A service that says nothing three times running is left alone for a
// while: the word being read waits for each question.
static void
BooxGiveUp(void)
{
	gQuestion = nullptr;
	std::lock_guard<std::mutex> hold(gLock);
	if (++gSilent < 3)
		return;
	gSilent = 0;
	gRestUntil = Now() + 30000;
	LOG("the handwriting service does not answer: not asked for 30 seconds");
}

static const SWordReader kBooxReader = { "Boox", "Use Boox handwriting engine", BooxUse, BooxAsk, BooxAnswer, BooxGiveUp, false };

const SWordReader*
HostBooxReader(void)
{
	JavaFrame java;
	JNIEnv* env = java.env;
	if (env == nullptr || !java.pushed || java.activity == nullptr)
		return nullptr;
	// the service, as the package manager knows it (the manifest's <queries>)
	jmethodID getManager = env->GetMethodID(env->GetObjectClass(java.activity), "getPackageManager", "()Landroid/content/pm/PackageManager;");
	jobject manager = env->CallObjectMethod(java.activity, getManager);
	jclass nameClass = env->FindClass("android/content/ComponentName");
	jobject name = env->NewObject(nameClass, env->GetMethodID(nameClass, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V"),
		env->NewStringUTF(kPackage), env->NewStringUTF(kService));
	jmethodID getInfo = env->GetMethodID(env->GetObjectClass(manager), "getServiceInfo",
		"(Landroid/content/ComponentName;I)Landroid/content/pm/ServiceInfo;");
	env->CallObjectMethod(manager, getInfo, name, (jint) 0);
	if (env->ExceptionCheck())
	{
		env->ExceptionClear();				// NameNotFoundException: not a Boox
		return nullptr;
	}
	if (!LoadBinder())
		return nullptr;
	gConnectionClass = B.defineClass("android.app.IServiceConnection", Same, Nothing, ConnectionTransact);
	gCallbackClass = B.defineClass("com.onyx.android.sdk.hwr.service.HWROutputCallback", Same, DropQuestion, CallbackTransact);
	gServiceClass = B.defineClass("com.onyx.android.sdk.hwr.service.IHWRService", Same, Nothing, NoTransact);
	if (gConnectionClass == nullptr || gCallbackClass == nullptr || gServiceClass == nullptr)
		return nullptr;
	gConnection = B.newBinder(gConnectionClass, nullptr);
	LOG("this tablet has a handwriting service");
	return &kBooxReader;
}
