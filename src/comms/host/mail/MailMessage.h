/*
	File:		comms/host/mail/MailMessage.h

	Contains:	A message as a mail server hands it over (RFC 5322 and
				MIME, RFC 2045-2047, 2231, 3676) made into what the Newton's
				In Box shows: who it is from, its subject, when it was sent,
				its text, and the names of what is attached.

				The text is the first readable kind of each part: plain text
				before HTML, HTML with its tags taken out, attachments only
				named.  Everything comes out as UTF-8 with no control
				characters but \n.

				What comes in is anybody's: nothing in it is trusted.  The
				depth of parts in parts, the number of them and the length of
				what comes out are limited, and a message cut short or badly
				made gives what could be read of it.

				No network and no Newton in it, so that it is tested alone
				(comms/tests/test_MailMessage.cpp).

	Host only (DEVIATION, host addition).
*/

#ifndef __MAILMESSAGE_H
#define __MAILMESSAGE_H

#include <string>
#include <vector>

struct MailMessage
{
	std::string					fFromName;			// "" when only the address is given
	std::string					fFromAddress;
	std::string					fTo;				// as written, for the reader
	std::string					fCc;
	std::string					fSubject;
	long long					fWhen = 0;			// seconds since 1970 UTC; 0 when it does not say
	std::string					fText;
	std::vector<std::string>	fAttachments;		// their names ("image/png" for one without)
	bool						fTextCut = false;	// there was more text than `maxText`
};

// the longest text kept, in characters: what one Notepad paragraph and a
// soup entry hold comfortably
const size_t	kMailMaxText = 8000;

MailMessage		ParseMailMessage(const std::string& raw, size_t maxText = kMailMaxText);

// For the tests: a header's RFC 2047 words, and HTML as text
std::string		MailDecodeWords(const std::string& header);
std::string		MailTextOfHTML(const std::string& html);
// "Sat, 12 Dec 2026 09:30:00 -0500" ==> seconds since 1970 UTC, 0 for none
long long		MailDate(const std::string& text);

#endif	/* __MAILMESSAGE_H */
