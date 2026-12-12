/*
	File:		host/android/HostAudio.cpp

	Contains:	The host's loudspeaker over AAudio (HostAudio.h), which is
				what an Android tablet plays through (docs/host-android.md,
				"Sound").  The Linux one is host/alsa/HostAudio.cpp and
				answers the same six calls.

	HostAudioPlay is called from the sound server's own task as a DMA buffer
	starts and must come back at once, so it only copies the samples into a
	ring (a fifth of a second; what will not fit is dropped, as the ALSA and
	Windows ones drop it).  The stream takes them from there itself, through
	its data callback, and is given silence when the ring is empty - so it
	never runs dry.  Writing into the stream instead (the first version,
	2026-12-11) ran it dry between every two sounds; Android's track, disabled
	by the underrun, then waited for a start threshold before it played again,
	so a tap's click (a few hundred samples) sat in the stream and came out
	late, bunched with the next sound, whose middle then overflowed the stream
	and was dropped - the "double sound" the owner heard opening the Extras
	drawer (the trace below showed it).

	The stream stops itself after kIdleStopMs of silence, so that the audio
	path (and the speaker's amplifier) can rest, and the next buffer starts
	it again: a started stream takes the ring at once.  A stop is decided in
	the callback, which marks gIdleStopping before it looks at the ring a last
	time, and HostAudioPlay looks at the mark after it has filled the ring, so
	a sound handed over as the stream decides to stop is never left behind.

	The stream is shared (Android's mixer resamples the Newton's rate to the
	device's) and of the media kind, so the tablet's own volume (buttons, or
	the Boox's control centre) sets how loud it plays; the Newton's volume
	slider is applied to the samples by the host sound driver.  When the
	device goes away (headphones plugged in or out) the stream reports itself
	disconnected and is opened again on the next buffer.

	The trace: `adb shell setprop debug.newton.sound 1` (read as the stream
	opens, so set it before newton starts) logs each buffer handed over - when,
	how many samples, how many the ring took, its loudest sample and a
	fingerprint of its samples (the same sound handed over twice shows the
	same one) - and the stream's starts and stops and underruns.

	The microphone is an AAudio input stream filling a second ring, which
	HostMicrophoneRecord takes from.  It listens only while the Newton records:
	a thread of its own ("nt-mic"), started by the first buffer asked for, asks
	the user for the RECORD_AUDIO permission if it has not been given (Android's
	own question; the recording is silent until it is answered), opens the
	stream, and closes it and ends kMicIdleMs after the last buffer asked for -
	so Android's microphone sign is lit only while the Newton records, and the
	sound server's task never waits for Java or for the device.  What has not
	arrived yet is silence, but the sound begins only once the ring holds a
	cushion beyond what is asked, so that a burst arriving late does not cut a
	hole in a word.  Android hands over the microphone's plain samples, which
	are quiet (the owner's first recordings were barely heard) and hiss once
	they are brought up: NoiseCleaner.h turns the steady noise down, AutoLevel.h
	brings speech up to a level of its own, and the Newton's "Recording volume"
	is applied after it, by the host sound driver.
*/

#include "HostAudio.h"
#include "HostAndroid.h"
#include "AutoLevel.h"
#include "NoiseCleaner.h"

#include <atomic>
#include <mutex>
#include <aaudio/AAudio.h>
#include <android/log.h>
#include <pthread.h>
#include <sys/system_properties.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define nil 0			// (no Newton headers here, as in the other ones)

#define LOG(...)	__android_log_print(ANDROID_LOG_INFO, "newton", __VA_ARGS__)

static const long	kRingSize = 8192;					// samples, a power of two: more than a fifth of a second at 21600 Hz
static const long	kIdleStopMs = 2000;					// silence after which the stream stops itself

static AAudioStream*		gOut = nil;
static long					gOutRate = 0;
static long					gRingLimit = 0;				// the most the ring holds: a fifth of a second
static std::atomic<bool>	gDisconnected(false);		// (the error callback: the device went away)
static std::atomic<bool>	gIdleStopping(false);		// (the callback: stopping, the ring was empty)

// The ring: one writer (HostAudioPlay), one reader (the callback)
static short				gRing[kRingSize];
static std::atomic<long>	gRingHead(0);				// the next to play (the callback's)
static std::atomic<long>	gRingTail(0);				// where the next goes (HostAudioPlay's)

