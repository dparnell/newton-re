/*
	File:		hal/host/HostSoundDriver.cpp

	Contains:	PMainSoundDriver: the host's sound output (HostSoundDriver.h).
*/

#include "HostSoundDriver.h"
#include "HostInterruptSources.h"
#include "CompMath.h"
#include "hal/Timer.h"
#include "SampleWords.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

PROTOCOL_IMPL_SOURCE_MACRO(PMainSoundDriver)
PROTOCOL_CLASSINFO(PMainSoundDriver, "PSoundDriver", "SoundOutput\0\0SoundInput\0\0", 0, 0, nil)

const long	kHostSoundRate = 21600;

static PMainSoundDriver*		gHostSoundDriver = nil;
static const HostSoundBackend*	gHostSoundBackend = nil;

static short*	gCaptured = nil;
static long		gCapturedCount = 0;
static long		gCapturedRoom = 0;
static long		gPlayedCount = 0;		// every sample played, kept or not

// The null backend keeps the first this many samples played (a test's
// sound is seconds long) and only counts the rest: a long session plays
// sounds all the while - the soak's clicks and slips - and every sample
// kept grew newton by some 18 MB an hour (docs/host-lp64.md, "Memory over
// time").  A minute at the host's rate.
const long		kCaptureLimit = 60 * 21600;


/*------------------------------------------------------------------------------
	The null backend: the samples kept.
------------------------------------------------------------------------------*/

static Boolean	gSetAside = false;		// what plays until the output stops is counted, not kept
static long		gSetAsideCount = 0;

static void
CapturePlay(const short* samples, long count)
{
	if (gSetAside)
	{
		gSetAsideCount += count;
		return;
	}
	gPlayedCount += count;
	if (gCapturedCount + count > kCaptureLimit)
		count = kCaptureLimit - gCapturedCount;
	if (count <= 0)
		return;
	if (gCapturedCount + count > gCapturedRoom)
	{
		long room = gCapturedRoom * 2;
		if (room < gCapturedCount + count)
			room = gCapturedCount + count + 0x4000;
		if (room > kCaptureLimit)
			room = kCaptureLimit;
		short* p = (short*) realloc(gCaptured, room * sizeof(short));
		if (p == NULL)
			return;
		gCaptured = p;
		gCapturedRoom = room;
	}
	memcpy(gCaptured + gCapturedCount, samples, count * sizeof(short));
	gCapturedCount += count;
}

static const short*	gSource = nil;
static long			gSourceCount = 0;
static long			gSourceAt = 0;

static void
SourceRecord(short* samples, long count)
{
	for (long i = 0; i < count; i++)
		samples[i] = (gSourceAt < gSourceCount) ? gSource[gSourceAt++] : 0;
}


void
HostSoundSetSource(const short* samples, long count)
{
	gSource = samples;
	gSourceCount = count;
	gSourceAt = 0;
}


static const HostSoundBackend	gNullBackend = { CapturePlay, SourceRecord };


const short*
HostSoundCaptured(long* count)
{
	*count = gCapturedCount;
	return gCaptured;
}


long
HostSoundPlayedCount(void)
{
	return gPlayedCount;
}


void
HostSoundClearCapture(void)
{
	gCapturedCount = 0;
	gPlayedCount = 0;
}


long
HostSoundSetAside(void)
{
	HostSoundClearCapture();
	if (gHostSoundDriver != nil && gHostSoundDriver->fRunning)
		gSetAside = true;
	return gSetAsideCount;
}


long
HostSoundSetAsideCount(void)
{
	return gSetAsideCount;
}


Boolean
HostSoundSettingAside(void)
{
	return gSetAside;
}


/*------------------------------------------------------------------------------
	The interrupt: a buffer played to its end.
------------------------------------------------------------------------------*/

static Boolean
SoundDeadline(Int64* when)
{
	PMainSoundDriver* driver = gHostSoundDriver;
	if (driver == nil || !driver->fPlaying)
		return false;
	*when = driver->fEnd;
	return true;
}


// The buffer that was playing done with, the next one started, and the
// server told (it refills the one just played and schedules it behind).
static void
SoundDeliver(void)
{
	PMainSoundDriver* driver = gHostSoundDriver;
	if (driver == nil || !driver->fPlaying)
		return;
	driver->fPlaying = false;
	driver->fQueue[0] = driver->fQueue[1];
	driver->fQueueSize[0] = driver->fQueueSize[1];
	driver->fQueue[1] = -1;
	driver->fQueued--;
	driver->StartPlaying();
	driver->OutputIntHandlerDispatcher();
}


