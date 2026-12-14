/*
	File:		comms/host/mail/MailMessage.cpp

	Contains:	A received message read (MailMessage.h).

	Host only.
*/

#include "MailMessage.h"

#include <map>
#include <utility>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

const int		kMaxDepth = 8;				// parts in parts
const int		kMaxParts = 100;			// parts in all
const size_t	kMaxHeader = 2000;			// a header's value kept, in bytes
const size_t	kMaxAttachments = 20;		// named, at most
const size_t	kMaxDecoded = 1 << 20;		// a part's text decoded, at most


std::string
Lower(std::string s)
{
	for (char& c : s)
		c = (char) tolower((unsigned char) c);
	return s;
}


std::string
Trim(const std::string& s)
{
	size_t from = s.find_first_not_of(" \t\r\n");
	if (from == std::string::npos)
		return "";
	return s.substr(from, s.find_last_not_of(" \t\r\n") - from + 1);
}


void
PutUTF8(std::string& out, unsigned long c)
{
	if (c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF))
		c = 0xFFFD;
	if (c < 0x80)
		out += (char) c;
	else if (c < 0x800)
	{
		out += (char) (0xC0 | (c >> 6));
		out += (char) (0x80 | (c & 0x3F));
	}
	else if (c < 0x10000)
	{
		out += (char) (0xE0 | (c >> 12));
		out += (char) (0x80 | ((c >> 6) & 0x3F));
		out += (char) (0x80 | (c & 0x3F));
	}
	else
	{
		out += (char) (0xF0 | (c >> 18));
		out += (char) (0x80 | ((c >> 12) & 0x3F));
		out += (char) (0x80 | ((c >> 6) & 0x3F));
		out += (char) (0x80 | (c & 0x3F));
	}
}


// the character at `i` of UTF-8 text, `i` moved past it; a byte that is
// none is answered as U+FFFD
unsigned long
GetUTF8(const std::string& s, size_t& i)
{
	unsigned char c = (unsigned char) s[i++];
	if (c < 0x80)
		return c;
	int more = c >= 0xF0 && c < 0xF5 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
	if (more == 0)
		return 0xFFFD;
	unsigned long v = c & (0x3F >> more);
	size_t at = i;
	for (int k = 0; k < more; k++, at++)
	{
		if (at >= s.size() || ((unsigned char) s[at] & 0xC0) != 0x80)
			return 0xFFFD;
		v = (v << 6) | ((unsigned char) s[at] & 0x3F);
	}
	if ((more == 2 && v < 0x800) || (more == 3 && v < 0x10000))
		return 0xFFFD;
	i = at;
	return v;
}


// text in `charset` as UTF-8.  A charset not known is taken as Latin 1
// where the text is not UTF-8 already.
std::string
ToUTF8(const std::string& text, const std::string& charset)
{
	// Windows-1252's 0x80 to 0x9F (Latin 1 names controls there that no
	// message means)
	static const unsigned short kWindows[32] = {
		0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD,
		0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178 };
	std::string name = Lower(Trim(charset));
	std::string out;
	bool utf8 = name == "utf-8" || name == "utf8";
	if (!utf8 && name != "iso-8859-1" && name != "iso-8859-15" && name != "windows-1252" && name != "cp1252")
	{
		// (us-ascii, none given or one not known: UTF-8 if it is that all through)
		utf8 = true;
		for (size_t i = 0; i < text.size() && utf8; )
			utf8 = GetUTF8(text, i) != 0xFFFD;
	}
	for (size_t i = 0; i < text.size(); )
	{
		if (utf8)
			PutUTF8(out, GetUTF8(text, i));
		else
		{
			unsigned char c = (unsigned char) text[i++];
			PutUTF8(out, name == "iso-8859-15" && c == 0xA4 ? 0x20AC : c >= 0x80 && c < 0xA0 ? kWindows[c - 0x80] : c);
		}
	}
	return out;
}


