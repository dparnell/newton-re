/*
	File:		host/HostInkReader.cpp

	Contains:	The project's own reader of handwritten words as a
				WordReader.h one - HostInkReader.h.
*/

#include <thread>				// before anything else: a C header first upsets libc++'s locale support
#include <mutex>
#include <chrono>
#include <condition_variable>
#include <system_error>

#include "HostInkReader.h"
#include "InkReader.h"
#include "small/SmallReader.h"		// (WholePoint and WholeWord)

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#if defined(__linux__)
#include <unistd.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <pthread.h>
#endif


// A word to be read (no <vector> or <string>: they reach <locale.h>, which
// intl/Locale.h shadows on a case-insensitive file system)
struct InkJob
{
	InkReaderPoint*	fPoints;		// malloc'd, as fCounts; nil for no word
	long*			fCounts;
	long			fStrokes;
	unsigned long	fQuestion;		// its number
};

// (never destroyed: the thread waits on them still when newton exits, and
// glibc's pthread_cond_destroy waits for whoever does)
static std::mutex&				gLock = *new std::mutex;
static std::condition_variable&	gChanged = *new std::condition_variable;
static InkJob					gJob;					// the next word, under gLock
static unsigned long			gQuestion = 0;			// the last one asked; its answer, once gAnswered
static bool						gAnswered = false;
static WordReaderAnswer			gAnswer;
static bool						gStarted = false;
static bool						gOn = false;
static InkReaderModel*			gModel = nullptr;
static InkReaderWords*			gWords = nullptr;
static char						gDir[4096];		// with its slash

// Learning (all under gLock): the last words asked about, by the time each
// began, and those to be learnt, which the reading thread does when it has no
// word to read
struct KeptInk
{
	InkJob			fInk;				// fPoints nil for none; fQuestion the last use of the place
	unsigned long	fKey;
	char			fText[kWordReaderMaxLength];	// what it says, once it is to be learnt; "" until then
};
const long						kKept		= 64;	// (the Newton remembers forty words)
const long						kSaveEvery	= 10;	// words learnt between two savings,
const long						kSaveAfter	= 15;	// or seconds with nothing to do after one
static KeptInk					gKept[kKept];
static InkJob					gAsked;				// the last word asked about, until it is kept
static bool						gLearn = false;		// on
static bool						gLearnt = false;	// the model holds what was learnt (the thread's)
static bool						gForget = false;	// to be forgotten
static bool						gSaveNow = false;
static long						gWordsLearnt = 0;
static char						gHand[1100] = "";	// the file; "" for none


static bool
IsFile(const char* path)
{
	struct stat st;
	return stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFREG;
}


// The directory with model.bin and words.tsv ==> whether there is one
static bool
FindFiles(void)
{
	const char* env = getenv("NEWTON_INKREADER");
	if (env != nullptr && env[0] != 0)
		snprintf(gDir, sizeof(gDir) - 32, "%s%s", env, env[strlen(env) - 1] == '/' ? "" : "/");
	else
	{
		gDir[0] = 0;
#if defined(__linux__)
		char exe[4000];
		ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
		exe[n > 0 ? n : 0] = 0;
		char* slash = strrchr(exe, '/');
		if (slash != nullptr)
		{
			slash[1] = 0;
			snprintf(gDir, sizeof(gDir) - 32, "%sinkreader/", exe);
		}
#endif
	}
	if (gDir[0] == 0)
		return false;
	char path[sizeof(gDir)];
	snprintf(path, sizeof(path), "%smodel.bin", gDir);
	if (!IsFile(path))
		return false;
	snprintf(path, sizeof(path), "%swords.tsv", gDir);
	return IsFile(path);
}


static void
FreeInk(InkJob* job)
{
	free(job->fPoints);
	free(job->fCounts);
	job->fPoints = nullptr;
	job->fCounts = nullptr;
}


static bool
CopyInk(const InkJob& from, InkJob* to)
{
	long total = 0;
	for (long i = 0; i < from.fStrokes; i++)
		total += from.fCounts[i];
	*to = from;
	to->fPoints = (InkReaderPoint*) malloc((size_t) (total > 0 ? total : 1) * sizeof(InkReaderPoint));
	to->fCounts = (long*) malloc((size_t) (from.fStrokes > 0 ? from.fStrokes : 1) * sizeof(long));
	if (to->fPoints == nullptr || to->fCounts == nullptr)
	{
		FreeInk(to);
		return false;
	}
	memcpy(to->fPoints, from.fPoints, (size_t) total * sizeof(InkReaderPoint));
	memcpy(to->fCounts, from.fCounts, (size_t) from.fStrokes * sizeof(long));
	return true;
}