static Int64	gInLength;			// how long the input buffer filling takes (StartRecording's)

// The input's: a buffer filled.
static Boolean
RecordDeadline(Int64* when)
{
	PMainSoundDriver* driver = gHostSoundDriver;
	if (driver == nil || !driver->fRecording)
		return false;
	*when = driver->fInEnd;
	return true;
}


static void
RecordDeliver(void)
{
	PMainSoundDriver* driver = gHostSoundDriver;
	if (driver == nil || !driver->fRecording)
		return;
	driver->fRecording = false;
	driver->fInQueue[0] = driver->fInQueue[1];
	driver->fInQueueSize[0] = driver->fInQueueSize[1];
	driver->fInQueue[1] = -1;
	driver->fInQueued--;
	Int64 due = driver->fInEnd;
	driver->StartRecording();
	// the next one is timed from when this one was full, not from when its
	// interrupt was delivered: a microphone does not wait, and the delays of
	// a long recording would add up until the backend had samples to throw
	// away (unless it is a whole buffer late already)
	Int64 now;
	GetClock(&now);
	if (driver->fRecording)
	{
		CompAdd(&gInLength, &due);
		if (CompCompare(&due, &now) > 0)
			driver->fInEnd = due;
	}
	driver->InputIntHandlerDispatcher();
}


static void
RegisterHostSoundDriver(void)
{
	PMainSoundDriver::ClassInfo()->Register();
	HostRegisterInterruptSource(SoundDeadline, SoundDeliver);
	HostRegisterInterruptSource(RecordDeadline, RecordDeliver);
}


void
HostInstallSoundDriver(const HostSoundBackend* backend)
{
	gHostSoundBackend = (backend != nil) ? backend : &gNullBackend;
	gHostRegisterSoundDriver = RegisterHostSoundDriver;
}


/*------------------------------------------------------------------------------
	P M a i n S o u n d D r i v e r
------------------------------------------------------------------------------*/

PMainSoundDriver*
PMainSoundDriver::New()
{
	fOutputProc = nil;
	fOutputRefCon = nil;
	fInputProc = nil;
	fInputRefCon = nil;
	fBuffer[0] = fBuffer[1] = 0;
	fBufferSize[0] = fBufferSize[1] = 0;
	fQueue[0] = fQueue[1] = -1;
	fQueueSize[0] = fQueueSize[1] = 0;
	fQueued = 0;
	fRunning = false;
	fPowered = false;
	fPlaying = false;
	fEnd.hi = 0;
	fEnd.lo = 0;
	fVolume = 0;
	fInBuffer[0] = fInBuffer[1] = 0;
	fInBufferSize[0] = fInBufferSize[1] = 0;
	fInQueue[0] = fInQueue[1] = -1;
	fInQueueSize[0] = fInQueueSize[1] = 0;
	fInQueued = 0;
	fInRunning = false;
	fInPowered = false;
	fRecording = false;
	fInEnd.hi = 0;
	fInEnd.lo = 0;
	fInGain = 0x80;
	fPlay = nil;
	fPlaySize = 0;
	if (gHostSoundBackend == nil)
		gHostSoundBackend = &gNullBackend;
	gHostSoundDriver = this;
	return this;
}


void
PMainSoundDriver::Delete()
{
	if (gHostSoundDriver == this)
		gHostSoundDriver = nil;
}


NewtonErr
PMainSoundDriver::SetSoundHardwareInfo(const TSoundDriverInfo* /*info*/)
{
	return noErr;
}


// As PCirrusSoundDriver answers at its top rate.
NewtonErr
PMainSoundDriver::GetSoundHardwareInfo(TSoundDriverInfo* info)
{
	info->fUnknown00 = 1;
	info->fUnknown04 = 1;
	info->fUnknown08 = 1;
	info->fSampleRate = kHostSoundRate << 16;
	info->fFormat = 6;					// 16-bit linear
	info->fSampleBits = 16;
	info->fUnknown18 = 1;
	return noErr;
}


