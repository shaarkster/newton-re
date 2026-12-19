/*
	File:		host/HostInkReader.cpp

	Contains:	The project's own reader of handwritten words as a reader
				that only watches - HostInkReader.h.
*/

#include <thread>				// before anything else: a C header first upsets libc++'s locale support
#include <mutex>
#include <condition_variable>
#include <system_error>

#include "HostInkReader.h"
#include "InkReader.h"
#include "RecogTrace.h"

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


// A word waiting to be read (no <vector> or <string>: they reach
// <locale.h>, which intl/Locale.h shadows on a case-insensitive file system)
struct InkJob
{
	InkReaderPoint*	fPoints;		// malloc'd, as fCounts
	long*			fCounts;
	long			fStrokes;
	char			fRosetta[kWordReaderMaxLength];
	double			fAsked;
};

const long		kMaxWaiting = 8;		// words behind: the oldest is dropped

// (never destroyed: the reader thread still waits on them when newton
// exits, and glibc's pthread_cond_destroy waits for its waiters - for ever)
static std::mutex&				gLock = *new std::mutex;
static std::condition_variable&	gChanged = *new std::condition_variable;
static InkJob					gJobs[kMaxWaiting];		// a ring, under gLock
static long						gFirst = 0, gWaiting = 0;
static bool						gStarted = false;
static bool						gOn = false;
static InkReaderModel*			gModel = nullptr;
static InkReaderWords*			gWords = nullptr;
static char						gDir[4096];		// with its slash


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


// The thread that reads: one word at a time, the oldest first
static void
Reader(void)
{
#if defined(__linux__)
	pthread_setname_np(pthread_self(), "nt-inkreader");	// (for a look at what it costs: top -H)
	// (below newton's own tasks, so that the writer's ink and Rosetta go first)
	setpriority(PRIO_PROCESS, (id_t) syscall(SYS_gettid), 10);
#endif
	for (;;)
	{
		InkJob job;
		{
			std::unique_lock<std::mutex> hold(gLock);
			gChanged.wait(hold, [] { return gWaiting > 0; });
			job = gJobs[gFirst];
			gFirst = (gFirst + 1) % kMaxWaiting;
			gWaiting--;
		}
		double start = RecogTraceMs();
		InkReaderWord out[kWordReaderMaxWords];
		long n = ReadInk(gModel, gWords, job.fPoints, job.fCounts, job.fStrokes, out, kWordReaderMaxWords);
		free(job.fPoints);
		free(job.fCounts);
		double end = RecogTraceMs();
		char line[1024];
		int at = snprintf(line, sizeof(line), "reader: %.0f ms: Ours read %lu strokes as", end,
						  (unsigned long) job.fStrokes);
		if (n <= 0)
			at += snprintf(line + at, sizeof(line) - at, " nothing");
		for (long i = 0; i < n && at < (int) sizeof(line) - 100; i++)
			at += snprintf(line + at, sizeof(line) - at, " \"%s\"", out[i].fText);
		snprintf(line + at, sizeof(line) - at, "; Rosetta \"%s\": logged, %.0f ms (asked %.0f ms before)\n",
				 job.fRosetta, end - start, end - job.fAsked);
		fputs(line, stderr);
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
			fprintf(stderr, "[host] our handwriting reader: %s, logging beside Rosetta\n", gDir);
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


static void
InkLog(const WordReaderPoint* points, const long* counts, long strokes, const char* rosetta)
{
	std::lock_guard<std::mutex> hold(gLock);
	if (!gOn || !gStarted)
		return;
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
		return;
	}
	memcpy(job.fCounts, counts, strokes * sizeof(long));
	for (long i = 0; i < total; i++)
		job.fPoints[i] = {points[i].fX, points[i].fY};
	job.fStrokes = strokes;
	snprintf(job.fRosetta, sizeof(job.fRosetta), "%s", rosetta);
	job.fAsked = RecogTraceMs();
	if (gWaiting == kMaxWaiting)
	{
		fprintf(stderr, "reader: %.0f ms: Ours dropped a word, %ld behind\n", job.fAsked, gWaiting);
		free(gJobs[gFirst].fPoints);
		free(gJobs[gFirst].fCounts);
		gFirst = (gFirst + 1) % kMaxWaiting;
		gWaiting--;
	}
	gJobs[(gFirst + gWaiting) % kMaxWaiting] = job;
	gWaiting++;
	gChanged.notify_one();
}


static bool	InkAsk(const WordReaderPoint*, const long*, long)	{ return false; }
static int	InkAnswer(WordReaderAnswer*)						{ return kWordReaderNothing; }

static const SWordReader kInkReader = { "Ours", "Log our own reader's words", InkUse, InkAsk, InkAnswer, nullptr, InkLog };


const SWordReader*
HostInkReader(void)
{
	return FindFiles() ? &kInkReader : nullptr;
}
