/*
	File:		comms/tests/test_HostMail.cpp

	Contains:	Tests of the host's email engine (comms/host/mail/HostMail.h).

	With no arguments: the message as it is made - base64, quoted-printable,
	the headers (an encoded Subject and name, the Date in a zone, Bcc never
	in them), the providers' servers - with no network (ctest
	comms.HostMail).

	With "send USER PASSWORD": SMTP to tools/mail/fakemail.py, which runs
	this with NEWTON_MAIL_SERVER and NEWTON_MAIL_SECURITY set (ctests
	comms.HostMailTLS, comms.HostMailStartTLS, comms.HostMailPlain): a
	message sent; a wrong password refused; over TLS, a certificate the
	system does not vouch for refused without its pin, its fingerprint
	given; CRAM-MD5; no login refused by a server that wants one; a login
	not made yet (NTLM) refused with why; with --imap --pop, the incoming
	servers' logins (password, CRAM-MD5, APOP), right and wrong.  The test
	certificate is tools/print/testcerts/printer-a.pem.
*/

#include "HostMail.h"
#include "HostSockets.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <chrono>
#include <thread>

static int gFailed = 0;

#define CHECK(cond) do { if (!(cond)) { printf("FAILED line %d: %s\n", __LINE__, #cond); ++gFailed; } } while (0)

static const char kPin[] = "8D:85:C4:67:83:4A:B8:F0:41:34:79:B6:12:DC:EF:96:8D:2C:C6:FC:4D:C0:F4:31:F8:50:17:CA:95:7B:D1:56";


static void
TestText(void)
{
	char out[4096];
	// CRAM-MD5: RFC 2195's own example
	HostMailCramMD5("tim", "tanstaaftanstaaf", "<1896.697170952@postoffice.reston.mci.net>", out, sizeof(out));
	CHECK(strcmp(out, "tim b913a602c7eda7a495b4e6e7334d3890") == 0);
	HostMailBase64((const unsigned char*) "", 0, out, sizeof(out));
	CHECK(strcmp(out, "") == 0);
	HostMailBase64((const unsigned char*) "f", 1, out, sizeof(out));
	CHECK(strcmp(out, "Zg==") == 0);
	HostMailBase64((const unsigned char*) "fo", 2, out, sizeof(out));
	CHECK(strcmp(out, "Zm8=") == 0);
	HostMailBase64((const unsigned char*) "foobar", 6, out, sizeof(out));
	CHECK(strcmp(out, "Zm9vYmFy") == 0);
	// AUTH PLAIN's "\0user\0password" (RFC 4616's example)
	HostMailBase64((const unsigned char*) "\0tim\0tanstaaftanstaaf", 21, out, sizeof(out));
	CHECK(strcmp(out, "AHRpbQB0YW5zdGFhZnRhbnN0YWFm") == 0);

	HostMailQuotedPrintable("Hello, Newton", out, sizeof(out));
	CHECK(strcmp(out, "Hello, Newton\r\n") == 0);
	// = encoded; a line's trailing space encoded; \n, \r and \r\n all CRLF
	HostMailQuotedPrintable("a=b \nc\rd\r\ne", out, sizeof(out));
	CHECK(strcmp(out, "a=3Db=20\r\nc\r\nd\r\ne\r\n") == 0);
	// UTF-8 bytes encoded ("caf" and e-acute)
	HostMailQuotedPrintable("caf\xC3\xA9", out, sizeof(out));
	CHECK(strcmp(out, "caf=C3=A9\r\n") == 0);
	// a long line broken softly, no line longer than 76
	char longLine[301];
	memset(longLine, 'x', 300);
	longLine[300] = 0;
	HostMailQuotedPrintable(longLine, out, sizeof(out));
	int column = 0, longest = 0;
	for (const char* p = out; *p; ++p)
	{
		if (*p == '\r') { if (column > longest) longest = column; column = 0; ++p; }
		else ++column;
	}
	CHECK(longest <= 76);
	CHECK(strstr(out, "=\r\n") != NULL);
	// the text ending in a newline: no empty line after it
	HostMailQuotedPrintable("one\n", out, sizeof(out));
	CHECK(strcmp(out, "one\r\n") == 0);
}