std::string
DecodeBase64(const std::string& text)
{
	std::string out;
	unsigned v = 0;
	int bits = 0;
	for (char c : text)
	{
		int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
			  : c == '+' ? 62 : c == '/' ? 63 : -1;
		if (c == '=')
			break;
		if (d < 0)
			continue;
		v = ((v << 6) | (unsigned) d) & 0xFFFFFF;
		bits += 6;
		if (bits >= 8)
		{
			bits -= 8;
			out += (char) ((v >> bits) & 0xFF);
		}
	}
	return out;
}


int
HexDigit(char c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}


// quoted-printable: `word` for a header's (an underscore is a space),
// else a body's (a line ending in = goes on in the next)
std::string
DecodeQuoted(const std::string& text, bool word)
{
	std::string out;
	for (size_t i = 0; i < text.size(); i++)
	{
		char c = text[i];
		if (word && c == '_')
			out += ' ';
		else if (c != '=')
			out += c;
		else if (i + 2 < text.size() && HexDigit(text[i + 1]) >= 0 && HexDigit(text[i + 2]) >= 0)
		{
			out += (char) (HexDigit(text[i + 1]) * 16 + HexDigit(text[i + 2]));
			i += 2;
		}
		else if (!word)
		{
			size_t at = i + 1;
			while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '\r'))
				at++;
			if (at >= text.size() || text[at] == '\n')
				i = at;
			else
				out += c;
		}
		else
			out += c;
	}
	return out;
}


// a header's value cleaned for showing: one line, no controls
std::string
OneLineText(const std::string& s)
{
	std::string out;
	for (char c : s)
	{
		if ((unsigned char) c < 0x20 || c == 0x7F)
			c = ' ';
		if (c == ' ' && (out.empty() || out.back() == ' '))
			continue;
		out += c;
	}
	while (!out.empty() && out.back() == ' ')
		out.pop_back();
	return out;
}


typedef std::vector<std::pair<std::string, std::string>> Headers;	// the names in lower case

// the headers at the start of raw[from, to), unfolded; ==> where the body
// starts
size_t
ReadHeaders(const std::string& raw, size_t from, size_t to, Headers& headers)
{
	while (from < to)
	{
		size_t end = raw.find('\n', from);
		if (end == std::string::npos || end > to)
			end = to;
		std::string line = raw.substr(from, end - from);
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		from = end < to ? end + 1 : to;
		if (line.empty())
			break;
		if ((line[0] == ' ' || line[0] == '\t') && !headers.empty())
		{
			if (headers.back().second.size() < kMaxHeader)
				headers.back().second += " " + Trim(line.substr(0, kMaxHeader));
			continue;
		}
		size_t colon = line.find(':');
		if (colon != std::string::npos && headers.size() < 500)
			headers.emplace_back(Lower(Trim(line.substr(0, colon))), Trim(line.substr(colon + 1, kMaxHeader)));
	}
	return from;
}


std::string
Header(const Headers& headers, const char* name)
{
	for (const auto& h : headers)
		if (h.first == name)
			return h.second;
	return "";
}


