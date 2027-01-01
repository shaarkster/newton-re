/*
	File:		host/HostWordEngines.cpp

	Contains:	The host's handwriting engines offered in the Handwriting
				Recognition slip - HostWordEngines.h.
*/

#include <stdio.h>
#include "HostWordEngines.h"
#include "WordEngines.h"
#include "WordChooser.h"
#include "WordExamples.h"
#include "WordReader.h"
#include "RecogTrace.h"
#include "HostInkReader.h"
#include "HostInkLetters.h"
#include "UnitPublic.h"
#include "Stroke.h"
#include "ParagraphView.h"		// HostDoubtfulWordArea
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include "android/HostBooxReader.h"
#endif
#include "NewtWorld.h"
#include "Unicode.h"
#include "Frames.h"
#include "ObjectHeap.h"
#include "Interpreter.h"
#include "Compiler.h"
#include "NativeFunctions.h"
#include "NewtonExceptions.h"

extern const char gHostWordEnginesSource[];	// HostWordEngines.ns (HostWordEnginesSource.cpp, generated)
extern const char gHostMyLettersSource[];	// HostMyLetters.ns, likewise


// The word reader this host has (recognition/WordReader.h): a Boox's, or
// for the tests one that reads NEWTON_TEST_WORDREADER's word whatever is
// written.
static const char*	gTestWord = nil;

static double gTestAsked = 0;

static bool
TestAsk(const WordReaderPoint*, const long*, long)
{
	gTestAsked = RecogTraceMs();
	return true;
}

static int
TestAnswer(WordReaderAnswer* answer)
{
	if (RecogTraceMs() - gTestAsked < 100)		// (about what the Boox's takes)
		return kWordReaderWaiting;
	answer->fCount = 1;
	snprintf(answer->fWords[0], kWordReaderMaxLength, "%s", gTestWord);
	return kWordReaderAnswered;
}

static const SWordReader kTestReader = { "Test", "Use the test reader", nil, TestAsk, TestAnswer, nil, false };


static void
FindWordReader(void)
{
	gTestWord = getenv("NEWTON_TEST_WORDREADER");
	if (gTestWord != nil && gTestWord[0] != 0)
		SetHostWordReader(&kTestReader);
#ifdef __ANDROID__
	else if (HostWordReader() == nil)
		SetHostWordReader(HostBooxReader());
#endif
	if (InkWordReader() == nil)
		SetInkWordReader(HostInkReader());		// (our own, where its files are)
}


// HostWordReaderTitle() ==> the text of the checkbox for the machine's own
// reader, nil where there is none
static Ref
FHostWordReaderTitle(RefArg /*rcvr*/)
{
	return HostWordReader() != nil ? MakeString(HostWordReader()->fTitle) : NILREF;
}


// HostWordsByChoices() ==> who can read the words here (recognition/WordReader.h),
// [{item: "Rosetta", value: 0}, ...]; HostUseWordsBy(value), nil as 0;
// HostWordsBy() ==> the value in force; HostCompareReaders(on), every reader
// shown each word and logged; HostComparingReaders()
static Ref
FHostWordsByChoices(RefArg /*rcvr*/)
{
	const char* names[] = { "Rosetta", "Rosetta + Ink", "Ink Reader", "MyScript" };
	RefVar choices(MakeArray(0));
	for (long by = kWordsByRosetta; by <= kWordsByHost; by++)
	{
		if (!CanReadWordsBy(by))
			continue;
		RefVar choice(AllocateFrame());
		SetFrameSlot(choice, RefVar(Intern((char*) "item")), RefVar(MakeString(names[by])));
		SetFrameSlot(choice, RefVar(Intern((char*) "value")), RefVar(MAKEINT(by)));
		AddArraySlot(choices, choice);
	}
	return choices;
}

static Ref
FHostUseWordsBy(RefArg /*rcvr*/, RefArg by)
{
	UseWordsBy(ISINT(by) ? (long) RINT(by) : (long) kWordsByRosetta);
	return NILREF;
}

static Ref
FHostWordsBy(RefArg /*rcvr*/)
{
	return MAKEINT(WordsBy());
}

static Ref
FHostCompareReaders(RefArg /*rcvr*/, RefArg on)
{
	CompareWordReaders(NOTNIL(on));
	return NILREF;
}

static Ref
FHostComparingReaders(RefArg /*rcvr*/)
{
	return ComparingWordReaders() ? TRUEREF : NILREF;
}


