/*
	File:		host/android/HostBooxReader.h

	Contains:	The handwriting service of an Onyx Boox tablet as newton's
				word reader (recognition/WordReader.h): MyScript's engine,
				in the tablet's own application com.onyx.android.ksync,
				offline (docs/recognition/boox-reader.md).
*/

#ifndef __HOSTBOOXREADER_H
#define __HOSTBOOXREADER_H

struct SWordReader;

// The reader, or nil on a tablet that has no such service.  Nothing is
// connected to until it is used.
const SWordReader*	HostBooxReader(void);

#endif	/* __HOSTBOOXREADER_H */
