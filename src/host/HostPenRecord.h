/*
	File:		host/HostPenRecord.h

	Contains:	A session of writing kept in files, for a host whose window
				has no NEWTON_RM_PENLOG to be started with (Android): while
				the Developer panel's "Log handwriting" is on
				(recognition/RecogTrace.h), in the directory the host gives,

				pen-<date>-<time>-<width>x<height>.log
							every pen event the Newton is given, a line each,
							"milliseconds what x y" (what 0 down, 1 move, 2
							up; display pixels, to an eighth) - the format
							HostPenReplay.h plays back, at a display of the
							size in the name.  A display turned or resized
							while recording starts another file.
				words-<date>-<time>.log
							what newton prints meanwhile: the recognisers'
							traces, what each word was read as.

				The milliseconds are the host's steady clock's, the one the
				traces are stamped with, so a word read can be put beside its
				strokes (docs/recognition/README.md, "Tracing a session").

				Any thread may call these.  No Newton headers.
*/

#ifndef __HOSTPENRECORD_H
#define __HOSTPENRECORD_H

void	HostPenRecordDirectory(const char* path);	// where the files go; nil or "": nothing is recorded
void	HostPenRecordSwitch(bool on);
bool	HostPenRecording(void);

// the pen, in eighths of a display pixel; the display's size with each down
void	HostPenRecordDown(long x8, long y8, long width, long height);
void	HostPenRecordMove(long x8, long y8);
void	HostPenRecordUp(void);

void	HostPenRecordLine(const char* line);		// a line newton printed

#endif	/* __HOSTPENRECORD_H */
