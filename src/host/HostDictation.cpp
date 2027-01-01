/*
	File:		host/HostDictation.cpp

	Contains:	see HostDictation.h.
*/
#include "HostDictation.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {
struct Phrase { long number; std::u16string text; std::string utf8; double began, ended, ready; bool wantText, toldKept; };
struct Visit { double entered, left; };		// the caret in a password line
const size_t		kVisits = 64;
const double		kStillThere = 1e18;

std::mutex			gLock;			// the queue, the ids and the password marks
std::mutex			gFileLock;
std::deque<Phrase>	gQueue;
std::set<uint64_t>	gTaken;			// this dictation's lines already queued
std::string			gDir;
long				gNumber = 0;
std::deque<Visit>	gVisits;
bool				gWantText = false, gToldNoCaret = false, gToldFull = false, gFull = false, gFresh = false, gRetry = false, gSpoke = false;
double				gForgotten = -1e9, gLastRetry = -1e9;	// (all before gForgotten counts as a visit)
std::condition_variable& gNews = *new std::condition_variable;	// (with gLock) what the listener's thread waits for; never destroyed, as that would wait for the thread
uint64_t			gNewsCount = 0;
bool				gWanted = false, gChanged = false;
DictationState		gState = kDictationOff;
DictationWhy		gMessage = kWhyNone;
double				gHeardAt = 0;		// the last finished phrase, or the start of listening
double				gQuietAfter = 120;
std::atomic<int>	gMic{kMicNobody};
std::atomic<void (*)(void)>	gWake{nullptr};

void
News(void)		// (gLock held)
{
	gNewsCount++;
	gNews.notify_all();
}

bool
Due(void)		// (gLock held)
{
	return !gQueue.empty() || gFull || gChanged || gMessage != kWhyNone;
}

void
Wake(void)
{
	void (* const wake)(void) = gWake;
	if (DictationKickDue(DictationNow()) && wake != nullptr)
		wake();
}

void
Is(DictationState state)
{
	std::lock_guard<std::mutex> hold(gLock);
	if (state == gState)
		return;
	gState = state;
	if (state == kDictationListening)
		gHeardAt = DictationNow();
	gChanged = gFresh = true;
}

void
Tell(DictationWhy why)		// (gLock held)
{
	if (gMessage == kWhyNone)
	{
		gMessage = why;
		gFresh = true;
	}
}

// ==> why this dictation ended
DictationWhy
Listen(DictationEngine& engine)
{
	using std::this_thread::sleep_for;
	const auto aWhile = std::chrono::milliseconds(100);
	if (!engine.MayRecord())
	{
		engine.AskToRecord();		// (Android's own question, which pauses the application)
		bool covered = false;		// (the question has been over the application)
		for (int i = 0; i < 600 && DictationWanted() && !engine.MayRecord(); i++)
		{
			if (engine.Away())
				covered = true;
			else if (covered || i >= 50)
				break;				// (come and gone, or not come in 5 s - refused for good, Android asks nothing)
			sleep_for(aWhile);
		}
		if (!DictationWanted())
			return kWhyTap;
		if (!engine.MayRecord())
			return kWhyNoPermission;
		for (int i = 0; i < 20 && engine.Away(); i++)
			sleep_for(aWhile);
	}
	const DictationWhy loaded = engine.Load();
	if (loaded != kWhyNone)
		return loaded;
	if (!DictationWanted())
		return kWhyTap;				// (a second tap while it was starting)
	if (engine.Away())
		return kWhyAway;
	if (engine.Asleep())
		return kWhyAsleep;
	if (!engine.Open())
		return kWhyNoMic;
	Is(kDictationListening);
	DictationWhy why = kWhyNone;
	while (why == kWhyNone)
	{
		Wake();
		bool quiet;
		{
			std::lock_guard<std::mutex> hold(gLock);
			quiet = DictationNow() - gHeardAt >= gQuietAfter;
		}
		why = !DictationWanted() ? kWhyTap : engine.Away() ? kWhyAway : engine.Asleep() ? kWhyAsleep : quiet ? kWhyQuiet : engine.Step();
	}
	engine.Close();
	return why;
}

std::u16string
FromUTF8(const char* s)
{
	std::u16string out;
	for (const unsigned char* p = (const unsigned char*) s; *p; )
	{
		uint32_t c = *p;
		const int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
		if (more) c &= 0x3f >> more;
		p++;
		for (int i = 0; i < more && (*p & 0xc0) == 0x80; i++) c = c << 6 | (*p++ & 0x3f);
		out += c > 0xffff ? u'?' : (char16_t) c;
	}
	return out;
}

