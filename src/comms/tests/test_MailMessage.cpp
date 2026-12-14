/*
	File:		comms/tests/test_MailMessage.cpp

	Contains:	Received mail read (comms/host/mail/MailMessage.h): names and
				subjects in RFC 2047 words, dates and zones, plain text in its
				encodings and charsets, flowed text, HTML, the parts of a
				multipart, attachments named, and messages badly made, cut
				short anywhere or nested without end.
*/

#include "MailMessage.h"
#include <stdio.h>

static int	gFailed = 0;

static void
Same(const char* what, const std::string& got, const std::string& want)
{
	if (got != want)
	{
		printf("%s: \"%s\", not \"%s\"\n", what, got.c_str(), want.c_str());
		gFailed++;
	}
}

#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); gFailed++; } } while (0)


int
main()
{
	// headers: folded, encoded, a character split over two words
	Same("a word", MailDecodeWords("=?UTF-8?B?Q2Fmw6k=?= at noon"), "Caf\xC3\xA9 at noon");
	Same("Q and an underscore", MailDecodeWords("=?iso-8859-1?q?Caf=E9_au_lait?="), "Caf\xC3\xA9 au lait");
	Same("two words", MailDecodeWords("=?utf-8?Q?Caf=C3?= =?utf-8?Q?=A9?="), "Caf\xC3\xA9");
	Same("not a word", MailDecodeWords("1 =? 2"), "1 =? 2");
	Same("a word not ended", MailDecodeWords("=?utf-8?Q?abc"), "=?utf-8?Q?abc");

	CHECK(MailDate("Thu, 01 Jan 1970 00:00:00 +0000") == 0);
	CHECK(MailDate("Sat, 12 Dec 2026 09:30:00 -0500") == 1797085800LL);
	CHECK(MailDate("12 Dec 2026 14:30 GMT") == 1797085800LL);
	CHECK(MailDate("Sat, 12 Dec 2026 09:30:00 EST") == 1797085800LL);
	CHECK(MailDate("yesterday") == 0);
	CHECK(MailDate("Sat, 99 Dec 2026 09:30:00") == 0);

	Same("HTML", MailTextOfHTML("<html><head><title>no</title><style>p { x }</style></head><body><p>Hello&nbsp;<b>there</b> &amp; "
			"you</p><div>one<br>two</div><ul><li>a<li>b</ul><!-- hidden --><a title=\"a > b\" href='x'>link</a> 3 < 4</body>"),
		"Hello there & you\n\none\ntwo\n\n\xE2\x80\xA2 a\n\xE2\x80\xA2 b\n\nlink 3 < 4");

	MailMessage m = ParseMailMessage(
		"Received: from somewhere\r\n by somewhere else\r\n"
		"From: \"Ng, Alice\" <alice@example.com>\r\nTo: newton@example.com\r\n"
		"Subject: =?utf-8?Q?Lunch_=E2=80=93?=\r\n tomorrow\r\nDate: Sat, 12 Dec 2026 09:30:00 -0500\r\n"
		"Content-Type: text/plain; charset=iso-8859-1\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n"
		"Caf=E9 at =\r\nnoon?\r\n\r\n\r\n\r\nAlice\r\n");
	Same("from's name", m.fFromName, "Ng, Alice");
	Same("from's address", m.fFromAddress, "alice@example.com");
	Same("subject", m.fSubject, "Lunch \xE2\x80\x93 tomorrow");
	Same("text", m.fText, "Caf\xC3\xA9 at noon?\n\nAlice");
	CHECK(m.fWhen == 1797085800LL && m.fAttachments.empty() && !m.fTextCut);
	Same("an address alone", ParseMailMessage("From: bob@example.org\n\n").fFromAddress, "bob@example.org");
	Same("the old way", ParseMailMessage("From: bob@example.org (Bob)\n\n").fFromName, "Bob");

	// plain text before HTML; an attachment named, its content not shown
	std::string multi =
		"From: a@b.c\r\nContent-Type: multipart/mixed; boundary=\"out er\"\r\n\r\nnot shown\r\n--out er\r\n"
		"Content-Type: multipart/alternative; boundary=in\r\n\r\n--in\r\nContent-Type: text/plain; charset=\"utf-8\"; format=flowed\r\n\r\n"
		"A long line \r\ngoes on.\r\n> quoted \r\n> text\r\n--in\r\nContent-Type: text/html\r\n\r\n<p>HTML</p>\r\n--in--\r\n"
		"--out er\r\nContent-Type: application/pdf; name=\"x.pdf\"\r\nContent-Disposition: attachment;\r\n filename*=utf-8''caf%C3%A9.pdf\r\n"
		"Content-Transfer-Encoding: base64\r\n\r\nQUJD\r\n--out er\r\nContent-Type: image/png\r\n\r\nxx\r\n--out er--\r\nafter\r\n";
	m = ParseMailMessage(multi);
	Same("the plain part", m.fText, "A long line goes on.\n> quoted text");
	CHECK(m.fAttachments.size() == 2);
	if (m.fAttachments.size() == 2)
	{
		Same("an attachment", m.fAttachments[0], "caf\xC3\xA9.pdf");
		Same("one without a name", m.fAttachments[1], "image/png");
	}
	Same("HTML alone", ParseMailMessage("Content-Type: text/html; charset=utf-8\nContent-Transfer-Encoding: base64\n\nPGI+SGk8L2I+IDxpPmFsbDwvaT4=\n").fText, "Hi all");
	Same("controls dropped", ParseMailMessage("Subject: a\x01\x1b" "b\n\nx\x07y\xE2\x80\xAEz").fText, "xyz");
	Same("Windows quotes", ParseMailMessage("Content-Type: text/plain; charset=windows-1252\n\n\x93hi\x94").fText, "\xE2\x80\x9Chi\xE2\x80\x9D");

	// too long: cut at a word
	m = ParseMailMessage("\nfour four four four", 12);
	Same("cut", m.fText, "four four");
	CHECK(m.fTextCut);

	// cut short anywhere it gives something and does not crash
	for (size_t n = 0; n <= multi.size(); n++)
		ParseMailMessage(multi.substr(0, n));
	// parts in parts without end
	std::string deep;
	for (int i = 0; i < 2000; i++)
		deep += "Content-Type: multipart/mixed; boundary=b" + std::to_string(i) + "\n\n--b" + std::to_string(i) + "\n";
	ParseMailMessage(deep + "\ntext");
	ParseMailMessage(std::string(300000, '<'));
	ParseMailMessage("Content-Type: text/html\n\n" + std::string(200000, '<') + std::string(800000, '&'));
	// every byte, in every place a byte can be
	for (int c = 0; c < 256; c++)
		ParseMailMessage("From: " + std::string(3, (char) c) + "\nSubject: =?" + std::string(2, (char) c) + "?B?" + (char) c + "?=\nContent-Type: text/html; charset="
			+ (char) c + "\n\n<" + (char) c + "&#" + (char) c + ";" + (char) c);

	if (gFailed)
	{
		printf("test_MailMessage: %d FAILED\n", gFailed);
		return 1;
	}
	printf("test_MailMessage: all passed\n");
	return 0;
}
