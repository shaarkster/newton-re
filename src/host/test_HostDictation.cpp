/*
	File:		host/test_HostDictation.cpp

	Contains:	HostDictation with made-up phrases and a made-up page.
*/
#include "HostDictation.h"
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>

static int gFailed = 0;
#define EXPECT(c) do { if (!(c)) { printf("%s:%d: FAILED %s\n", __FILE__, __LINE__, #c); gFailed++; } } while (0)

struct Page : DictationTarget
{
	std::u16string text;
	std::vector<std::string> notices;
	bool caret = true, password = false;
	size_t at = 0;
	bool HasCaret() override { return caret; }
	bool InPassword() override { return password; }
	char16_t CharBefore() override { return at ? text[at - 1] : 0; }
	char16_t CharAfter() override { return at < text.size() ? text[at] : 0; }
	bool Has(char16_t c) override { return c < 0x100 || c == 0x2019; }
	bool cannot = false;
	bool Type(const char16_t* c) override { if (cannot) return false; const std::u16string s(c); text.insert(at, s); at += s.size(); return true; }
	void Notice(const char* s) override { notices.push_back(s); }
};

static void Say(uint64_t id, const char* text, double start = 100, bool complete = true)
{
	const DictationLine line = { id, complete, text, start, 1 };
	DictationLines(&line, 1, 0, 0, start + 1.5);
}

static std::string Read(const std::string& path)
{
	std::string s;
	if (FILE* f = fopen(path.c_str(), "r")) { int c; while ((c = fgetc(f)) != EOF) s += (char) c; fclose(f); }
	return s;
}

// a made-up microphone and engine: `then` is asked at each step, and may change anything
struct Mic : DictationEngine
{
	bool away = false, asleep = false, may = true, loads = true, opens = true, grant = false;
	int open = 0, opened = 0, asked = 0, steps = 0;
	DictationState seen = kDictationOff;
	void (*loading)(Mic&) = nullptr;
	DictationWhy (*then)(Mic&) = nullptr;
	int dialog = 0;		// looks for which the question still covers the application
	bool Away() override { if (dialog > 0) { dialog--; return true; } return away; }
	bool Asleep() override { return asleep; }
	bool MayRecord() override { return may; }
	bool refuse = false, silent = false;
	void AskToRecord() override { asked++; may = grant; if (refuse) dialog = 5; else if (!grant && !silent) DictationWant(false); }
	bool model = true;
	DictationWhy Load() override { if (loading) loading(*this); return !model ? kWhyNoModel : loads ? kWhyNone : kWhyFailed; }
	bool Open() override { if (opens) { open++; opened++; } return opens; }
	void Close() override { open--; }
	DictationWhy Step() override { seen = DictationShown(); steps++; return then ? then(*this) : steps > 3 ? (DictationWant(false), kWhyNone) : kWhyNone; }
};

// one dictation asked for ==> the message left for the user
static DictationWhy Run(Mic& m)
{
	DictationReset(); DictationWant(true);
	DictationOnce(m);
	EXPECT(m.open == 0 && DictationShown() == kDictationOff && !DictationWanted());
	EXPECT(DictationMicTake(kMicRecorder));		// (let go)
	DictationMicGive(kMicRecorder);
	const DictationWhy why = DictationTakeMessage();
	EXPECT(DictationTakeMessage() == kWhyNone);	// (one message only)
	return why;
}

