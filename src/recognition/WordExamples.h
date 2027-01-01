/*
	File:		recognition/WordExamples.h

	Contains:	HOST ONLY: "Keep examples of my handwriting on this device"
				(hostKeepExamples, off until it is set): each word underlined as
				unsure, and 1 in 20 of the others, is kept with its ink, both
				readers' guesses and what was on the page in the end, in "<store>.examples" beside the internal
				store, which only its owner may read.  Nothing of it is logged or
				sent anywhere.  docs/recognition/ink-reader.md, "Examples of the
				hand".

				A word without an underline is taken by its key alone (HostExampleSampled),
				never by how it was read: counts of the plain ones are to be taken 20 times.
				A word is noted as it is read (its ink, then the guesses) and written to the file once it
				has settled: ten words later, or if underlined once the writer has picked a word for it, even the same.  A password is never noted (no
				reader is shown it), nor is a word deleted, joined, or changed to
				none of the guesses - but for an underlined one typed over or put right
				letter by letter, if like a guess (TParagraphView::FollowRepair).

				At most kMostExamples words or kMostExampleBytes; the oldest go
				first.  A file cut short or damaged loses what follows the damage.

	DEVIATION: all of it.  No Newton headers: the host's side includes it.
*/

#ifndef __WORDEXAMPLES_H
#define __WORDEXAMPLES_H

#include <stddef.h>

struct WordReaderPoint;			// WordReader.h

const long		kMostExamples		= 2000;
const long		kMostExampleBytes	= 2 << 20;

void	HostExamplesSetFile(const char* storePath);		// nil for none
void	HostKeepExamples(bool on);
bool	HostKeepingExamples(void);
void	HostExamplesForget(void);						// the file as well
long	HostExamplesCount(void);						// underlined words in the file (a test's)
long	HostExamplesNoted(void);						// words whose ink has been noted since newton started (a test's)

// The ink of the word about to be read, under `key` (the time its first stroke began)
void	HostExampleInk(unsigned long key, const WordReaderPoint* points, const long* counts, long strokes);
bool	HostExampleSampled(unsigned long key);			// one of the 1 in 20 kept without an underline
// What was made of it: kept waiting when underlined or sampled, else its ink is dropped.
// Text is Mac Roman; `scores` Rosetta's, `chances` the ink reader's
void	HostExampleGuesses(unsigned long key, bool underlined, char** words, const unsigned short* scores, long count,
						   const char* const* ours, const float* chances, long ourCount, const char* written);
bool	HostExampleWaiting(unsigned long key);
// The word has settled as `final`: written to the file when that is what was
// written or one of the guesses (capitals apart), or `repaired`: the writer put it right by hand
void	HostExampleSettle(unsigned long key, const char* final, bool repaired = false);

// The file's words, oldest first ==> how many are whole (for tests)
struct WordExample
{
	bool	fPicked;			// another than was written
	bool	fUnderlined;		// else one of the sample
	long	fStrokes, fPoints;	// of its ink
	char	fWritten[72], fFinal[72];
	short	fFirstX, fFirstY, fLastX, fLastY;	// eighths of a pixel
};
long	HostExamplesRead(const char* path, void (*each)(void* context, const WordExample& word), void* context);

#endif	/* __WORDEXAMPLES_H */
