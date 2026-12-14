/*
	File:		host/AutoLevel.h

	Contains:	A microphone's level kept where speech can be heard, for a
				host whose system hands over the plain, quiet samples of its
				capture device (Android: host/android/HostAudio.cpp).  The
				MessagePad's codec had its microphone's amplifier set for
				its own microphone; a tablet's, held at arm's length, gives
				speech some twenty decibels down.

				The level is measured in pieces of a hundredth of a second
				and followed fast upwards and slowly (seconds) downwards, so
				a word does not swell and the pauses between sentences are
				not filled with the room's noise: a piece quieter than
				kRoomLevel is taken for a pause and leaves the level as it
				was.  The gain brings that level to kSpeechLevel, between
				one and kMostGain, and changes smoothly over a piece; what
				would still pass kKnee is bent under the full scale rather
				than cut off.

	Header-only, with no Newton headers (HostAudio.h says why).
*/

#ifndef __AUTOLEVEL_H
#define __AUTOLEVEL_H

#include <math.h>

struct AutoLevel
{
	static constexpr float	kSpeechLevel	= 8000;		// the level aimed at (RMS of 32767: -12 dB)
	static constexpr float	kRoomLevel		= 40;		// quieter than this is a pause
	static constexpr float	kMostGain		= 20;		// (26 dB)
	static constexpr float	kFirstLevel		= 1600;		// before anything has been heard (speech on a Boox Note Mini C)
	static constexpr float	kKnee			= 16000;

	float	fLevel = kFirstLevel;
	float	fGain = kSpeechLevel / kFirstLevel;

	// the gain the level asks for
	float
	Wanted(void) const
	{
		float gain = kSpeechLevel / fLevel;
		return gain < 1 ? 1 : gain > kMostGain ? kMostGain : gain;
	}

	// the samples, at sampleRate a second, levelled in place
	void
	Process(short* samples, long count, long sampleRate)
	{
		const long piece = sampleRate / 100;
		for (long at = 0; at < count; at += piece)
		{
			long n = count - at < piece ? count - at : piece;
			float sum = 0;
			for (long i = 0; i < n; i++)
				sum += (float) samples[at + i] * samples[at + i];
			float level = sqrtf(sum / n);
			if (level > fLevel)
				fLevel += (level - fLevel) * 0.3f;			// (in about 30 ms)
			else if (level > kRoomLevel)
				fLevel += (level - fLevel) * 0.004f;		// (in about 2.5 s)
			float from = fGain;
			fGain = Wanted();
			for (long i = 0; i < n; i++)
			{
				float v = samples[at + i] * (from + (fGain - from) * i / n);
				float a = fabsf(v);
				if (a > kKnee)
				{
					a = kKnee + (32767 - kKnee) * tanhf((a - kKnee) / (32767 - kKnee));
					v = v < 0 ? -a : a;
				}
				samples[at + i] = (short) v;
			}
		}
	}
};

#endif	/* __AUTOLEVEL_H */