static inline long	RingCount(void)	{ return (gRingTail.load() - gRingHead.load()) & (kRingSize - 1); }


/*------------------------------------------------------------------------------
	The trace.
------------------------------------------------------------------------------*/

static bool			gTrace = false;
static long long	gTraceLast = 0;

static long long
NowMs(void)
{
	timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long long) t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void
TracePlay(const short* samples, long count, long taken, const char* started)
{
	unsigned long hash = 2166136261UL;
	long peak = 0;
	for (long i = 0; i < count; i++)
	{
		hash = (hash ^ (unsigned short) samples[i]) * 16777619UL;
		long a = samples[i] < 0 ? -samples[i] : samples[i];
		if (a > peak)
			peak = a;
	}
	long long now = NowMs();
	LOG("[sound] +%lld ms: %ld samples (%ld ms), %ld taken, peak %ld, #%08lx, ring %ld, underruns %d%s",
		gTraceLast ? now - gTraceLast : 0, count, count * 1000 / (gOutRate > 0 ? gOutRate : 1), taken, peak,
		hash & 0xffffffffUL, RingCount(), gOut ? AAudioStream_getXRunCount(gOut) : -1, started);
	gTraceLast = now;
}


/*------------------------------------------------------------------------------
	The stream's callbacks (on the audio system's own thread).
------------------------------------------------------------------------------*/

static aaudio_data_callback_result_t
DataCallback(AAudioStream*, void*, void* audioData, int32_t numFrames)
{
	static long silentFrames = 0;
	short* out = (short*) audioData;
	long head = gRingHead.load(), count = RingCount();
	long n = count < numFrames ? count : numFrames;
	for (long i = 0; i < n; i++)
		out[i] = gRing[(head + i) & (kRingSize - 1)];
	gRingHead.store((head + n) & (kRingSize - 1));
	if (n < numFrames)
		memset(out + n, 0, (size_t) (numFrames - n) * sizeof(short));
	if (n > 0)
	{
		silentFrames = 0;
		return AAUDIO_CALLBACK_RESULT_CONTINUE;
	}
	silentFrames += numFrames;
	if (silentFrames < gOutRate * kIdleStopMs / 1000)
		return AAUDIO_CALLBACK_RESULT_CONTINUE;
	// a long silence: stopped - unless a sound came as it was decided
	gIdleStopping.store(true);
	if (RingCount() > 0)
	{
		gIdleStopping.store(false);
		silentFrames = 0;
		return AAUDIO_CALLBACK_RESULT_CONTINUE;
	}
	silentFrames = 0;
	return AAUDIO_CALLBACK_RESULT_STOP;
}

static void
ErrorCallback(AAudioStream*, void*, aaudio_result_t error)
{
	if (error == AAUDIO_ERROR_DISCONNECTED)
		gDisconnected.store(true);			// (closed and opened again by HostAudioPlay, not here)
}


/*------------------------------------------------------------------------------
	An output stream for 16-bit mono at the rate, not started.  ==> nil if
	there is none.
------------------------------------------------------------------------------*/

static AAudioStream*
OpenOutput(long sampleRate)
{
	AAudioStreamBuilder* builder = nil;
	if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK)
		return nil;
	AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
	AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
	AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
	AAudioStreamBuilder_setChannelCount(builder, 1);
	AAudioStreamBuilder_setSampleRate(builder, (int32_t) sampleRate);
	AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_NONE);
	AAudioStreamBuilder_setDataCallback(builder, DataCallback, nil);
	AAudioStreamBuilder_setErrorCallback(builder, ErrorCallback, nil);
	AAudioStream* stream = nil;
	aaudio_result_t result = AAudioStreamBuilder_openStream(builder, &stream);
	AAudioStreamBuilder_delete(builder);
	if (result != AAUDIO_OK)
	{
		LOG("[host] no sound: %s", AAudio_convertResultToText(result));
		return nil;
	}
	gDisconnected.store(false);
	gIdleStopping.store(false);
	LOG("[host] sound: %ld Hz asked, %d Hz on the device, %d frames a burst",
		sampleRate, AAudioStream_getSampleRate(stream), AAudioStream_getFramesPerBurst(stream));
	return stream;
}