static void
TestCompose(void)
{
	HostMailAccount account;
	memset(&account, 0, sizeof(account));
	strcpy(account.fAddress, "newton@example.com");
	strcpy(account.fName, "Newton User");
	HostMailMessage message = { "a@example.com, B <b@example.org>", "c@example.net", "secret@example.com",
								"Lunch", "Meet at noon.\n.\nBye" };
	char out[8192];
	// 2026-12-04 20:00:00 UTC, eight hours west
	size_t size = HostMailCompose(&account, &message, 1796414400LL, -480, "1.2@example.com", out, sizeof(out));
	CHECK(size > 0);
	printf("%s---\n", out);
	CHECK(strstr(out, "Date: Fri, 04 Dec 2026 12:00:00 -0800\r\n") == out);
	CHECK(strstr(out, "\r\nFrom: Newton User <newton@example.com>\r\n") != NULL);
	CHECK(strstr(out, "\r\nTo: a@example.com,\r\n b@example.org\r\n") != NULL);
	CHECK(strstr(out, "\r\nCc: c@example.net\r\n") != NULL);
	CHECK(strstr(out, "secret@") == NULL);
	CHECK(strstr(out, "\r\nSubject: Lunch\r\n") != NULL);
	CHECK(strstr(out, "\r\nMessage-ID: <1.2@example.com>\r\n") != NULL);
	CHECK(strstr(out, "\r\nContent-Type: text/plain; charset=UTF-8\r\n") != NULL);
	CHECK(strstr(out, "\r\nContent-Transfer-Encoding: quoted-printable\r\n") != NULL);
	// (the lone dot left as it is: dot-stuffing is SMTP's)
	CHECK(strstr(out, "\r\n\r\nMeet at noon.\r\n.\r\nBye\r\n") != NULL);

	// a Subject and a name not ASCII: RFC 2047 words; a header never broken
	// by a newline in its value
	strcpy(account.fName, "Ren\xC3\xA9");
	HostMailMessage accented = { "a@example.com", "", "", "Caf\xC3\xA9 \xE2\x82\xAC" "5", "x" };
	HostMailCompose(&account, &accented, 0, 60, "id", out, sizeof(out));
	CHECK(strstr(out, "Date: Thu, 01 Jan 1970 01:00:00 +0100\r\n") == out);
	CHECK(strstr(out, "\r\nFrom: =?UTF-8?B?UmVuw6k=?= <newton@example.com>\r\n") != NULL);
	CHECK(strstr(out, "\r\nSubject: =?UTF-8?B?Q2Fmw6kg4oKsNQ==?=\r\n") != NULL);
	strcpy(account.fName, "Doe, John");
	HostMailMessage injected = { "a@example.com", "", "", "one\r\nBcc: evil@example.com", "x" };
	HostMailCompose(&account, &injected, 0, 0, "id", out, sizeof(out));
	CHECK(strstr(out, "\r\nFrom: \"Doe, John\" <newton@example.com>\r\n") != NULL);
	CHECK(strstr(out, "\r\nBcc:") == NULL);
	CHECK(strstr(out, "\r\nSubject: one  Bcc: evil@example.com\r\n") != NULL);
	// only Bcc: the To says so
	HostMailMessage blind = { "", "", "x@example.com", "s", "t" };
	HostMailCompose(&account, &blind, 0, 0, "id", out, sizeof(out));
	CHECK(strstr(out, "\r\nTo: undisclosed-recipients:;\r\n") != NULL);
	// too small a buffer: nothing
	CHECK(HostMailCompose(&account, &message, 0, 0, "id", out, 20) == 0);
}


