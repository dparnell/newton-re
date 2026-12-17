/*
	File:		tools/android/hwrprobe/hwrprobe.cpp

	Contains:	A probe: can the Boox's own handwriting service be asked from
				C++, with no Java in the application?  (README.md here.)

				The service is com.onyx.android.ksync's KHwrService, exported
				with no permission; its engine is MyScript.  Its interface was
				read from the tablet's own copy (dexdump):

				  IHWRService, all calls one-way
				    3  batchRecognize(in ParcelFileDescriptor, HWROutputCallback)
				       the file is a protobuf HWRInputProto (below)
				  HWROutputCallback
				    1  read(in HWROutputArgs)  - `hwrResult` is JSON

				bindService wants a ServiceConnection, an interface only Java can
				implement.  Under it is android.app.IServiceConnection, a binder
				like any other: the probe implements that natively
				(libbinder_ndk) and hands it to the activity manager itself,
				which are hidden calls of Android's.

				Every `*.strokes` asset is sent in turn and the answer logged,
				tag `hwrprobe`,
				with the JSON in the application's files/answers.txt (README.md).
				Strokes file: "x y milliseconds down|move|up"
				as "x y t 0|1|2", one point a line.
*/

#include <android/asset_manager.h>
#include <android/binder_ibinder_jni.h>
#include <android/binder_parcel.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <android/sharedmem.h>
#include <jni.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "hwrprobe", __VA_ARGS__)

static std::mutex				gLock;
static std::condition_variable	gChanged;
static AIBinder*				gService = nullptr;
static bool						gAnswered = false;
static ANativeActivity*			gActivity = nullptr;
static FILE*					gAnswers = nullptr;		// answers.txt: name, tab, the JSON
static std::string				gAsked;

static void
Save(const std::string& json)
{
	if (gAnswers == nullptr)
		return;
	fprintf(gAnswers, "%s\t%s\n", gAsked.c_str(), json.c_str());
	fflush(gAnswers);
}

static long long
Now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

// --- protobuf, as much as is needed ------------------------------------------

static void
Varint(std::string& out, unsigned long long v)
{
	for (; v >= 0x80; v >>= 7)
		out += (char) (v | 0x80);
	out += (char) v;
}
static void Key(std::string& out, int field, int wire)	{ Varint(out, field << 3 | wire); }
static void Text(std::string& out, int field, const std::string& s)	{ Key(out, field, 2); Varint(out, s.size()); out += s; }
static void Bool(std::string& out, int field, bool b)	{ if (b) { Key(out, field, 0); out += (char) 1; } }
static void Float(std::string& out, int field, float f)	{ Key(out, field, 5); out.append((const char*) &f, 4); }

static std::string
InputProto(const char* strokes, const char* recognizer)
{
	std::string out;
	Text(out, 1, "en_US");				// lang
	Text(out, 2, "Text");				// contentType
	Text(out, 4, recognizer);			// recognizerType
	Float(out, 5, 1536);				// viewWidth, viewHeight
	Float(out, 6, 2048);
	Bool(out, 10, true);				// recognizeText
	float x, y;
	long long t;
	int kind, used;
	for (const char* p = strokes; sscanf(p, "%f %f %lld %d%n", &x, &y, &t, &kind, &used) == 4; p += used)
	{
		std::string e;
		Float(e, 1, x);
		Float(e, 2, y);
		Key(e, 3, 0);
		Varint(e, (unsigned long long) t << 1);		// sint64, never negative
		Float(e, 4, 0.5f);				// the pressure
		if (kind != 0)					// eventType DOWN 0, MOVE 1, UP 2; pointerType PEN 0
		{
			Key(e, 6, 0);
			Varint(e, kind);
		}
		Text(out, 15, e);
	}
	return out;
}

// --- binder ------------------------------------------------------------------

static void*	OnCreate(void* args)	{ return args; }
static void		OnDestroy(void*)		{}
static binder_status_t	NoTransact(AIBinder*, transaction_code_t, const AParcel*, AParcel*)	{ return STATUS_UNKNOWN_TRANSACTION; }

static bool
StringAllocator(void* data, int32_t length, char** buffer)
{
	std::string* s = (std::string*) data;
	if (length < 0)
	{
		*s = "(null)";
		return true;
	}
	s->resize(length);
	*buffer = &(*s)[0];
	return true;
}

static std::string
ReadString(const AParcel* in)
{
	std::string s;
	if (AParcel_readString(in, &s, StringAllocator) != STATUS_OK)
		return "(unreadable)";
	if (!s.empty() && s.back() == 0)
		s.pop_back();
	return s;
}