// a parameter of Content-Type or Content-Disposition (`name` in lower
// case): quoted or not, and RFC 2231's name*=utf-8''... and name*0=
std::string
Parameter(const std::string& value, const std::string& name)
{
	std::map<std::string, std::string> all;
	size_t i = value.find(';');
	while (i != std::string::npos && i < value.size() && all.size() < 50)
	{
		i++;
		size_t equals = value.find_first_of("=;", i);
		if (equals == std::string::npos)
			break;
		if (value[equals] == ';')
		{
			i = equals;
			continue;
		}
		std::string key = Lower(Trim(value.substr(i, equals - i)));
		i = equals + 1;
		while (i < value.size() && (value[i] == ' ' || value[i] == '\t'))
			i++;
		std::string v;
		if (i < value.size() && value[i] == '"')
		{
			for (i++; i < value.size() && value[i] != '"'; i++)
			{
				if (value[i] == '\\' && i + 1 < value.size())
					i++;
				v += value[i];
			}
			i = value.find(';', i);
		}
		else
		{
			size_t end = value.find(';', i);
			v = Trim(value.substr(i, end == std::string::npos ? end : end - i));
			i = end;
		}
		all.emplace(key, v);
	}
	auto plain = all.find(name);
	if (plain != all.end())
		return plain->second;
	std::string joined, charset;
	bool found = false;
	for (int n = -1; n < 20; n++)
	{
		std::string key = n < 0 ? name : name + "*" + std::to_string(n);
		bool encoded = true;
		auto at = all.find(key + "*");
		if (at == all.end())
		{
			encoded = false;
			at = all.find(key);
		}
		if (at == all.end())
		{
			if (n < 0)
				continue;
			break;
		}
		std::string v = at->second;
		if (encoded)
		{
			if (!found)
			{
				size_t quote = v.find('\'');
				size_t second = quote == std::string::npos ? quote : v.find('\'', quote + 1);
				if (second != std::string::npos)
				{
					charset = v.substr(0, quote);
					v = v.substr(second + 1);
				}
			}
			std::string bytes;
			for (size_t k = 0; k < v.size(); k++)
				if (v[k] == '%' && k + 2 < v.size() && HexDigit(v[k + 1]) >= 0 && HexDigit(v[k + 2]) >= 0)
				{
					bytes += (char) (HexDigit(v[k + 1]) * 16 + HexDigit(v[k + 2]));
					k += 2;
				}
				else
					bytes += v[k];
			v = bytes;
		}
		joined += v;
		found = true;
		if (n < 0)
			break;
	}
	return found ? ToUTF8(joined, charset) : "";
}


// text's lines ending \n, its controls gone, its trailing blanks and its
// runs of more than two empty lines too
std::string
CleanText(const std::string& text)
{
	std::string out;
	int empty = 0;
	size_t i = 0;
	std::string line;
	auto flush = [&]()
	{
		while (!line.empty() && (line.back() == ' ' || line.back() == '\t'))
			line.pop_back();
		empty = line.empty() ? empty + 1 : 0;
		if (empty <= 1 && !(out.empty() && line.empty()))
			out += line + "\n";
		line.clear();
	};
	while (i < text.size())
	{
		unsigned long c = GetUTF8(text, i);
		if (c == '\n')
			flush();
		else if (c == '\t' || c == 0xA0)
			line += ' ';
		// (no controls, nor the characters that show as nothing or turn the
		// line round: zero-width ones, the byte order mark, soft hyphens)
		else if (c >= 0x20 && !(c >= 0x7F && c < 0xA0) && c != 0xAD && !(c >= 0x200B && c <= 0x200F)
				&& !(c >= 0x202A && c <= 0x202E) && !(c >= 0x2060 && c <= 0x2069) && c != 0xFEFF && c != 0x034F)
			PutUTF8(line, c);
	}
	flush();
	while (!out.empty() && out.back() == '\n')
		out.pop_back();
	return out;
}


// format=flowed (RFC 3676): a line ending in a space goes on in the next.
// `delSp`: that space is not part of the text.
std::string
Unflowed(const std::string& text, bool delSp)
{
	std::string out;
	size_t i = 0;
	int lastDepth = -1;			// the quoting of a line left open, -1 none
	while (i < text.size())
	{
		size_t end = text.find('\n', i);
		if (end == std::string::npos)
			end = text.size();
		std::string line = text.substr(i, end - i);
		i = end + 1;
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		int depth = 0;
		while ((size_t) depth < line.size() && line[depth] == '>')
			depth++;
		std::string body = line.substr(depth);
		if (!body.empty() && body[0] == ' ')
			body.erase(0, 1);		// (space-stuffing)
		bool signature = body == "-- ";
		bool open = !signature && !body.empty() && body.back() == ' ';
		if (lastDepth >= 0 && (lastDepth != depth || signature))
			out += "\n";
		if (lastDepth != depth || signature)
			out += std::string(depth, '>') + (depth > 0 ? " " : "");
		if (open && delSp)
			body.pop_back();
		out += body;
		if (!open)
			out += "\n";
		lastDepth = open ? depth : -1;
	}
	return out;
}


/*------------------------------------------------------------------------------
	The parts
------------------------------------------------------------------------------*/

