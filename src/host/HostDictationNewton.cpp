/*
	File:		host/HostDictationNewton.cpp

	Contains:	Dictation's Newton side (HostDictation.h).  The thread that
				listens only queues.  The kernel services task (HostKeyboard.cpp,
				and newton.cpp's headless loop) sends the newt world a 'scpt
				event, as a turn of the screen is sent (HostOrientation.cpp): the
				world runs hostDictation:Type() from its own event loop, between
				events, where running script is safe - and there the queue is
				typed, as keys, as WordEngines.cpp types.  The same event shows
				the button what the listener is doing (HostDictation.ns) and
				tells the user why it stopped.
*/

#include "HostDictation.h"
#include "HostPasswordForm.h"
#include "HostUTF8.h"
#include "hal/host/HostPower.h"
#include "NewtWorld.h"
#include "Frames.h"
#include "ObjectHeap.h"
#include "Interpreter.h"
#include "NativeFunctions.h"
#include "UserPorts.h"
#include "NameServer.h"
#include "RootView.h"
#include "TXView.h"
#include "Keyboard.h"
#include "Areas.h"
#include "Unicode.h"
#include "HostKeyboard.h"
#include "Compiler.h"
#include "NewtonExceptions.h"
#include <stdio.h>
#include <stdlib.h>
#ifndef __ANDROID__
#include <atomic>
#include <chrono>
#include <thread>
#endif

extern const char gHostDictationSource[];	// HostDictation.ns (HostDictationSource.cpp, generated)

namespace {
TView*
CaretView()
{
	TView* view = gRootView != nil ? gRootView->fCaretView : nil;
	return view != nil && (view->DerivedFrom(clParagraphView) || view->DerivedFrom(clEditView) || view->DerivedFrom(clTXView)) ? view : nil;	// (clTXView: NewtWorks' pages)
}

struct Newton : DictationTarget
{
	bool HasCaret() override	{ return CaretView() != nil && GetPostingView(false) != nil; }
	bool InPassword() override	{ return CaretInPassword() || HostPasswordFormOpen(); }

	static char16_t CharAt(long at)			// of the caret's text; 0: none there
	{
		TView* view = CaretView();
		if (view == nil || at < 0)
			return 0;
		if (view->DerivedFrom(clTXView))
			return at < ((TXView*) view)->CountChars() ? CharOf(RefVar(view->GetRangeText(at, 1)), 0) : 0;
		if (!view->DerivedFrom(clParagraphView))
			return 0;						// (a page, no paragraph yet: nothing there)
		return CharOf(RefVar(view->GetProto(RefVar(Intern((char*) "text")))), at);
	}

	static char16_t CharOf(RefArg text, long at)
	{
		return IsString(text) && at < (long) Length(text) / 2 - 1 ? ((const UniChar*) BinaryData(text))[at] : 0;
	}

	char16_t CharBefore() override	{ return CharAt(gRootView->fCaretOffset - 1); }
	char16_t CharAfter() override	{ return CharAt(gRootView->fCaretOffset + gRootView->fCaretLength); }

	bool Has(char16_t c) override
	{
		const UniChar in[2] = { (UniChar) c, 0 };
		char byte[2] = { 0, 0 };
		ConvertFromUnicode(in, byte, kMacRomanEncoding, 1);
		return ConvertToUnicode(byte[0]) == (UniChar) c;
	}

	bool Type(const char16_t* text) override
	{
		bool typed = false;
		newton_try
		{
			PostKeyString(GetPostingView(false), RefVar(MakeString((const UniChar*) text)));
			typed = true;
		}
		newton_catch_all
		{ }
		end_try;
		return typed;
	}

