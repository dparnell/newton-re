/*
	File:		host/android/AndroidMain.cpp

	Contains:	The Newton as an Android application: a NativeActivity whose
				library is newton itself (docs/host-android.md).  android_main
				runs on the thread the activity glue gives it and does what an
				event loop does - the activity's window to the display
				(HostAndroidSetWindow), its input to the pen (HostAndroidInput)
				- while the machine, newton's own main, runs on a thread of
				its own, the way the other hosts' windows leave it.

				Before the machine starts the object file it boots from and
				the word chooser's counts are copied out of the package's
				assets (an asset is not a file the machine can map), into the application's private directory,
				where its store is kept too; what the machine prints goes to
				the log (adb logcat -s newton).
*/

#include <thread>				// before anything else: a C header first upsets libc++'s locale support
#include <string>
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/stat.h>
#include <android/log.h>
#include <android/asset_manager.h>
#include <android_native_app_glue.h>

#include "HostAndroid.h"
#include "host/HostPenRecord.h"
#include "power/host/HostBattery.h"

extern "C" int	main(int argc, char** argv);		// host/newton.cpp's

#define LOG(...)	__android_log_print(ANDROID_LOG_INFO, "newton", __VA_ARGS__)

static const char*	kObjectsAsset = "romsrc-objects.bin";
static const char*	kWordsAsset = "english-words.bin";		// the word chooser's counts


// stdout and stderr to the log, a line at a time
static void
StartLogPipe(void)
{
	static int fds[2];
	if (pipe(fds) != 0)
		return;
	dup2(fds[1], 1);
	dup2(fds[1], 2);
	setvbuf(stdout, nullptr, _IOLBF, 0);
	setvbuf(stderr, nullptr, _IONBF, 0);
	std::thread([] {
		pthread_setname_np(pthread_self(), "nt-log");
		std::string line;
		char buffer[512];
		for (ssize_t n; (n = read(fds[0], buffer, sizeof(buffer))) > 0; )
			for (ssize_t i = 0; i < n; i++)
			{
				if (buffer[i] == '\n')
				{
					__android_log_write(ANDROID_LOG_INFO, "newton", line.c_str());
					HostPenRecordLine(line.c_str());	// (while "Log handwriting" is on)
					line.clear();
				}
				else
					line += buffer[i];
			}
	}).detach();
}


// whether the file at path holds exactly these bytes
static bool
FileHolds(const std::string& path, const std::vector<char>& bytes)
{
	struct stat st;
	if (stat(path.c_str(), &st) != 0 || (size_t) st.st_size != bytes.size())
		return false;
	FILE* f = fopen(path.c_str(), "rb");
	if (f == nullptr)
		return false;
	std::vector<char> held(bytes.size());
	bool same = fread(held.data(), 1, held.size(), f) == held.size() && held == bytes;
	fclose(f);
	return same;
}


// a file out of the assets, unless the copy is the same already.  The bytes
// are compared, not the size alone: the object file is padded, so that one
// build's is as long as the next's, and an update would go on running the old
// one.  Written beside and renamed, so that a copy cut short is never used.
static bool
ExtractAsset(android_app* app, const char* name, const std::string& to)
{
	AAsset* asset = AAssetManager_open(app->activity->assetManager, name, AASSET_MODE_STREAMING);
	if (asset == nullptr)
	{
		LOG("no %s in the package's assets", name);
		return false;
	}
	std::vector<char> bytes((size_t) AAsset_getLength(asset));
	size_t got = 0;
	for (int n; got < bytes.size() && (n = AAsset_read(asset, bytes.data() + got, bytes.size() - got)) > 0; )
		got += (size_t) n;
	AAsset_close(asset);
	if (got != bytes.size())
	{
		LOG("cannot read %s from the package's assets", name);
		return false;
	}
	if (FileHolds(to, bytes))
		return true;
	std::string part = to + ".part";
	FILE* f = fopen(part.c_str(), "wb");
	bool written = f != nullptr && fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
	if (f != nullptr && fclose(f) != 0)
		written = false;
	if (!written || rename(part.c_str(), to.c_str()) != 0)
	{
		LOG("cannot write %s", to.c_str());
		unlink(part.c_str());
		return false;
	}
	LOG("%s extracted: %ld bytes", name, (long) bytes.size());
	return true;
}