struct Reading
{
	const std::string&	fRaw;
	MailMessage&		fMessage;
	int					fParts = 0;
};


std::string
DecodedBody(const Headers& headers, const std::string& body)
{
	std::string how = Lower(Trim(Header(headers, "content-transfer-encoding")));
	std::string in = body.substr(0, kMaxDecoded);
	if (how == "base64")
		return DecodeBase64(in);
	if (how == "quoted-printable")
		return DecodeQuoted(in, false);
	return in;
}


// the part in raw[from, to), its headers first: its text ("" for none), and
// what is attached put on the message
std::string
PartText(Reading& r, size_t from, size_t to, int depth, const Headers* given)
{
	if (++r.fParts > kMaxParts || depth > kMaxDepth)
		return "";
	Headers own;
	size_t start = given != nullptr ? from : ReadHeaders(r.fRaw, from, to, own);
	const Headers& headers = given != nullptr ? *given : own;
	std::string type = Header(headers, "content-type");
	std::string kind = Lower(Trim(type.substr(0, type.find(';'))));
	if (kind.find('/') == std::string::npos)
		kind = "text/plain";

	if (kind.compare(0, 10, "multipart/") == 0)
	{
		std::string boundary = Parameter(type, "boundary");
		if (boundary.empty())
			return "";
		// where each part is: between lines that are --boundary
		std::string mark = "--" + boundary;
		std::vector<std::pair<size_t, size_t>> parts;
		size_t open = std::string::npos;
		for (size_t line = start; line < to && parts.size() < (size_t) kMaxParts; )
		{
			size_t end = r.fRaw.find('\n', line);
			if (end == std::string::npos || end > to)
				end = to;
			if (r.fRaw.compare(line, mark.size(), mark) == 0)
			{
				if (open != std::string::npos)
					parts.emplace_back(open, line);
				open = end < to ? end + 1 : to;
				if (r.fRaw.compare(line + mark.size(), 2, "--") == 0)
				{
					open = std::string::npos;
					break;
				}
			}
			line = end + 1;
		}
		if (open != std::string::npos)
			parts.emplace_back(open, to);		// (cut short: the last one as far as it goes)

		if (kind == "multipart/alternative")
		{
			// the same thing several ways: plain text if there is any, else
			// the last that can be read
			std::string best;
			for (const auto& p : parts)
			{
				Headers sub;
				ReadHeaders(r.fRaw, p.first, p.second, sub);
				std::string text = PartText(r, p.first, p.second, depth + 1, nullptr);
				if (text.find_first_not_of(" \n") == std::string::npos)
					continue;
				best = text;
				std::string subType = Lower(Header(sub, "content-type"));
				if (subType.empty() || subType.compare(0, 10, "text/plain") == 0)
					break;
			}
			return best;
		}
		std::string all;
		for (const auto& p : parts)
		{
			std::string text = PartText(r, p.first, p.second, depth + 1, nullptr);
			if (!text.empty())
				all += (all.empty() ? "" : "\n\n") + text;
		}
		return all;
	}

	std::string disposition = Header(headers, "content-disposition");
	std::string name = Parameter(disposition, "filename");
	if (name.empty())
		name = Parameter(type, "name");
	bool attached = Lower(Trim(disposition.substr(0, disposition.find(';')))) == "attachment";
	if (attached || (kind != "text/plain" && kind != "text/html"))
	{
		if (r.fMessage.fAttachments.size() < kMaxAttachments)
			r.fMessage.fAttachments.push_back(name.empty() ? OneLineText(kind).substr(0, 60) : OneLineText(MailDecodeWords(name)));
		return "";
	}
	std::string text = ToUTF8(DecodedBody(headers, r.fRaw.substr(start, to - start)), Parameter(type, "charset"));
	if (kind == "text/html")
		return CleanText(MailTextOfHTML(text));
	if (Lower(Parameter(type, "format")) == "flowed")
		text = Unflowed(text, Lower(Parameter(type, "delsp")) == "yes");
	return CleanText(text);
}


