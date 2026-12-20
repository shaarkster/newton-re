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

#endif	/* __HOSTINKREADER_H */
