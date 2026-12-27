/*
	File:		host/HostInkLetters.cpp

	Contains:	The writer's own letters - HostInkLetters.h.
*/

#include <chrono>				// before anything else: a C header first upsets libc++'s locale support

#include "HostInkLetters.h"
#include "InkLetters.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

// A box's ink while the page is open, in parts of the box
struct BoxInk
{
	WordReaderPoint*	fPoints;		// nil for none
	long				fCounts[kInkLetterStrokes];
	long				fStrokes, fTotal;
	bool				fLooked;		// (what was kept has been fetched)
};

const long		kMostBoxPoints	= 6000;		// (some 25 s of the pen)
// a letter that was kept is shown so large, its x-height in parts of the box,
// and its top line so far down: from a "b" to a "g" all fit
const float		kShownHeight	= 0.27f;
const float		kShownTop		= 0.33f;
const float		kShownWidth		= 0.88f;	// at most
const double	kMostMs			= 60;		// a word's time for all its guesses: the writer is waiting

static InkLetters*	gLetters = nullptr;
static InkShape*	gShape = nullptr;		// the word's, while letters are in use
static BoxInk		gBoxes[kInkLetterPlaces][kInkLetterCopies];
static char			gFile[1100] = "";		// "" for none
static bool			gLooked = false;		// the file has been read
static bool			gUse = false;
static bool			gUnsaved = false;
static double		gSpent = 0;				// on this word


static double
Now(void)
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}


// The letters, read from their file the first time; nil only without memory
static InkLetters*
Letters(void)
{
	if (!gLooked)
	{
		gLooked = true;
		struct stat st;
		if (gFile[0] != 0 && stat(gFile, &st) == 0 && (gLetters = LoadInkLetters(gFile)) == nullptr)
			fprintf(stderr, "[host] the writer's letters: %s is damaged: they are to be written again\n", gFile);
	}
	if (gLetters == nullptr)
		gLetters = NewInkLetters();
	return gLetters;
}


void
HostInkLettersSetFile(const char* storePath)
{
	const int n = storePath != nullptr ? snprintf(gFile, sizeof(gFile), "%s.letters", storePath) : 0;
	if (n <= 0 || (size_t) n >= sizeof(gFile))
		gFile[0] = 0;
}


void
HostInkLettersUse(bool on)
{
	gUse = on;
	if (!on)
		HostInkLettersWord(nullptr, nullptr, 0);
}


bool
HostInkLetterWritten(char letter)
{
	const InkLetters* letters = Letters();
	for (long copy = 0; copy < kInkLetterCopies; copy++)
		if (HasInkLetter(letters, letter, copy))
			return true;
	return false;
}


/*------------------------------------------------------------------------
	The page
------------------------------------------------------------------------*/

static void
Empty(BoxInk* box)
{
	free(box->fPoints);
	*box = {};
}


static void
EmptyAll(void)
{
	for (auto& copies : gBoxes)
		for (BoxInk& box : copies)
			Empty(&box);
}


static bool
AddStroke(BoxInk* box, const WordReaderPoint* points, long count)
{
	if (count < 1 || box->fStrokes >= kInkLetterStrokes || count > kMostBoxPoints - box->fTotal)
		return false;
	WordReaderPoint* more = (WordReaderPoint*) realloc(box->fPoints, (size_t) (box->fTotal + count) * sizeof(WordReaderPoint));
	if (more == nullptr)
		return false;
	box->fPoints = more;
	memcpy(more + box->fTotal, points, (size_t) count * sizeof(WordReaderPoint));
	box->fTotal += count;
	box->fCounts[box->fStrokes++] = count;
	return true;
}


// The box, with the letter that is kept in it when it is first looked at; nil for no such box
static BoxInk*
Box(char letter, long copy)
{
	const long kind = InkLetterPlace(letter);
	if (kind < 0 || copy < 0 || copy >= kInkLetterCopies)
		return nullptr;
	BoxInk* box = &gBoxes[kind][copy];
	if (box->fLooked)
		return box;
	box->fLooked = true;
	if (!HasInkLetter(Letters(), letter, copy))
		return box;
	InkReaderPoint* kept = (InkReaderPoint*) malloc((size_t) kInkLetterPoints * sizeof(InkReaderPoint));
	WordReaderPoint* shown = (WordReaderPoint*) malloc((size_t) kInkLetterPoints * sizeof(WordReaderPoint));
	long counts[kInkLetterStrokes];
	const long strokes = kept != nullptr && shown != nullptr ? GetInkLetter(gLetters, letter, copy, kept, counts) : 0;
	long total = 0;
	for (long s = 0; s < strokes; s++)
		total += counts[s];
	float width = 0;
	for (long i = 0; i < total; i++)
		width = fmaxf(width, kept[i].fX);
	const float scale = width * kShownHeight > kShownWidth ? kShownWidth / width : kShownHeight;
	const WordReaderPoint* p = shown;
	for (long i = 0; i < total; i++)
		shown[i] = { 0.5f + (kept[i].fX - width / 2) * scale, kShownTop + kept[i].fY * scale, 0 };
	for (long s = 0; s < strokes; p += counts[s], s++)
		AddStroke(box, p, counts[s]);
	free(kept);
	free(shown);
	return box;
}


