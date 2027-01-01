/*
	File:		host/android/HostSpeech.cpp

	Contains:	Dictation's listening (HostDictation.h): the microphone and the
				engine of DictationServe.  When the button (or a key over the
				cable) asks for it, a microphone stream of its own feeds
				Moonshine small streaming (the model in <files>/sm-model), and
				each finished line is queued for the Newton.  The audio
				callback only copies into a buffer.  Nothing here runs
				NewtonScript or keeps the sound; the thread sleeps until wanted.

				<files>/dictation.log: numbers only, never words.  With a file
				<files>/phrases.on there when a dictation starts (it is taken
				away at once), that dictation's phrases are written to
				<files>/phrases.txt.

				While another application has the microphone Android may give
				silence instead: that is logged, and listening goes on (the two
				quiet minutes end it).
*/

#include <aaudio/AAudio.h>
#include <android/log.h>
#include <dirent.h>
#include <pthread.h>
#include <unistd.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include "moonshine-c-api.h"
#include "HostAndroid.h"
#include "../HostDictation.h"

extern void	(*gHostRegisterExtra)(void);	// (HostOrientation.cpp)
extern void	(*gHostExtraSend)(void);		// (HostKeyboard.cpp)
void	RegisterHostDictation(void);		// (HostDictationNewton.cpp, whose Newton headers stay there)
void	HostSendDictation(void);
bool	HostDictationAsleep(void);

#define SAY(...) __android_log_print(ANDROID_LOG_INFO, "dict", __VA_ARGS__)

namespace {
const size_t kRing = 16000 * 30;		// 30 s: more than it may ever be behind
int16_t gRing[kRing];
std::atomic<size_t> gHave{0};
std::atomic<bool> gMicGone{false};	// the system took the stream away
std::atomic<bool> gAway{false};		// the application left

aaudio_data_callback_result_t
Take(AAudioStream*, void*, void* data, int32_t n)
{
	const size_t at = gHave.load(std::memory_order_relaxed);
	for (int32_t i = 0; i < n; i++) gRing[(at + i) % kRing] = ((const int16_t*) data)[i];
	gHave.store(at + n, std::memory_order_release);
	return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void
Gone(AAudioStream*, void*, aaudio_result_t)
{
	gMicGone = true;		// (the stream may not be closed here)
}

double Now() { return DictationNow(); }

int
Threads()
{
	int n = 0;
	if (DIR* d = opendir("/proc/self/task")) { while (dirent* e = readdir(d)) if (e->d_name[0] != '.') n++; closedir(d); }
	return n;
}

long
Memory()	// VmRSS, KB
{
	long kb = 0; char line[160];
	if (FILE* f = fopen("/proc/self/status", "r")) { while (fgets(line, sizeof line, f)) sscanf(line, "VmRSS: %ld", &kb); fclose(f); }
	return kb;
}

// the finished lines (all of them, once the stream has stopped) queued (the listener wakes the Newton)
void
Queue(const transcript_t* out, double soundStart, size_t lost, bool stopped)
{
	if (out != nullptr)
		for (uint64_t i = 0; i < out->line_count; i++)
		{
			const transcript_line_t& l = out->lines[i];
			const DictationLine line = { l.id, stopped || l.is_complete != 0, l.text, l.start_time, l.duration };
			DictationLines(&line, 1, soundStart, lost / 16000.0, Now());
		}
}

class Speech : public DictationEngine
{
public:
	explicit Speech(const char* filesDir) : dir(filesDir) {}
	bool Away() override		{ return gAway; }
	bool Asleep() override		{ return HostDictationAsleep(); }
	bool MayRecord() override	{ return HostAndroidMayRecord(); }
	void AskToRecord() override	{ HostAndroidAskToRecord(); }

	DictationWhy Load() override
	{
		if (tr < 0)
		{
			if (access((dir + "/sm-model/encoder.ort").c_str(), R_OK) != 0) return kWhyNoModel;
			const int before = Threads();
			const long kb = Memory();
			const double t = Now();
			tr = moonshine_load_transcriber_from_files((dir + "/sm-model").c_str(), MOONSHINE_MODEL_ARCH_SMALL_STREAMING, nullptr, 0, MOONSHINE_HEADER_VERSION);
			if (tr < 0) { SAY("model not loaded: %s", moonshine_error_to_string(tr)); return kWhyFailed; }
			SAY("model loaded in %.2f s: %d threads more, %ld KB more", Now() - t, Threads() - before, Memory() - kb);
		}
		return kWhyNone;
	}

	bool Open() override;
	DictationWhy Step() override;
	void Close() override;

private:
	int Feed(size_t n);
	void Drop();

	const std::string dir;
	int tr = -1, stream = -1;
	AAudioStream* s = nullptr;
	std::vector<float> piece = std::vector<float>(1600);
	transcript_t* out = nullptr;
	size_t fed = 0, lost = 0, zeros = 0;
	DictationEar ear = {};
	double soundStart = 0, busy = 0, behind = 0;
	int err = 0, pieces = 0, peak = 0;
};

bool
Speech::Open()
{
	stream = moonshine_create_stream(tr, 0);
	if (stream < 0 || moonshine_start_stream(tr, stream) != 0) { SAY("no stream"); Drop(); return false; }
	AAudioStreamBuilder* b = nullptr;
	if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) { Drop(); return false; }
	AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_INPUT);
	AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
	AAudioStreamBuilder_setChannelCount(b, 1);
	AAudioStreamBuilder_setSampleRate(b, 16000);
	AAudioStreamBuilder_setDataCallback(b, Take, nullptr);
	AAudioStreamBuilder_setErrorCallback(b, Gone, nullptr);
	gMicGone = false;
	gHave = 0;
	aaudio_result_t r = AAudioStreamBuilder_openStream(b, &s);
	AAudioStreamBuilder_delete(b);
	if (r == AAUDIO_OK && AAudioStream_getSampleRate(s) != 16000) r = AAUDIO_ERROR_INVALID_RATE;
	if (r == AAUDIO_OK) r = AAudioStream_requestStart(s);
	if (r != AAUDIO_OK)
	{
		SAY("microphone refused: %s", AAudio_convertResultToText(r));
		DictationLog("microphone refused: %d", (int) r);
		Drop();
		return false;
	}
	soundStart = Now();
	fed = lost = zeros = 0;
	busy = behind = 0;
	err = pieces = peak = 0;
	out = nullptr;
	ear = { 0, soundStart, false };
	DictationStart(soundStart, unlink((dir + "/phrases.on").c_str()) == 0);		// (asked for over the cable: one dictation)
	SAY("LISTENING, %d threads, %ld KB", Threads(), Memory());
	return true;
}