NewtonErr
PMainSoundDriver::SetOutputBuffers(VAddr buffer1, ULong size1, VAddr buffer2, ULong size2)
{
	fBuffer[0] = buffer1;
	fBufferSize[0] = size1;
	fBuffer[1] = buffer2;
	fBufferSize[1] = size2;
	return noErr;
}


NewtonErr
PMainSoundDriver::SetInputBuffers(VAddr buffer1, ULong size1, VAddr buffer2, ULong size2)
{
	fInBuffer[0] = buffer1;
	fInBufferSize[0] = size1;
	fInBuffer[1] = buffer2;
	fInBufferSize[1] = size2;
	return noErr;
}


// A buffer put behind whatever is playing; an empty one says there is
// nothing more, which stops the output once the queue has run dry.
NewtonErr
PMainSoundDriver::ScheduleOutputBuffer(ULong which, ULong size)
{
	if (size == 0)
	{
		if (fRunning && !fPlaying && fQueued == 0)
			StopOutput();
		return noErr;
	}
	if (fQueued == 2)
		fQueued = 1;					// (the hardware's next-buffer register overwritten)
	fQueue[fQueued] = which & 1;
	fQueueSize[fQueued] = size;
	fQueued++;
	if (fRunning && !fPlaying)
		StartPlaying();
	return noErr;
}


// A buffer to fill, behind the one filling.
NewtonErr
PMainSoundDriver::ScheduleInputBuffer(ULong which, ULong size)
{
	if (size == 0)
		return noErr;
	if (fInQueued == 2)
		fInQueued = 1;
	fInQueue[fInQueued] = which & 1;
	fInQueueSize[fInQueued] = size;
	fInQueued++;
	if (fInRunning && !fRecording)
		StartRecording();
	return noErr;
}


// DEVIATION: the input gain ("Recording volume", 0 to 255) as a factor on
// the samples, in 4096ths - the ROM's PCirrusSoundDriver::InputVolume
// (0x0005a18c) looks the setting's high four bits up in a table (0x003777cc)
// and gives the codec the step it finds; the host's backends have no such
// amplifier.  The steps are taken for the 1.5 dB usual in such a codec (not
// established), and the setting the machine starts with, 128, for a factor
// of one: up to 4.5 dB louder, 18 dB softer.
static long
InputGainFactor(long gain)
{
	static const unsigned char kGainSteps[16] = { 0, 1, 3, 5, 7, 9, 10, 11, 12, 12, 13, 13, 14, 14, 15, 15 };	// ROM 0x003777cc
	gain = gain < 0 ? 0 : gain > 255 ? 255 : gain;
	long steps = kGainSteps[gain >> 4] - kGainSteps[0x80 >> 4];
	return steps == 0 ? 4096 : (long) (pow(10.0, steps * 1.5 / 20.0) * 4096.0 + 0.5);
}


// The buffer at the head of the queue filled, as the hardware would fill
// it over the time it takes: the samples are taken from the backend now,
// and the interrupt falls due when the last of them would have arrived.
void
PMainSoundDriver::StartRecording(void)
{
	if (fInQueued == 0)
		return;
	long which = fInQueue[0];
	long samples = fInQueueSize[0] / 2;
	short* buffer = (short*) fInBuffer[which];
	// (the backend's samples are the host's shorts; the buffer's are
	// big-endian, as the hardware's are - SampleWords.h)
	if (gHostSoundBackend->record != nil)
	{
		gHostSoundBackend->record(buffer, samples);
		long gain = InputGainFactor(fInGain);
		for (long i = 0; i < samples; i++)
		{
			long sample = buffer[i] * gain / 4096;
			PutSampleAt(buffer, i, (short) (sample > 32767 ? 32767 : sample < -32768 ? -32768 : sample));
		}
	}
	else
		memset(buffer, 0, samples * sizeof(short));
	GetClock(&fInEnd);
	gInLength.hi = 0;
	gInLength.lo = (ULong) (((long long) samples * kSeconds) / kHostSoundRate);
	CompAdd(&gInLength, &fInEnd);
	fRecording = true;
}