// whether the caret was in a password line at any time of the phrase (a second's margin: the engine's times are not exact)
bool
Overheard(const Phrase& p)		// (gLock held)
{
	if (p.began - 1.0 <= gForgotten)
		return true;
	for (const Visit& v : gVisits)
		if (p.began - 1.0 <= v.left && p.ended + 1.0 >= v.entered)
			return true;
	return false;
}

// a character the Newton lacks, as a plain one
char16_t
Plain(char16_t c)
{
	if (c >= 0x2010 && c <= 0x2015) return u'-';
	if (c == 0x2212) return u'-';
	if (c == 0x2032) return u'\'';
	if (c == 0x2033) return u'"';
	if (c >= 0x2000 && c <= 0x200a) return u' ';
	static const char16_t* from = u"ĀāĂăĄąĆćČčĎďĐđĒēĘęĚěĞğĪīŁłŃńŇňŌōŐőŘřŚśŞşŠšŢţŤťŪūŮůŰűŹźŻżŽž";
	static const char* to = "AaAaAaCcCcDdDdEeEeEeGgIiLlNnNnOoOoRrSsSsSsTtTtUuUuUuZzZzZz";
	for (int i = 0; from[i]; i++)
		if (from[i] == c) return to[i];
	return u'?';
}

// spaces single, none at the ends; control characters are spaces
std::u16string
Tidy(const std::u16string& s, DictationTarget& target)
{
	std::u16string out;
	bool space = false;
	for (char16_t c : s)
	{
		if (c < 0x20 || c == 0x7f || c == 0xa0) c = u' ';
		if (c > 0x7f && !target.Has(c)) c = Plain(c);
		if (c == u' ') { space = !out.empty(); continue; }
		if (space) out += u' ';
		space = false;
		out += c;
	}
	return out;
}

void
Keep(const std::string& path, const std::string& line, long most)	// appended, the oldest dropped past `most`
{
	std::lock_guard<std::mutex> hold(gFileLock);
	FILE* f = fopen(path.c_str(), "a");
	if (!f) return;
	fputs(line.c_str(), f);
	const long size = ftell(f);
	fclose(f);
	if (size <= most) return;
	f = fopen(path.c_str(), "r");
	if (!f) return;
	std::vector<char> tail(most / 2);
	fseek(f, size - (long) tail.size(), SEEK_SET);
	const size_t n = fread(tail.data(), 1, tail.size(), f);
	fclose(f);
	size_t at = 0;
	while (at < n && tail[at++] != '\n') { }
	f = fopen(path.c_str(), "w");
	if (!f) return;
	fwrite(tail.data() + at, 1, n - at, f);
	fclose(f);
}

void
Fate(const Phrase& p, const char* what, double now)
{
	DictationLog("phrase %ld: %zu characters, speech ended %.2f, ready %.2f, %s %.2f", p.number, p.text.size(), p.ended, p.ready, what, now);
}
}	// namespace

void
DictationFiles(const char* dir)
{
	std::lock_guard<std::mutex> hold(gFileLock);
	gDir = dir;
}

void
DictationLog(const char* format, ...)
{
	char line[240];
	va_list args;
	va_start(args, format);
	vsnprintf(line, sizeof(line) - 1, format, args);
	va_end(args);
	if (!gDir.empty())
		Keep(gDir + "/dictation.log", std::string(line) + "\n", kDictationLogMost);
}

void
DictationStart(double now, bool wantText)
{
	{
		std::lock_guard<std::mutex> hold(gLock);
		gTaken.clear();
		gWantText = wantText;
	}
	if (wantText && !gDir.empty())
		unlink((gDir + "/phrases.txt").c_str());
	DictationLog("dictation begins %.2f%s", now, wantText ? ", text kept" : "");
}