struct MachineArgs
{
	std::vector<std::string>	args;
};

static void*
MachineThread(void* arg)
{
	MachineArgs* m = (MachineArgs*) arg;
	pthread_setname_np(pthread_self(), "nt-machine");	// (newton's main: the boot, then the machine's own loop)
	std::vector<char*> argv;
	for (std::string& a : m->args)
		argv.push_back(const_cast<char*>(a.c_str()));
	argv.push_back(nullptr);
	int status = main((int) m->args.size(), argv.data());
	LOG("the machine ended: %d", status);
	_exit(status);
	return nullptr;
}


static void
OnCommand(android_app* app, int32_t command)
{
	switch (command)
	{
	case APP_CMD_INIT_WINDOW:
		HostAndroidSetWindow(app->window);
		break;
	case APP_CMD_TERM_WINDOW:
		HostAndroidSetWindow(nullptr);
		break;
	case APP_CMD_PAUSE:
		HostAndroidPaused(true);
		break;
	case APP_CMD_RESUME:
		HostAndroidPaused(false);
		break;
	case APP_CMD_DESTROY:
		HostAndroidDestroyed();
		break;
	}
}


static int32_t
OnInput(android_app* app, AInputEvent* event)
{
	(void) app;
	return HostAndroidInput(event);
}


extern "C" void
android_main(android_app* app)
{
	app->onAppCmd = OnCommand;
	app->onInputEvent = OnInput;
	StartLogPipe();
	{
		// (activity->env is the UI thread's: this thread gets its own)
		JNIEnv* env = nullptr;
		if (app->activity->vm->AttachCurrentThread(&env, nullptr) == JNI_OK)
			HostAndroidSetActivity(app->activity->vm, env, app->activity->clazz);
		HostBatterySetSource(HostAndroidBattery);
	}

	// an APK made with --diag shows the display report first
	if (AAsset* flag = AAssetManager_open(app->activity->assetManager, "diag.flag", AASSET_MODE_BUFFER))
	{
		AAsset_close(flag);
		HostAndroidSetDiag(true);
	}
	if (AAsset* flag = AAssetManager_open(app->activity->assetManager, "overlay.flag", AASSET_MODE_BUFFER))
	{
		AAsset_close(flag);
		HostAndroidSetOverlay(true);
	}
	std::string dir = app->activity->internalDataPath;
	mkdir(dir.c_str(), 0700);
	chdir(dir.c_str());
	// (the files a computer may copy over USB: the application's own directory
	// on the shared storage, closed to other applications)
	HostPenRecordDirectory(app->activity->externalDataPath);
	std::string objects = dir + "/" + kObjectsAsset;
	if (!ExtractAsset(app, kObjectsAsset, objects))
	{
		ANativeActivity_finish(app->activity);
		return;
	}
	// (beside the object file, where HostWordsFile looks; without it newton
	// runs, and "Choose words that fit" has nothing to choose by)
	ExtractAsset(app, kWordsAsset, dir + "/" + kWordsAsset);
	// (our own handwriting reader's, in a package made with them for experiments:
	// host/HostInkReader.h; an update without them takes the old ones away)
	std::string reader = dir + "/inkreader";
	mkdir(reader.c_str(), 0700);
	if (ExtractAsset(app, "inkreader-model.bin", reader + "/model.bin")
	 && ExtractAsset(app, "inkreader-words.tsv", reader + "/words.tsv"))
		setenv("NEWTON_INKREADER", reader.c_str(), 1);
	else
	{
		unlink((reader + "/model.bin").c_str());
		unlink((reader + "/words.tsv").c_str());
	}
	HostAndroidSetActive(true);

	static MachineArgs machine;
	machine.args = { "newton", "--objects", objects, "--store", dir + "/Internal.store" };
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, 16 << 20);
	pthread_t thread;
	pthread_create(&thread, &attr, MachineThread, &machine);

	// the event loop: until the activity is destroyed (the machine ends the process)
	while (!app->destroyRequested)
	{
		int events;
		android_poll_source* source;
		while (ALooper_pollOnce(-1, nullptr, &events, (void**) &source) >= 0)
		{
			if (source != nullptr)
				source->process(app, source);
			if (app->destroyRequested)
				break;
		}
	}
	_exit(0);
}
