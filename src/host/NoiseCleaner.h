/*
	File:		host/NoiseCleaner.h

	Contains:	A microphone's steady noise - its hiss, a fan - turned down,
				under the speech as well as in the pauses, for a host whose
				system does not do it (Android: host/android/HostAudio.cpp).
				What AutoLevel.h brings up afterwards is then the voice.

				Spectral suppression: overlapping pieces of kSize samples,
				each turned into its spectrum.  In each band the noise is
				taken for the least the band falls to (a voice comes and
				goes, noise stays), rising slowly so that it follows a room;
				a band is turned down by how little of it stands above that
				noise (a Wiener gain, the estimate of what stands above
				smoothed from piece to piece - Ephraim and Malah's
				"decision-directed" one - which is what keeps the leftover
				noise from twinkling), and never by more than kLeast, so a
				pause keeps a quiet room in it rather than nothing.

				As many samples come out as go in, kSize later.

	Header-only, with no Newton headers (HostAudio.h says why).
*/

#ifndef __NOISECLEANER_H
#define __NOISECLEANER_H

#include <math.h>
#include <string.h>

struct NoiseCleaner
{
	static const long		kSize		= 512;			// 24 ms at 21600 Hz
	static const long		kHop		= kSize / 2;
	static const long		kBands		= kSize / 2 + 1;
	static constexpr double	kPi			= 3.14159265358979323846;	// (Windows has no M_PI)
	static constexpr float	kLeast		= 0.18f;		// the most a band is turned down (15 dB)
	static constexpr float	kSmooth		= 0.85f;		// of a band's power, piece to piece
	static constexpr float	kRise		= 1.006f;		// the noise, each piece it is below the band (2 dB a second)
	static constexpr float	kOver		= 2.2f;			// the least of a smoothed power is below its mean
	static constexpr float	kFirstNoise	= 20;			// the noise (RMS) before any has been heard
	static constexpr float	kNoSound	= 2;			// quieter (RMS) than any microphone: the device starting, not a room

	float	fWindow[kSize];
	float	fIn[kSize];				// the last kSize samples
	float	fOut[kSize];			// what is added up of the output
	float	fReady[kHop];			// finished samples, handed out as samples come in
	long	fAt = 0;				// in the hop
	float	fPower[kBands];			// each band's power, smoothed
	float	fNoise[kBands];			// and the noise in it
	float	fClean[kBands];			// the last piece's power after its gain
	bool	fHeard = false;

	NoiseCleaner()
	{
		memset(fIn, 0, sizeof(fIn));
		memset(fOut, 0, sizeof(fOut));
		memset(fReady, 0, sizeof(fReady));
		memset(fPower, 0, sizeof(fPower));
		memset(fClean, 0, sizeof(fClean));
		for (long i = 0; i < kSize; i++)
			fWindow[i] = sinf((float) kPi * (i + 0.5f) / kSize);		// (squared, two overlapping add up to one)
		for (long k = 0; k < kBands; k++)
			fNoise[k] = kFirstNoise * kFirstNoise * (kSize / 2) / kOver;
	}

	// a recording starts: nothing left of the last one but what the noise was
	void
	Restart(void)
	{
		memset(fIn, 0, sizeof(fIn));
		memset(fOut, 0, sizeof(fOut));
		memset(fReady, 0, sizeof(fReady));
		memset(fClean, 0, sizeof(fClean));
		fAt = 0;
		fHeard = false;
	}

	// the noise, as an RMS of samples
	float
	Noise(void) const
	{
		float sum = 0;
		for (long k = 0; k < kBands; k++)
			sum += fNoise[k] * kOver * (k == 0 || k == kBands - 1 ? 1 : 2);
		return sqrtf(sum / kSize / (kSize / 2));
	}

	void
	Process(short* samples, long count)
	{
		for (long i = 0; i < count; i++)
		{
			fIn[kHop + fAt] = samples[i];
			float v = fReady[fAt];
			samples[i] = (short) (v > 32767 ? 32767 : v < -32768 ? -32768 : v);
			if (++fAt == kHop)
			{
				Piece();
				fAt = 0;
			}
		}
	}

	void
	Piece(void)
	{
		float re[kSize], im[kSize];
		for (long i = 0; i < kSize; i++)
		{
			re[i] = fIn[i] * fWindow[i];
			im[i] = 0;
		}
		memmove(fIn, fIn + kHop, kHop * sizeof(float));
		Transform(re, im, -1);
		// noughts - what a device gives as it starts - say nothing of the
		// noise: taken for it, they left it at nought, which nothing rises from
		float sound = 0;
		for (long i = 0; i < kSize; i++)
			sound += re[i] * re[i] + im[i] * im[i];
		bool deviceOn = sqrtf(sound / kSize / (kSize / 2)) > kNoSound;
		for (long k = 0; k < kBands; k++)
		{
			float power = re[k] * re[k] + im[k] * im[k];
			if (deviceOn)
			{
				fPower[k] = fHeard ? kSmooth * fPower[k] + (1 - kSmooth) * power : power;
				fNoise[k] = fPower[k] < fNoise[k] ? fPower[k] : fNoise[k] * kRise;
			}
			float noise = fNoise[k] * kOver + 1e-3f;
			float above = power / noise - 1;
			float ratio = 0.96f * fClean[k] / noise + 0.04f * (above > 0 ? above : 0);
			float gain = ratio / (1 + ratio);
			if (gain < kLeast)
				gain = kLeast;
			fClean[k] = gain * gain * power;
			re[k] *= gain;
			im[k] *= gain;
			if (k > 0 && k < kBands - 1)
			{
				re[kSize - k] = re[k];
				im[kSize - k] = -im[k];
			}
		}
		if (deviceOn)
			fHeard = true;
		Transform(re, im, 1);
		for (long i = 0; i < kSize; i++)
			fOut[i] += re[i] / kSize * fWindow[i];
		memcpy(fReady, fOut, sizeof(fReady));
		memmove(fOut, fOut + kHop, kHop * sizeof(float));
		memset(fOut + kHop, 0, kHop * sizeof(float));
	}

	// the discrete Fourier transform of kSize numbers in place (radix 2; sign 1: back, not divided)
	static void
	Transform(float* re, float* im, int sign)
	{
		for (long i = 1, j = 0; i < kSize; i++)
		{
			long bit = kSize >> 1;
			for (; j & bit; bit >>= 1)
				j ^= bit;
			j ^= bit;
			if (i < j)
			{
				float t = re[i]; re[i] = re[j]; re[j] = t;
				t = im[i]; im[i] = im[j]; im[j] = t;
			}
		}
		for (long length = 2; length <= kSize; length <<= 1)
		{
			double angle = sign * 2 * kPi / length;
			for (long k = 0; k < length / 2; k++)
			{
				float c = (float) cos(angle * k), s = (float) sin(angle * k);
				for (long i = k; i < kSize; i += length)
				{
					long j = i + length / 2;
					float x = re[j] * c - im[j] * s, y = re[j] * s + im[j] * c;
					re[j] = re[i] - x;
					im[j] = im[i] - y;
					re[i] += x;
					im[i] += y;
				}
			}
		}
	}
};

#endif	/* __NOISECLEANER_H */