int
Speech::Feed(size_t n)
{
	for (size_t i = 0; i < n; i++)
	{
		const int16_t v = gRing[(fed + i) % kRing];
		if (v > peak) peak = v;
		zeros = v == 0 ? zeros + 1 : 0;
		piece[i] = v / 32768.f;
	}
	fed += n;
	return moonshine_transcribe_add_audio_to_stream(tr, stream, piece.data(), n, 16000, 0);
}

DictationWhy
Speech::Step()
{
	const size_t have = gHave.load(std::memory_order_acquire);
	const DictationHeard heard = DictationHear(ear, have, zeros, Now());
	if (gMicGone || heard == kDictationGone) return kWhyMicGone;
	if (heard == kDictationSilent) DictationLog("the microphone gives only silence (another application may have it)");
	if (heard == kDictationBack) DictationLog("the microphone hears again");
	if (have - fed > kRing) { lost += have - fed - kRing; fed = have - kRing; }
	if (have - fed < 1600) { std::this_thread::sleep_for(std::chrono::milliseconds(100)); return kWhyNone; }
	const double t = Now();
	err = Feed(1600);
	if (!err && ++pieces % 5 == 0)
	{
		err = moonshine_transcribe_stream(tr, stream, 0, &out);
		if (!err) Queue(out, soundStart, lost, false);
		const double late = (gHave - fed) / 16000.0;
		if (late > behind) behind = late;
	}
	busy += Now() - t;
	return err ? kWhyFailed : kWhyNone;
}

// what was said up to here is still read and queued
void
Speech::Close()
{
	const double end = Now();
	const int32_t xruns = AAudioStream_getXRunCount(s);
	AAudioStream_requestStop(s);
	const size_t all = gHave;
	while (!err && fed < all) err = Feed(all - fed < 1600 ? all - fed : 1600);
	if (!err) err = moonshine_stop_stream(tr, stream);
	if (!err) err = moonshine_transcribe_stream(tr, stream, 0, &out);
	if (!err) Queue(out, soundStart, lost, true);
	DictationLog("dictation ends: sound %.1f s, busy %.0f%%, behind at most %.2f s, finished %.2f s, glitches %d, samples lost %zu, loudest %d, %ld KB, error %d",
		fed / 16000.0, fed ? 100 * busy / (fed / 16000.0) : 0, behind, Now() - end, xruns, lost, peak, Memory(), err);
	SAY("STOPPED");
	Drop();
}

void
Speech::Drop()
{
	if (s) AAudioStream_close(s);
	s = nullptr;
	if (stream >= 0) moonshine_free_stream(tr, stream);
	stream = -1;
}
}	// namespace

void
HostSpeechAway(bool away)
{
	gAway = away;
}

void
HostSpeechToggle(void)
{
	DictationWant(!DictationWanted());
}

void
HostSpeechStart(const char* filesDir)
{
	DictationFiles(filesDir);
	gHostRegisterExtra = RegisterHostDictation;		// (before the machine boots)
	gHostExtraSend = HostSendDictation;
	static Speech speech(filesDir);
	std::thread([]
	{
		pthread_setname_np(pthread_self(), "nt-speech");
		DictationServe(speech);
	}).detach();
}
