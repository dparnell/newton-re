/*
	File:		comms/host/mail/HostMail.cpp

	Contains:	The host's email engine (HostMail.h): the message made
				(RFC 5322 and MIME), and SMTP spoken on a thread of its own
				over the host's sockets and TLS.

	Host only.
*/

#include "HostMail.h"
#include "MailMessage.h"
#include "HostSockets.h"
#include "HostTLS.h"

#include <chrono>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace {

const int	kTimeoutMs = 30000;		// the longest a server is waited for, each time
const size_t	kMaxLine = 1 << 20;		// a line longer than this is no mail server's
const size_t	kWholeMessage = 512 * 1024;		// a message larger than this is fetched only as far as kTopLines
const size_t	kMaxMessage = 4 * 1024 * 1024;	// what a server may send for one, whatever it said
const int	kTopLines = 400;
const size_t	kTopBytes = 128 * 1024;		// the same, by IMAP
const int	kIdleSeconds = 15;		// a connection is kept for the next message this long, when nobody says there is none
const size_t	kMaxListed = 200000;	// messages in a mailbox, at most


int
SameText(const char* a, const char* b)
{
	for ( ; *a != 0 && *b != 0; ++a, ++b)
		if (tolower((unsigned char) *a) != tolower((unsigned char) *b))
			return 0;
	return *a == *b;
}


/*------------------------------------------------------------------------------
	Text
------------------------------------------------------------------------------*/

const char	kBase64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string
Base64(const std::string& data)
{
	std::string out;
	size_t i = 0;
	for ( ; i + 2 < data.size(); i += 3)
	{
		unsigned v = ((unsigned char) data[i] << 16) | ((unsigned char) data[i+1] << 8) | (unsigned char) data[i+2];
		out += kBase64[(v >> 18) & 63];
		out += kBase64[(v >> 12) & 63];
		out += kBase64[(v >> 6) & 63];
		out += kBase64[v & 63];
	}
	if (i + 1 == data.size())
	{
		unsigned v = (unsigned char) data[i] << 16;
		out += kBase64[(v >> 18) & 63];
		out += kBase64[(v >> 12) & 63];
		out += "==";
	}
	else if (i + 2 == data.size())
	{
		unsigned v = ((unsigned char) data[i] << 16) | ((unsigned char) data[i+1] << 8);
		out += kBase64[(v >> 18) & 63];
		out += kBase64[(v >> 12) & 63];
		out += kBase64[(v >> 6) & 63];
		out += '=';
	}
	return out;
}


// base64 decoded (anything not of its alphabet skipped)
std::string
Unbase64(const std::string& text)
{
	std::string out;
	unsigned v = 0;
	int bits = 0;
	for (char c : text)
	{
		const char* at = strchr(kBase64, c);
		if (c == 0 || at == NULL)
			continue;
		v = (v << 6) | (unsigned) (at - kBase64);
		bits += 6;
		if (bits >= 8)
		{
			bits -= 8;
			out += (char) ((v >> bits) & 0xFF);
		}
	}
	return out;
}


/*------------------------------------------------------------------------------
	MD5 (RFC 1321) and HMAC-MD5 (RFC 2104), for CRAM-MD5 (RFC 2195)
------------------------------------------------------------------------------*/

