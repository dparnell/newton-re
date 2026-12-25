/*
	File:		host/HostPasswordForm.h

	Contains:	HOST ONLY: whether a form with a password line is open.  While
				one is, nothing that is written, or tapped on a keyboard, is
				recorded: not the recognisers' traces (recognition/
				RecogTrace.h), our own reader's words (host/HostInkReader.h)
				nor the pen (host/HostPenRecord.h, the reMarkable window's
				NEWTON_RM_PENLOG).  The form says so itself, with
				HostPasswordForm(true) when it opens and (nil) when it has
				closed (host/HostDeveloper.cpp; comms/host/HostMail.ns).

				The tablets' windows ask from threads of their own.  No Newton
				headers.
*/

#ifndef __HOSTPASSWORDFORM_H
#define __HOSTPASSWORDFORM_H

#include <atomic>

inline std::atomic<int>	gHostPasswordForms{0};		// how many are open

inline bool	HostPasswordFormOpen(void)		{ return gHostPasswordForms.load() > 0; }

#endif	/* __HOSTPASSWORDFORM_H */