// From's first mailbox: "Alice Ng" <alice@example.com>, alice@example.com
// (Alice Ng), or the address alone
void
ReadMailbox(const std::string& header, std::string& name, std::string& address)
{
	std::string plain, comment, angle;
	bool quoted = false, inAngle = false;
	int comments = 0;
	for (size_t i = 0; i < header.size(); i++)
	{
		char c = header[i];
		if (c == '\\' && (quoted || comments > 0) && i + 1 < header.size())
			c = header[++i];
		else if (c == '"' && comments == 0)
		{
			quoted = !quoted;
			continue;
		}
		else if (!quoted && c == '(')
		{
			if (comments++ == 0)
				continue;
		}
		else if (!quoted && c == ')' && comments > 0)
		{
			if (--comments == 0)
				continue;
		}
		else if (!quoted && comments == 0 && c == '<')
		{
			inAngle = true;
			angle.clear();
			continue;
		}
		else if (!quoted && comments == 0 && c == '>')
		{
			inAngle = false;
			continue;
		}
		else if (!quoted && comments == 0 && c == ',' && !inAngle)
			break;
		(comments > 0 ? comment : inAngle ? angle : plain) += c;
	}
	plain = OneLineText(MailDecodeWords(plain));
	if (!angle.empty())
	{
		address = OneLineText(angle);
		name = plain;
	}
	else
	{
		address = plain;
		name = OneLineText(MailDecodeWords(comment));
	}
	if (name == address)
		name.clear();
}


// `text` cut to `most` characters, at a word's end where there is one near
bool
CutText(std::string& text, size_t most)
{
	size_t count = 0, i = 0;
	while (i < text.size() && count < most)
	{
		GetUTF8(text, i);
		count++;
	}
	if (i >= text.size())
		return false;
	size_t space = text.find_last_of(" \n", i);
	if (space != std::string::npos && space + 200 > i)
		i = space;
	text.erase(i);
	return true;
}

}	// namespace


/*------------------------------------------------------------------------------
	The interface
------------------------------------------------------------------------------*/

std::string
MailDecodeWords(const std::string& header)
{
	std::string out, bytes, bytesCharset;
	auto flush = [&]()
	{
		if (!bytes.empty())
			out += ToUTF8(bytes, bytesCharset);
		bytes.clear();
	};
	size_t i = 0;
	std::string plain;				// what is not a word, since the last one
	bool afterWord = false;
	while (i < header.size())
	{
		if (header[i] == '=' && i + 1 < header.size() && header[i + 1] == '?')
		{
			// =?charset?B or Q?text?=
			size_t q1 = header.find('?', i + 2);
			size_t q2 = q1 == std::string::npos ? q1 : header.find('?', q1 + 1);
			size_t end = q2 == std::string::npos ? q2 : header.find("?=", q2 + 1);
			if (end != std::string::npos && q2 == q1 + 2)
			{
				std::string charset = header.substr(i + 2, q1 - i - 2);
				charset = charset.substr(0, charset.find('*'));		// (a language: RFC 2231)
				char how = (char) toupper((unsigned char) header[q1 + 1]);
				std::string text = header.substr(q2 + 1, end - q2 - 1);
				if (how == 'B' || how == 'Q')
				{
					// (blanks between two words are not part of the text, and a
					// character may be split over them)
					bool blank = plain.find_first_not_of(" \t") == std::string::npos;
					if (!(afterWord && blank))
					{
						flush();
						out += ToUTF8(plain, "");
					}
					else if (Lower(charset) != Lower(bytesCharset))
						flush();
					plain.clear();
					bytesCharset = charset;
					bytes += how == 'B' ? DecodeBase64(text) : DecodeQuoted(text, true);
					afterWord = true;
					i = end + 2;
					continue;
				}
			}
		}
		plain += header[i++];
	}
	flush();
	return out + ToUTF8(plain, "");
}