std::string
MD5(const std::string& data)
{
	static const uint32_t k[64] = {
		0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
		0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
		0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
		0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
		0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
		0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
		0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
		0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391 };
	static const int r[64] = {
		7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
		5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
		4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
		6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21 };
	uint32_t h[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
	std::string m = data;
	uint64_t bitLength = (uint64_t) data.size() * 8;
	m += (char) 0x80;
	while (m.size() % 64 != 56)
		m += (char) 0;
	for (int i = 0; i < 8; ++i)
		m += (char) ((bitLength >> (8 * i)) & 0xFF);		// (little-endian, as MD5 is)
	for (size_t block = 0; block < m.size(); block += 64)
	{
		uint32_t w[16];
		for (int i = 0; i < 16; ++i)
			w[i] = (uint32_t) (unsigned char) m[block + 4*i] | ((uint32_t) (unsigned char) m[block + 4*i + 1] << 8)
				| ((uint32_t) (unsigned char) m[block + 4*i + 2] << 16) | ((uint32_t) (unsigned char) m[block + 4*i + 3] << 24);
		uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
		for (int i = 0; i < 64; ++i)
		{
			uint32_t f;
			int g;
			if (i < 16)			{ f = (b & c) | (~b & d); g = i; }
			else if (i < 32)	{ f = (d & b) | (~d & c); g = (5 * i + 1) % 16; }
			else if (i < 48)	{ f = b ^ c ^ d; g = (3 * i + 5) % 16; }
			else				{ f = c ^ (b | ~d); g = (7 * i) % 16; }
			uint32_t t = d;
			d = c;
			c = b;
			uint32_t x = a + f + k[i] + w[g];
			b = b + ((x << r[i]) | (x >> (32 - r[i])));
			a = t;
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d;
	}
	std::string out;
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
			out += (char) ((h[i] >> (8 * j)) & 0xFF);
	return out;
}


// HMAC-MD5 of text keyed by key, in lower-case hex (CRAM-MD5's digest)
std::string
HMACMD5Hex(const std::string& key, const std::string& text)
{
	std::string k = key.size() > 64 ? MD5(key) : key;
	k.resize(64, (char) 0);
	std::string inner, outer;
	for (char c : k)
	{
		inner += (char) (c ^ 0x36);
		outer += (char) (c ^ 0x5C);
	}
	std::string digest = MD5(outer + MD5(inner + text));
	static const char kHex[] = "0123456789abcdef";
	std::string out;
	for (char c : digest)
	{
		out += kHex[((unsigned char) c) >> 4];
		out += kHex[((unsigned char) c) & 15];
	}
	return out;
}


// the text's lines, split at \r\n, \n or \r (a last empty line - the text
// ending in a newline - not one of them)
std::vector<std::string>
Lines(const std::string& text)
{
	std::vector<std::string> lines;
	std::string line;
	for (size_t i = 0; i < text.size(); ++i)
	{
		char c = text[i];
		if (c == '\r' || c == '\n')
		{
			lines.push_back(line);
			line.clear();
			if (c == '\r' && i + 1 < text.size() && text[i+1] == '\n')
				++i;
		}
		else
			line += c;
	}
	if (!line.empty() || lines.empty())
		lines.push_back(line);
	return lines;
}


// quoted-printable (RFC 2045 6.7): each line its own, CRLF ended, none
// longer than 76 characters (a soft break, "=", where it would be)
std::string
QuotedPrintable(const std::string& text)
{
	static const char kHex[] = "0123456789ABCDEF";
	std::string out;
	for (const std::string& line : Lines(text))
	{
		size_t column = 0;
		for (size_t i = 0; i < line.size(); ++i)
		{
			unsigned char c = (unsigned char) line[i];
			bool last = (i + 1 == line.size());
			std::string piece;
			if ((c >= 33 && c <= 126 && c != '=') || ((c == ' ' || c == '\t') && !last))
				piece = (char) c;
			else
			{
				piece = '=';
				piece += kHex[c >> 4];
				piece += kHex[c & 15];
			}
			if (column + piece.size() > 75)
			{
				out += "=\r\n";
				column = 0;
			}
			out += piece;
			column += piece.size();
		}
		out += "\r\n";
	}
	return out;
}


// a header's value never breaks the header: CR and LF made spaces
std::string
OneLine(const char* text)
{
	std::string s(text ? text : "");
	for (char& c : s)
		if (c == '\r' || c == '\n')
			c = ' ';
	return s;
}


bool
IsASCII(const std::string& s)
{
	for (char c : s)
		if ((unsigned char) c >= 0x80 || ((unsigned char) c < 0x20 && c != '\t'))
			return false;
	return true;
}


// RFC 2047 encoded words (UTF-8, base64), each at most 75 characters, a
// character never split between two; folded onto lines of their own
std::string
EncodedWords(const std::string& text)
{
	std::string out;
	size_t i = 0;
	while (i < text.size())
	{
		size_t end = i;
		while (end < text.size() && end - i < 45)
		{
			// (a UTF-8 character whole: its continuation bytes with it)
			size_t next = end + 1;
			while (next < text.size() && ((unsigned char) text[next] & 0xC0) == 0x80)
				++next;
			if (next - i > 45 && end > i)
				break;
			end = next;
		}
		if (!out.empty())
			out += "\r\n ";
		out += "=?UTF-8?B?" + Base64(text.substr(i, end - i)) + "?=";
		i = end;
	}
	return out;
}


std::string
HeaderText(const char* text)
{
	std::string s = OneLine(text);
	return IsASCII(s) ? s : EncodedWords(s);
}


// a display name and an address: "Name <address>", the name quoted when it
// has characters an atom may not, encoded when it is not ASCII
std::string
Mailbox(const char* name, const char* address)
{
	std::string n = OneLine(name), a = OneLine(address);
	if (n.empty())
		return a;
	if (!IsASCII(n))
		return EncodedWords(n) + " <" + a + ">";
	bool plain = true;
	for (char c : n)
		if (!(isalnum((unsigned char) c) || strchr(" !#$%&'*+-/=?^_`{|}~", c)))
			plain = false;
	if (plain)
		return n + " <" + a + ">";
	std::string q = "\"";
	for (char c : n)
	{
		if (c == '"' || c == '\\')
			q += '\\';
		q += c;
	}
	return q + "\" <" + a + ">";
}


// addresses separated by commas, each trimmed (and anything but the address
// itself in angle brackets dropped); empty ones left out
std::vector<std::string>
Addresses(const char* list)
{
	std::vector<std::string> out;
	std::string s = OneLine(list), one;
	s += ',';
	for (char c : s)
	{
		if (c == ',')
		{
			size_t lt = one.find('<'), gt = one.rfind('>');
			if (lt != std::string::npos && gt != std::string::npos && gt > lt)
				one = one.substr(lt + 1, gt - lt - 1);
			size_t b = one.find_first_not_of(" \t"), e = one.find_last_not_of(" \t");
			if (b != std::string::npos)
				out.push_back(one.substr(b, e - b + 1));
			one.clear();
		}
		else
			one += c;
	}
	return out;
}


std::string
Joined(const std::vector<std::string>& list)
{
	std::string out;
	for (size_t i = 0; i < list.size(); ++i)
		out += (i > 0 ? ",\r\n " : "") + list[i];
	return out;
}


// days since 1970-01-01 to the civil date (Howard Hinnant's algorithm): the
// same on every host, whatever its C library's gmtime does
void
CivilFromDays(long long z, int* year, int* month, int* day)
{
	z += 719468;
	long long era = (z >= 0 ? z : z - 146096) / 146097;
	unsigned doe = (unsigned) (z - era * 146097);
	unsigned yoe = (doe - doe/1460 + doe/36524 - doe/146096) / 365;
	long long y = (long long) yoe + era * 400;
	unsigned doy = doe - (365*yoe + yoe/4 - yoe/100);
	unsigned mp = (5*doy + 2)/153;
	unsigned d = doy - (153*mp + 2)/5 + 1;
	unsigned m = mp < 10 ? mp + 3 : mp - 9;
	*year = (int) (y + (m <= 2));
	*month = (int) m;
	*day = (int) d;
}


long long
DaysFromCivil(int y, int m, int d)
{
	y -= m <= 2;
	long long era = (y >= 0 ? y : y - 399) / 400;
	unsigned yoe = (unsigned) (y - era * 400);
	unsigned doy = (153*(m > 2 ? m - 3 : m + 9) + 2)/5 + d - 1;
	unsigned doe = yoe * 365 + yoe/4 - yoe/100 + doy;
	return era * 146097 + (long long) doe - 719468;
}


// RFC 5322 3.3: "Fri, 04 Dec 2026 12:00:00 -0800"
std::string
DateText(long long when, int zoneMinutes)
{
	static const char* const kDays[] = { "Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed" };
	static const char* const kMonths[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
	long long local = when + (long long) zoneMinutes * 60;
	long long days = local >= 0 ? local / 86400 : (local - 86399) / 86400;
	long long seconds = local - days * 86400;
	int year, month, day;
	CivilFromDays(days, &year, &month, &day);
	int zone = zoneMinutes < 0 ? -zoneMinutes : zoneMinutes;
	char text[64];
	snprintf(text, sizeof(text), "%s, %02d %s %04d %02d:%02d:%02d %c%02d%02d",
			 kDays[((days % 7) + 7) % 7], day, kMonths[month - 1], year,
			 (int) (seconds / 3600), (int) (seconds / 60 % 60), (int) (seconds % 60),
			 zoneMinutes < 0 ? '-' : '+', zone / 60, zone % 60);
	return text;
}


// the host's own zone now, in minutes east of UTC
int
ZoneMinutes(time_t now)
{
	struct tm local;
#if defined(_WIN32)
	localtime_s(&local, &now);
#else
	localtime_r(&now, &local);
#endif
	long long asUTC = DaysFromCivil(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday) * 86400
					+ local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec;
	return (int) ((asUTC - (long long) now) / 60);
}


std::string
Compose(const HostMailAccount* account, const HostMailMessage* message,
		long long when, int zoneMinutes, const char* messageId)
{
	std::vector<std::string> to = Addresses(message->fTo), cc = Addresses(message->fCc);
	std::string m;
	m += "Date: " + DateText(when, zoneMinutes) + "\r\n";
	m += "From: " + Mailbox(account->fName, account->fAddress) + "\r\n";
	if (!to.empty())
		m += "To: " + Joined(to) + "\r\n";
	else if (cc.empty())
		m += "To: undisclosed-recipients:;\r\n";
	if (!cc.empty())
		m += "Cc: " + Joined(cc) + "\r\n";
	m += "Subject: " + HeaderText(message->fSubject) + "\r\n";
	m += "Message-ID: <" + OneLine(messageId) + ">\r\n";
	m += "MIME-Version: 1.0\r\n";
	m += "Content-Type: text/plain; charset=UTF-8\r\n";
	m += "Content-Transfer-Encoding: quoted-printable\r\n";
	m += "User-Agent: Newton MessagePad (newton-re)\r\n";
	m += "\r\n";
	m += QuotedPrintable(message->fText ? message->fText : "");
	return m;
}


/*------------------------------------------------------------------------------
	A connection: TCP, TLS from the start or after STARTTLS
------------------------------------------------------------------------------*/

long long
NowMs()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}


void
Nap()
{
	std::this_thread::sleep_for(std::chrono::milliseconds(5));
}


class MailConnection
{
public:
	~MailConnection() { Close(); }

	void Close()
	{
		if (fSocket >= 0)
			HostSocketClose(fSocket);
		fSocket = -1;
		if (fTLS != NULL)
			HostTLSFree(fTLS);
		fTLS = NULL;
		fSecure = false;
	}

	bool Open(const HostMailServer& server)
	{
		fHost = server.fHost;
		uint32_t address;
		if (!Resolve(&address))
			return false;
		// (a password never sent in the clear, except to this host itself:
		// the tests)
		if (server.fSecurity == kHostMailPlain && server.fAuth != kHostMailAuthNone && (address >> 24) != 127)
			return Fail("a password is sent only over TLS or STARTTLS: " + fHost + " needs TLS, or no login");
		if (HostTCPConnect(address, (uint16_t) server.fPort, &fSocket) != kHostSocketOK)
			return Fail("cannot connect to " + fHost);
		long long deadline = NowMs() + kTimeoutMs;
		for (;;)
		{
			int result = HostSocketConnected(fSocket);
			if (result == kHostSocketOK)
				return true;
			if (result != kHostSocketWouldBlock)
				return Fail(fHost + " port " + std::to_string(server.fPort) + " does not answer");
			if (NowMs() > deadline)
				return Fail(fHost + " port " + std::to_string(server.fPort) + " took too long to answer");
			if (Stopped())
				return false;
			Nap();
		}
	}

	// TLS begun over the connection, and the server's certificate judged:
	// the system's store vouches for it and its name, or it is the one
	// pinned
	bool StartTLS(const char* pin)
	{
		if (!HostTLSAvailable())
			return Fail("this host has no TLS");
		fIn.clear();
		fTLS = HostTLSNew(fHost.c_str());
		if (fTLS == NULL)
			return Fail("TLS could not start");
		long long deadline = NowMs() + kTimeoutMs;
		for (;;)
		{
			int done = HostTLSHandshake(fTLS);
			if (!SendPendingTLS())
				return false;
			if (done == 1)
				break;
			if (done < 0)
				return Fail(std::string("TLS with ") + fHost + " failed: " + HostTLSError(fTLS));
			int got = ReceiveRaw();
			if (got < 0)
				return false;
			if (got == 0)
			{
				if (NowMs() > deadline)
					return Fail(fHost + " took too long to start TLS");
				if (Stopped())
					return false;
				Nap();
			}
		}
		fSecure = true;
		char fingerprint[96];
		HostTLSFingerprint(fTLS, fingerprint);
		fFingerprint = fingerprint;
		if (HostTLSSystemTrusts(fTLS))
			return true;
		if (pin != NULL && pin[0] != 0 && SameText(pin, fingerprint))
			return true;
		fUntrusted = true;
		return Fail("the certificate of " + fHost + " is not one this Newton trusts");
	}

	bool Write(const std::string& data)
	{
		if (Stopped())
			return false;
		if (fSecure)
		{
			if (HostTLSWrite(fTLS, (const unsigned char*) data.data(), data.size()) != 0)
				return Fail(std::string("TLS with ") + fHost + " failed: " + HostTLSError(fTLS));
			return SendPendingTLS();
		}
		return SendRaw(data.data(), data.size());
	}

	// a line the server sent, without its CRLF
	bool ReadLine(std::string& line)
	{
		long long deadline = NowMs() + kTimeoutMs;
		for (;;)
		{
			size_t newline = fIn.find('\n');
			if (newline != std::string::npos)
			{
				line = fIn.substr(0, newline);
				if (!line.empty() && line.back() == '\r')
					line.pop_back();
				fIn.erase(0, newline + 1);
				return true;
			}
			if (Stopped())
				return false;
			if (fIn.size() > kMaxLine)
				return Fail(fHost + " sent something that is not mail");
			int got = ReceiveRaw();
			if (got < 0)
				return false;
			if (got == 0)
			{
				if (NowMs() > deadline)
					return Fail(fHost + " stopped answering");
				Nap();
			}
		}
	}

	// `size` bytes as they are (IMAP's literals)
	bool ReadBytes(size_t size, std::string& bytes)
	{
		long long deadline = NowMs() + kTimeoutMs;
		while (fIn.size() < size)
		{
			if (Stopped())
				return false;
			int got = ReceiveRaw();
			if (got < 0)
				return false;
			if (got > 0)
				deadline = NowMs() + kTimeoutMs;
			else if (NowMs() > deadline)
				return Fail(fHost + " stopped answering");
			else
				Nap();
		}
		bytes = fIn.substr(0, size);
		fIn.erase(0, size);
		return true;
	}

	bool Fail(const std::string& why)
	{
		if (fError.empty())
			fError = why;
		return false;
	}

	// asked to stop (HostMailSendStop, HostMailFetchStop): every wait ends
	// so - but not while fFinishing
	bool Stopped()
	{
		if (fStop == NULL || !*fStop || fFinishing)
			return false;
		Fail("stopped");
		return true;
	}

	const std::atomic<bool>*	fStop = NULL;
	bool		fFinishing = false;

	std::string	fHost;
	std::string	fError;
	std::string	fFingerprint;
	bool		fUntrusted = false;

private:
	// the name looked up on a thread of its own: the resolver blocks, for as
	// long as it likes, and a stop does not wait for it
	bool Resolve(uint32_t* address)
	{
		struct Lookup
		{
			std::atomic<bool>	fDone { false };
			uint32_t			fAddress = 0;
			bool				fFound = false;
		};
		std::shared_ptr<Lookup> lookup = std::make_shared<Lookup>();
		std::string name = fHost;
		std::thread([lookup, name]()
		{
			int count = 0;
			lookup->fFound = HostResolveName(name.c_str(), &lookup->fAddress, 1, &count) == kHostSocketOK && count > 0;
			lookup->fDone = true;
		}).detach();
		while (!lookup->fDone)
		{
			if (Stopped())
				return false;
			Nap();
		}
		*address = lookup->fAddress;
		return lookup->fFound || Fail("cannot find " + fHost);
	}

	bool SendRaw(const char* data, size_t size)
	{
		long long deadline = NowMs() + kTimeoutMs;
		while (size > 0)
		{
			size_t count = 0;
			int result = HostSocketSend(fSocket, data, size, &count);
			if (result == kHostSocketOK)
			{
				data += count;
				size -= count;
				if (count > 0)
					continue;
			}
			else if (result != kHostSocketWouldBlock)
				return Fail(fHost + " closed the connection");
			if (NowMs() > deadline)
				return Fail(fHost + " stopped taking what was sent");
			if (Stopped())
				return false;
			Nap();
		}
		return true;
	}

	bool SendPendingTLS()
	{
		unsigned char buffer[16384];
		while (HostTLSPendingToSend(fTLS) > 0)
		{
			size_t size = HostTLSTakeToSend(fTLS, buffer, sizeof(buffer));
			if (!SendRaw((const char*) buffer, size))
				return false;
		}
		return true;
	}

	// what has come: ==> more than 0 something did, 0 nothing yet, -1 the
	// connection gone
	int ReceiveRaw()
	{
		if (fSecure)
		{
			int decrypted = Decrypt();
			if (decrypted != 0)
				return decrypted;
		}
		char buffer[16384];
		size_t count = 0;
		int result = HostSocketReceive(fSocket, buffer, sizeof(buffer), &count);
		if (result == kHostSocketWouldBlock || (result == kHostSocketOK && count == 0))
			return 0;
		if (result != kHostSocketOK)
		{
			Fail(fHost + " closed the connection");
			return -1;
		}
		if (fTLS == NULL)
		{
			fIn.append(buffer, count);
			return (int) count;
		}
		HostTLSPutReceived(fTLS, (const unsigned char*) buffer, count);
		if (fSecure && Decrypt() < 0)
			return -1;
		return 1;
	}

	// the TLS records that have come decrypted into fIn (and what reading
	// them gave TLS to send - a TLS 1.3 key update - sent)
	int Decrypt()
	{
		int got = 0;
		unsigned char buffer[16384];
		for (;;)
		{
			long n = HostTLSRead(fTLS, buffer, sizeof(buffer));
			if (n <= 0)
			{
				if (!SendPendingTLS())
					return -1;
				if (n < 0 && got == 0)
				{
					Fail(fHost + " closed the connection");
					return -1;
				}
				return got;
			}
			fIn.append((const char*) buffer, (size_t) n);
			got += (int) n;
		}
	}

	int			fSocket = -1;
	HostTLS*	fTLS = NULL;
	bool		fSecure = false;
	std::string	fIn;					// what the server has sent, not yet read
};


// a login method this Newton does not make yet: why, or "" (it does)
std::string
NotYetLogin(int how)
{
	if (how == kHostMailAuthExternal)
		return "a TLS client certificate login is not available on this Newton yet";
	if (how == kHostMailAuthGSSAPI)
		return "Kerberos 5 login is not available on this Newton yet";
	if (how == kHostMailAuthNTLM)
		return "NTLM login is not available on this Newton yet";
	return "";
}


std::string
Hex(const std::string& data)
{
	static const char kHex[] = "0123456789abcdef";
	std::string out;
	for (char c : data)
	{
		out += kHex[((unsigned char) c) >> 4];
		out += kHex[((unsigned char) c) & 15];
	}
	return out;
}


/*------------------------------------------------------------------------------
	SMTP (RFC 5321; AUTH RFC 4954; STARTTLS RFC 3207)
------------------------------------------------------------------------------*/

class SMTPSession
{
public:
	explicit SMTPSession(const HostMailAccount& account, const std::atomic<bool>* stop = NULL) : fAccount(account) { fConn.fStop = stop; }

	// connected, greeted, TLS on and logged in
	bool Begin()
	{
		const HostMailServer& server = fAccount.fSMTP;
		if (!fConn.Open(server))
			return false;
		if (server.fSecurity == kHostMailTLS && !fConn.StartTLS(fAccount.fPin))
			return false;
		if (!Expect(2, "greet"))
			return false;
		if (!Hello())
			return false;
		if (server.fSecurity == kHostMailStartTLS)
		{
			if (fCapabilities.find(" STARTTLS ") == std::string::npos)
				return fConn.Fail(fConn.fHost + " does not offer STARTTLS");
			if (!Command("STARTTLS", 2, "start TLS"))
				return false;
			if (!fConn.StartTLS(fAccount.fPin))
				return false;
			if (!Hello())
				return false;
		}
		return LogIn();
	}

	// one message; as many as one likes on a connection, one after another
	bool Send(const std::vector<std::string>& recipients, const std::string& message)
	{
		fRefusal = 0;
		fTaken = false;
		fGiven = false;
		if (!Command("MAIL FROM:<" + OneLine(fAccount.fAddress) + ">", 2, "take mail from " + std::string(fAccount.fAddress)))
			return false;
		fTaken = true;
		for (const std::string& r : recipients)
			if (!Command("RCPT TO:<" + r + ">", 2, "take mail for " + r))
				return false;
		if (!Command("DATA", 3, "take the message"))
			return false;
		// (dot-stuffed: a line beginning with a dot has another put before it)
		std::string data;
		bool lineStart = true;
		for (char c : message)
		{
			if (lineStart && c == '.')
				data += '.';
			data += c;
			lineStart = (c == '\n');
		}
		data += ".\r\n";
		fGiven = true;
		if (!fConn.Write(data))
			return false;
		// (the whole of it is with the server: whether it took it must be
		// known, stopped or not)
		fConn.fFinishing = true;
		long long given = NowMs();
		bool taken = Expect(2, "take the message");
		fAnswerMs = NowMs() - given;
		fConn.fFinishing = false;
		return taken;
	}

	// After a Send that failed on a connection used before: whether the
	// message may go over a new one.  It may when the connection was gone or
	// the server would take no more on it (421, or its answer to MAIL: some
	// take only so many on one), and never once the message itself was
	// handed over, or it could arrive twice.
	bool MayTryAnother() const
	{
		return !fGiven && (fRefusal == 0 || fRefusal == 421 || !fTaken);
	}

	// After a Send that failed: ready for the next message (RSET), or not -
	// the connection is gone
	bool Recover()
	{
		if (fRefusal == 0 || fRefusal == 421)
			return false;
		fConn.fError.clear();
		return Command("RSET", 2, "start again");
	}

	void End()
	{
		if (fConn.Write("QUIT\r\n"))
		{
			int code;
			std::string text;
			Reply(&code, &text);
		}
	}

	MailConnection& Connection() { return fConn; }

	long long		fAnswerMs = 0;		// how long the server took over the last message it was given

private:
	bool Reply(int* code, std::string* text)
	{
		text->clear();
		std::string line;
		for (;;)
		{
			if (!fConn.ReadLine(line))
				return false;
			if (line.size() < 3 || !isdigit((unsigned char) line[0]))
				return fConn.Fail(fConn.fHost + " does not speak SMTP");
			if (!text->empty())
				*text += "\n";
			*text += line;
			if (line.size() == 3 || line[3] != '-')
				break;
		}
		*code = atoi(line.substr(0, 3).c_str());
		return true;
	}

	bool Expect(int kind, const std::string& what)
	{
		int code;
		std::string text;
		if (!Reply(&code, &text))
			return false;
		if (code / 100 != kind)
		{
			fRefusal = code;
			// (the server's answer in one: Gmail's runs over several lines,
			// "535-5.7.8 Username and Password not accepted. For more
			// information, go to" and "535 5.7.8 https://...", each line's
			// code given once)
			std::string why = text.substr(0, 3);
			size_t start = 0;
			while (start < text.size())
			{
				size_t end = text.find('\n', start);
				if (end == std::string::npos)
					end = text.size();
				std::string line = text.substr(start, end - start);
				line = line.size() > 4 ? line.substr(4) : "";
				// (the enhanced status code, 5.7.8, said once too)
				size_t space = line.find(' ');
				if (start > 0 && space != std::string::npos && isdigit((unsigned char) line[0]) && line.find('.') < space)
					line = line.substr(space + 1);
				size_t text0 = line.find_first_not_of(' ');
				why += " " + (text0 == std::string::npos ? std::string() : line.substr(text0));
				start = end + 1;
			}
			return fConn.Fail(fConn.fHost + " would not " + what + ": " + why);
		}
		fLastReply = text;
		return true;
	}

	bool Command(const std::string& command, int kind, const std::string& what)
	{
		return fConn.Write(command + "\r\n") && Expect(kind, what);
	}

	// EHLO: the server's extensions, upper-cased, each between spaces
	bool Hello()
	{
		if (!Command("EHLO [127.0.0.1]", 2, "say hello"))
			return false;
		fCapabilities = " ";
		bool first = true;
		size_t start = 0;
		while (start <= fLastReply.size())
		{
			size_t end = fLastReply.find('\n', start);
			if (end == std::string::npos)
				end = fLastReply.size();
			if (!first && end > start + 4)
			{
				std::string ext = fLastReply.substr(start + 4, end - start - 4);
				for (char& c : ext)
					c = (char) toupper((unsigned char) c);
				fCapabilities += ext + " ";
			}
			first = false;
			start = end + 1;
		}
		return true;
	}

	bool LogIn()
	{
		int how = fAccount.fSMTP.fAuth;
		if (how == kHostMailAuthNone || fAccount.fUser[0] == 0)
			return true;
		std::string user = fAccount.fUser, password = fAccount.fPassword;
		size_t auth = fCapabilities.find(" AUTH ");
		std::string methods = auth == std::string::npos ? "" : fCapabilities.substr(auth + 5);
		// (NOT YET: a client certificate, Kerberos and NTLM, which no
		// account of the owner's asks for)
		std::string notYet = NotYetLogin(how);
		if (!notYet.empty())
			return fConn.Fail(notYet);
		if (how == kHostMailAuthAPOP)
			return fConn.Fail("APOP is POP's: a sending server takes the password or MD5 challenge-response");
		if (how == kHostMailAuthMD5)
		{
			if (methods.find(" CRAM-MD5 ") == std::string::npos)
				return fConn.Fail(fConn.fHost + " does not offer MD5 challenge-response (CRAM-MD5): choose Password");
			// (the server's challenge, base64; the answer the user and the
			// challenge's HMAC-MD5 keyed by the password, in hex)
			if (!Command("AUTH CRAM-MD5", 3, "start the login"))
				return false;
			std::string challenge = Unbase64(fLastReply.size() > 4 ? fLastReply.substr(4) : "");
			return Command(Base64(user + " " + HMACMD5Hex(password, challenge)), 2, "take the login (" + user + ")");
		}
		if (methods.find(" PLAIN ") != std::string::npos)
			return Command("AUTH PLAIN " + Base64(std::string(1, '\0') + user + std::string(1, '\0') + password), 2, "take the login (" + user + ")");
		if (methods.find(" LOGIN ") != std::string::npos)
			return Command("AUTH LOGIN", 3, "start the login")
				&& Command(Base64(user), 3, "take the login (" + user + ")")
				&& Command(Base64(password), 2, "take the login (" + user + ")");
		return fConn.Fail(fConn.fHost + " offers no login this Newton can use");
	}

	HostMailAccount	fAccount;
	MailConnection	fConn;
	std::string		fCapabilities;
	std::string		fLastReply;
	int				fRefusal = 0;		// the code a command was refused with, 0 when none was
	bool			fTaken = false;		// MAIL taken
	bool			fGiven = false;		// the message handed over, whatever became of it
};


/*------------------------------------------------------------------------------
	The incoming server: its login, for the settings' Test, by IMAP (RFC
	9051; STARTTLS RFC 2595; AUTHENTICATE CRAM-MD5 RFC 2195) or POP (RFC
	1939: USER/PASS, APOP; STLS RFC 2595; AUTH RFC 5034); and receiving, by
	either.
------------------------------------------------------------------------------*/

// an IMAP quoted string (RFC 9051: \ and " escaped)
std::string
IMAPQuoted(const std::string& text)
{
	std::string out = "\"";
	for (char c : text)
	{
		if (c == '\\' || c == '"')
			out += '\\';
		out += c;
	}
	return out + "\"";
}


// a message that has come
struct Fetched
{
	std::string	fId;
	MailMessage	fMessage;
	std::string	fAttachments;		// its attachments' names, one to a line
};


class IncomingSession
{
public:
	explicit IncomingSession(const HostMailAccount& account, const std::atomic<bool>* stop = NULL) : fAccount(account) { fConn.fStop = stop; }

	// connected, TLS on and logged in, then logged out
	bool Check()
	{
		if (!Begin())
			return false;
		return fAccount.fInType == kHostMailPOP ? CheckPOP() : CheckIMAP();
	}

	// the new messages (HostMailFetch): each put on `messages` as it comes
	bool Fetch(const std::vector<std::string>& known, size_t most, std::vector<Fetched>& messages, size_t* left)
	{
		if (!Begin())
			return false;
		return fAccount.fInType == kHostMailPOP ? FetchPOP(known, most, messages, left)
												: FetchIMAP(known, most, messages, left);
	}

	MailConnection& Connection() { return fConn; }

private:
	bool FetchPOP(const std::vector<std::string>& known, size_t most, std::vector<Fetched>& messages, size_t* left)
	{
		if (!LogInPOP())
			return false;
		// the messages' ids, in the mailbox's order: "number id"
		std::vector<std::pair<long, std::string>> list;
		std::vector<std::string> lines;
		if (!POPList("UIDL", "list its mail (it may not tell one message from another: UIDL)", lines))
			return false;
		for (const std::string& line : lines)
		{
			size_t space = line.find(' ');
			long number = atol(line.c_str());
			std::string id = space == std::string::npos ? "" : line.substr(space + 1);
			// (RFC 1939: 1 to 70 printable characters)
			bool good = number > 0 && !id.empty() && id.size() <= 200;
			for (char c : id)
				good = good && c > 0x20 && c < 0x7F;
			if (good)
				list.emplace_back(number, id);
		}
		std::map<long, size_t> sizes;
		if (!POPList("LIST", "say how big its mail is", lines))
			return false;
		for (const std::string& line : lines)
		{
			char* end;
			long number = strtol(line.c_str(), &end, 10);
			sizes[number] = (size_t) strtoull(end, NULL, 10);
		}
		// the new ones: after the last that is known, and not known
		std::set<std::string> had(known.begin(), known.end());
		size_t from = list.size();
		while (from > 0 && had.count(list[from - 1].second) == 0)
			from--;
		if (from == 0 && list.size() > most)
			from = list.size() - most;
		size_t to = std::min(list.size(), from + most);
		*left = list.size() - to;
		for (size_t i = from; i < to; i++)
		{
			Fetched one;
			one.fId = list[i].second;
			bool whole = sizes[list[i].first] <= kWholeMessage;
			std::string number = std::to_string(list[i].first), raw;
			if (!whole)
			{
				// (TOP is optional; a server without it keeps the message)
				std::string answer;
				if (!fConn.Write("TOP " + number + " " + std::to_string(kTopLines) + "\r\n") || !fConn.ReadLine(answer))
					return false;
				if (answer.compare(0, 3, "+OK") == 0)
				{
					if (!POPText(raw))
						return false;
				}
				else
					raw = "Subject: A message too big to fetch\r\n\r\nThis message is " + std::to_string(sizes[list[i].first] / 1024)
						+ " KB. It is still on the server.\r\n";
			}
			else if (!POPCommand("RETR " + number, "hand over message " + number) || !POPText(raw))
				return false;
			Add(one, raw, whole, messages);
		}
		// (what has come has come, whatever the server says to this)
		fConn.Write("QUIT\r\n");
		return true;
	}

	// a message read, and put on the list
	static void Add(Fetched& one, const std::string& raw, bool whole, std::vector<Fetched>& messages)
	{
		one.fMessage = ParseMailMessage(raw);
		if (!whole)
			one.fMessage.fTextCut = true;
		for (const std::string& name : one.fMessage.fAttachments)
			one.fAttachments += (one.fAttachments.empty() ? "" : "\n") + name;
		messages.push_back(std::move(one));
	}

	// The Inbox, opened to look only (EXAMINE) and read without marking
	// anything read (BODY.PEEK).  A message is known by the mailbox's
	// UIDVALIDITY and its UID ("imap:validity.uid"): a UID is never used
	// again and they only go up, so what is above the highest one had is
	// new, whether or not that one is still there.  Another UIDVALIDITY is
	// another mailbox, and begins as the first time does.
	bool FetchIMAP(const std::vector<std::string>& known, size_t most, std::vector<Fetched>& messages, size_t* left)
	{
		if (!LogInIMAP())
			return false;
		std::vector<Untagged> answer;
		if (!IMAPQuery("EXAMINE INBOX", "open the Inbox", answer))
			return false;
		unsigned long long exists = 0, validity = 0;
		for (const Untagged& u : answer)
		{
			unsigned long long n;
			char word[16];
			if (sscanf(u.fText.c_str(), "* %llu %15s", &n, word) == 2 && strcmp(word, "EXISTS") == 0)
				exists = n;
			NumberAfter(u.fText, "[UIDVALIDITY ", &validity);
		}
		std::string prefix = "imap:" + std::to_string(validity) + ".";
		unsigned long long highest = 0;
		for (const std::string& id : known)
			if (id.compare(0, prefix.size(), prefix) == 0)
				highest = std::max(highest, strtoull(id.c_str() + prefix.size(), NULL, 10));

		*left = 0;
		if (exists == 0)
		{
			fConn.Write("z LOGOUT\r\n");
			return true;
		}
		std::map<unsigned long long, size_t> sizes;		// the ones to fetch, by UID
		if (highest == 0)
		{
			unsigned long long from = exists > most ? exists - most + 1 : 1;
			if (!IMAPSizes("FETCH " + std::to_string(from) + ":*", sizes))
				return false;
			while (sizes.size() > most)			// (more came meanwhile)
				sizes.erase(sizes.begin());
		}
		else
		{
			if (!IMAPQuery("UID SEARCH UID " + std::to_string(highest + 1) + ":*", "look for new mail", answer))
				return false;
			std::set<unsigned long long> uids;
			for (const Untagged& u : answer)
				if (u.fText.compare(0, 8, "* SEARCH") == 0)
				{
					const char* p = u.fText.c_str() + 8;
					char* end;
					for (unsigned long long uid; uid = strtoull(p, &end, 10), end != p; p = end)
						if (uid > highest)		// (n:* is the last message when there is none from n)
							uids.insert(uid);
				}
			std::string list;
			size_t count = 0;
			for (unsigned long long uid : uids)
				if (count < most)
				{
					list += (count++ > 0 ? "," : "") + std::to_string(uid);
				}
			*left = uids.size() - count;
			if (count > 0 && !IMAPSizes("UID FETCH " + list, sizes))
				return false;
		}
		for (const auto& s : sizes)
		{
			Fetched one;
			one.fId = prefix + std::to_string(s.first);
			bool whole = s.second <= kWholeMessage;
			std::string part = whole ? "BODY.PEEK[]" : "BODY.PEEK[]<0." + std::to_string(kTopBytes) + ">";
			if (!IMAPQuery("UID FETCH " + std::to_string(s.first) + " (UID " + part + ")", "hand over a message", answer))
				return false;
			for (const Untagged& u : answer)
			{
				unsigned long long uid = 0;
				if (u.fText.find(" BODY[]") == std::string::npos && u.fText.find("(BODY[]") == std::string::npos)
					continue;					// (news of another message's flags)
				if (!NumberAfter(u.fText, "UID ", &uid) || uid != s.first)
					continue;
				Add(one, u.fLiteral, whole, messages);
				break;
			}
			// (none: it was deleted meanwhile)
		}
		// (what has come has come, whatever the server says to this)
		fConn.Write("z LOGOUT\r\n");
		return true;
	}

	bool Begin()
	{
		const HostMailServer& server = fAccount.fIMAP;
		std::string notYet = NotYetLogin(server.fAuth);
		if (!notYet.empty())
			return fConn.Fail(notYet);
		if (!fConn.Open(server))
			return false;
		return server.fSecurity != kHostMailTLS || fConn.StartTLS(fAccount.fPin);
	}

	/*-------- IMAP --------*/

	// a tagged command's answer: the untagged lines kept in fUntagged; ==>
	// whether it was OK (else the server's words in the error)
	bool IMAPCommand(const std::string& command, const std::string& what, bool shown = true)
	{
		std::string tag = "a" + std::to_string(++fTag);
		if (!fConn.Write(tag + " " + command + "\r\n"))
			return false;
		(void) shown;
		return IMAPAnswer(tag, what);
	}

	bool IMAPAnswer(const std::string& tag, const std::string& what)
	{
		std::string line;
		for (;;)
		{
			if (!fConn.ReadLine(line))
				return false;
			if (line.compare(0, tag.size() + 1, tag + " ") == 0)
				break;
			if (line.compare(0, 2, "+ ") == 0 || line == "+")
			{
				fContinuation = line.size() > 2 ? line.substr(2) : "";
				return true;
			}
			fUntagged += line + "\n";
		}
		std::string rest = line.substr(tag.size() + 1);
		if (rest.compare(0, 2, "OK") == 0)
			return true;
		return fConn.Fail(fConn.fHost + " would not " + what + ": " + rest);
	}

	// an untagged answer, in capitals, and what its literal ({n}, then n
	// bytes) held: the last one, when there are several
	struct Untagged
	{
		std::string	fText;
		std::string	fLiteral;
	};

	// a command and all the server answers to it
	bool IMAPQuery(const std::string& command, const std::string& what, std::vector<Untagged>& answer)
	{
		answer.clear();
		std::string tag = "a" + std::to_string(++fTag);
		if (!fConn.Write(tag + " " + command + "\r\n"))
			return false;
		for (;;)
		{
			std::string line;
			if (!fConn.ReadLine(line))
				return false;
			if (line.compare(0, tag.size() + 1, tag + " ") == 0)
			{
				std::string rest = line.substr(tag.size() + 1);
				if (rest.compare(0, 2, "OK") == 0)
					return true;
				return fConn.Fail(fConn.fHost + " would not " + what + ": " + rest);
			}
			Untagged u;
			size_t size;
			while (Literal(line, &size))
			{
				if (size > kMaxMessage)
					return fConn.Fail(fConn.fHost + " sent a message far bigger than it said");
				u.fText += line + " ";
				if (!fConn.ReadBytes(size, u.fLiteral) || !fConn.ReadLine(line))
					return false;
				if (u.fText.size() > kMaxLine)
					return fConn.Fail(fConn.fHost + " sent something that is not mail");
			}
			u.fText += line;
			for (char& c : u.fText)
				c = (char) toupper((unsigned char) c);
			if (u.fText.compare(0, 5, "* BYE") == 0)
				return fConn.Fail(fConn.fHost + " ended the connection: " + line);
			answer.push_back(std::move(u));
			if (answer.size() > kMaxListed)
				return fConn.Fail(fConn.fHost + " sent something that is not mail");
		}
	}

	// whether a line ends in {n}: n bytes follow it
	static bool Literal(const std::string& line, size_t* size)
	{
		size_t open = line.rfind('{');
		if (open == std::string::npos || line.back() != '}' || open + 2 >= line.size() || line.size() - open > 22)
			return false;
		for (size_t i = open + 1; i + 1 < line.size(); ++i)
			if (!isdigit((unsigned char) line[i]))
				return false;
		*size = (size_t) strtoull(line.c_str() + open + 1, NULL, 10);
		return true;
	}

	// the number after `word` ("UID " not being the end of a longer word)
	static bool NumberAfter(const std::string& text, const std::string& word, unsigned long long* number)
	{
		for (size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1))
		{
			const char* p = text.c_str() + at + word.size();
			if ((at > 0 && isalnum((unsigned char) text[at - 1])) || !isdigit((unsigned char) *p))
				continue;
			*number = strtoull(p, NULL, 10);
			return true;
		}
		return false;
	}

	// the UIDs and sizes of the messages a FETCH names
	bool IMAPSizes(const std::string& fetch, std::map<unsigned long long, size_t>& sizes)
	{
		std::vector<Untagged> answer;
		if (!IMAPQuery(fetch + " (UID RFC822.SIZE)", "list its mail", answer))
			return false;
		for (const Untagged& u : answer)
		{
			unsigned long long uid, size;
			if (NumberAfter(u.fText, "UID ", &uid) && NumberAfter(u.fText, "RFC822.SIZE ", &size))
				sizes[uid] = (size_t) size;
		}
		return true;
	}

	bool CheckIMAP()
	{
		if (!LogInIMAP())
			return false;
		IMAPCommand("LOGOUT", "log out");
		return true;
	}

	bool LogInIMAP()
	{
		std::string greeting;
		if (!fConn.ReadLine(greeting))
			return false;
		if (greeting.compare(0, 4, "* OK") != 0 && greeting.compare(0, 9, "* PREAUTH") != 0)
			return fConn.Fail(fConn.fHost + " does not speak IMAP: " + greeting.substr(0, 80));
		if (fAccount.fIMAP.fSecurity == kHostMailStartTLS)
		{
			if (!IMAPCommand("STARTTLS", "start TLS"))
				return false;
			if (!fConn.StartTLS(fAccount.fPin))
				return false;
		}
		std::string user = fAccount.fUser, password = fAccount.fPassword;
		int how = fAccount.fIMAP.fAuth;
		bool ok;
		if (how == kHostMailAuthNone || greeting.compare(0, 9, "* PREAUTH") == 0)
			ok = true;
		else if (how == kHostMailAuthAPOP)
			return fConn.Fail("APOP is POP's: an IMAP server takes the password or MD5 challenge-response");
		else if (how == kHostMailAuthMD5)
		{
			std::string tag = "a" + std::to_string(++fTag);
			fContinuation.clear();
			if (!fConn.Write(tag + " AUTHENTICATE CRAM-MD5\r\n") || !IMAPAnswer(tag, "start the MD5 login"))
				return false;
			std::string challenge = Unbase64(fContinuation);
			if (!fConn.Write(Base64(user + " " + HMACMD5Hex(password, challenge)) + "\r\n"))
				return false;
			ok = IMAPAnswer(tag, "take the login (" + user + ")");
		}
		else
			ok = IMAPCommand("LOGIN " + IMAPQuoted(user) + " " + IMAPQuoted(password), "take the login (" + user + ")");
		return ok;
	}

	/*-------- POP --------*/

	bool POPCommand(const std::string& command, const std::string& what)
	{
		if (!fConn.Write(command + "\r\n"))
			return false;
		return POPAnswer(what);
	}

	bool POPAnswer(const std::string& what)
	{
		std::string line;
		if (!fConn.ReadLine(line))
			return false;
		if (line.compare(0, 3, "+OK") == 0)
			return true;
		if (line.compare(0, 2, "+ ") == 0 || line == "+")
		{
			fContinuation = line.size() > 2 ? line.substr(2) : "";
			return true;
		}
		return fConn.Fail(fConn.fHost + " would not " + what + ": " + line);
	}

	// a multi-line answer's lines, to the one that is a dot alone (a line
	// beginning with a dot has another before it)
	bool POPLine(std::string& line, bool* end)
	{
		if (!fConn.ReadLine(line))
			return false;
		*end = line == ".";
		if (!line.empty() && line[0] == '.')
			line.erase(0, 1);
		return true;
	}

	bool POPList(const std::string& command, const std::string& what, std::vector<std::string>& lines)
	{
		lines.clear();
		if (!POPCommand(command, what))
			return false;
		std::string line;
		bool end;
		for (;;)
		{
			if (!POPLine(line, &end))
				return false;
			if (end)
				return true;
			if (lines.size() >= kMaxListed)
				return fConn.Fail(fConn.fHost + " lists more mail than this Newton can take");
			lines.push_back(line.substr(0, 300));
		}
	}

	bool POPText(std::string& text)
	{
		std::string line;
		bool end;
		for (;;)
		{
			if (!POPLine(line, &end))
				return false;
			if (end)
				return true;
			text += line + "\r\n";
			if (text.size() > kMaxMessage)
				return fConn.Fail(fConn.fHost + " sent a message far bigger than it said");
		}
	}

	bool CheckPOP()
	{
		if (!LogInPOP())
			return false;
		POPCommand("QUIT", "log out");
		return true;
	}

	bool LogInPOP()
	{
		std::string greeting;
		if (!fConn.ReadLine(greeting))
			return false;
		if (greeting.compare(0, 3, "+OK") != 0)
			return fConn.Fail(fConn.fHost + " does not speak POP: " + greeting.substr(0, 80));
		if (fAccount.fIMAP.fSecurity == kHostMailStartTLS)
		{
			if (!POPCommand("STLS", "start TLS"))
				return false;
			if (!fConn.StartTLS(fAccount.fPin))
				return false;
		}
		std::string user = fAccount.fUser, password = fAccount.fPassword;
		int how = fAccount.fIMAP.fAuth;
		bool ok;
		if (how == kHostMailAuthNone)
			ok = true;
		else if (how == kHostMailAuthAPOP)
		{
			// (the greeting's timestamp, <...>, and the password: their MD5)
			size_t open = greeting.find('<'), close = greeting.find('>', open == std::string::npos ? 0 : open);
			if (open == std::string::npos || close == std::string::npos)
				return fConn.Fail(fConn.fHost + " does not offer APOP: choose Password");
			std::string stamp = greeting.substr(open, close - open + 1);
			ok = POPCommand("APOP " + user + " " + Hex(MD5(stamp + password)), "take the login (" + user + ")");
		}
		else if (how == kHostMailAuthMD5)
		{
			fContinuation.clear();
			if (!POPCommand("AUTH CRAM-MD5", "start the MD5 login"))
				return false;
			std::string challenge = Unbase64(fContinuation);
			ok = POPCommand(Base64(user + " " + HMACMD5Hex(password, challenge)), "take the login (" + user + ")");
		}
		else
			ok = POPCommand("USER " + user, "take the user name (" + user + ")")
				&& POPCommand("PASS " + password, "take the login (" + user + ")");
		return ok;
	}

	HostMailAccount	fAccount;
	MailConnection	fConn;
	int				fTag = 0;
	std::string		fUntagged;
	std::string		fContinuation;
};


/*------------------------------------------------------------------------------
	Sendings and checks, each on a thread of its own
------------------------------------------------------------------------------*/

struct Job
{
	int			fState = 0;				// 0 going, 1 done, -1 failed
	bool		fWaiting = false;		// a sending: the server has not greeted and taken the login yet
	std::string	fError;
	std::string	fFingerprint;
};

std::mutex							gJobsLock;
std::map<int, std::shared_ptr<Job>>	gJobs;
int									gNextJob = 1;


int
NewJob(std::shared_ptr<Job>* job)
{
	std::lock_guard<std::mutex> lock(gJobsLock);
	int id = gNextJob++;
	*job = std::make_shared<Job>();
	gJobs[id] = *job;
	return id;
}


void
Finish(const std::shared_ptr<Job>& job, bool ok, const std::string& error, const std::string& fingerprint)
{
	std::lock_guard<std::mutex> lock(gJobsLock);
	job->fState = ok ? 1 : -1;
	job->fError = ok ? "" : (error.empty() ? "the mail could not be sent" : error);
	job->fFingerprint = fingerprint;
}


void
Finish(const std::shared_ptr<Job>& job, bool ok, const MailConnection& conn)
{
	Finish(job, ok, conn.fError, conn.fUntrusted ? conn.fFingerprint : "");
}


int
JobState(int id, char* error, size_t errorSize, char* fingerprint, size_t fingerprintSize)
{
	std::lock_guard<std::mutex> lock(gJobsLock);
	auto found = gJobs.find(id);
	if (error != NULL && errorSize > 0)
		error[0] = 0;
	if (fingerprint != NULL && fingerprintSize > 0)
		fingerprint[0] = 0;
	if (found == gJobs.end())
	{
		if (error != NULL && errorSize > 0)
			snprintf(error, errorSize, "no such sending");
		return -1;
	}
	int state = found->second->fState;
	if (state == 0)
		return 0;
	if (error != NULL && errorSize > 0)
		snprintf(error, errorSize, "%s", found->second->fError.c_str());
	if (fingerprint != NULL && fingerprintSize > 0)
		snprintf(fingerprint, fingerprintSize, "%s", found->second->fFingerprint.c_str());
	gJobs.erase(found);
	return state;
}


const char*
SecurityName(int security)
{
	return security == kHostMailTLS ? "TLS" : security == kHostMailStartTLS ? "STARTTLS" : "no TLS";
}


/*	The messages of one account, sent one after another over one connection:
	a server may take many seconds to greet (Comcast's 5 to 10).  The thread
	waits for the next message until HostMailSendEnd, or kIdleSeconds. */
struct Outgoing
{
	struct Message
	{
		std::shared_ptr<Job>		fJob;
		std::vector<std::string>	fRecipients;
		std::string					fText;
	};

	HostMailAccount			fAccount;
	std::deque<Message>		fMessages;			// (these two under gJobsLock)
	bool					fEnded = false;
	bool					fOpen = false;		// connected and logged in
	std::atomic<bool>		fStop { false };	// HostMailSendStop
	std::condition_variable	fWake;
};

std::vector<std::shared_ptr<Outgoing>>	gOutgoing;		// those that take more messages (under gJobsLock)


bool
SameSender(const HostMailAccount& a, const HostMailAccount& b)
{
	return strcmp(a.fAddress, b.fAddress) == 0 && strcmp(a.fUser, b.fUser) == 0
		&& strcmp(a.fPassword, b.fPassword) == 0 && strcmp(a.fPin, b.fPin) == 0
		&& strcmp(a.fSMTP.fHost, b.fSMTP.fHost) == 0 && a.fSMTP.fPort == b.fSMTP.fPort
		&& a.fSMTP.fSecurity == b.fSMTP.fSecurity && a.fSMTP.fAuth == b.fSMTP.fAuth;
}


void
SetOpen(const std::shared_ptr<Outgoing>& outgoing, const std::shared_ptr<Job>& job, bool open)
{
	std::lock_guard<std::mutex> lock(gJobsLock);
	outgoing->fOpen = open;
	if (job)
		job->fWaiting = !open;
}


void
RunOutgoing(const std::shared_ptr<Outgoing>& outgoing)
{
	const char* host = outgoing->fAccount.fSMTP.fHost;
	std::unique_ptr<SMTPSession> session;
	// why the server could not be reached or would not take the login: the
	// answer for the messages after that one too (a wrong password is not
	// tried again for each)
	bool unreachable = false;
	std::string error, fingerprint;
	int sent = 0;					// on this connection
	for (;;)
	{
		Outgoing::Message message;
		{
			std::unique_lock<std::mutex> lock(gJobsLock);
			outgoing->fWake.wait_for(lock, std::chrono::seconds(kIdleSeconds),
				[&outgoing]() { return outgoing->fEnded || !outgoing->fMessages.empty(); });
			if (outgoing->fMessages.empty())
			{
				gOutgoing.erase(std::remove(gOutgoing.begin(), gOutgoing.end(), outgoing), gOutgoing.end());
				break;
			}
			message = std::move(outgoing->fMessages.front());
			outgoing->fMessages.pop_front();
		}
		bool ok = false;
		long long started = 0;
		while (!unreachable)
		{
			bool fresh = !session;
			if (fresh)
			{
				SetOpen(outgoing, message.fJob, false);
				session.reset(new SMTPSession(outgoing->fAccount, &outgoing->fStop));
				sent = 0;
				long long start = NowMs();
				bool begun = session->Begin();
				if (begun)
					fprintf(stderr, "[host] mail: %s ready after %.1f s\n", host, (NowMs() - start) / 1000.0);
				SetOpen(outgoing, message.fJob, begun);
				if (!begun)
				{
					unreachable = true;
					const MailConnection& conn = session->Connection();
					error = conn.fError;
					fingerprint = conn.fUntrusted ? conn.fFingerprint : "";
					session.reset();
					break;
				}
			}
			started = NowMs();
			ok = session->Send(message.fRecipients, message.fText);
			if (ok)
				break;
			error = session->Connection().fError;
			if (fresh || outgoing->fStop || !session->MayTryAnother())
				break;
			fprintf(stderr, "[host] mail: connecting to %s again: %s\n", host, error.c_str());
			session.reset();
		}
		if (ok)
			fprintf(stderr, "[host] mail: sent through %s: message %d on its connection, %.1f s (%.1f s of it the server's answer)\n",
					host, ++sent, (NowMs() - started) / 1000.0, session->fAnswerMs / 1000.0);
		else
			fprintf(stderr, "[host] mail: not sent: %s\n", error.c_str());
		Finish(message.fJob, ok, error, fingerprint);
		if (!ok && session && !session->Recover())
		{
			session.reset();
			SetOpen(outgoing, NULL, false);
		}
	}
	if (session)
		session->End();
}

}	// namespace


