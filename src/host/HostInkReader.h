/*
	File:		host/HostInkReader.h

	Contains:	The project's own reader of handwritten words
				(recognition/InkReader.h) as the host's word reader
				(recognition/WordReader.h), for now one that only watches:
				each word Rosetta reads is read again on a thread of its own,
				at a lower priority, and both readings are logged, so that
				the two can be compared over a session of real writing
				(docs/recognition/ink-reader.md).  Rosetta's reading stands
				and the writer is never kept waiting.

				The network and its word list are not in the repository
				(the network was trained on a set of writing for
				non-commercial use): they are looked for in the directory
				NEWTON_INKREADER names, else in inkreader/ beside the newton
				program, as model.bin and words.tsv.  Without them there is
				no reader and no checkbox.
*/

#ifndef __HOSTINKREADER_H
#define __HOSTINKREADER_H

#include "WordReader.h"

// the reader when its files are there; nil when not
const SWordReader*	HostInkReader(void);

#endif	/* __HOSTINKREADER_H */
