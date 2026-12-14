/*
	File:		host/HostMailNatives.h

	Contains:	The host's Mail transport (comms/host/HostMail.ns) and the
				natives under it (HostMailNatives.cpp, over
				comms/host/mail/HostMail.h).

	Host only (DEVIATION, host addition).
*/

#ifndef __HOSTMAILNATIVES_H
#define __HOSTMAILNATIVES_H

// HostMailAvailable, HostMailSend, ... in the global functions
// (host/HostViews.cpp, with the other hosts' natives)
void	HostRegisterMailFunctions(void);

// The Mail transport evaluated (the global Mail:host), registered with
// RegTransport in the 'mail group, and its preferences panel with RegPrefs
// (newton.cpp, at boot)
void	HostMailStart(void);

#endif