	void Notice(const char* text) override
	{
		if (gRootView == nil)
			return;
		RefVar args(AllocateArray(RefVar(Intern((char*) "array")), 3));
		SetArraySlot(args, 0, RefVar(MAKEINT(3)));
		SetArraySlot(args, 1, RefVar(HostStringOfUTF8("Dictation")));
		SetArraySlot(args, 2, RefVar(HostStringOfUTF8(text)));
		DoMessage(RefVar(gRootView->fContext), RefVar(Intern((char*) "Notify")), args);
	}
};

Ref
FHostDictationType(RefArg /*rcvr*/, RefArg /*data*/)		// (a 'scpt event's method is sent its data, here none)
{
	// speech is use of the machine, as the pen is: the ROM's idle script sleeps on
	// EventPause, which this sets back (HostNoteUserActivity is not what it looks at)
	if (DictationSpoke() && gRootView != nil)
	{
		RefVar args(AllocateArray(RefVar(Intern((char*) "array")), 1));		// (not nil: mark it used just now)
		SetArraySlot(args, 0, RefVar(TRUEREF));
		DoMessage(RefVar(gRootView->fContext), RefVar(Intern((char*) "EventPause")), args);
	}
	Newton newton;
	DictationType(newton, DictationNow());
	if (const char* words = DictationWords(DictationTakeMessage()))
		newton.Notice(words);
	RefVar button(GetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "Dictation:host"))));
	if (DictationTakeChanged() && NOTNIL(button))
		NSSend(button, RefVar(Intern((char*) "Update")));
	return NILREF;
}

// 0 off, 1 starting, 2 listening: what the listener says, never what was asked
Ref
FHostDictationState(RefArg /*rcvr*/)
{
	return MAKEINT(DictationShown());
}

Ref
FHostDictationWake(RefArg /*rcvr*/)
{
	HostKeyboardKick();
	return NILREF;
}

Ref
FHostDictationTap(RefArg /*rcvr*/)
{
	DictationWant(!DictationWanted());
	return NILREF;
}

void
CaretChanged()
{
	DictationCaret(CaretInPassword() || HostPasswordFormOpen(), DictationNow());
	if (DictationPending())
		HostKeyboardKick();		// (only the kick: the typing is in the later event)
}

#ifndef __ANDROID__
// HostDictationSay(text): a made-up phrase, for the test (demo/dictation.ns)
Ref
FHostDictationSay(RefArg /*rcvr*/, RefArg text)
{
	static uint64_t id = 0;
	char utf8[256];
	HostUTF8Of(text, utf8, sizeof(utf8));
	const double now = DictationNow();
	const DictationLine line = { ++id, true, utf8, now, 0 };
	DictationLines(&line, 1, 0, 0, now);
	if (DictationKickDue(now))
		HostKeyboardKick();
	return NILREF;
}
#endif
}	// namespace

#ifndef __ANDROID__
namespace {
// the made-up microphone and engine of the test: what the test says of them
struct FakeEngine : DictationEngine
{
	std::atomic<bool> away{false}, asleep{false}, gone{false}, broken{false}, mayRecord{true};
	std::atomic<int> open{0}, opened{0};
	bool Away() override		{ return away; }
	bool Asleep() override		{ return asleep || HostPowerAsleep(); }
	bool MayRecord() override	{ return mayRecord; }
	void AskToRecord() override	{ }
	DictationWhy Load() override	{ std::this_thread::sleep_for(std::chrono::milliseconds(200)); return kWhyNone; }
	bool Open() override		{ open++; opened++; return true; }
	void Close() override		{ open--; }
	DictationWhy Step() override
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(20));
		return gone ? kWhyMicGone : broken ? kWhyFailed : kWhyNone;
	}
} gFake;

