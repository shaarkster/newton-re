/*
	File:		host/HostInkReader.h

	Contains:	The project's own reader of handwritten words
				(recognition/InkReader.h) as the host's word reader
				(recognition/WordReader.h), on a thread of its own at a
				lower priority (docs/recognition/ink-reader.md).

				The network and its word list are not in the repository
				(the network was trained on a set of writing for
				non-commercial use): they are looked for in the directory
				NEWTON_INKREADER names, else in inkreader/ beside the newton
				program, as model.bin and words.tsv.  Without them there is
				no reader.
*/

#ifndef __HOSTINKREADER_H
#define __HOSTINKREADER_H

#include "WordReader.h"

// the reader when its files are there; nil when not
const SWordReader*	HostInkReader(void);

// Learning the writer's hand (docs/recognition/ink-reader.md, "Learning a
// hand"; an experiment, off until it is turned on): the reader learns from
// each word that was left as it was read, or put right.  What it learnt is kept
// in "<store>.hand" beside the internal store, for its owner alone to read, and
// goes nowhere else; with no store it lasts till newton ends.  Off, the
// reader is as it came, and the file stays for the next time.
void	HostInkReaderSetFile(const char* storePath);	// nil for none
void	HostInkLearn(bool on);
bool	HostInkLearning(void);
void	HostInkForget(void);			// the file as well
long	HostInkWordsLearnt(void);		// -1 when the reader or the learning is off

#endif	/* __HOSTINKREADER_H */