/*------------------------------------------------------------------------------
	The interface
------------------------------------------------------------------------------*/

int
HostMailKnownServers(const char* address, HostMailServer* smtp, HostMailServer* imap)
{
	static const struct { const char* domain; const char* smtp; int smtpPort; int smtpSecurity; const char* imap; }
	kKnown[] =
	{
		{ "gmail.com",		"smtp.gmail.com",		465, kHostMailTLS,		"imap.gmail.com" },
		{ "googlemail.com",	"smtp.gmail.com",		465, kHostMailTLS,		"imap.gmail.com" },
		{ "comcast.net",	"smtp.comcast.net",		465, kHostMailTLS,		"imap.comcast.net" },
		{ "xfinity.com",	"smtp.comcast.net",		465, kHostMailTLS,		"imap.comcast.net" },
		{ "yahoo.com",		"smtp.mail.yahoo.com",	465, kHostMailTLS,		"imap.mail.yahoo.com" },
		{ "icloud.com",		"smtp.mail.me.com",		587, kHostMailStartTLS,	"imap.mail.me.com" },
		{ "me.com",			"smtp.mail.me.com",		587, kHostMailStartTLS,	"imap.mail.me.com" },
		{ "mac.com",		"smtp.mail.me.com",		587, kHostMailStartTLS,	"imap.mail.me.com" },
		{ "fastmail.com",	"smtp.fastmail.com",	465, kHostMailTLS,		"imap.fastmail.com" },
	};
	const char* at = address != NULL ? strrchr(address, '@') : NULL;
	if (at == NULL)
		return 0;
	for (const auto& known : kKnown)
		if (SameText(at + 1, known.domain))
		{
			if (smtp != NULL)
			{
				snprintf(smtp->fHost, sizeof(smtp->fHost), "%s", known.smtp);
				smtp->fPort = known.smtpPort;
				smtp->fSecurity = known.smtpSecurity;
			}
			if (imap != NULL)
			{
				snprintf(imap->fHost, sizeof(imap->fHost), "%s", known.imap);
				imap->fPort = 993;
				imap->fSecurity = kHostMailTLS;
			}
			return 1;
		}
	return 0;
}