// the stream started if it is not playing (stopped while idle, or never
// started); ==> a word for the trace
static const char*
EnsureStarted(void)
{
	aaudio_stream_state_t state = AAudioStream_getState(gOut);
	if (gIdleStopping.load() || state == AAUDIO_STREAM_STATE_STOPPING)
	{
		// (stopping itself: let it finish, then start it again)
		aaudio_stream_state_t next = state;
		if (state == AAUDIO_STREAM_STATE_STARTED || state == AAUDIO_STREAM_STATE_STOPPING)
			AAudioStream_waitForStateChange(gOut, state, &next, 100LL * 1000 * 1000);
		state = next;
		if (state == AAUDIO_STREAM_STATE_STOPPING)
			AAudioStream_waitForStateChange(gOut, state, &state, 100LL * 1000 * 1000);
	}
	if (state == AAUDIO_STREAM_STATE_STARTED || state == AAUDIO_STREAM_STATE_STARTING)
		return "";
	gIdleStopping.store(false);
	aaudio_result_t result = AAudioStream_requestStart(gOut);
	if (result != AAUDIO_OK)
		LOG("[host] sound not started: %s", AAudio_convertResultToText(result));
	return ", started";
}


/*------------------------------------------------------------------------------
	The loudspeaker.
------------------------------------------------------------------------------*/

bool
HostAudioOpen(long sampleRate)
{
	if (gOut != nil)
		return true;
	char value[PROP_VALUE_MAX] = "";
	gTrace = __system_property_get("debug.newton.sound", value) > 0 && atoi(value) != 0;
	gOutRate = sampleRate;
	gRingLimit = sampleRate / 5 < kRingSize - 1 ? sampleRate / 5 : kRingSize - 1;
	gRingHead.store(0);
	gRingTail.store(0);
	gOut = OpenOutput(sampleRate);
	return gOut != nil;
}


void
HostAudioPlay(const short* samples, long count)
{
	if (count <= 0 || gOutRate == 0)
		return;
	if (gOut != nil && gDisconnected.load())
	{
		// the device went away: the stream opened again on the new one
		AAudioStream_close(gOut);
		gOut = nil;
	}
	if (gOut == nil)
	{
		gOut = OpenOutput(gOutRate);
		if (gOut == nil)
			return;
	}
	// into the ring, as much as fits
	long room = gRingLimit - RingCount();
	long taken = count < room ? count : (room > 0 ? room : 0);
	long tail = gRingTail.load();
	for (long i = 0; i < taken; i++)
		gRing[(tail + i) & (kRingSize - 1)] = samples[i];
	gRingTail.store((tail + taken) & (kRingSize - 1));
	const char* started = EnsureStarted();
	if (gTrace)
		TracePlay(samples, count, taken, started);
}


void
HostAudioClose(void)
{
	if (gOut != nil)
	{
		// what is in the ring let play (a second at most), then stopped
		for (int i = 0; i < 100 && RingCount() > 0 && AAudioStream_getState(gOut) == AAUDIO_STREAM_STATE_STARTED; i++)
		{
			timespec t = { 0, 10 * 1000 * 1000 };
			nanosleep(&t, nil);
		}
		AAudioStream_requestStop(gOut);
		aaudio_stream_state_t state = AAUDIO_STREAM_STATE_UNINITIALIZED;
		AAudioStream_waitForStateChange(gOut, AAUDIO_STREAM_STATE_STOPPING, &state, 1000LL * 1000 * 1000);
		AAudioStream_close(gOut);
		gOut = nil;
	}
	gOutRate = 0;
}


/*------------------------------------------------------------------------------
	The microphone.
------------------------------------------------------------------------------*/

static const long	kMicRingSize = 65536;				// samples, a power of two: three seconds at 21600 Hz
static const long	kMicIdleMs = 2000;					// with no buffer asked for this long, the stream is closed
static const long	kMicPollMs = 100;					// how often the thread looks
static const long	kMicCushionMs = 100;				// kept in the ring against a late burst

