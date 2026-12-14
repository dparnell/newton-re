/*
	File:		comms/host/mail/HostMail.h

	Contains:	Email for the host's Mail transport (comms/host/HostMail.ns):
				SMTP to send, on a thread of its own, over the host's own
				TCP/IP (hal/host/HostSockets.h) and TLS (print/host/tls/
				HostTLS.h: Schannel on Windows, OpenSSL elsewhere - never
				cryptography of our own).  NewtonScript starts a sending and
				then asks after it, as the Text Message transport does with
				the cellular engine.

				TLS is required: implicit TLS (port 465) or STARTTLS (587).
				A server's certificate is trusted when the system's store
				vouches for it and its name, or when it is the one pinned for
				the account (its SHA-256 fingerprint: a self-hosted server,
				and the tests' server).  Plain SMTP is taken only to the
				host's own loopback address, for tests.

				The message itself (RFC 5322, UTF-8 text as quoted-printable)
				is made by HostMailCompose, which has no network in it and is
				tested on its own.

				Built without the Newton include paths (std::thread and the
				platforms' headers): a plain C interface.  The password is
				never written to the log.

	Host only (DEVIATION, host addition: the ROM's own mail transport is
	America Online's, over a dial-up packet network).
*/

#ifndef __HOSTMAIL_H
#define __HOSTMAIL_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// how a server is reached
enum
{
	kHostMailTLS = 0,			// TLS from the start (SMTP 465, IMAP 993)
	kHostMailStartTLS = 1,		// plain, then STARTTLS (SMTP 587)
	kHostMailPlain = 2			// no TLS: to another host only without a login (a password is never sent in the clear)
};

// how the login is made (the settings' Authentication)
enum
{
	kHostMailAuthPassword = 0,	// the password: SMTP AUTH PLAIN or LOGIN, whichever the server offers
	kHostMailAuthNone = 1,		// no login (an SMTP relay that takes mail from anyone on its network)
	kHostMailAuthMD5 = 2,		// MD5 challenge-response: SMTP AUTH CRAM-MD5 (RFC 2195)
	kHostMailAuthAPOP = 3,		// POP's APOP (RFC 1939): receiving only
	kHostMailAuthExternal = 4,	// a TLS client certificate (SASL EXTERNAL): NOT YET
	kHostMailAuthGSSAPI = 5,	// Kerberos 5 (SASL GSSAPI): NOT YET
	kHostMailAuthNTLM = 6		// NTLM: NOT YET
};

typedef struct HostMailServer
{
	char	fHost[256];
	int		fPort;
	int		fSecurity;			// kHostMailTLS, kHostMailStartTLS, kHostMailPlain
	int		fAuth;				// kHostMailAuthPassword, ...
} HostMailServer;

// the incoming server's kind
enum
{
	kHostMailIMAP = 0,
	kHostMailPOP = 1
};

typedef struct HostMailAccount
{
	char			fAddress[256];		// the account's address: the From of what it sends
	char			fName[128];			// the sender's name ("" none)
	char			fUser[256];			// the login (usually the address)
	char			fPassword[256];
	HostMailServer	fSMTP;
	HostMailServer	fIMAP;				// the incoming server, IMAP's or POP's (fInType)
	int				fInType;			// kHostMailIMAP or kHostMailPOP
	char			fPin[96];			// a certificate trusted for it ("" none): the fingerprint
} HostMailAccount;

// The servers a well-known provider's addresses use, filled in from the
// address's domain (gmail.com, googlemail.com, comcast.net, ...).  ==> 1
// known, 0 not (the servers left as they were).
int		HostMailKnownServers(const char* address, HostMailServer* smtp, HostMailServer* imap);

// One message, as NewtonScript hands it over.  Recipients are bare
// addresses; to, cc and bcc each "" or addresses separated by commas.
typedef struct HostMailMessage
{
	const char*	fTo;
	const char*	fCc;
	const char*	fBcc;			// in the envelope only, never in the headers
	const char*	fSubject;		// UTF-8
	const char*	fText;			// UTF-8; lines ending in \n or \r
} HostMailMessage;

// The message's RFC 5322 text, into out (==> its length, or 0 when it does
// not fit): Date (`when`, seconds since 1970 UTC, in the zone `zoneMinutes`
// east of UTC), From, To, Cc, Subject (an RFC 2047 encoded word when it is
// not ASCII), Message-ID, MIME-Version and a text/plain UTF-8 body as
// quoted-printable; lines ending CRLF.  No dot-stuffing: that is SMTP's.
size_t	HostMailCompose(const HostMailAccount* account, const HostMailMessage* message,
						long long when, int zoneMinutes, const char* messageId,
						char* out, size_t size);