size_t
HostMailCompose(const HostMailAccount* account, const HostMailMessage* message,
				long long when, int zoneMinutes, const char* messageId,
				char* out, size_t size)
{
	std::string m = Compose(account, message, when, zoneMinutes, messageId);
	if (m.size() + 1 > size)
		return 0;
	memcpy(out, m.c_str(), m.size() + 1);
	return m.size();
}


int
HostMailSend(const HostMailAccount* account, const HostMailMessage* message)
{
	if (account == NULL || message == NULL)
		return 0;
	std::vector<std::string> recipients;
	for (const char* list : { message->fTo, message->fCc, message->fBcc })
		for (const std::string& r : Addresses(list))
			recipients.push_back(r);
	if (recipients.empty())
		return 0;
	HostSocketsInit();

	time_t now = time(NULL);
	static int sCount = 0;
	const char* at = strrchr(account->fAddress, '@');
	char messageId[300];
	snprintf(messageId, sizeof(messageId), "%llx.%x.%x@%s", (unsigned long long) now, (unsigned) ++sCount,
			 (unsigned) (NowMs() & 0xFFFFF), at != NULL && at[1] != 0 ? at + 1 : "newton.invalid");
	std::string text = Compose(account, message, (long long) now, ZoneMinutes(now), messageId);

	Outgoing::Message outgoingMessage;
	int id = NewJob(&outgoingMessage.fJob);
	outgoingMessage.fRecipients = recipients;
	outgoingMessage.fText = text;
	fprintf(stderr, "[host] mail: sending to %d recipient(s) through %s port %d (%s)\n",
			(int) recipients.size(), account->fSMTP.fHost, account->fSMTP.fPort, SecurityName(account->fSMTP.fSecurity));
	std::shared_ptr<Outgoing> outgoing;
	{
		std::lock_guard<std::mutex> lock(gJobsLock);
		for (const std::shared_ptr<Outgoing>& o : gOutgoing)
			if (SameSender(o->fAccount, *account))
			{
				outgoingMessage.fJob->fWaiting = !o->fOpen;
				o->fMessages.push_back(std::move(outgoingMessage));
				o->fWake.notify_one();
				return id;
			}
		outgoing = std::make_shared<Outgoing>();
		outgoing->fAccount = *account;
		outgoingMessage.fJob->fWaiting = true;
		outgoing->fMessages.push_back(std::move(outgoingMessage));
		gOutgoing.push_back(outgoing);
	}
	std::thread([outgoing]() { RunOutgoing(outgoing); }).detach();
	return id;
}