static void
TestKnownServers(void)
{
	HostMailServer smtp, imap;
	memset(&smtp, 0, sizeof(smtp));
	memset(&imap, 0, sizeof(imap));
	CHECK(HostMailKnownServers("someone@gmail.com", &smtp, &imap) == 1);
	CHECK(strcmp(smtp.fHost, "smtp.gmail.com") == 0 && smtp.fPort == 465 && smtp.fSecurity == kHostMailTLS);
	CHECK(strcmp(imap.fHost, "imap.gmail.com") == 0 && imap.fPort == 993);
	CHECK(HostMailKnownServers("Someone@Comcast.NET", &smtp, &imap) == 1);
	CHECK(strcmp(smtp.fHost, "smtp.comcast.net") == 0 && strcmp(imap.fHost, "imap.comcast.net") == 0);
	CHECK(HostMailKnownServers("someone@example.com", &smtp, &imap) == 0);
	CHECK(strcmp(smtp.fHost, "smtp.comcast.net") == 0);		// (left as it was)
	CHECK(HostMailKnownServers("no address", &smtp, &imap) == 0);
}


// a sending carried to its end: 1 sent, -1 failed
static int
Wait(int id, bool check, char* error, size_t size, char* fingerprint = NULL)
{
	for (int i = 0; i < 6000; ++i)
	{
		char fp[96];
		int state = check ? HostMailCheckState(id, error, size, fp, sizeof(fp)) : HostMailSendState(id, error, size);
		if (state != 0)
		{
			if (fingerprint != NULL)
				strcpy(fingerprint, check ? fp : "");
			return state;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	strcpy(error, "timed out");
	return -1;
}


// a fetch to its end: ==> its state, its count and how many are left
static int
Fetch(const HostMailAccount& in, const char* known, int most, int* id, int* count, int* left, char* error, char* fingerprint)
{
	*id = HostMailFetch(&in, known, most);
	int state = 0;
	for (int i = 0; i < 2000 && state == 0; i++)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
		state = HostMailFetchState(*id, count, left, error, 512, fingerprint, 96);
	}
	return state;
}


// receiving by POP, from fakemail.py's mailbox: tools/mail/samples, and
// then what has been sent to it
static void
TestFetch(const HostMailAccount& in, bool tls)
{
	char error[512], fingerprint[96];
	int id, count, left;
	HostMailReceived m;

	// the first time: the newest, the oldest of them first
	CHECK(Fetch(in, "", 3, &id, &count, &left, error, fingerprint) == 1);
	printf("test_HostMail: fetched %d, %d left %s\n", count, left, error);
	CHECK(count == 3 && left == 0);
	CHECK(HostMailFetched(id, 2, &m) && strcmp(m.fSubject, "Hello from test_HostMail") == 0);
	// (what was sent has come back as it was, the dot included)
	CHECK(strcmp(m.fText, "First line.\n.leading dot\nCaf\xC3\xA9") == 0 && strcmp(m.fFromName, "Test Newton") == 0);
	CHECK(!HostMailFetched(id, 3, &m) && !HostMailFetched(id, -1, &m));
	HostMailFetchEnd(id);
	CHECK(!HostMailFetched(id, 0, &m));

	// after one that is known, two at a time
	CHECK(Fetch(in, "gone\n01-plain", 2, &id, &count, &left, error, fingerprint) == 1);
	CHECK(count == 2 && left == 2);
	CHECK(HostMailFetched(id, 0, &m) && strcmp(m.fId, "02-parts") == 0);
	CHECK(strcmp(m.fText, "Here they are. The caf\xC3\xA9 is the second one.") == 0 && strcmp(m.fAttachments, "harbour.jpg") == 0);
	CHECK(strcmp(m.fCc, "alice@example.com") == 0 && m.fWhen == 1796997900LL && m.fCut == 0);
	CHECK(HostMailFetched(id, 1, &m) && strcmp(m.fText, "Thank you & goodbye.\n\n\xE2\x80\xA2 One lamp\n\xE2\x80\xA2 Two chairs") == 0);
	HostMailFetchEnd(id);
	CHECK(Fetch(in, "03-html", 1, &id, &count, &left, error, fingerprint) == 1);
	CHECK(count == 1 && left == 1 && HostMailFetched(id, 0, &m) && m.fCut == 1 && strlen(m.fText) <= 8000);
	HostMailFetchEnd(id);

	// nothing new
	CHECK(Fetch(in, "01-plain\nmail-1", 25, &id, &count, &left, error, fingerprint) == 1 && count == 0 && left == 0);
	HostMailFetchEnd(id);

	// refused
	HostMailAccount wrong = in;
	strcpy(wrong.fPassword, "not the password");
	CHECK(Fetch(wrong, "", 3, &id, &count, &left, error, fingerprint) == -1 && count == 0 && strstr(error, "would not take the login") != NULL);
	HostMailFetchEnd(id);
	if (tls)
	{
		HostMailAccount unpinned = in;
		unpinned.fPin[0] = 0;
		CHECK(Fetch(unpinned, "", 3, &id, &count, &left, error, fingerprint) == -1 && strcmp(fingerprint, kPin) == 0);
		HostMailFetchEnd(id);
	}
}


// receiving by IMAP, from the same mailbox: its UIDs 11, 21, 31, ..., its
// UIDVALIDITY 7
static void
TestFetchIMAP(const HostMailAccount& in, bool tls)
{
	char error[512], fingerprint[96];
	int id, count, left;
	HostMailReceived m;

	// the first time: the newest
	CHECK(Fetch(in, "", 3, &id, &count, &left, error, fingerprint) == 1);
	printf("test_HostMail: IMAP fetched %d, %d left %s\n", count, left, error);
	CHECK(count == 3 && left == 0);
	CHECK(HostMailFetched(id, 0, &m) && strcmp(m.fId, "imap:7.31") == 0);
	CHECK(HostMailFetched(id, 2, &m) && strcmp(m.fId, "imap:7.51") == 0 && strcmp(m.fSubject, "Hello from test_HostMail") == 0);
	CHECK(strcmp(m.fText, "First line.\n.leading dot\nCaf\xC3\xA9") == 0 && m.fCut == 0);
	HostMailFetchEnd(id);

	// after the highest known, two at a time
	CHECK(Fetch(in, "imap:7.11\nimap:7.5", 2, &id, &count, &left, error, fingerprint) == 1);
	CHECK(count == 2 && left == 2);
	CHECK(HostMailFetched(id, 0, &m) && strcmp(m.fId, "imap:7.21") == 0 && strcmp(m.fAttachments, "harbour.jpg") == 0);
	CHECK(strcmp(m.fText, "Here they are. The caf\xC3\xA9 is the second one.") == 0);
	HostMailFetchEnd(id);
	// (the one known last deleted on the server since)
	CHECK(Fetch(in, "imap:7.25", 25, &id, &count, &left, error, fingerprint) == 1 && count == 3 && left == 0);
	CHECK(HostMailFetched(id, 0, &m) && strcmp(m.fId, "imap:7.31") == 0);
	HostMailFetchEnd(id);

	// nothing new, whether the last is there or not
	CHECK(Fetch(in, "imap:7.51", 25, &id, &count, &left, error, fingerprint) == 1 && count == 0 && left == 0);
	HostMailFetchEnd(id);
	CHECK(Fetch(in, "imap:7.99", 25, &id, &count, &left, error, fingerprint) == 1 && count == 0 && left == 0);
	HostMailFetchEnd(id);

	// ids of another mailbox (UIDVALIDITY), or POP's: as the first time
	CHECK(Fetch(in, "imap:6.51\n01-plain", 25, &id, &count, &left, error, fingerprint) == 1 && count == 5 && left == 0);
	HostMailFetchEnd(id);

	HostMailAccount md5 = in;
	md5.fIMAP.fAuth = kHostMailAuthMD5;
	CHECK(Fetch(md5, "imap:7.41", 25, &id, &count, &left, error, fingerprint) == 1 && count == 1);
	HostMailFetchEnd(id);
	HostMailAccount wrong = in;
	strcpy(wrong.fPassword, "not the password");
	CHECK(Fetch(wrong, "", 3, &id, &count, &left, error, fingerprint) == -1 && count == 0 && strstr(error, "would not take the login") != NULL);
	HostMailFetchEnd(id);
	if (tls)
	{
		HostMailAccount unpinned = in;
		unpinned.fPin[0] = 0;
		CHECK(Fetch(unpinned, "", 3, &id, &count, &left, error, fingerprint) == -1 && strcmp(fingerprint, kPin) == 0);
		HostMailFetchEnd(id);
	}
}


// several at once: over one connection, one refused not stopping the rest,
// and another connection when the server takes no more on the first
// (fakemail.py --refuse-rcpt nobody@example.com --per-connection 3; that it
// was so is in its log, which the ctest looks at)
static void
TestSeveral(const HostMailAccount& account)
{
	char error[512];
	HostMailSendEnd();
	const char* to[5] = { "first@example.com", "nobody@example.com", "second@example.com", "third@example.com", "fourth@example.com" };
	int ids[5];
	for (int i = 0; i < 5; ++i)
	{
		HostMailMessage message = { to[i], "", "", "One of several", "Text." };
		ids[i] = HostMailSend(&account, &message);
		CHECK(ids[i] > 0);
	}
	for (int i = 0; i < 5; ++i)
	{
		int state = Wait(ids[i], false, error, sizeof(error));
		printf("test_HostMail: several, to %s: %d %s\n", to[i], state, error);
		if (i == 1)
			CHECK(state == -1 && strstr(error, "550") != NULL);
		else
			CHECK(state == 1);
	}

	// the login refused: each is told so
	HostMailAccount wrong = account;
	strcpy(wrong.fPassword, "still not the password");
	HostMailMessage message = { "first@example.com", "", "", "One of several", "Text." };
	int one = HostMailSend(&wrong, &message), two = HostMailSend(&wrong, &message);
	CHECK(Wait(one, false, error, sizeof(error)) == -1 && strstr(error, "535") != NULL);
	CHECK(Wait(two, false, error, sizeof(error)) == -1 && strstr(error, "535") != NULL);

	// one over a connection that is there already waits for no server; one
	// that needs one does
	HostMailSendEnd();
	int first = HostMailSend(&account, &message);
	CHECK(HostMailSendWaiting(first) == 1);
	CHECK(Wait(first, false, error, sizeof(error)) == 1);
	CHECK(HostMailSendWaiting(first) == 0);

	// ended with one still waiting to go: it goes
	int last = HostMailSend(&account, &message);
	CHECK(HostMailSendWaiting(last) == 0);
	HostMailSendEnd();
	CHECK(Wait(last, false, error, sizeof(error)) == 1);
}


// the user's Stop, while a server that never greets is waited for
static void
TestStop()
{
	uint16_t port = 0;
	int listener;
	HostSocketsInit();
	CHECK(HostTCPListen(0x7F000001, &port, &listener) == kHostSocketOK);
	HostMailAccount account;
	memset(&account, 0, sizeof(account));
	strcpy(account.fAddress, "newton@example.com");
	strcpy(account.fSMTP.fHost, "127.0.0.1");
	account.fSMTP.fPort = port;
	account.fSMTP.fSecurity = kHostMailPlain;
	account.fIMAP = account.fSMTP;
	account.fInType = kHostMailPOP;
	HostMailMessage message = { "first@example.com", "", "", "Stopped", "Text." };
	int one = HostMailSend(&account, &message), two = HostMailSend(&account, &message);
	int fetch = HostMailFetch(&account, "", 3);
	std::this_thread::sleep_for(std::chrono::milliseconds(200));
	char error[512], fingerprint[96];
	int count, left;
	CHECK(HostMailSendWaiting(one) == 1 && HostMailSendWaiting(two) == 1);
	CHECK(HostMailFetchState(fetch, &count, &left, error, sizeof(error), fingerprint, sizeof(fingerprint)) == 0);
	auto start = std::chrono::steady_clock::now();
	HostMailSendStop();
	HostMailFetchStop(fetch);
	CHECK(Wait(one, false, error, sizeof(error)) == -1 && strcmp(error, "stopped") == 0);
	CHECK(Wait(two, false, error, sizeof(error)) == -1 && strcmp(error, "stopped") == 0);
	int state = 0;
	for (int i = 0; i < 500 && state == 0; ++i)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
		state = HostMailFetchState(fetch, &count, &left, error, sizeof(error), fingerprint, sizeof(fingerprint));
	}
	CHECK(state == -1 && count == 0 && strcmp(error, "stopped") == 0);
	HostMailFetchEnd(fetch);
	// (at once, not when the server's 30 seconds are over)
	CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
	HostSocketClose(listener);
}