std::string
MailTextOfHTML(const std::string& html)
{
	static const struct { const char* name; unsigned short code; } kEntities[] = {
		{ "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", ' ' },
		{ "copy", 0xA9 }, { "reg", 0xAE }, { "trade", 0x2122 }, { "hellip", 0x2026 }, { "mdash", 0x2014 }, { "ndash", 0x2013 },
		{ "lsquo", 0x2018 }, { "rsquo", 0x2019 }, { "ldquo", 0x201C }, { "rdquo", 0x201D }, { "bull", 0x2022 }, { "middot", 0xB7 },
		{ "euro", 0x20AC }, { "pound", 0xA3 }, { "yen", 0xA5 }, { "cent", 0xA2 }, { "deg", 0xB0 }, { "laquo", 0xAB }, { "raquo", 0xBB },
		{ "eacute", 0xE9 }, { "egrave", 0xE8 }, { "agrave", 0xE0 }, { "aacute", 0xE1 }, { "ccedil", 0xE7 }, { "ntilde", 0xF1 },
		{ "ouml", 0xF6 }, { "uuml", 0xFC }, { "auml", 0xE4 }, { "Ouml", 0xD6 }, { "Uuml", 0xDC }, { "Auml", 0xC4 }, { "szlig", 0xDF },
		{ "oacute", 0xF3 }, { "iacute", 0xED }, { "uacute", 0xFA }, { "zwnj", 0x200C }, { "shy", 0xAD }, { "times", 0xD7 } };
	std::string out;
	// lines asked for before the next character; a blank asked for
	int lines = 0;
	bool blank = false;
	auto put = [&](unsigned long c)
	{
		if (out.empty())
			lines = 0;
		if (lines > 0)
			out += std::string(lines, '\n');
		else if (blank && !out.empty() && out.back() != '\n')
			out += ' ';
		lines = 0;
		blank = false;
		PutUTF8(out, c);
	};
	size_t i = 0;
	while (i < html.size())
	{
		char c = html[i];
		if (c == '<' && i + 1 < html.size() && (isalpha((unsigned char) html[i + 1]) || strchr("/!?", html[i + 1]) != nullptr))
		{
			if (html.compare(i, 4, "<!--") == 0)
			{
				size_t end = html.find("-->", i + 4);
				i = end == std::string::npos ? html.size() : end + 3;
				continue;
			}
			bool closing = html[i + 1] == '/';
			size_t at = i + (closing ? 2 : 1);
			std::string tag;
			while (at < html.size() && isalnum((unsigned char) html[at]) && tag.size() < 12)
				tag += (char) tolower((unsigned char) html[at++]);
			// (to the tag's end: a > inside quotes is not it)
			char quote = 0;
			while (at < html.size() && (quote != 0 || html[at] != '>'))
			{
				if (quote != 0)
					quote = html[at] == quote ? 0 : quote;
				else if ((html[at] == '"' || html[at] == '\'') && html[at - 1] == '=')
					quote = html[at];
				at++;
			}
			i = at < html.size() ? at + 1 : at;
			if (!closing && (tag == "script" || tag == "style" || tag == "head" || tag == "title"))
			{
				// nothing in these is for reading
				size_t end = i;
				for (; end < html.size(); end++)
					if (html[end] == '<' && end + 1 < html.size() && html[end + 1] == '/'
					 && Lower(html.substr(end + 2, tag.size())) == tag)
						break;
				i = end;
			}
			else if (tag == "br")
				lines = lines < 2 ? lines + 1 : 2;
			else if (tag == "p" || tag == "blockquote" || tag == "table" || tag == "ul" || tag == "ol" || tag == "hr"
				  || (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6'))
				lines = 2;
			else if (tag == "div" || tag == "tr" || tag == "li" || tag == "dt" || tag == "dd" || tag == "pre")
			{
				lines = lines < 1 ? 1 : lines;
				if (tag == "li" && !closing)
				{
					put(0x2022);
					blank = true;
				}
			}
			else if (tag == "td" || tag == "th")
				blank = true;
			continue;
		}
		if (c == '&')
		{
			// (looked for no further than an entity is long)
			size_t end = i + 1;
			while (end < html.size() && end - i <= 10 && html[end] != ';')
				end++;
			if (end < html.size() && html[end] == ';')
			{
				std::string name = html.substr(i + 1, end - i - 1);
				unsigned long code = 0;
				if (name.size() > 1 && name[0] == '#')
					code = name[1] == 'x' || name[1] == 'X' ? strtoul(name.c_str() + 2, nullptr, 16) : strtoul(name.c_str() + 1, nullptr, 10);
				else
					for (const auto& e : kEntities)
						if (name == e.name)
							code = e.code;
				if (code != 0)
				{
					i = end + 1;
					if (code == ' ' || code == 0xA0)
						blank = true;
					else
						put(code);
					continue;
				}
			}
		}
		if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
		{
			blank = true;
			i++;
			continue;
		}
		put(GetUTF8(html, i));
	}
	return out;
}


long long
MailDate(const std::string& text)
{
	static const char kMonths[] = "janfebmaraprmayjunjulaugsepoctnovdec";
	std::string s = text;
	size_t comma = s.find(',');
	if (comma != std::string::npos)
		s = s.substr(comma + 1);
	int day = 0, year = 0, hour = 0, minute = 0, second = 0;
	char month[8] = "", zone[8] = "";
	int got = sscanf(s.c_str(), " %d %3s %d %d:%d:%d %7s", &day, month, &year, &hour, &minute, &second, zone);
	if (got == 5)
		got = sscanf(s.c_str(), " %d %3s %d %d:%d %7s", &day, month, &year, &hour, &minute, zone);
	if (got < 5 || strlen(month) != 3)
		return 0;
	const char* at = strstr(kMonths, Lower(month).c_str());
	if (at == nullptr || (at - kMonths) % 3 != 0)
		return 0;
	int m = (int) (at - kMonths) / 3 + 1;
	if (year < 50)
		year += 2000;
	else if (year < 1000)
		year += 1900;
	if (day < 1 || day > 31 || year < 1970 || year > 9999 || hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 60)
		return 0;
	// the days since 1970 (the civil calendar's, from March)
	long long y = m <= 2 ? year - 1 : year;
	long long era = y / 400, yoe = y - era * 400;
	long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + day - 1;
	long long days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
	long long when = days * 86400 + hour * 3600LL + minute * 60 + second;
	int offset = 0;
	if ((zone[0] == '+' || zone[0] == '-') && strlen(zone) >= 5)
	{
		int hhmm = atoi(zone + 1);
		offset = (hhmm / 100 * 60 + hhmm % 100) * (zone[0] == '-' ? -1 : 1);
	}
	else
	{
		static const struct { const char* name; int hours; } kZones[] = {
			{ "EST", -5 }, { "EDT", -4 }, { "CST", -6 }, { "CDT", -5 }, { "MST", -7 }, { "MDT", -6 }, { "PST", -8 }, { "PDT", -7 } };
		for (const auto& z : kZones)
			if (strcmp(zone, z.name) == 0)
				offset = z.hours * 60;
	}
	return when - offset * 60LL;
}


MailMessage
ParseMailMessage(const std::string& raw, size_t maxText)
{
	MailMessage message;
	Headers headers;
	size_t start = ReadHeaders(raw, 0, raw.size(), headers);
	ReadMailbox(Header(headers, "from"), message.fFromName, message.fFromAddress);
	message.fTo = OneLineText(MailDecodeWords(Header(headers, "to")));
	message.fCc = OneLineText(MailDecodeWords(Header(headers, "cc")));
	message.fSubject = OneLineText(MailDecodeWords(Header(headers, "subject")));
	message.fWhen = MailDate(Header(headers, "date"));
	Reading reading = { raw, message };
	message.fText = PartText(reading, start, raw.size(), 0, &headers);
	message.fTextCut = CutText(message.fText, maxText);
	// (the rest is shown in a line or two of the Newton's screen)
	CutText(message.fFromName, 100);
	CutText(message.fFromAddress, 250);
	CutText(message.fTo, 250);
	CutText(message.fCc, 250);
	CutText(message.fSubject, 250);
	for (std::string& name : message.fAttachments)
		CutText(name, 100);
	return message;
}