void
HostMailSendStop(void)
{
	{
		std::lock_guard<std::mutex> lock(gJobsLock);
		for (const std::shared_ptr<Outgoing>& o : gOutgoing)
			o->fStop = true;
	}
	HostMailSendEnd();
}


int
HostMailSendWaiting(int id)
{
	std::lock_guard<std::mutex> lock(gJobsLock);
	auto found = gJobs.find(id);
	return found != gJobs.end() && found->second->fState == 0 && found->second->fWaiting;
}


void
HostMailSendEnd(void)
{
	std::lock_guard<std::mutex> lock(gJobsLock);
	for (const std::shared_ptr<Outgoing>& o : gOutgoing)
	{
		o->fEnded = true;
		o->fWake.notify_one();
	}
	gOutgoing.clear();
}


int
HostMailSendState(int id, char* error, size_t errorSize)
{
	return JobState(id, error, errorSize, NULL, 0);
}


int
HostMailCheck(const HostMailAccount* account)
{
	if (account == NULL)
		return 0;
	HostSocketsInit();
	std::shared_ptr<Job> job;
	int id = NewJob(&job);
	HostMailAccount copy = *account;
	fprintf(stderr, "[host] mail: checking %s port %d (%s)\n", copy.fSMTP.fHost, copy.fSMTP.fPort, SecurityName(copy.fSMTP.fSecurity));
	std::thread([job, copy]()
	{
		SMTPSession session(copy);
		bool ok = session.Begin();
		if (ok)
			session.End();
		Finish(job, ok, session.Connection());
		if (ok)
			fprintf(stderr, "[host] mail: %s took the login\n", copy.fSMTP.fHost);
		else
			fprintf(stderr, "[host] mail: check failed: %s\n", session.Connection().fError.c_str());
	}).detach();
	return id;
}


