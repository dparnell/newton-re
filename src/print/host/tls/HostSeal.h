/*
	File:		print/host/tls/HostSeal.h

	Contains:	A few bytes sealed with a key - AES-256 in GCM, which also
				tells when what is opened is not what was sealed, or not
				with that key - by the host's own library, the one HostTLS.h
				uses: BCrypt on Windows, OpenSSL elsewhere.  Never
				cryptography of our own.  The Mail transport keeps its
				passwords so (comms/host/mail/HostMailKey.h).

				What is sealed is the nonce (12 bytes, random), the bytes
				encrypted, and the tag (16).

				Built without the Newton include paths: a plain C interface.

	Host only.
*/

#ifndef __HOSTSEAL_H
#define __HOSTSEAL_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { kHostSealKeySize = 32, kHostSealExtra = 28 };

// Random bytes fit for a key: 1, or 0 when the host has no library for it.
int		HostSealRandom(unsigned char* bytes, size_t size);

// size bytes sealed into out (size + kHostSealExtra bytes): 1, or 0.
int		HostSeal(const unsigned char key[kHostSealKeySize], const unsigned char* plain, size_t size, unsigned char* out);

// What was sealed opened into out (size - kHostSealExtra bytes): 1, or 0
// when it was not sealed with this key, or has been changed.
int		HostUnseal(const unsigned char key[kHostSealKeySize], const unsigned char* sealed, size_t size, unsigned char* out);

#ifdef __cplusplus
}
#endif

#endif	/* __HOSTSEAL_H */
