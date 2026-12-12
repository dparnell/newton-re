/*
	test_AutoLevel - the microphone's automatic level (host/AutoLevel.h):
	quiet speech brought up, loud speech left alone and never cut off, and a
	pause not turned into noise; and the steady noise under it turned down
	(host/NoiseCleaner.h).
*/

#include "host/AutoLevel.h"
#include "host/NoiseCleaner.h"
#include <stdio.h>
#include <stdlib.h>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const long	kRate = 21600;
static short		gSamples[2160];

// seconds of a 300 Hz tone of the amplitude through the level, in the
// buffers the sound server asks for; ==> the last buffer's peak
static long
Tone(AutoLevel& level, double amplitude, double seconds)
{
	static long at = 0;
	long peak = 0;
	for (long done = 0; done < seconds * kRate; done += 2160)
	{
		for (long i = 0; i < 2160; i++, at++)
			gSamples[i] = (short) (amplitude * sin(at * 2 * 3.14159265358979 * 300 / kRate));
		level.Process(gSamples, 2160, kRate);
		peak = 0;
		for (long i = 0; i < 2160; i++)
			peak = labs(gSamples[i]) > peak ? labs(gSamples[i]) : peak;
	}
	return peak;
}

// Words - a third of a second of five harmonics of 150 Hz, as long a pause - in
// white noise of the RMS `noise`, through the cleaner for 12 seconds; the last
// six's level in the words and in the pauses (their middles)
// (digitalSilence: the first half second all noughts, as Android gives while a
// microphone starts)
static void
Words(double noise, double* word, double* pause, bool digitalSilence = false)
{
	static NoiseCleaner cleaner;
	cleaner = NoiseCleaner();
	double sum[2] = { 0, 0 };
	long n[2] = { 0, 0 };
	srand(1);
	const long spell = kRate / 3;
	for (long at = 0; at < 12 * kRate; at += 2160)
	{
		for (long i = 0; i < 2160; i++)
		{
			double v = 0;
			if ((at + i) / spell % 2 == 0)
				for (long h = 1; h <= 5; h++)
					v += 600 * sin((at + i) * 2 * 3.14159265358979 * 150 * h / kRate);
			double hiss = 0;
			for (long r = 0; r < 12; r++)
				hiss += (double) rand() / RAND_MAX - 0.5;
			gSamples[i] = digitalSilence && at + i < kRate / 2 ? 0 : (short) (v + hiss * noise);
		}
		cleaner.Process(gSamples, 2160);
		for (long i = 0; i < 2160; i++)
		{
			long when = at + i - NoiseCleaner::kSize;			// (it comes out that much later)
			if (when < 6 * kRate || when % spell < spell / 3 || when % spell > spell * 5 / 6)
				continue;
			long quiet = when / spell % 2;
			sum[quiet] += (double) gSamples[i] * gSamples[i];
			n[quiet]++;
		}
	}
	*word = sqrt(sum[0] / n[0]);
	*pause = sqrt(sum[1] / n[1]);
	printf("noise %.0f (taken for %.0f): words %.0f, pauses %.0f\n", noise, cleaner.Noise(), *word, *pause);
}

int main()
{
	// the cleaner: the words (an RMS of 600 * sqrt(5 / 2) = 949) come through
	// within a decibel, and the noise goes down by ten at least
	double word, pause;
	Words(100, &word, &pause);
	EXPECT(word > 845 && word < 1060);
	EXPECT(pause < 32);
	Words(100, &word, &pause, true);
	EXPECT(word > 845 && word < 1060);
	EXPECT(pause < 32);
	Words(0, &word, &pause);
	EXPECT(word > 845 && word < 1060);
	EXPECT(pause < 2);

	// quiet speech (an amplitude of 900 is an RMS of 636) comes up to the level aimed at
	AutoLevel quiet;
	long peak = Tone(quiet, 900, 15);
	printf("quiet: 900 -> %ld, gain %.1f\n", peak, quiet.fGain);
	EXPECT(peak > 10000 && peak < 12500);
	// and a pause after it leaves the gain where it was: the room's noise is not brought up further
	float before = quiet.fGain;
	Tone(quiet, 30, 5);
	EXPECT(quiet.fGain == before);
	// nor is there ever more than the most
	AutoLevel faint;
	Tone(faint, 80, 60);
	EXPECT(faint.fGain <= AutoLevel::kMostGain);

	// loud speech is left nearly as it is (the top bent under), and a shout after quiet does not wrap or cut off
	AutoLevel loud;
	peak = Tone(loud, 20000, 1);
	printf("loud: 20000 -> %ld, gain %.1f\n", peak, loud.fGain);
	EXPECT(peak > 19000 && peak <= 20000);
	AutoLevel shout;
	Tone(shout, 900, 5);
	for (long i = 0; i < 2160; i++)
		gSamples[i] = i % 2 ? 32767 : -32768;
	shout.Process(gSamples, 2160, kRate);
	for (long i = 0; i < 2160; i++)
		EXPECT(i % 2 ? gSamples[i] > 20000 : gSamples[i] < -20000);

	printf(failures ? "test_AutoLevel: %d failures\n" : "test_AutoLevel: all passed\n", failures);
	return failures != 0;
}