int
HostMailCheckIncoming(const HostMailAccount* account)
{
	if (account == NULL)
		return 0;
	HostSocketsInit();
	std::shared_ptr<Job> job;
	int id = NewJob(&job);
	HostMailAccount copy = *account;
	const char* kind = copy.fInType == kHostMailPOP ? "POP" : "IMAP";
	fprintf(stderr, "[host] mail: checking %s server %s port %d (%s)\n", kind, copy.fIMAP.fHost, copy.fIMAP.fPort, SecurityName(copy.fIMAP.fSecurity));
	std::thread([job, copy, kind]()
	{
		IncomingSession session(copy);
		bool ok = session.Check();
		Finish(job, ok, session.Connection());
		if (ok)
			fprintf(stderr, "[host] mail: %s took the login (%s)\n", copy.fIMAP.fHost, kind);
		else
			fprintf(stderr, "[host] mail: %s check failed: %s\n", kind, session.Connection().fError.c_str());
	}).detach();
	return id;
}


namespace {

// a fetch going on or done: kept until HostMailFetchEnd, as what it has is
// pointed at
struct FetchJob
{
	int						fState = 0;
	size_t					fLeft = 0;
	std::string				fError;
	std::string				fFingerprint;
	std::vector<Fetched>	fMessages;
	std::atomic<bool>		fStop { false };	// HostMailFetchStop
};

std::map<int, std::shared_ptr<FetchJob>>	gFetches;		// (under gJobsLock)

}	// namespace