// (under gLock) the oldest word waiting to be learnt; nil for none
static KeptInk*
NextLesson(void)
{
	KeptInk* next = nullptr;
	for (KeptInk& kept : gKept)
		if (kept.fInk.fPoints != nullptr && kept.fText[0] != 0 && (next == nullptr || kept.fInk.fQuestion < next->fInk.fQuestion))
			next = &kept;
	return next;
}


static void
DropKept(void)
{
	for (KeptInk& kept : gKept)
		FreeInk(&kept.fInk);
	FreeInk(&gAsked);
}


static bool
SomethingToLearn(void)
{
	return gForget || gSaveNow || gLearn != gLearnt || (gLearn && NextLesson() != nullptr);
}


// (the thread's, with nothing to read; `hold` has gLock, and is let go while
// the model or the file is worked on, which nobody else touches)
static void
Learn(std::unique_lock<std::mutex>& hold, long* unsaved)
{
	char path[sizeof(gHand)];
	strcpy(path, gHand);
	if (gForget)
	{
		gForget = false;
		*unsaved = 0;
		gWordsLearnt = 0;
		hold.unlock();
		ForgetInkWords(gModel);
		if (path[0] != 0)
			remove(path);
		hold.lock();
		return;
	}
	KeptInk* lesson = gLearn && gLearnt ? NextLesson() : nullptr;
	const bool save = *unsaved > 0 && (gSaveNow || !gLearn || *unsaved >= kSaveEvery);
	gSaveNow = false;
	if (save)
	{
		*unsaved = 0;
		if (path[0] == 0)
			return;
		hold.unlock();
		if (!SaveInkWords(gModel, path))
			fprintf(stderr, "[host] our handwriting reader: what it learnt could not be kept in %s\n", path);
		hold.lock();
		return;
	}
	if (gLearn != gLearnt)
	{
		const bool on = gLearnt = gLearn;
		hold.unlock();
		ForgetInkWords(gModel);
		if (on && path[0] != 0 && IsFile(path) && !LoadInkWords(gModel, path))
			fprintf(stderr, "[host] our handwriting reader: %s is damaged, or another network's: it learns anew\n", path);
		const long words = InkWordsLearnt(gModel);
		hold.lock();
		gWordsLearnt = words;
		return;
	}
	if (lesson == nullptr)
		return;
	InkJob job = lesson->fInk;
	lesson->fInk.fPoints = nullptr;
	lesson->fInk.fCounts = nullptr;
	char text[kWordReaderMaxLength];
	strcpy(text, lesson->fText);
	hold.unlock();
	const bool learnt = LearnInkWord(gModel, job.fPoints, job.fCounts, job.fStrokes, text);
	FreeInk(&job);
	const long words = InkWordsLearnt(gModel);
	hold.lock();
	if (learnt)
		(*unsaved)++;
	if (!gForget)
		gWordsLearnt = words;
}


// Words Rosetta may have taken for one, "the gas", are cut apart as the ink
// reader's package does it, which is in whole numbers: 65536 is 1
#include "package/rules.inc"
#include "package/cut.inc"

static void
CutWords(const InkJob& job, char* out)
{
	out[0] = 0;
	long total = 0;
	for (long i = 0; i < job.fStrokes; i++)
		total += job.fCounts[i];
	WholePoint* whole = (WholePoint*) malloc(2 * (total + 1) * sizeof(WholePoint));
	InkReaderPoint* piece = (InkReaderPoint*) malloc((total + 1) * sizeof(InkReaderPoint));
	WholeWord cut;
	if (whole != nullptr && piece != nullptr)
	{
		for (long i = 0; i < total; i++)
			whole[i] = {(int32_t) lroundf(job.fPoints[i].fX * 8), (int32_t) lroundf(job.fPoints[i].fY * 8)};
		if (Cut(whole, job.fCounts, job.fStrokes, whole + total, &cut,
				[&](const WholePoint* p, const long* counts, long strokes, WholeWord* word) {
			long n = 0;
			for (long i = 0; i < strokes; i++)
				for (long j = 0; j < counts[i]; j++, n++)
					piece[n] = {p[n].fX / 8.f, p[n].fY / 8.f};
			InkReaderWord read;
			if (ReadInk(gModel, gWords, piece, counts, strokes, &read, 1) < 1)
				return false;
			snprintf(word->fText, sizeof(word->fText), "%s", read.fText);
			word->fScore = (int32_t) (read.fScore * 65536);
			return true; }) && strlen(cut.fText) < (size_t) kWordReaderMaxLength)
			strcpy(out, cut.fText);
	}
	free(whole);
	free(piece);
}