// The box's ink made the letter ==> whether it is one
static bool
Take(char letter, long copy, const BoxInk& box)
{
	InkReaderPoint* points = (InkReaderPoint*) malloc((size_t) (box.fTotal > 0 ? box.fTotal : 1) * sizeof(InkReaderPoint));
	if (points == nullptr)
		return false;
	for (long i = 0; i < box.fTotal; i++)
		points[i] = { box.fPoints[i].fX, box.fPoints[i].fY };
	const bool taken = SetInkLetter(Letters(), letter, copy, points, box.fCounts, box.fStrokes);
	free(points);
	gUnsaved = gUnsaved || taken;
	return taken;
}


bool
HostInkLetterStroke(char letter, long copy, const WordReaderPoint* points, long count)
{
	BoxInk* box = Box(letter, copy);
	if (box == nullptr || !AddStroke(box, points, count))
		return false;
	// (a dot alone is no letter yet, but the first of an "i" perhaps)
	if (Take(letter, copy, *box) || !HasInkLetter(gLetters, letter, copy))
		return true;
	box->fTotal -= box->fCounts[--box->fStrokes];
	return false;
}


long
HostInkLetterGet(char letter, long copy, long stroke, const WordReaderPoint** points)
{
	const BoxInk* box = Box(letter, copy);
	if (box == nullptr || stroke < 0 || stroke >= box->fStrokes)
		return 0;
	*points = box->fPoints;
	for (long s = 0; s < stroke; s++)
		*points += box->fCounts[s];
	return box->fCounts[stroke];
}


void
HostInkLetterClear(char letter, long copy)
{
	BoxInk* box = Box(letter, copy);
	if (box == nullptr)
		return;
	Empty(box);
	box->fLooked = true;
	Take(letter, copy, *box);
}


void
HostInkLettersSave(void)
{
	if (!gUnsaved || gFile[0] == 0)
		return;
	bool any = false;
	for (const char* c = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"; *c != 0; c++)
		any = any || HostInkLetterWritten(*c);
	if (!any)
		remove(gFile);
	else if (!SaveInkLetters(gLetters, gFile))
	{
		fprintf(stderr, "[host] the writer's letters could not be kept in %s\n", gFile);
		return;								// (tried again at the next chance)
	}
	gUnsaved = false;
}


void
HostInkLettersDone(void)
{
	HostInkLettersSave();
	EmptyAll();
}


void
HostInkLettersForget(void)
{
	EmptyAll();
	FreeInkLetters(gLetters);
	gLetters = nullptr;
	gLooked = true;
	gUnsaved = false;
	if (gFile[0] != 0)
		remove(gFile);
}


/*------------------------------------------------------------------------
	A word
------------------------------------------------------------------------*/

void
HostInkLettersWord(const WordReaderPoint* points, const long* counts, long strokes)
{
	FreeInkShape(gShape);
	gShape = nullptr;
	gSpent = 0;
	if (!gUse || points == nullptr)
		return;
	long total = 0;
	for (long i = 0; i < strokes; i++)
		total += counts[i];
	InkReaderPoint* ink = (InkReaderPoint*) malloc((size_t) (total > 0 ? total : 1) * sizeof(InkReaderPoint));
	if (ink == nullptr)
		return;
	for (long i = 0; i < total; i++)
		ink[i] = { points[i].fX, points[i].fY };
	gShape = NewInkShape(ink, counts, strokes);
	free(ink);
}


double
HostInkLettersUnlike(const char* text, double most)
{
	if (gShape == nullptr || gSpent > kMostMs)
		return -1;
	const double start = Now();
	const double far = InkLettersDistance(Letters(), gShape, text, most);
	gSpent += Now() - start;
	return far;
}