// HostWordChooserTitle() ==> the checkbox's text, nil without the counts
// (recognition/WordChooser.h); HostUseWordChooser(on)
static Ref
FHostWordChooserTitle(RefArg /*rcvr*/)
{
	return HaveWordChooser() ? MakeString("Choose words that fit") : NILREF;
}

static Ref
FHostUseWordChooser(RefArg /*rcvr*/, RefArg on)
{
	UseWordChooser(NOTNIL(on));
	return NILREF;
}

// HostUseSecondThoughts(on): the next word may make the one before it doubtful
static Ref
FHostUseSecondThoughts(RefArg /*rcvr*/, RefArg on)
{
	UseSecondThoughts(NOTNIL(on));
	return NILREF;
}

// HostUseUnsureMarks(on): words the chooser is unsure of are underlined
static Ref
FHostUseUnsureMarks(RefArg /*rcvr*/, RefArg on)
{
	UseUnsureMarks(NOTNIL(on));
	return NILREF;
}

// HostSureness(word, sure): as if the chooser had chosen it, unsure when `sure` is nil (a test's)
static Ref
FHostSureness(RefArg /*rcvr*/, RefArg word, RefArg sure)
{
	char text[72];
	ConvertFromUnicode(GetCString(word), text, kMacRomanEncoding, 71);
	text[71] = 0;
	NoteSureness(text, NOTNIL(sure) ? kUnsureAhead + 1 : 0);
	return NILREF;
}

// HostKeepExamples(on): underlined words are kept with their ink (WordExamples.h)
static Ref
FHostKeepExamples(RefArg /*rcvr*/, RefArg on)
{
	HostKeepExamples(NOTNIL(on));
	return NILREF;
}

// HostExamplesCount(): the underlined words kept (a test's: the sample of the others is by chance)
static Ref
FHostExamplesCount(RefArg /*rcvr*/)
{
	return MAKEINT(HostExamplesCount());
}

// HostExamplesNoted(): the words whose ink has been noted (a test's)
static Ref
FHostExamplesNoted(RefArg /*rcvr*/)
{
	return MAKEINT(HostExamplesNoted());
}

// HostRescueInk(on): with "Rosetta + Ink", our reader is shown what Rosetta
// leaves as ink too (recognition/WordReader.h)
static Ref
FHostRescueInk(RefArg /*rcvr*/, RefArg on)
{
	RescueInk(NOTNIL(on));
	return NILREF;
}

// HostSecondThought(was, now, word): as if the chooser had had one (a test's)
static Ref
FHostSecondThought(RefArg /*rcvr*/, RefArg was, RefArg now, RefArg word)
{
	char text[3][72];
	const RefVar* given[3] = { &was, &now, &word };
	for (int i = 0; i < 3; i++)
	{
		ConvertFromUnicode(GetCString(*given[i]), text[i], kMacRomanEncoding, 71);
		text[i][71] = 0;
	}
	RememberSecondThought(text[0], text[1], text[2]);
	return NILREF;
}

// HostDoubtfulWord(): the underline of the newest doubtful word ("Suggest for
// the word before"), {left, top, right, bottom} on the screen; else nil
static Ref
FHostDoubtfulWord(RefArg /*rcvr*/)
{
	Rect area;
	if (!HostDoubtfulWordArea(&area))
		return NILREF;
	RefVar frame(AllocateFrame());
	SetFrameSlot(frame, RefVar(Intern((char*) "left")), RefVar(MAKEINT(area.left)));
	SetFrameSlot(frame, RefVar(Intern((char*) "top")), RefVar(MAKEINT(area.top)));
	SetFrameSlot(frame, RefVar(Intern((char*) "right")), RefVar(MAKEINT(area.right)));
	SetFrameSlot(frame, RefVar(Intern((char*) "bottom")), RefVar(MAKEINT(area.bottom)));
	return frame;
}


// HostCanLearnInk() ==> whether our own reader is here, which can learn a
// writer's hand (host/HostInkReader.h); HostLearnInk(on); HostInkLearnt() ==>
// how many words it has learnt from, nil when it is not learning;
// HostForgetInk()
static Ref
FHostCanLearnInk(RefArg /*rcvr*/)
{
	return InkWordReader() != nil && InkWordReader()->fLearn != nil ? TRUEREF : NILREF;
}

static Ref
FHostLearnInk(RefArg /*rcvr*/, RefArg on)
{
	HostInkLearn(NOTNIL(on));
	return NILREF;
}