static void
TestSend(const char* user, const char* password)
{
	const char* server = getenv("NEWTON_MAIL_SERVER");
	const char* security = getenv("NEWTON_MAIL_SECURITY");
	if (server == NULL || security == NULL)
	{
		printf("FAILED: run by tools/mail/fakemail.py (no NEWTON_MAIL_SERVER)\n");
		++gFailed;
		return;
	}
	HostMailAccount account;
	memset(&account, 0, sizeof(account));
	strcpy(account.fAddress, "newton@example.com");
	strcpy(account.fName, "Test Newton");
	strcpy(account.fUser, user);
	strcpy(account.fPassword, password);
	const char* colon = strchr(server, ':');
	snprintf(account.fSMTP.fHost, sizeof(account.fSMTP.fHost), "%.*s", (int) (colon - server), server);
	account.fSMTP.fPort = atoi(colon + 1);
	account.fSMTP.fSecurity = strcmp(security, "tls") == 0 ? kHostMailTLS
							: strcmp(security, "starttls") == 0 ? kHostMailStartTLS : kHostMailPlain;
	bool tls = account.fSMTP.fSecurity != kHostMailPlain;
	if (tls)
		strcpy(account.fPin, kPin);
	char error[512], fingerprint[96];

	HostMailMessage message = { "one@example.com", "two@example.com", "three@example.com",
								"Hello from test_HostMail", "First line.\n.leading dot\nCaf\xC3\xA9" };
	int id = HostMailSend(&account, &message);
	CHECK(id > 0);
	int state = Wait(id, false, error, sizeof(error));
	printf("test_HostMail: sent: %d %s\n", state, error);
	CHECK(state == 1);

	// the login checked alone (the settings' Test)
	id = HostMailCheck(&account);
	state = Wait(id, true, error, sizeof(error), fingerprint);
	printf("test_HostMail: checked: %d %s\n", state, error);
	CHECK(state == 1);

	// MD5 challenge-response (CRAM-MD5), right and wrong
	HostMailAccount md5 = account;
	md5.fSMTP.fAuth = kHostMailAuthMD5;
	state = Wait(HostMailCheck(&md5), true, error, sizeof(error), fingerprint);
	printf("test_HostMail: CRAM-MD5: %d %s\n", state, error);
	CHECK(state == 1);
	strcpy(md5.fPassword, "not the password");
	state = Wait(HostMailCheck(&md5), true, error, sizeof(error), fingerprint);
	printf("test_HostMail: CRAM-MD5 wrong: %d %s\n", state, error);
	CHECK(state == -1 && strstr(error, "535") != NULL);

	// no login: the server wants one, and says so at MAIL
	HostMailAccount none = account;
	none.fSMTP.fAuth = kHostMailAuthNone;
	state = Wait(HostMailSend(&none, &message), false, error, sizeof(error));
	printf("test_HostMail: no login: %d %s\n", state, error);
	CHECK(state == -1 && strstr(error, "530") != NULL);

	// a login this Newton cannot make yet
	HostMailAccount ntlm = account;
	ntlm.fSMTP.fAuth = kHostMailAuthNTLM;
	state = Wait(HostMailCheck(&ntlm), true, error, sizeof(error), fingerprint);
	printf("test_HostMail: NTLM: %d %s\n", state, error);
	CHECK(state == -1 && strstr(error, "not available on this Newton yet") != NULL);

	// a wrong password: the server's own words
	HostMailAccount wrong = account;
	strcpy(wrong.fPassword, "not the password");
	state = Wait(HostMailSend(&wrong, &message), false, error, sizeof(error));
	printf("test_HostMail: wrong password: %d %s\n", state, error);
	// (Gmail's two lines in one, each code said once)
	CHECK(state == -1 && strstr(error, ": 535 5.7.8 Username and Password not accepted. For more information, go to https://support.google.com/") != NULL);
	CHECK(strstr(error, "not the password") == NULL);

	if (tls)
	{
		// the certificate not pinned: refused, its fingerprint given
		HostMailAccount unpinned = account;
		unpinned.fPin[0] = 0;
		state = Wait(HostMailCheck(&unpinned), true, error, sizeof(error), fingerprint);
		printf("test_HostMail: unpinned: %d %s, %s\n", state, error, fingerprint);
		CHECK(state == -1 && strstr(error, "not one this Newton trusts") != NULL);
		CHECK(strcmp(fingerprint, kPin) == 0);
	}
	else
	{
		// no TLS: a password only to this host itself
		HostMailAccount away = account;
		strcpy(away.fSMTP.fHost, "192.0.2.1");
		state = Wait(HostMailSend(&away, &message), false, error, sizeof(error));
		printf("test_HostMail: plain away: %d %s\n", state, error);
		CHECK(state == -1 && strstr(error, "needs TLS") != NULL);
	}

	// the incoming servers' logins (the settings' Test), when fakemail.py
	// answers IMAP and POP too
	const char* kinds[2] = { "NEWTON_MAIL_IMAP", "NEWTON_MAIL_POP" };
	for (int k = 0; k < 2; ++k)
	{
		const char* at = getenv(kinds[k]);
		if (at == NULL)
			continue;
		HostMailAccount in = account;
		in.fInType = k == 0 ? kHostMailIMAP : kHostMailPOP;
		const char* c = strchr(at, ':');
		snprintf(in.fIMAP.fHost, sizeof(in.fIMAP.fHost), "%.*s", (int) (c - at), at);
		in.fIMAP.fPort = atoi(c + 1);
		in.fIMAP.fSecurity = account.fSMTP.fSecurity;
		const char* name = k == 0 ? "IMAP" : "POP";
		int hows[3] = { kHostMailAuthPassword, kHostMailAuthMD5, k == 0 ? kHostMailAuthPassword : kHostMailAuthAPOP };
		for (int how : hows)
		{
			in.fIMAP.fAuth = how;
			strcpy(in.fPassword, password);
			state = Wait(HostMailCheckIncoming(&in), true, error, sizeof(error), fingerprint);
			printf("test_HostMail: %s login %d: %d %s\n", name, how, state, error);
			CHECK(state == 1);
			strcpy(in.fPassword, "not the password");
			state = Wait(HostMailCheckIncoming(&in), true, error, sizeof(error), fingerprint);
			printf("test_HostMail: %s wrong login %d: %d %s\n", name, how, state, error);
			CHECK(state == -1 && strstr(error, "would not take the login") != NULL);
			CHECK(strstr(error, "not the password") == NULL);
		}
		in.fIMAP.fAuth = kHostMailAuthNTLM;
		state = Wait(HostMailCheckIncoming(&in), true, error, sizeof(error), fingerprint);
		CHECK(state == -1 && strstr(error, "not available on this Newton yet") != NULL);
		if (tls)
		{
			HostMailAccount unpinned = in;
			unpinned.fIMAP.fAuth = kHostMailAuthPassword;
			unpinned.fPin[0] = 0;
			state = Wait(HostMailCheckIncoming(&unpinned), true, error, sizeof(error), fingerprint);
			printf("test_HostMail: %s unpinned: %d %s\n", name, state, error);
			CHECK(state == -1 && strcmp(fingerprint, kPin) == 0);
		}
	}

	const char* pop = getenv("NEWTON_MAIL_POP");
	if (pop != NULL)
	{
		HostMailAccount in = account;
		in.fInType = kHostMailPOP;
		const char* c = strchr(pop, ':');
		snprintf(in.fIMAP.fHost, sizeof(in.fIMAP.fHost), "%.*s", (int) (c - pop), pop);
		in.fIMAP.fPort = atoi(c + 1);
		in.fIMAP.fSecurity = account.fSMTP.fSecurity;
		TestFetch(in, tls);
	}

	const char* imap = getenv("NEWTON_MAIL_IMAP");
	if (imap != NULL)
	{
		HostMailAccount in = account;
		in.fInType = kHostMailIMAP;
		const char* c = strchr(imap, ':');
		snprintf(in.fIMAP.fHost, sizeof(in.fIMAP.fHost), "%.*s", (int) (c - imap), imap);
		in.fIMAP.fPort = atoi(c + 1);
		in.fIMAP.fSecurity = account.fSMTP.fSecurity;
		TestFetchIMAP(in, tls);
	}

	TestSeveral(account);

	// nobody to send to: not started
	HostMailMessage nobody = { "", "", "", "s", "t" };
	CHECK(HostMailSend(&account, &nobody) == 0);
}


