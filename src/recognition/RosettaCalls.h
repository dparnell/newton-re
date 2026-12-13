/*
	File:		recognition/RosettaCalls.h

	Contains:	HOST ONLY: every call made into the Rosetta engine from
				outside it written to a file, with everything it was handed,
				so that the same reading can be done again - by the
				reconstruction (tools: rosettacalls) or by the ROM's own
				code in an emulator (tools/newton-rom/analysis/rosettarom.py)
				- and the two compared word for word
				(docs/recognition/README.md, "Rosetta against the ROM").

				NEWTON_ROSETTA_CALLS=<file> turns it on.  One line a call:

				  I <xScale> <yScale>					RosettaInitialize (16.16)
				  V										RosettaInitializeValues
				  D <what>								RosettaDontClassify
				  A <field>=<value> ...					RosettaSetArea (dictionaries as hex bytes, - for none)
				  C <count> <start> <end> <x> <y> ...	RosettaClassify (16.16 points; count 0 closes the word)
				  G										RosettaGetBaseLine
				  S										RosettaSleep
				  W <strokes> "<word>"/<score> ...		what came back (for reference)

				Calls the engine makes to its own entry points are not
				written, so only the outside world's calls are kept.
*/

#ifndef __ROSETTACALLS_H
#define __ROSETTACALLS_H

#include "NewtonTypes.h"

struct RosettaAreaInfo;

// whether calls are being written at all
Boolean	RosettaCallsOn(void);
// the engine calling its own entry points (Initialize -> Awaken ->
// InitializeValues, Quiesce -> InitializeValues): nothing written meanwhile.
// (A counter rather than a scope object: newton_try is setjmp/longjmp, and
// would skip a destructor.)
void	RosettaCallsQuiet(int delta);
// the lines (nothing while quiet)
void	RosettaCallsLine(const char* format, ...);
void	RosettaCallsArea(const RosettaAreaInfo* area);
void	RosettaCallsClassify(ULong count, const FPoint* points, ULong start, ULong end);
void	RosettaCallsWords(char** words, const UniChar* scores, ULong strokes, ULong count);

// A probe at the classifier, for comparing the engine with the ROM's stage
// by stage: when set (rosettacalls --net), WordRecogNetEvaluate hands it
// what it gave the net and what the net answered.  Nil otherwise.
struct BPNet;
typedef void (*RosettaNetProbe)(long strokes, const Fixed* geometry /* 9 */, const BPNet* net);
extern RosettaNetProbe	gRosettaNetProbe;
// ... and at each step of the search (SearchProcessSegment, on the way in):
// the letter scores it is handed and the newest column as the step before
// left it.
struct RosSegment;
typedef void (*RosettaSearchProbe)(long index, Fixed confidence, long endsWord,
									const Fixed* probs, const Fixed* scratch,
									const RosSegment* segment);
extern RosettaSearchProbe	gRosettaSearchProbe;

#endif	/* __ROSETTACALLS_H */
