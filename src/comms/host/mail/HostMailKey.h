/*
	File:		comms/host/mail/HostMailKey.h

	Contains:	The mail accounts' passwords sealed for keeping in the
				Newton's store (print/host/tls/HostSeal.h), with a key of
				this machine's own in a file beside the store,
				"<store>.key", made the first time one is needed and readable
				by its user alone.  A copy of the store without that file
				does not give the passwords; a copy of both does
				(docs/comms/mail.md, "The password").

	Host only (DEVIATION, host addition).
*/

#ifndef __HOSTMAILKEY_H
#define __HOSTMAILKEY_H

#include <stddef.h>

// The store's path (nil: no file - the key lasts as long as newton runs).
void	HostMailSetKeyFile(const char* storePath);

// A password sealed into out (strlen + kHostSealExtra bytes): how many
// bytes, or 0 when this host cannot (no library for it).
size_t	HostMailSealPassword(const char* password, unsigned char* out, size_t room);

// One opened into out, nul-terminated: whether it could be (not without the
// key it was sealed with).
bool	HostMailOpenPassword(const unsigned char* sealed, size_t size, char* out, size_t room);

#endif	/* __HOSTMAILKEY_H */