static void States()
{
	{	Mic m; EXPECT(Run(m) == kWhyNone && m.seen == kDictationListening && m.opened == 1 && DictationTakeChanged()); }	// a tap: no message
	{	Mic m; m.then = [](Mic& m) { m.away = true; return kWhyNone; }; EXPECT(Run(m) == kWhyAway); }
	{	Mic m; m.then = [](Mic& m) { m.asleep = true; return kWhyNone; }; EXPECT(Run(m) == kWhyAsleep); }
	{	Mic m; m.then = [](Mic&) { return kWhyMicGone; }; EXPECT(Run(m) == kWhyMicGone); }
	{	Mic m; m.then = [](Mic&) { return kWhyFailed; }; EXPECT(Run(m) == kWhyFailed); }
	{	Mic m; m.loads = false; EXPECT(Run(m) == kWhyFailed && m.opened == 0); }
	{	Mic m; m.model = false; EXPECT(Run(m) == kWhyNoModel && m.opened == 0); }
	{	Mic m; m.opens = false; EXPECT(Run(m) == kWhyNoMic); }
	{	Mic m; m.may = false; EXPECT(Run(m) == kWhyNone && m.asked == 1 && m.opened == 0); }		// (cancelled at the question)
	{	Mic m; m.may = false; m.grant = true; EXPECT(Run(m) == kWhyNone && m.asked == 1 && m.opened == 1); }
	{	// refused: the question comes and goes, and no permission: said at once, the microphone not held for a minute
		Mic m; m.may = false; m.refuse = true;
		const double t = DictationNow();
		EXPECT(Run(m) == kWhyNoPermission && m.opened == 0 && DictationNow() - t < 5);
	}
	{	// refused for good: Android shows no question, and the application is never seen covered
		Mic m; m.may = false; m.silent = true;
		const double t = DictationNow();
		EXPECT(Run(m) == kWhyNoPermission && m.opened == 0 && DictationNow() - t < 10);
	}
	{	Mic m; m.loading = [](Mic&) { DictationWant(false); }; EXPECT(Run(m) == kWhyNone && m.opened == 0); }	// a second tap while starting
	{	// quiet: nothing finished for the time; a phrase puts it off
		Mic m; DictationReset(); DictationQuietAfter(0.3); DictationWant(true);
		m.then = [](Mic& m) {
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
			if (m.steps <= 20) { const DictationLine line = { (uint64_t) m.steps, true, "x", 0, 1 }; DictationLines(&line, 1, DictationNow(), 0, DictationNow()); }
			return kWhyNone;
		};
		DictationOnce(m);
		EXPECT(m.steps > 30 && DictationTakeMessage() == kWhyQuiet && DictationPending());
	}
	{	// the recorder has the microphone; and dictation keeps it from the recorder
		Mic m; DictationReset(); EXPECT(DictationMicTake(kMicRecorder));
		DictationWant(true); DictationOnce(m);
		EXPECT(m.opened == 0 && DictationTakeMessage() == kWhyRecording && !DictationWanted());
		DictationMicGive(kMicDictation);			// (not its to give)
		EXPECT(!DictationMicTake(kMicDictation));
		DictationReset(); EXPECT(DictationMicTake(kMicDictation) && !DictationMicTake(kMicRecorder));
		DictationReset();
	}
	{	// the thread: asleep until wanted, and 50 taps on and off leave nothing open
		static Mic m; DictationReset();
		static int woken = 0; DictationOnNews([] { woken++; });
		m.then = [](Mic&) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); return kWhyNone; };
		std::thread([] { DictationServe(m); }).detach();
		for (int i = 0; i < 50; i++) { DictationWant(true); std::this_thread::sleep_for(std::chrono::milliseconds(i % 7)); DictationWant(false); std::this_thread::sleep_for(std::chrono::milliseconds(i % 3)); }
		DictationWant(true);
		for (int i = 0; i < 500 && DictationShown() != kDictationListening; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
		EXPECT(DictationShown() == kDictationListening && m.open == 1);
		DictationWant(false);
		for (int i = 0; i < 500 && DictationShown() != kDictationOff; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
		EXPECT(DictationShown() == kDictationOff && m.open == 0 && woken > 0);
		DictationOnNews(nullptr);
		EXPECT(DictationTakeMessage() == kWhyNone);
	}
	DictationReset();
}