// The thread that reads, and learns when it has nothing to read
static void
Reader(void)
{
#if defined(__linux__)
	pthread_setname_np(pthread_self(), "nt-inkreader");	// (for a look at what it costs: top -H)
	// (below newton's own tasks, so that the writer's ink and Rosetta go first)
	setpriority(PRIO_PROCESS, (id_t) syscall(SYS_gettid), 10);
#endif
	long unsaved = 0;
	for (;;)
	{
		InkJob job;
		{
			std::unique_lock<std::mutex> hold(gLock);
			const auto something = [] { return gJob.fPoints != nullptr || SomethingToLearn(); };
			if (unsaved == 0)
				gChanged.wait(hold, something);
			else if (!gChanged.wait_for(hold, std::chrono::seconds(kSaveAfter), something))
				gSaveNow = true;
			if (gJob.fPoints == nullptr)
			{
				Learn(hold, &unsaved);
				continue;
			}
			job = gJob;
			gJob.fPoints = nullptr;
		}
		InkReaderWord out[kWordReaderMaxWords];
		long n = ReadInk(gModel, gWords, job.fPoints, job.fCounts, job.fStrokes, out, kWordReaderMaxWords);
		char cut[kWordReaderMaxLength] = "";
		if (n > 0 && out[0].fScore < kCutUnder / 65536.)
			CutWords(job, cut);
		free(job.fPoints);
		free(job.fCounts);
		std::lock_guard<std::mutex> hold(gLock);
		if (job.fQuestion != gQuestion)			// (asked anew since)
			continue;
		gAnswer.fCount = 0;
		strcpy(gAnswer.fCut, cut);
		for (long i = 0; i < n; i++)
		{
			if (strlen(out[i].fText) >= (size_t) kWordReaderMaxLength)
				continue;
			strcpy(gAnswer.fWords[gAnswer.fCount], out[i].fText);
			gAnswer.fChances[gAnswer.fCount++] = (float) out[i].fScore;
		}
		gAnswered = true;
	}
}


static void
InkUse(bool on)
{
	std::lock_guard<std::mutex> hold(gLock);
	gOn = on;
	if (!on)
		return;
	if (gModel == nullptr)
	{
		char path[sizeof(gDir)];
		snprintf(path, sizeof(path), "%smodel.bin", gDir);
		gModel = LoadInkReaderModel(path);
		snprintf(path, sizeof(path), "%swords.tsv", gDir);
		gWords = gModel != nullptr ? LoadInkReaderWords(path) : nullptr;
		if (gModel == nullptr || gWords == nullptr)
		{
			fprintf(stderr, "[host] our handwriting reader: %s%s could not be read, or is damaged: it stays off\n", gDir,
					gModel == nullptr ? "model.bin" : "words.tsv");
			FreeInkReaderModel(gModel);		// (so that both are tried again when next turned on)
			gModel = nullptr;
		}
		else
			fprintf(stderr, "[host] our handwriting reader: %s\n", gDir);
	}
	if (gModel != nullptr && gWords != nullptr && !gStarted)
	{
#if defined(__cpp_exceptions)
		try
		{
			std::thread(Reader).detach();
			gStarted = true;
		}
		catch (const std::system_error&)
		{
			fprintf(stderr, "[host] our handwriting reader: no thread for it: it stays off\n");
		}
#else
		std::thread(Reader).detach();
		gStarted = true;
#endif
	}
}