static std::mutex				gMicLock;				// (the thread's start and end)
static bool						gMicRunning = false;	// the thread is there to be joined
static bool						gMicDone = false;		// and has decided to end
static pthread_t				gMicThread;
static std::atomic<bool>		gMicClosing(false);
static std::atomic<bool>		gMicDisconnected(false);
static std::atomic<long long>	gMicAsked(0);			// when a buffer was last asked for
static long						gMicRate = 0;			// HostMicrophoneOpen's (0: closed)

// The ring: one writer (the input callback), one reader (HostMicrophoneRecord)
static short					gMicRing[kMicRingSize];
static std::atomic<long>		gMicHead(0);			// the oldest not taken (HostMicrophoneRecord's)
static std::atomic<long>		gMicTail(0);			// where the next goes (the callback's)
static bool						gMicFlowing = false;	// the cushion was there: samples are handed over (HostMicrophoneRecord's)

// for the line logged as the microphone closes
static std::atomic<long>		gMicHeard(0);			// samples that arrived
static std::atomic<long>		gMicDropped(0);			// did not fit in the ring
static std::atomic<long>		gMicMissing(0);			// silence handed over for what was late
static std::atomic<long>		gMicPeak(0);
static double					gMicSquares = 0;		// of what was handed over, before its level was set and after
static double					gMicLevelSquares = 0;
static long						gMicHanded = 0;

static NoiseCleaner				gMicCleaner;			// (HostMicrophoneRecord's, both)
static AutoLevel				gMicLevel;

static inline long	MicCount(void)	{ return (gMicTail.load() - gMicHead.load()) & (kMicRingSize - 1); }


static aaudio_data_callback_result_t
MicDataCallback(AAudioStream*, void*, void* audioData, int32_t numFrames)
{
	const short* in = (const short*) audioData;
	long room = kMicRingSize - 1 - MicCount();
	long n = numFrames < room ? numFrames : room;
	long tail = gMicTail.load(), peak = gMicPeak.load();
	for (long i = 0; i < n; i++)
	{
		long a = in[i] < 0 ? -(long) in[i] : in[i];
		if (a > peak)
			peak = a;
		gMicRing[(tail + i) & (kMicRingSize - 1)] = in[i];
	}
	gMicTail.store((tail + n) & (kMicRingSize - 1));
	gMicPeak.store(peak);
	gMicHeard.fetch_add(numFrames);
	gMicDropped.fetch_add(numFrames - n);
	return AAUDIO_CALLBACK_RESULT_CONTINUE;
}


static void
MicErrorCallback(AAudioStream*, void*, aaudio_result_t)
{
	gMicDisconnected.store(true);			// (closed and opened again by the thread, not here)
}


// An input stream for 16-bit mono at the rate, started.  ==> nil if there is none
static AAudioStream*
OpenInput(long sampleRate)
{
	AAudioStreamBuilder* builder = nil;
	if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK)
		return nil;
	AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_INPUT);
	AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
	AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
	AAudioStreamBuilder_setChannelCount(builder, 1);
	AAudioStreamBuilder_setSampleRate(builder, (int32_t) sampleRate);
	AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_NONE);
	AAudioStreamBuilder_setDataCallback(builder, MicDataCallback, nil);
	AAudioStreamBuilder_setErrorCallback(builder, MicErrorCallback, nil);
	gMicDisconnected.store(false);
	AAudioStream* stream = nil;
	aaudio_result_t result = AAudioStreamBuilder_openStream(builder, &stream);
	AAudioStreamBuilder_delete(builder);
	if (result == AAUDIO_OK)
	{
		result = AAudioStream_requestStart(stream);
		if (result != AAUDIO_OK)
			AAudioStream_close(stream);
	}
	if (result != AAUDIO_OK)
	{
		LOG("[host] the microphone could not be opened (%s); recording silence", AAudio_convertResultToText(result));
		return nil;
	}
	LOG("[host] microphone: listening, %ld Hz asked, %d Hz on the device, %d frames a burst",
		sampleRate, AAudioStream_getSampleRate(stream), AAudioStream_getFramesPerBurst(stream));
	return stream;
}