// HostDictationFake(what, value): 'away, 'asleep, 'gone, 'broken, 'mayRecord set, 'quiet the seconds of silence that end it; 'open
// asks the streams open, 'opened all that were
Ref
FHostDictationFake(RefArg /*rcvr*/, RefArg what, RefArg value)
{
	auto is = [&](const char* name) { return EQ(what, RefVar(Intern((char*) name))); };	// (symbols keep the case they were first met in)
	const bool on = NOTNIL(value);
	if (is("open")) return MAKEINT(gFake.open.load());
	if (is("opened")) return MAKEINT(gFake.opened.load());
	if (is("quiet")) { DictationQuietAfter(RINT(value)); return NILREF; }
	if (is("away")) gFake.away = on;
	else if (is("asleep")) gFake.asleep = on;
	else if (is("gone")) gFake.gone = on;
	else if (is("broken")) gFake.broken = on;
	else if (is("mayRecord")) gFake.mayRecord = on;
	return NILREF;
}
}	// namespace

void
HostDictationFakeListener(void)
{
	std::thread([] { DictationServe(gFake); }).detach();
}
#endif

// on the Newton's task, once the root view is there
void
RegisterHostDictation(void)
{
	RefVar frame(AllocateFrame());
	SetFrameSlot(frame, RefVar(Intern((char*) "Type")), RefVar(MakeCFunction((void*) FHostDictationType, 1, nil)));
	SetFrameSlot(gRootView->fContext, RefVar(Intern((char*) "hostDictation")), frame);
	gHostCaretChanged = CaretChanged;
	DictationOnNews(HostKeyboardKick);
	RefVar functions(gFunctionFrame);
	SetFrameSlot(functions, RefVar(Intern((char*) "HostDictationWake")), RefVar(MakeCFunction((void*) FHostDictationWake, 0, nil)));
	SetFrameSlot(functions, RefVar(Intern((char*) "HostDictationState")), RefVar(MakeCFunction((void*) FHostDictationState, 0, nil)));
	SetFrameSlot(functions, RefVar(Intern((char*) "HostDictationTap")), RefVar(MakeCFunction((void*) FHostDictationTap, 0, nil)));
	newton_try
	{
		RefVar fn(ParseString(RefVar(MakeString(gHostDictationSource))));
		RefVar button(InterpretBlock(fn, RefVar()));
		SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "Dictation:host")), button);
		NSSend(button, RefVar(Intern((char*) "Start")));
	}
	newton_catch_all
	{
		DictationLog("the button could not be made");
	}
	end_try;
#ifndef __ANDROID__
	SetFrameSlot(functions, RefVar(Intern((char*) "HostDictationSay")), RefVar(MakeCFunction((void*) FHostDictationSay, 1, nil)));
	SetFrameSlot(functions, RefVar(Intern((char*) "HostDictationFake")), RefVar(MakeCFunction((void*) FHostDictationFake, 2, nil)));
#endif
}

// on the kernel services task, each time it is kicked
void
HostSendDictation(void)
{
	static TObjectId portId = 0;
	static Boolean failed = false;
	if (!DictationPending())
		return;
	if (HostPowerAsleep())
		return;					// (a kick does not wake the Newton: kicked again when it wakes, HostDictation.ns)
	if (!gNewtIsAliveAndWell)
	{
		DictationRetry();		// (asked again later)
		return;
	}
	if (portId == 0)
	{
		TUNameServer nameServer;
		ULong spec = 0;
		if (nameServer.Lookup((char*) "newt", (char*) "TUPort", &portId, &spec) != noErr)
		{
			portId = 0;
			DictationRetry();
			return;
		}
	}
	TRunScriptEvent event("hostDictation", "Type");
	TUPort newtPort(portId);
	ULong replySize = 0;
	long err = newtPort.SendRPC(&replySize, &event, sizeof(event), &event, sizeof(event));
	if (err == noErr)
		err = event.fError;
	if (err != noErr)
	{
		if (!failed)
			DictationLog("the Newton did not type (error %ld)", err);
		DictationRetry();
	}
	failed = err != noErr;
}

// what the listening thread, which has no Newton headers, asks of this side
bool	HostDictationAsleep(void)	{ return HostPowerAsleep(); }