void
DictationLines(const DictationLine* lines, uint64_t count, double soundStart, double lost, double now)
{
	for (uint64_t i = 0; i < count; i++)
	{
		const DictationLine& line = lines[i];
		if (!line.complete || line.utf8 == nullptr || line.utf8[0] == 0)
			continue;
		bool full = false;
		Phrase p;
		{
			std::lock_guard<std::mutex> hold(gLock);
			if (!gTaken.insert(line.id).second)
				continue;
			// (the engine counts only the sound it was fed: the true time is up to `lost` later,
			// so the phrase's span is widened by it)
			p = { ++gNumber, FromUTF8(line.utf8), line.utf8, soundStart + line.start, soundStart + line.start + line.duration + lost, now, gWantText, false };
			gSpoke = gFresh = true;
			gHeardAt = now;
			if ((long) gQueue.size() >= kDictationMost)
				full = gFull = true;
			else
				gQueue.push_back(p);
		}
		if (full)
			Fate(p, "lost, the queue full", now);
	}
}

DictationHeard
DictationHear(DictationEar& ear, uint64_t came, uint64_t zeros, double now)
{
	if (came != ear.came)
	{
		ear.came = came;
		ear.cameAt = now;
	}
	else if (now - ear.cameAt >= kDictationGoneAfter)
		return kDictationGone;
	const bool silent = zeros >= kDictationSilentAfter;
	if (silent == ear.silent)
		return kDictationHears;
	ear.silent = silent;
	return silent ? kDictationSilent : kDictationBack;
}

double
DictationNow(void)
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void
DictationCaret(bool inPassword, double now)
{
	std::lock_guard<std::mutex> hold(gLock);
	const bool was = !gVisits.empty() && gVisits.back().left == kStillThere;
	if (inPassword == was)
		return;
	if (!inPassword)
		gVisits.back().left = now;
	else
	{
		if (gVisits.size() == kVisits)
		{
			gForgotten = gVisits.front().left;
			gVisits.pop_front();
		}
		gVisits.push_back({ now, kStillThere });
	}
}

bool
DictationPending(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	return Due();
}

bool
DictationKickDue(double now)
{
	std::lock_guard<std::mutex> hold(gLock);
	if (gFresh)
	{
		gFresh = false;
		return true;
	}
	if (!gRetry || !Due() || now - gLastRetry < 2.0)
		return false;
	gLastRetry = now;
	return true;
}

void
DictationRetry(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	gRetry = true;
	News();
}

void
DictationWant(bool on)
{
	std::lock_guard<std::mutex> hold(gLock);
	if (on == gWanted)
		return;
	gWanted = on;
	if (on)
		gMessage = kWhyNone;		// (an old reason is no news now)
	News();
}

bool
DictationWanted(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	return gWanted;
}

DictationState
DictationShown(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	return gState;
}

void
DictationQuietAfter(double seconds)
{
	std::lock_guard<std::mutex> hold(gLock);
	gQuietAfter = seconds;
}

void
DictationOnNews(void (*wake)(void))
{
	gWake = wake;
}

void
DictationTell(DictationWhy why)
{
	{
		std::lock_guard<std::mutex> hold(gLock);
		Tell(why);
	}
	Wake();
}

DictationWhy
DictationTakeMessage(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	const DictationWhy why = gMessage;
	gMessage = kWhyNone;
	return why;
}

const char*
DictationWords(DictationWhy why)
{
	switch (why)
	{
		case kWhyAway:			return "Dictation stopped: newton-re was put into the background.";
		case kWhyAsleep:		return "Dictation stopped: the Newton went to sleep.";
		case kWhyQuiet:			return "Dictation stopped: nothing heard for 2 minutes.";
		case kWhyMicGone:		return "Dictation stopped: the microphone was taken away.";
		case kWhyFailed:		return "Dictation stopped: something went wrong.";
		case kWhyNoMic:			return "Dictation did not start: the microphone could not be opened.";
		case kWhyNoModel:		return "Dictation did not start: its speech files are missing.";
		case kWhyNoPermission:	return "Dictation did not start: it may not use the microphone.";
		case kWhyRecording:		return "Dictation did not start: the Newton is recording.";
		case kWhyNoRecording:	return "Nothing is being recorded: dictation is listening.";
		default:				return nullptr;
	}
}

bool
DictationTakeChanged(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	const bool changed = gChanged;
	gChanged = false;
	return changed;
}

bool
DictationMicTake(DictationMicUser who)
{
	int nobody = kMicNobody;
	return gMic.compare_exchange_strong(nobody, who) || nobody == who;
}

void
DictationMicGive(DictationMicUser who)
{
	int mine = who;
	gMic.compare_exchange_strong(mine, kMicNobody);
}

