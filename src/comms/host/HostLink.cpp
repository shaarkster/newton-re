/*
	File:		comms/host/HostLink.cpp

	Contains:	HostLinkStart and HostDockStart (HostLink.h).

	Host code (no ROM counterpart).
*/

#include "HostLink.h"
#include "Interpreter.h"
#include "Compiler.h"
#include "ObjectHeap.h"
#include "Frames.h"
#include "NewtonExceptions.h"

#include <stdio.h>

extern const char gHostLinkSource[];		// HostLink.ns (HostLinkSource.cpp, generated)
extern const char gHostDockSource[];		// HostDock.ns, likewise


// A built-in script evaluated, its frame kept in the global of that name (as
// DefGlobalVar makes one) and started.
static void
StartScript(const char* source, const char* global, const char* what)
{
	newton_try
	{
		RefVar fn(ParseString(RefVar(MakeString(source))));
		RefVar frame(InterpretBlock(fn, RefVar()));
		RefVar name(Intern((char*) global));
		SetFrameSlot(RefVar(gVarFrame), name, frame);
		NSSend(frame, RefVar(Intern((char*) "Start")));
	}
	newton_catch_all
	{
		fprintf(stderr, "[host] %s did not start: %s\n", what, CurrentException()->name);
	}
	end_try;
}


void
HostLinkStart(void)
{
	StartScript(gHostLinkSource, "HostLink:host", "the host's link for the NIE");
}


void
HostDockStart(void)
{
	StartScript(gHostDockSource, "HostDock:host", "the Dock's Network connection");
}