void
PMainSoundDriver::StartPlaying(void)
{
	if (fQueued == 0)
		return;
	long which = fQueue[0];
	long samples = fQueueSize[0] / 2;
	// (the buffer's samples are big-endian, as the hardware's are; the
	// backend is handed the host's shorts - SampleWords.h)
	if (samples > fPlaySize)
	{
		free(fPlay);
		fPlay = (short*) malloc(samples * sizeof(short));
		fPlaySize = (fPlay != nil) ? samples : 0;
	}
	if (fPlay != nil)
	{
		// DEVIATION: the output volume (the server's 16.16 decibels, the
		// loudest channel's) as a gain on the samples handed over - the
		// ROM's PCirrusSoundDriver::SetVolume (0x0005a414) sets the codec's
		// attenuation instead, and the host's backends have none of their
		// own; it was kept and never applied, so the volume slider changed
		// nothing.  Silence is 0x80000000; 0 dB and above, and the codec's
		// "never set"/"fixed" values (0x7fffffff, 0x7ffffffe), are full.
		long decibels = (Long32) fVolume;
		long gain = 32768;
		if (decibels == (Long32) 0x80000000)
			gain = 0;
		else if (decibels < 0)
			gain = (long) (pow(10.0, (decibels / 65536.0) / 20.0) * 32768.0 + 0.5);
		for (long i = 0; i < samples; i++)
		{
			long sample = GetSampleAt((const void*) fBuffer[which], i);
			fPlay[i] = (short) (sample * gain / 32768);
		}
		gHostSoundBackend->play(fPlay, samples);
	}
	GetClock(&fEnd);
	Int64 length = { 0, (ULong) (((long long) samples * kSeconds) / kHostSoundRate) };
	CompAdd(&length, &fEnd);
	fPlaying = true;
}


void		PMainSoundDriver::PowerOutputOn(long)	{ fPowered = true; }
void		PMainSoundDriver::PowerOutputOff(void)	{ fPowered = false; }
void		PMainSoundDriver::PowerInputOn(long)	{ fInPowered = true; }
void		PMainSoundDriver::PowerInputOff(void)	{ fInPowered = false; }


// The first buffer started; answers 1 - "schedule the other one too" - when
// only one is queued, so the server fills the second before the first ends
// and the output never waits on it.
NewtonErr
PMainSoundDriver::StartOutput(void)
{
	fRunning = true;
	if (!fPlaying)
		StartPlaying();
	return (fQueued < 2) ? 1 : noErr;
}


// The input started on the buffers scheduled.
NewtonErr
PMainSoundDriver::StartInput(void)
{
	fInRunning = true;
	if (!fRecording)
		StartRecording();
	return noErr;
}


// As PCirrusSoundDriver's: a running output stopped takes one last
// interrupt, which is how the server learns it has stopped.
NewtonErr
PMainSoundDriver::StopOutput(void)
{
	Boolean wasRunning = fRunning;
	fRunning = false;
	fPlaying = false;
	gSetAside = false;
	fQueued = 0;
	fQueue[0] = fQueue[1] = -1;
	if (!wasRunning)
		return noErr;
	long result = OutputIntHandler();
	if (fOutputProc != nil)
		fOutputProc(fOutputRefCon);
	return result;
}


NewtonErr
PMainSoundDriver::StopInput(void)
{
	fInRunning = false;
	fRecording = false;
	fInQueued = 0;
	fInQueue[0] = fInQueue[1] = -1;
	return noErr;
}
Boolean		PMainSoundDriver::OutputIsEnabled(void)		{ return fRunning; }
Boolean		PMainSoundDriver::InputIsEnabled(void)		{ return fInRunning; }
Boolean		PMainSoundDriver::OutputIsRunning(void)		{ return fRunning; }
Boolean		PMainSoundDriver::InputIsRunning(void)		{ return fInRunning; }
VAddr		PMainSoundDriver::CurrentOutputPtr(void)	{ return fPlaying ? fBuffer[fQueue[0]] : 0; }
VAddr		PMainSoundDriver::CurrentInputPtr(void)		{ return 0; }
void		PMainSoundDriver::OutputVolume(long decibels)	{ fVolume = decibels; }
long		PMainSoundDriver::OutputVolume(void)		{ return fVolume; }
void		PMainSoundDriver::InputVolume(long gain)	{ fInGain = gain; }
long		PMainSoundDriver::InputVolume(void)			{ return fInGain; }
void		PMainSoundDriver::EnableExtSoundSource(long)	{ }
void		PMainSoundDriver::DisableExtSoundSource(long)	{ }
long		PMainSoundDriver::OutputIntHandler(void)	{ return noErr; }
long		PMainSoundDriver::InputIntHandler(void)		{ return noErr; }