// messages too big to fetch whole, by IMAP (fakemail.py --oversize 600000
// says they are): their beginning, said to be cut
static void
TestBig(const char* user, const char* password)
{
	const char* imap = getenv("NEWTON_MAIL_IMAP");
	CHECK(imap != NULL);
	if (imap == NULL)
		return;
	HostMailAccount in;
	memset(&in, 0, sizeof(in));
	strcpy(in.fUser, user);
	strcpy(in.fPassword, password);
	in.fInType = kHostMailIMAP;
	const char* c = strchr(imap, ':');
	snprintf(in.fIMAP.fHost, sizeof(in.fIMAP.fHost), "%.*s", (int) (c - imap), imap);
	in.fIMAP.fPort = atoi(c + 1);
	in.fIMAP.fSecurity = kHostMailPlain;
	char error[512], fingerprint[96];
	int id, count, left;
	HostMailReceived m;
	CHECK(Fetch(in, "", 25, &id, &count, &left, error, fingerprint) == 1 && count == 4);
	for (int i = 0; i < 4; ++i)
		CHECK(HostMailFetched(id, i, &m) && m.fCut == 1 && m.fText[0] != 0);
	HostMailFetchEnd(id);
}


int
main(int argc, char** argv)
{
	if (argc >= 4 && strcmp(argv[1], "send") == 0)
		TestSend(argv[2], argv[3]);
	else if (argc >= 4 && strcmp(argv[1], "big") == 0)
		TestBig(argv[2], argv[3]);
	else
	{
		TestText();
		TestCompose();
		TestKnownServers();
		TestStop();
	}
	if (gFailed)
	{
		printf("test_HostMail: %d FAILED\n", gFailed);
		return 1;
	}
	printf("test_HostMail: all passed\n");
	return 0;
}