// The word handed to the thread, in place of one it has not begun
static bool
InkAsk(const WordReaderPoint* points, const long* counts, long strokes)
{
	std::lock_guard<std::mutex> hold(gLock);
	gAnswered = false;
	gQuestion++;
	if (gJob.fPoints != nullptr)
	{
		free(gJob.fPoints);
		free(gJob.fCounts);
		gJob.fPoints = nullptr;
	}
	if (!gOn || !gStarted)
		return false;
	long total = 0;
	for (long i = 0; i < strokes; i++)
		total += counts[i];
	InkJob job;
	job.fPoints = (InkReaderPoint*) malloc((total > 0 ? total : 1) * sizeof(InkReaderPoint));
	job.fCounts = (long*) malloc((strokes > 0 ? strokes : 1) * sizeof(long));
	if (job.fPoints == nullptr || job.fCounts == nullptr)
	{
		free(job.fPoints);
		free(job.fCounts);
		return false;
	}
	memcpy(job.fCounts, counts, strokes * sizeof(long));
	for (long i = 0; i < total; i++)
		job.fPoints[i] = {points[i].fX, points[i].fY};
	job.fStrokes = strokes;
	job.fQuestion = gQuestion;
	FreeInk(&gAsked);
	if (gLearn)
		CopyInk(job, &gAsked);
	gJob = job;
	gChanged.notify_one();
	return true;
}


// The word just asked about, kept under its key: in the place of an earlier
// asking about it (its strokes were grouped anew), or of the oldest
static void
InkKeep(unsigned long key)
{
	std::lock_guard<std::mutex> hold(gLock);
	key &= 0x1fffffff;						// (as a Newton integer has it)
	if (!gLearn || gAsked.fPoints == nullptr)
		return;
	KeptInk* place = nullptr;
	for (KeptInk& kept : gKept)
	{
		if (kept.fInk.fPoints != nullptr && kept.fKey == key)
		{
			place = &kept;
			break;
		}
		if (place == nullptr || (place->fInk.fPoints != nullptr
			&& (kept.fInk.fPoints == nullptr || kept.fInk.fQuestion < place->fInk.fQuestion)))
			place = &kept;
	}
	FreeInk(&place->fInk);
	place->fInk = gAsked;
	place->fKey = key;
	place->fText[0] = 0;
	gAsked.fPoints = nullptr;
	gAsked.fCounts = nullptr;
}


static KeptInk*
FindKept(unsigned long key)
{
	for (KeptInk& kept : gKept)
		if (kept.fInk.fPoints != nullptr && kept.fKey == (key & 0x1fffffff))
			return &kept;
	return nullptr;
}


static bool
InkKept(unsigned long key)
{
	std::lock_guard<std::mutex> hold(gLock);
	return gLearn && FindKept(key) != nullptr;
}


static void
InkLearn(unsigned long key, const char* text)
{
	if (strchr(text, ' ') != nullptr)			// (words cut apart: a space is never read)
		return;
	std::lock_guard<std::mutex> hold(gLock);
	KeptInk* kept = gLearn ? FindKept(key) : nullptr;
	if (kept == nullptr || strlen(text) >= sizeof(kept->fText))
		return;
	strcpy(kept->fText, text);
	gChanged.notify_one();
}


void
HostInkReaderSetFile(const char* storePath)
{
	std::lock_guard<std::mutex> hold(gLock);
	const int n = storePath != nullptr ? snprintf(gHand, sizeof(gHand), "%s.hand", storePath) : 0;
	if (n <= 0 || (size_t) n >= sizeof(gHand))
		gHand[0] = 0;
}


void
HostInkLearn(bool on)
{
	std::lock_guard<std::mutex> hold(gLock);
	gLearn = on;
	if (!on)
		DropKept();
	gChanged.notify_one();
}


bool
HostInkLearning(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	return gLearn;
}


void
HostInkForget(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	DropKept();
	gWordsLearnt = 0;
	if (gStarted)
	{
		gForget = true;			// (the thread's to do: it may be learning, or writing the file)
		gChanged.notify_one();
	}
	else if (gHand[0] != 0)
		remove(gHand);
}


long
HostInkWordsLearnt(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	return gLearn && gStarted ? gWordsLearnt : -1;
}


static int
InkAnswer(WordReaderAnswer* answer)
{
	std::lock_guard<std::mutex> hold(gLock);
	if (!gAnswered)
		return kWordReaderWaiting;
	*answer = gAnswer;
	return answer->fCount > 0 ? kWordReaderAnswered : kWordReaderNothing;
}


static const SWordReader kInkReader = { "Ours", "Ink Reader", InkUse, InkAsk, InkAnswer, nullptr, true, InkKeep, InkKept, InkLearn };


const SWordReader*
HostInkReader(void)
{
	return FindFiles() ? &kInkReader : nullptr;
}