// The microphone's thread: there while the Newton records
static void*
MicThread(void*)
{
	pthread_setname_np(pthread_self(), "nt-mic");
	AAudioStream* in = nil;
	bool asked = false, failed = false;
	for (;;)
	{
		if (in != nil && gMicDisconnected.load())
		{
			// the device went away: opened again on the new one
			AAudioStream_close(in);
			in = nil;
		}
		if (in == nil && !failed)
		{
			if (HostAndroidMayRecord())
			{
				in = OpenInput(gMicRate);
				failed = (in == nil);		// (no more tries for this recording)
			}
			else if (!asked)
			{
				LOG("[host] microphone: asking for the permission; recording silence meanwhile");
				HostAndroidAskToRecord();
				asked = true;
			}
		}
		timespec t = { 0, kMicPollMs * 1000 * 1000 };
		nanosleep(&t, nil);
		std::lock_guard<std::mutex> lock(gMicLock);
		if (gMicClosing.load() || NowMs() - gMicAsked.load() > kMicIdleMs)
		{
			gMicDone = true;				// (a buffer asked for from now on starts another thread)
			break;
		}
	}
	if (in != nil)
	{
		AAudioStream_requestStop(in);
		AAudioStream_close(in);
		LOG("[host] microphone: closed; %ld samples heard, %ld dropped, %ld late, peak %ld; level %.0f brought to %.0f, gain %.1f at the end, noise %.0f",
			gMicHeard.load(), gMicDropped.load(), gMicMissing.load(), gMicPeak.load(),
			sqrt(gMicSquares / (gMicHanded > 0 ? gMicHanded : 1)), sqrt(gMicLevelSquares / (gMicHanded > 0 ? gMicHanded : 1)), gMicLevel.fGain, gMicCleaner.Noise());
	}
	return nil;
}


bool
HostMicrophoneOpen(long sampleRate)
{
	if (!HostAndroidHasMicrophone())
		return false;
	gMicClosing.store(false);
	gMicRate = sampleRate;
	return true;
}


void
HostMicrophoneRecord(short* samples, long count)
{
	long long now = NowMs();
	long long since = now - gMicAsked.load();
	if (gMicRate == 0)
	{
		memset(samples, 0, (size_t) count * sizeof(short));
		return;
	}
	{
		std::lock_guard<std::mutex> lock(gMicLock);
		gMicAsked.store(now);
		if (gMicRunning && gMicDone)
		{
			pthread_join(gMicThread, nil);	// (it has only its stream left to close)
			gMicRunning = false;
		}
		if (!gMicRunning)
		{
			gMicHeard.store(0);
			gMicDropped.store(0);
			gMicMissing.store(0);
			gMicPeak.store(0);
			gMicSquares = gMicLevelSquares = 0;
			gMicHanded = 0;
			gMicLevel = AutoLevel();
			gMicCleaner.Restart();
			gMicDone = false;
			gMicRunning = pthread_create(&gMicThread, nil, MicThread, nil) == 0;
		}
	}
	// a new recording, or one resumed: not what was heard in between
	if (since > 2 * count * 1000 / gMicRate + 200)
	{
		gMicHead.store(gMicTail.load());
		gMicFlowing = false;
	}
	long have = MicCount();
	if (!gMicFlowing)
		gMicFlowing = have >= count + gMicRate * kMicCushionMs / 1000;
	long n = !gMicFlowing ? 0 : (have < count ? have : count);
	long head = gMicHead.load();
	for (long i = 0; i < n; i++)
		samples[i] = gMicRing[(head + i) & (kMicRingSize - 1)];
	gMicHead.store((head + n) & (kMicRingSize - 1));
	for (long i = 0; i < n; i++)
		gMicSquares += (double) samples[i] * samples[i];
	gMicCleaner.Process(samples, n);
	gMicLevel.Process(samples, n, gMicRate);
	for (long i = 0; i < n; i++)
		gMicLevelSquares += (double) samples[i] * samples[i];
	gMicHanded += n;
	memset(samples + n, 0, (size_t) (count - n) * sizeof(short));
	if (gMicFlowing)
		gMicMissing.fetch_add(count - n);
	if (gTrace)
		LOG("[sound] microphone: +%lld ms: %ld samples asked, %ld handed over, %ld left; level %.0f, gain %.1f", since, count, n, MicCount(), gMicLevel.fLevel, gMicLevel.fGain);
}


void
HostMicrophoneClose(void)
{
	gMicClosing.store(true);
	if (gMicRunning)
	{
		pthread_join(gMicThread, nil);
		gMicRunning = false;
	}
	gMicRate = 0;
}