static Ref
FHostInkLearnt(RefArg /*rcvr*/)
{
	const long words = HostInkWordsLearnt();
	return words >= 0 ? MAKEINT(words) : NILREF;
}

static Ref
FHostForgetInk(RefArg /*rcvr*/)
{
	HostInkForget();
	HostExamplesForget();
	return NILREF;
}


// The writer's own letters (host/HostInkLetters.h, the page HostMyLetters.ns):
// HostCanUseLetters() ==> whether there is a reader to weigh them; HostUseLetters(on);
// HostLettersWritten(text) ==> how many of its characters have been written
static Ref
FHostCanUseLetters(RefArg /*rcvr*/)
{
	return InkWordReader() != nil && InkWordReader()->fUnlike != nil && CanReadWordsBy(kWordsByBoth) ? TRUEREF : NILREF;
}

static Ref
FHostUseLetters(RefArg /*rcvr*/, RefArg on)
{
	HostInkLettersUse(NOTNIL(on));
	return NILREF;
}

static Ref
FHostLettersWritten(RefArg /*rcvr*/, RefArg text)
{
	char letters[72];
	ConvertFromUnicode(GetCString(text), letters, kMacRomanEncoding, 71);
	letters[71] = 0;
	long written = 0;
	for (const char* c = letters; *c != 0; c++)
		written += HostInkLetterWritten(*c);
	return MAKEINT(written);
}

// HostLetterStroke(unit, letter, copy, box): the stroke added to that box of the page,
// `box` on the screen ==> whether it was taken
static Ref
FHostLetterStroke(RefArg /*rcvr*/, RefArg unit, RefArg letter, RefArg copy, RefArg box)
{
	TStroke* stroke = StrokeFromRef(unit)->Stroke();
	Rect r;
	if (!FromObject(box, r) || r.right <= r.left || r.bottom <= r.top)
		return NILREF;
	const long count = StrokeFromRef(unit)->Size();
	WordReaderPoint* points = count > 0 ? (WordReaderPoint*) malloc(count * sizeof(WordReaderPoint)) : nil;
	if (points == nil)
		return NILREF;
	// (to an eighth of a pixel, as the readers have a word)
	Boolean locked = AcquireStroke(stroke);
	for (long i = 0; i < count; i++)
	{
		FPoint at;
		stroke->GetFPoint(i, &at);
		points[i].fX = ((float) at.x / 65536 - r.left) / (r.right - r.left);
		points[i].fY = ((float) at.y / 65536 - r.top) / (r.bottom - r.top);
		points[i].fMs = 0;
	}
	if (locked)
		ReleaseStroke();
	const bool taken = HostInkLetterStroke((char) RCHAR(letter), RINT(copy), points, count);
	free(points);
	return taken ? TRUEREF : NILREF;
}

// HostLetterInk(letter, copy, box) ==> its strokes in the box (which is in the
// drawing view's own coordinates), each [x, y, x, y, ...] for MakePolygon
static Ref
FHostLetterInk(RefArg /*rcvr*/, RefArg letter, RefArg copy, RefArg box)
{
	RefVar strokes(MakeArray(0));
	Rect r;
	if (!FromObject(box, r))
		return strokes;
	const WordReaderPoint* points;
	for (long s = 0, count; (count = HostInkLetterGet((char) RCHAR(letter), RINT(copy), s, &points)) > 0; s++)
	{
		long* at = (long*) malloc((count + 1) * 2 * sizeof(long));
		if (at == nil)
			break;
		long n = 0;
		for (long i = 0; i < count; i++)
		{
			const long x = r.left + lroundf(points[i].fX * (r.right - r.left)), y = r.top + lroundf(points[i].fY * (r.bottom - r.top));
			if (n > 0 && at[2 * n - 2] == x && at[2 * n - 1] == y)
				continue;
			at[2 * n] = x;
			at[2 * n++ + 1] = y;
		}
		if (n == 1)									// (a dot: a line has two ends)
		{
			at[2] = at[0] + 1;
			at[3] = at[1];
			n = 2;
		}
		RefVar line(MakeArray(2 * n));
		for (long i = 0; i < 2 * n; i++)
			SetArraySlot(line, i, RefVar(MAKEINT(at[i])));
		free(at);
		AddArraySlot(strokes, line);
	}
	return strokes;
}