// IServiceConnection.connected(in ComponentName, IBinder, boolean dead)
static binder_status_t
ConnectionTransact(AIBinder*, transaction_code_t code, const AParcel* in, AParcel*)
{
	if (code != 1)
		return STATUS_UNKNOWN_TRANSACTION;
	int32_t there = 0;
	AParcel_readInt32(in, &there);
	std::string package, name;
	if (there)
	{
		package = ReadString(in);
		name = ReadString(in);
	}
	AIBinder* service = nullptr;
	binder_status_t err = AParcel_readStrongBinder(in, &service);
	LOG("connected: %s/%s binder %p (%d)", package.c_str(), name.c_str(), (void*) service, err);
	std::lock_guard<std::mutex> hold(gLock);
	gService = service;
	gChanged.notify_all();
	return STATUS_OK;
}

// HWROutputCallback.read(in HWROutputArgs): a file or null, three flags, the JSON
static binder_status_t
CallbackTransact(AIBinder*, transaction_code_t code, const AParcel* in, AParcel*)
{
	if (code != 1)
		return STATUS_UNKNOWN_TRANSACTION;
	int32_t there = 0;
	AParcel_readInt32(in, &there);
	std::string file = ReadString(in);		// writeParcelable: the class's name, null for none
	if (file != "(null)")
	{
		// Java's ParcelFileDescriptor.writeToParcel: [has a status channel: 0]
		// [the file, a binder object of 24 bytes].  libbinder_ndk reads only
		// AIDL's form of it, with a "not null" 1 in front, so that is made.
		int fd = -1;
		AParcel* copy = AParcel_create();
		AParcel_writeInt32(copy, 1);
		binder_status_t err = AParcel_appendFrom(in, copy, AParcel_getDataPosition(in), 28);
		AParcel_setDataPosition(copy, 0);
		if (err == STATUS_OK)
			err = AParcel_readParcelFileDescriptor(copy, &fd);
		AParcel_delete(copy);
		size_t size = fd >= 0 ? ASharedMemory_getSize(fd) : 0;
		LOG("the answer is a file, %d, %zu bytes (%d)", fd, size, err);
		std::string json;
		void* p = size > 0 ? mmap(nullptr, size, PROT_READ, MAP_SHARED, fd, 0) : MAP_FAILED;
		if (p != MAP_FAILED)
		{
			json.assign((const char*) p, size);
			munmap(p, size);
		}
		if (fd >= 0)
			close(fd);
		Save(json);
	}
	else
	{
		int8_t a = 0, b = 0, c = 0;
		AParcel_readByte(in, &a);
		AParcel_readByte(in, &b);
		AParcel_readByte(in, &c);
		std::string json = ReadString(in);
		LOG("flags %d %d %d, %zu characters", a, b, c, json.size());
		Save(json);
	}
	std::lock_guard<std::mutex> hold(gLock);
	gAnswered = true;
	gChanged.notify_all();
	return STATUS_OK;
}

static bool
Threw(JNIEnv* env, const char* where)
{
	if (!env->ExceptionCheck())
		return false;
	LOG("java threw at %s", where);
	env->ExceptionDescribe();
	env->ExceptionClear();
	return true;
}

static bool
Bind(JNIEnv* env, AIBinder* connection)
{
	jclass threadClass = env->FindClass("android/app/ActivityThread");
	if (Threw(env, "ActivityThread")) return false;
	jmethodID current = env->GetStaticMethodID(threadClass, "currentActivityThread", "()Landroid/app/ActivityThread;");
	if (Threw(env, "currentActivityThread")) return false;
	jmethodID appThread = env->GetMethodID(threadClass, "getApplicationThread", "()Landroid/app/ActivityThread$ApplicationThread;");
	if (Threw(env, "getApplicationThread")) return false;
	jobject caller = env->CallObjectMethod(env->CallStaticObjectMethod(threadClass, current), appThread);
	if (Threw(env, "the application thread")) return false;

	jclass amClass = env->FindClass("android/app/ActivityManager");
	jmethodID getService = env->GetStaticMethodID(amClass, "getService", "()Landroid/app/IActivityManager;");
	if (Threw(env, "ActivityManager.getService")) return false;
	jobject am = env->CallStaticObjectMethod(amClass, getService);
	if (Threw(env, "getService")) return false;

	jclass stub = env->FindClass("android/app/IServiceConnection$Stub");
	if (Threw(env, "IServiceConnection$Stub")) return false;
	jmethodID asInterface = env->GetStaticMethodID(stub, "asInterface", "(Landroid/os/IBinder;)Landroid/app/IServiceConnection;");
	if (Threw(env, "asInterface")) return false;
	jobject conn = env->CallStaticObjectMethod(stub, asInterface, AIBinder_toJavaBinder(env, connection));
	if (Threw(env, "the connection")) return false;

	jclass intentClass = env->FindClass("android/content/Intent");
	jobject intent = env->NewObject(intentClass, env->GetMethodID(intentClass, "<init>", "()V"));
	jmethodID setClassName = env->GetMethodID(intentClass, "setClassName", "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;");
	env->CallObjectMethod(intent, setClassName, env->NewStringUTF("com.onyx.android.ksync"),
		env->NewStringUTF("com.onyx.android.ksync.service.KHwrService"));
	if (Threw(env, "the intent")) return false;

	jclass iam = env->FindClass("android/app/IActivityManager");
	jmethodID bind = env->GetMethodID(iam, "bindService",
		"(Landroid/app/IApplicationThread;Landroid/os/IBinder;Landroid/content/Intent;Ljava/lang/String;"
		"Landroid/app/IServiceConnection;JLjava/lang/String;I)I");
	if (Threw(env, "IActivityManager.bindService")) return false;
	jint bound = env->CallIntMethod(am, bind, caller, (jobject) nullptr, intent, (jobject) nullptr, conn,
		(jlong) 1 /* BIND_AUTO_CREATE */, env->NewStringUTF("re.newton.hwrprobe"), (jint) 0);
	if (Threw(env, "bindService")) return false;
	LOG("bindService answered %d", bound);
	return bound > 0;
}