int
HostMailFetch(const HostMailAccount* account, const char* known, int most)
{
	if (account == NULL || most <= 0)
		return 0;
	HostSocketsInit();
	std::vector<std::string> had;
	std::string one;
	for (const char* p = known != NULL ? known : ""; ; p++)
	{
		if (*p != 0 && *p != '\n')
		{
			one += *p;
			continue;
		}
		if (!one.empty())
			had.push_back(one);
		one.clear();
		if (*p == 0)
			break;
	}
	std::shared_ptr<FetchJob> job = std::make_shared<FetchJob>();
	int id;
	{
		std::lock_guard<std::mutex> lock(gJobsLock);
		id = gNextJob++;
		gFetches[id] = job;
	}
	HostMailAccount copy = *account;
	fprintf(stderr, "[host] mail: receiving from %s port %d (%s)\n", copy.fIMAP.fHost, copy.fIMAP.fPort, SecurityName(copy.fIMAP.fSecurity));
	std::thread([job, copy, had, most]()
	{
		IncomingSession session(copy, &job->fStop);
		std::vector<Fetched> messages;
		size_t left = 0;
		bool ok = session.Fetch(had, (size_t) most, messages, &left);
		const MailConnection& conn = session.Connection();
		if (ok)
			fprintf(stderr, "[host] mail: %d new message(s) from %s, %d left there\n", (int) messages.size(), copy.fIMAP.fHost, (int) left);
		else
			fprintf(stderr, "[host] mail: receiving failed: %s\n", conn.fError.c_str());
		std::lock_guard<std::mutex> lock(gJobsLock);
		job->fMessages = std::move(messages);
		job->fLeft = left;
		job->fError = ok ? "" : conn.fError.empty() ? "the mail could not be received" : conn.fError;
		job->fFingerprint = conn.fUntrusted ? conn.fFingerprint : "";
		job->fState = ok ? 1 : -1;
	}).detach();
	return id;
}