int main()
{
	char dir[] = "/tmp/dictation-XXXXXX";
	if (!mkdtemp(dir)) return 1;
	const std::string log = std::string(dir) + "/dictation.log", words = std::string(dir) + "/phrases.txt";
	DictationFiles(dir);
	{	// typing that fails: the phrases are logged as lost, not typed again
		Page p; DictationReset(); DictationStart(0, false);
		p.cannot = true; Say(1, "gone"); DictationType(p, 102);
		EXPECT(!DictationPending() && Read(log).find("lost, the Newton could not type") != std::string::npos);
		p.cannot = false; DictationType(p, 103); EXPECT(p.text.empty());
	}
	{	// order, each once by id (not by text), only finished lines, spaces
		Page p; DictationReset(); DictationStart(0, false);
		Say(1, " Alpha  beta. ");
		Say(2, "half", 100, false);
		Say(1, "Alpha beta.");
		Say(3, "Alpha beta.");
		DictationType(p, 102);
		Say(2, "Gamma\ndelta");
		DictationType(p, 103);
		EXPECT(p.text == u"Alpha beta. Alpha beta. Gamma delta");
		EXPECT(!DictationPending());
		EXPECT(Read(words).empty());						// the text is not kept unless asked
		EXPECT(Read(log).find("Alpha") == std::string::npos);	// no words in the log
		EXPECT(Read(log).find("phrase 1:") != std::string::npos && Read(log).find("typed") != std::string::npos);
	}
	{	// the caret moved between phrases; a line's start; no doubled space
		Page p; DictationReset(); DictationStart(0, false);
		p.text = u"one \ntwo"; p.at = 4;
		Say(1, "A"); DictationType(p, 102);
		p.at = p.text.find(u'\n') + 1;
		Say(2, "B"); DictationType(p, 103);
		p.at = p.text.size();
		Say(3, "C"); DictationType(p, 104);
		EXPECT(p.text == u"one A\nB two C");
		p.at = 0; Say(4, "D"); Say(5, "E"); DictationType(p, 105);		// before a word: one space after all of it
		p.at = p.text.size() - 2; Say(6, "F"); DictationType(p, 106);	// before a space: none
		EXPECT(p.text == u"D E one A\nB two F C");
		p.text = u"yes."; p.at = 3; Say(7, "G"); DictationType(p, 107);	// before a full stop: none
		EXPECT(p.text == u"yes G.");
	}
	{	// no caret (a note closed): kept, one message, typed when it is back; a stop in mid-phrase queues the last
		Page p; DictationReset(); DictationStart(0, false);
		p.caret = false;
		Say(1, "kept"); DictationType(p, 102); DictationType(p, 103);
		Say(2, "too"); DictationType(p, 104);
		EXPECT(p.text.empty() && p.notices.size() == 1 && DictationPending());
		p.caret = true; DictationType(p, 105);
		EXPECT(p.text == u"kept too");
		DictationStart(200, false);						// the next dictation's ids begin anew
		Say(1, "again", 201); DictationType(p, 203);
		EXPECT(p.text == u"kept too again");
	}
	{	// full: no more than the limit, and said once
		Page p; DictationReset(); DictationStart(0, false);
		p.caret = false;
		for (int i = 0; i < kDictationMost + 5; i++) Say(i, "x");
		DictationType(p, 102); Say(999, "y"); DictationType(p, 103);
		EXPECT(p.notices.size() == 2);
		p.caret = true; DictationType(p, 104);
		EXPECT(p.text.size() == 2 * kDictationMost - 1);
	}
	{	// password lines: a phrase overlapping a visit is thrown away; one said before or after waits or is typed
		Page p; DictationReset(); DictationStart(0, false);
		p.caret = false;
		Say(1, "long before", 50); DictationType(p, 52);		// no caret: waits
		p.caret = true; p.password = true;
		DictationCaret(true, 100);
		Say(2, "secret", 110); DictationType(p, 112);			// said in the line
		EXPECT(p.text.empty() && DictationPending());			// the earlier one waits
		p.password = false; DictationCaret(false, 120);
		Say(3, "straddles", 119); DictationType(p, 122);		// began before the caret left
		EXPECT(p.text == u"long before");
		Say(4, "open", 130); DictationType(p, 132);
		EXPECT(p.text == u"long before open");
		DictationCaret(true, 140); DictationCaret(false, 141);	// a visit between two typings
		Say(5, "secret two", 139.5); Say(6, "earlier", 135); Say(7, "later", 150); DictationType(p, 152);
		EXPECT(p.text == u"long before open earlier later");
		EXPECT(Read(log).find("secret") == std::string::npos);
		EXPECT(Read(log).find("kept, no caret") != std::string::npos);
	}
	{	// sound lost: the phrase's span is widened by it
		Page p; DictationReset(); DictationStart(0, false);
		DictationCaret(true, 110); DictationCaret(false, 111);
		const DictationLine line = { 1, true, "late", 100, 1 };
		DictationLines(&line, 1, 0, 10, 115); DictationType(p, 116);
		EXPECT(p.text.empty() && !DictationPending());
	}
	{	// more visits than are remembered: what is older counts as one
		Page p; DictationReset(); DictationStart(0, false);
		for (int i = 0; i < 70; i++) { DictationCaret(true, 200 + 10 * i); DictationCaret(false, 201 + 10 * i); }
		Say(1, "old", 190); DictationType(p, 1000);
		EXPECT(p.text.empty());
	}
	{	// the Newton woken once per cause, again only after it could not be asked, and not ten times a second
		Page p; DictationReset(); DictationStart(0, false);
		p.caret = false;
		EXPECT(!DictationKickDue(10));
		Say(1, "x"); EXPECT(DictationKickDue(102) && !DictationKickDue(102.1));
		DictationType(p, 102.2); EXPECT(!DictationKickDue(200));
		DictationRetry(); EXPECT(DictationKickDue(201) && !DictationKickDue(202) && DictationKickDue(203.5));
		EXPECT(DictationSpoke() && !DictationSpoke());
	}
	{	// the text, asked for: typed phrases only, one dictation
		Page p; DictationReset(); DictationStart(0, true);
		Say(1, "wanted"); DictationType(p, 102);
		p.password = true; Say(2, "hidden", 103); DictationType(p, 103); p.password = false; DictationCaret(false, 105);
		DictationStart(200, false);
		Say(1, "later", 210); DictationType(p, 212);
		EXPECT(Read(words) == "wanted\n");
	}
	{	// characters the Newton lacks
		Page p; DictationReset(); DictationStart(0, false);
		Say(1, "caf\xc3\xa9 \xe2\x80\x94 \xc5\xa0 \xe2\x80\x99 \xf0\x9f\x99\x82"); DictationType(p, 102);
		EXPECT(p.text == u"caf\u00e9 - S \u2019 ?");
	}
	{	// the microphone: gone after 3 s without a sample, a slow look between two is not; silence told once, and its end
		DictationEar ear = { 0, 100, false };
		EXPECT(DictationHear(ear, 0, 0, 102.9) == kDictationHears && DictationHear(ear, 0, 0, 103) == kDictationGone);
		EXPECT(DictationHear(ear, 1600, 0, 120) == kDictationHears && DictationHear(ear, 1600, 0, 122.9) == kDictationHears);
		EXPECT(DictationHear(ear, 1600, 0, 123) == kDictationGone);
		EXPECT(DictationHear(ear, 200000, 159999, 124) == kDictationHears);
		EXPECT(DictationHear(ear, 201600, 160000, 124.1) == kDictationSilent);
		EXPECT(DictationHear(ear, 203200, 161600, 124.2) == kDictationHears);
		EXPECT(DictationHear(ear, 204800, 0, 124.3) == kDictationBack && DictationHear(ear, 206400, 0, 124.4) == kDictationHears);
	}
	{	// the log's limit
		for (int i = 0; i < 4000; i++) DictationLog("line %d ----------------------------------------", i);
		const std::string s = Read(log);
		EXPECT((long) s.size() <= kDictationLogMost);
		EXPECT(s.find("line 3999 ") != std::string::npos && s.find("line 0 ") == std::string::npos);
		EXPECT(s.compare(0, 5, "line ") == 0);
	}
	DictationTakeChanged();
	States();		// (last: it leaves its thread waiting)
	unlink(log.c_str()); unlink(words.c_str()); rmdir(dir);
	printf(gFailed ? "%d failed\n" : "all passed\n", gFailed);
	return gFailed != 0;
}