void
DictationOnce(DictationEngine& engine)
{
	Is(kDictationStarting);
	Wake();
	DictationWhy why = kWhyRecording;
	if (DictationMicTake(kMicDictation))
	{
		why = Listen(engine);
		DictationMicGive(kMicDictation);
	}
	DictationLog("dictation off (%s)", why == kWhyTap ? "tapped" : DictationWords(why));
	{
		std::lock_guard<std::mutex> hold(gLock);
		if (why != kWhyTap)
		{
			gWanted = false;
			Tell(why);
		}
	}
	Is(kDictationOff);
	Wake();
}

void
DictationServe(DictationEngine& engine)
{
	for (;;)
	{
		uint64_t seen;
		bool again;
		{
			std::lock_guard<std::mutex> hold(gLock);
			seen = gNewsCount;
			again = gRetry && Due();
		}
		Wake();
		if (DictationWanted())
		{
			DictationOnce(engine);
			continue;
		}
		std::unique_lock<std::mutex> hold(gLock);
		if (again)		// (the Newton could not be asked: looked at again in a while)
			gNews.wait_for(hold, std::chrono::seconds(2), [&] { return gNewsCount != seen; });
		else
			gNews.wait(hold, [&] { return gNewsCount != seen; });
	}
}

bool
DictationSpoke(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	const bool spoke = gSpoke;
	gSpoke = false;
	return spoke;
}

void
DictationType(DictationTarget& target, double now)
{
	const bool inPassword = target.InPassword(), caret = target.HasCaret();
	DictationCaret(inPassword, now);
	std::deque<Phrase> mine;
	std::vector<Phrase> thrown, kept;
	bool full = false, noCaret = false;
	{
		std::lock_guard<std::mutex> hold(gLock);
		gRetry = false;
		full = gFull && !gToldFull;
		gToldFull = gToldFull || gFull;
		gFull = false;
		for (auto i = gQueue.begin(); i != gQueue.end(); )
			if (Overheard(*i))
			{
				thrown.push_back(*i);
				i = gQueue.erase(i);
			}
			else
				++i;
		if (caret && !inPassword)
		{
			mine.swap(gQueue);
			gToldNoCaret = gToldFull = false;
		}
		else
		{
			for (Phrase& p : gQueue)
				if (!p.toldKept)
				{
					p.toldKept = true;
					kept.push_back(p);
				}
			if (!inPassword && !gQueue.empty() && !gToldNoCaret)
				noCaret = gToldNoCaret = true;
		}
	}
	for (const Phrase& p : kept)
		Fate(p, inPassword ? "kept, the caret in a password line" : "kept, no caret", now);
	for (const Phrase& p : thrown)
		Fate(p, "thrown away (password line)", now);
	if (full)
		target.Notice("Too much is waiting: words are being lost. Tap in a note.");
	if (noCaret)
		target.Notice("Tap in a note to put your words there.");
	if (mine.empty())
		return;
	const char16_t before = target.CharBefore();
	bool space = before != 0 && before != u' ' && before != u'\n' && before != u'\r' && before != u'\t';
	std::u16string all;
	for (const Phrase& p : mine)
	{
		const std::u16string text = Tidy(p.text, target);
		if (text.empty())
			continue;
		if (space)
			all += u' ';
		all += text;
		space = true;
	}
	const char16_t after = target.CharAfter();
	if (!all.empty() && after != 0 && std::u16string(u" \n\r\t,.;:!?)\u2019\u201d").find(after) == std::u16string::npos)
		all += u' ';		// (put in before a word)
	if (!all.empty() && !target.Type(all.c_str()))
	{
		// (not typed again: some of it may be in)
		for (const Phrase& p : mine)
			Fate(p, "lost, the Newton could not type", now);
		return;
	}
	for (const Phrase& p : mine)
	{
		Fate(p, "typed", now);
		if (p.wantText && !gDir.empty())
			Keep(gDir + "/phrases.txt", p.utf8 + "\n", kDictationLogMost);
	}
}

void
DictationReset(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	gQueue.clear();
	gTaken.clear();
	gVisits.clear();
	gNumber = 0;
	gWantText = gToldNoCaret = gToldFull = gFull = gFresh = gRetry = gSpoke = gWanted = gChanged = false;
	gState = kDictationOff;
	gQuietAfter = 120;
	gMessage = kWhyNone;
	gMic = kMicNobody;
	gForgotten = gLastRetry = -1e9;
}