// A sending started on a thread of its own.  ==> its id (> 0), or 0 when it
// could not start.  The messages of one account go one after another over
// one connection, kept for the next until HostMailSendEnd (or 15 seconds
// without one).  A message refused does not stop the rest; a server that
// cannot be reached, or refuses the login, is not tried again before then.
int		HostMailSend(const HostMailAccount* account, const HostMailMessage* message);

// What became of it: 0 still going, 1 sent, -1 failed (error: why, in
// words - the server's answer when it gave one).  A finished sending is
// forgotten once asked.
int		HostMailSendState(int id, char* error, size_t errorSize);

// ==> 1 while it waits for the server: not connected, greeted and logged in
// yet.  (Nothing is forgotten by asking.)
int		HostMailSendWaiting(int id);

// No more messages for now: the connections are ended, each once what it was
// given before this has gone.
void	HostMailSendEnd(void);

// The user's Stop: what has not gone is not sent (its state -1, "stopped").
// A message wholly handed to the server already is waited for as before, as
// it cannot be called back: it is sent, or refused.
void	HostMailSendStop(void);

// A connection's certificate check and login, for the settings' Test
// button: ==> 1 the server took the login, 0 still going, -1 failed (error
// says why; fingerprint, when the certificate was not trusted, its
// SHA-256 fingerprint to pin).  Started by HostMailCheck, asked by
// HostMailCheckState.
int		HostMailCheck(const HostMailAccount* account);
// The incoming server's (fIMAP, fInType) certificate check and login,
// with fUser, fPassword and fPin: as HostMailCheck, asked by
// HostMailCheckState.
int		HostMailCheckIncoming(const HostMailAccount* account);
int		HostMailCheckState(int id, char* error, size_t errorSize, char* fingerprint, size_t fingerprintSize);

/* Receiving.  The incoming server (fIMAP, fInType) is asked for the mail
   that is new: what comes after the last message known already.  Nothing is
   deleted there, nor marked read.  `known` is the ids (POP's UIDL, RFC
   1939; IMAP's UIDVALIDITY and UID, "imap:1.23") of the messages
   had before, the newest last, one to a line; the first time, and whenever
   none of them is there any more, the newest `most` messages are taken to
   be the new ones.  At most `most` are fetched, the oldest first, so that
   the next fetch goes on from there. */
int		HostMailFetch(const HostMailAccount* account, const char* known, int most);

// ==> 0 still going, 1 done (count: how many came; left: how many new ones
// are still on the server), -1 failed (error says why; count those that
// came before it did).  Asked as often as one likes, until HostMailFetchEnd.
int		HostMailFetchState(int id, int* count, int* left, char* error, size_t errorSize, char* fingerprint, size_t fingerprintSize);

// The user's Stop: the fetch ends soon (-1, "stopped"), with the messages
// that had come whole.
void	HostMailFetchStop(int id);

typedef struct HostMailReceived
{
	const char*	fId;			// the server's id for it, to be known by
	const char*	fFromName;		// UTF-8, all of them; "" for what it does not say
	const char*	fFromAddress;
	const char*	fTo;
	const char*	fCc;
	const char*	fSubject;
	const char*	fText;
	const char*	fAttachments;	// the names of what is attached, one to a line
	long long	fWhen;			// seconds since 1970 UTC, 0 when it does not say
	int			fCut;			// 1: the text goes on, or was too big to fetch whole
} HostMailReceived;

// a message that came, index 0 the oldest; what it points at is good until
// HostMailFetchEnd.  ==> 1, or 0 for no such message (or still going)
int		HostMailFetched(int id, int index, HostMailReceived* message);
void	HostMailFetchEnd(int id);

// CRAM-MD5's answer (RFC 2195) before its base64: the user, a space, and
// the challenge's HMAC-MD5 keyed by the password in hex.  For the tests.
size_t	HostMailCramMD5(const char* user, const char* password, const char* challenge, char* out, size_t outSize);

// Base64 (RFC 4648) and quoted-printable (RFC 2045), for the tests.
size_t	HostMailBase64(const unsigned char* data, size_t size, char* out, size_t outSize);
size_t	HostMailQuotedPrintable(const char* text, char* out, size_t outSize);

#ifdef __cplusplus
}
#endif

#endif	/* __HOSTMAIL_H */