// HostClearLetter(letter, copy), its box emptied; HostSaveLetters();
// HostLettersDone(), the page closed; HostForgetLetters(), all of them
static Ref
FHostClearLetter(RefArg /*rcvr*/, RefArg letter, RefArg copy)
{
	HostInkLetterClear((char) RCHAR(letter), RINT(copy));
	return NILREF;
}

static Ref
FHostSaveLetters(RefArg /*rcvr*/)
{
	HostInkLettersSave();
	return NILREF;
}

static Ref
FHostLettersDone(RefArg /*rcvr*/)
{
	HostInkLettersDone();
	return NILREF;
}

static Ref
FHostForgetLetters(RefArg /*rcvr*/)
{
	HostInkLettersForget();
	return NILREF;
}


void
HostInstallWordEngines(void)
{
	FindWordReader();
	static const struct { const char* fName; void* fCode; long fArgs; } kNatives[] = {
		{ "HostWordReaderTitle", (void*) FHostWordReaderTitle, 0 },
		{ "HostWordsByChoices", (void*) FHostWordsByChoices, 0 },
		{ "HostUseWordsBy", (void*) FHostUseWordsBy, 1 },
		{ "HostWordsBy", (void*) FHostWordsBy, 0 },
		{ "HostCompareReaders", (void*) FHostCompareReaders, 1 },
		{ "HostComparingReaders", (void*) FHostComparingReaders, 0 },
		{ "HostWordChooserTitle", (void*) FHostWordChooserTitle, 0 },
		{ "HostUseWordChooser", (void*) FHostUseWordChooser, 1 },
		{ "HostUseSecondThoughts", (void*) FHostUseSecondThoughts, 1 },
		{ "HostUseUnsureMarks", (void*) FHostUseUnsureMarks, 1 },
		{ "HostSureness", (void*) FHostSureness, 2 },
		{ "HostKeepExamples", (void*) FHostKeepExamples, 1 },
		{ "HostExamplesCount", (void*) FHostExamplesCount, 0 },
		{ "HostExamplesNoted", (void*) FHostExamplesNoted, 0 },
		{ "HostRescueInk", (void*) FHostRescueInk, 1 },
		{ "HostSecondThought", (void*) FHostSecondThought, 3 },
		{ "HostDoubtfulWord", (void*) FHostDoubtfulWord, 0 },
		{ "HostCanLearnInk", (void*) FHostCanLearnInk, 0 },
		{ "HostLearnInk", (void*) FHostLearnInk, 1 },
		{ "HostInkLearnt", (void*) FHostInkLearnt, 0 },
		{ "HostForgetInk", (void*) FHostForgetInk, 0 },
		{ "HostWordEngines", (void*) FHostWordEngines, 0 },
		{ "HostCanUseLetters", (void*) FHostCanUseLetters, 0 },
		{ "HostUseLetters", (void*) FHostUseLetters, 1 },
		{ "HostLettersWritten", (void*) FHostLettersWritten, 1 },
		{ "HostLetterStroke", (void*) FHostLetterStroke, 4 },
		{ "HostLetterInk", (void*) FHostLetterInk, 3 },
		{ "HostClearLetter", (void*) FHostClearLetter, 2 },
		{ "HostSaveLetters", (void*) FHostSaveLetters, 0 },
		{ "HostLettersDone", (void*) FHostLettersDone, 0 },
		{ "HostForgetLetters", (void*) FHostForgetLetters, 0 },
	};
	for (const auto& native : kNatives)
		SetFrameSlot(RefVar(gFunctionFrame), RefVar(Intern((char*) native.fName)),
					 RefVar(MakeCFunction(native.fCode, native.fArgs, nil)));
	newton_try
	{
		// (the lines it serves are there with more readers than Rosetta alone)
		if (InkWordReader() != nil || HostWordReader() != nil)
		{
			RefVar page(ParseString(RefVar(MakeString(gHostMyLettersSource))));
			RefVar letters(InterpretBlock(page, RefVar()));
			NSSend(letters, RefVar(Intern((char*) "Start")));
		}
		RefVar fn(ParseString(RefVar(MakeString(gHostWordEnginesSource))));
		RefVar slip(InterpretBlock(fn, RefVar()));
		NSSend(slip, RefVar(Intern((char*) "Start")));
	}
	newton_catch_all
	{
		fprintf(stderr, "[host] the handwriting engines were not added to the Handwriting Recognition slip: %s\n",
				CurrentException()->name);
	}
	end_try;
}