int
HostMailFetchState(int id, int* count, int* left, char* error, size_t errorSize, char* fingerprint, size_t fingerprintSize)
{
	std::lock_guard<std::mutex> lock(gJobsLock);
	auto found = gFetches.find(id);
	int state = found == gFetches.end() ? -1 : found->second->fState;
	bool ended = found != gFetches.end() && state != 0;
	if (count != NULL)
		*count = ended ? (int) found->second->fMessages.size() : 0;
	if (left != NULL)
		*left = ended ? (int) found->second->fLeft : 0;
	if (error != NULL && errorSize > 0)
		snprintf(error, errorSize, "%s", ended ? found->second->fError.c_str() : state < 0 ? "no such fetch" : "");
	if (fingerprint != NULL && fingerprintSize > 0)
		snprintf(fingerprint, fingerprintSize, "%s", ended ? found->second->fFingerprint.c_str() : "");
	return state;
}


void
HostMailFetchStop(int id)
{
	std::lock_guard<std::mutex> lock(gJobsLock);
	auto found = gFetches.find(id);
	if (found != gFetches.end())
		found->second->fStop = true;
}


int
HostMailFetched(int id, int index, HostMailReceived* message)
{
	std::lock_guard<std::mutex> lock(gJobsLock);
	auto found = gFetches.find(id);
	if (found == gFetches.end() || found->second->fState == 0 || index < 0 || index >= (int) found->second->fMessages.size())
		return 0;
	const Fetched& one = found->second->fMessages[index];
	message->fId = one.fId.c_str();
	message->fFromName = one.fMessage.fFromName.c_str();
	message->fFromAddress = one.fMessage.fFromAddress.c_str();
	message->fTo = one.fMessage.fTo.c_str();
	message->fCc = one.fMessage.fCc.c_str();
	message->fSubject = one.fMessage.fSubject.c_str();
	message->fText = one.fMessage.fText.c_str();
	message->fAttachments = one.fAttachments.c_str();
	message->fWhen = one.fMessage.fWhen;
	message->fCut = one.fMessage.fTextCut ? 1 : 0;
	return 1;
}


void
HostMailFetchEnd(int id)
{
	std::lock_guard<std::mutex> lock(gJobsLock);
	auto found = gFetches.find(id);
	// (one still going finishes by itself, its answer dropped)
	if (found != gFetches.end())
		gFetches.erase(found);
}


int
HostMailCheckState(int id, char* error, size_t errorSize, char* fingerprint, size_t fingerprintSize)
{
	return JobState(id, error, errorSize, fingerprint, fingerprintSize);
}


size_t
HostMailBase64(const unsigned char* data, size_t size, char* out, size_t outSize)
{
	std::string s = Base64(std::string((const char*) data, size));
	if (s.size() + 1 > outSize)
		return 0;
	memcpy(out, s.c_str(), s.size() + 1);
	return s.size();
}


size_t
HostMailQuotedPrintable(const char* text, char* out, size_t outSize)
{
	std::string s = QuotedPrintable(text != NULL ? text : "");
	if (s.size() + 1 > outSize)
		return 0;
	memcpy(out, s.c_str(), s.size() + 1);
	return s.size();
}


size_t
HostMailCramMD5(const char* user, const char* password, const char* challenge, char* out, size_t outSize)
{
	std::string answer = std::string(user) + " " + HMACMD5Hex(password, challenge);
	if (answer.size() + 1 > outSize)
		return 0;
	memcpy(out, answer.c_str(), answer.size() + 1);
	return answer.size();
}