static bool
Recognize(AIBinder* service, AIBinder* callback, const std::string& proto)
{
	int fd = ASharedMemory_create("hwrprobe", proto.size());
	void* p = mmap(nullptr, proto.size(), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED)
		return false;
	memcpy(p, proto.data(), proto.size());
	munmap(p, proto.size());

	AParcel* in = nullptr;
	AParcel* out = nullptr;
	binder_status_t err = AIBinder_prepareTransaction(service, &in);
	if (err == STATUS_OK) err = AParcel_writeParcelFileDescriptor(in, fd);
	if (err == STATUS_OK) err = AParcel_writeStrongBinder(in, callback);
	if (err == STATUS_OK) err = AIBinder_transact(service, 3, &in, &out, FLAG_ONEWAY);
	AParcel_delete(out);
	close(fd);
	LOG("batchRecognize sent, %zu bytes (%d)", proto.size(), err);
	return err == STATUS_OK;
}

static void
Probe(void)
{
	JNIEnv* env = nullptr;
	gActivity->vm->AttachCurrentThread(&env, nullptr);

	AIBinder_Class* connClass = AIBinder_Class_define("android.app.IServiceConnection", OnCreate, OnDestroy, ConnectionTransact);
	AIBinder_Class* callClass = AIBinder_Class_define("com.onyx.android.sdk.hwr.service.HWROutputCallback", OnCreate, OnDestroy, CallbackTransact);
	AIBinder_Class* hwrClass = AIBinder_Class_define("com.onyx.android.sdk.hwr.service.IHWRService", OnCreate, OnDestroy, NoTransact);
	AIBinder* connection = AIBinder_new(connClass, nullptr);
	AIBinder* callback = AIBinder_new(callClass, nullptr);

	if (Bind(env, connection))
	{
		std::unique_lock<std::mutex> hold(gLock);
		gChanged.wait_for(hold, std::chrono::seconds(20), [] { return gService != nullptr; });
		AIBinder* service = gService;
		hold.unlock();
		if (service == nullptr)
			LOG("no connection in 20 seconds");
		else if (!AIBinder_associateClass(service, hwrClass))
			LOG("the service is not an IHWRService");
		else
		{
			gAnswers = fopen((std::string(gActivity->internalDataPath) + "/answers.txt").c_str(), "w");
			AAssetDir* dir = AAssetManager_openDir(gActivity->assetManager, "");
			while (const char* name = AAssetDir_getNextFileName(dir))
			{
				if (strstr(name, ".strokes") == nullptr)
					continue;
				AAsset* a = AAssetManager_open(gActivity->assetManager, name, AASSET_MODE_BUFFER);
				std::string text((const char*) AAsset_getBuffer(a), AAsset_getLength(a));
				AAsset_close(a);
				gAsked = name;
				gAnswered = false;
				long long start = Now();
				if (!Recognize(service, callback, InputProto(text.c_str(), "MS_ON_SCREEN")))
					continue;
				std::unique_lock<std::mutex> wait(gLock);
				bool ok = gChanged.wait_for(wait, std::chrono::seconds(30), [] { return gAnswered; });
				LOG("%s: %s after %lld ms", name, ok ? "answered" : "NO ANSWER", Now() - start);
			}
			AAssetDir_close(dir);
		}
	}
	LOG("probe: done");
	gActivity->vm->DetachCurrentThread();
}

extern "C" __attribute__((visibility("default"))) void
ANativeActivity_onCreate(ANativeActivity* activity, void*, size_t)
{
	if (gActivity != nullptr)
		return;
	gActivity = activity;
	std::thread(Probe).detach();
}
