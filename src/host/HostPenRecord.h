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
							Where the host knows them, three more numbers
							follow on a down or a move: the pen's pressure
							(0 to 1, as the device reports it), its tilt
							from upright and its orientation (radians) -
							"milliseconds what x y pressure tilt
							orientation"; and a pen held near the glass
							without touching it is recorded too, what 3
							(a hover), with the same numbers.  Replaying
							reads the first four and skips hovers.  The
							time is the event's own when the host gives one
							(a batch of points then keeps each point's
							time), else when it was handled.
				words-<date>-<time>.log
							what newton prints meanwhile: the recognisers'
							traces, what each word was read as.

				Nothing the pen does is recorded while a form with a password
				line is open (HostPasswordForm.h).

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

// what the host knows of a pen sample besides where it is: its time on the
// steady clock (ms; < 0: now), and its pressure, tilt and orientation
// (pressure < 0: not known, nothing more written)
struct HostPenSample
{
	double	ms = -1;
	double	pressure = -1;
	double	tilt = 0;
	double	orientation = 0;
};

// the pen, in eighths of a display pixel; the display's size with each down
// and each hover (a hover before the first down opens the file)
void	HostPenRecordDown(long x8, long y8, long width, long height, const HostPenSample* sample = nullptr);
void	HostPenRecordMove(long x8, long y8, const HostPenSample* sample = nullptr);
void	HostPenRecordUp(const HostPenSample* sample = nullptr);
void	HostPenRecordHover(long x8, long y8, long width, long height, const HostPenSample* sample = nullptr);

void	HostPenRecordLine(const char* line);		// a line newton printed

#endif	/* __HOSTPENRECORD_H */
