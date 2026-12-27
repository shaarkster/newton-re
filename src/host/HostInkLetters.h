/*
	File:		host/HostInkLetters.h

	Contains:	The writer's own letters: a-z, A-Z and 0-9, each written
				twice on the page My Letters (host/HostMyLetters.ns), and how
				far a word's ink is from a guess drawn in them, which "Rosetta +
				Ink" has its chooser weigh (docs/recognition/ink-reader.md,
				"The writer's own letters"; an experiment, off until it is
				turned on).

				They are kept in "<store>.letters" beside the internal store,
				for its owner alone to read, and go nowhere else, nor into any
				log; with no store they last till newton ends.  Turned off, the
				file stays for the next time.

				All of it is for the Newton's own tasks, never for another
				thread.
*/

#ifndef __HOSTINKLETTERS_H
#define __HOSTINKLETTERS_H

#include "WordReader.h"

#if NEWTON_INKREADER

void	HostInkLettersSetFile(const char* storePath);	// nil for none
void	HostInkLettersUse(bool on);
bool	HostInkLetterWritten(char letter);				// one of its two at least

// The page's boxes: a letter's strokes as they were written, in parts of its
// box, (0, 0) its top left and (1, 1) its bottom right.
// A stroke more ==> whether it was taken: not the thirteenth, or far too long
bool	HostInkLetterStroke(char letter, long copy, const WordReaderPoint* points, long count);
// A stroke of it ==> how many points; 0 when there are no more
long	HostInkLetterGet(char letter, long copy, long stroke, const WordReaderPoint** points);
void	HostInkLetterClear(char letter, long copy);
void	HostInkLettersSave(void);						// what is new, if anything
void	HostInkLettersDone(void);						// ... and the page's own copies let go
void	HostInkLettersForget(void);						// the file as well

// The word about to be read, so that fUnlike can be asked of it (nil: none)
void	HostInkLettersWord(const WordReaderPoint* points, const long* counts, long strokes);
double	HostInkLettersUnlike(const char* text, double most);			// SWordReader::fUnlike

#else
inline void	HostInkLettersSetFile(const char* /*storePath*/)	{}
inline void	HostInkLettersUse(bool /*on*/)						{}
inline bool	HostInkLetterWritten(char /*letter*/)				{ return false; }
inline bool	HostInkLetterStroke(char, long, const WordReaderPoint*, long)		{ return false; }
inline long	HostInkLetterGet(char, long, long, const WordReaderPoint**)			{ return 0; }
inline void	HostInkLetterClear(char /*letter*/, long /*copy*/)	{}
inline void	HostInkLettersSave(void)							{}
inline void	HostInkLettersDone(void)							{}
inline void	HostInkLettersForget(void)							{}
#endif

#endif	/* __HOSTINKLETTERS_H */
