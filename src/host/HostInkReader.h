/*
	File:		host/HostInkReader.h

	Contains:	The project's own reader of handwritten words
				(InkReader.h, in a repository of its own:
				cmake/InkReader.cmake) as the host's word reader
				(recognition/WordReader.h), on a thread of its own at a
				lower priority (docs/recognition/ink-reader.md).

				The network and its word list, model.bin and words.tsv,
				are looked for in the directory NEWTON_INKREADER names,
				else in inkreader/ beside the newton program, where the
				build puts them.  Without them there is
				no reader; nor is there one in a newton built without it
				(-DNEWTON_INKREADER=ON builds it in).
*/

#ifndef __HOSTINKREADER_H
#define __HOSTINKREADER_H

#include "WordReader.h"

#if NEWTON_INKREADER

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

#else
inline const SWordReader*	HostInkReader(void)				{ return nullptr; }
inline void	HostInkReaderSetFile(const char* /*storePath*/)	{}
inline void	HostInkLearn(bool /*on*/)						{}
inline void	HostInkForget(void)								{}
inline long	HostInkWordsLearnt(void)						{ return -1; }
#endif

#endif	/* __HOSTINKREADER_H */
