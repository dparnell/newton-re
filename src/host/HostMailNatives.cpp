/*
	File:		host/HostMailNatives.cpp

	Contains:	The NewtonScript natives over the host's email engine
				(comms/host/mail/HostMail.h), and HostMailStart, which
				evaluates the Mail transport (comms/host/HostMail.ns) and
				registers it.  The engine speaks UTF-8; a NewtonScript
				string is UTF-16, turned here.

				HostMailAvailable()					whether this host has TLS
				HostMailKnownServers(address)		{smtpHost, smtpPort, smtpSecurity,
													 imapHost, imapPort} or nil
				HostMailSend(account, message)		a sending's id, or nil
				HostMailSendState(id)				'busy, 'sent, or why not (a string)
				HostMailSendWaiting(id)				whether it still waits for the server
				HostMailSendEnd()					no more to send: the connections ended
				HostMailSendStop()					stopped: what has not gone does not go
				HostMailCheck(account)				a check's id, or nil
				HostMailCheckIncoming(account)		the incoming server's: its id, or nil
				HostMailCheckState(id)				'busy, 'ok, or {error, fingerprint}

				HostMailFetch(account, known, most)	receiving started (known: the ids
													had already, an array of strings): its id, or nil
				HostMailFetchState(id)				'busy, or {ok, count, left, error, fingerprint}
				HostMailFetchStop(id)				stopped: what has come stays
				HostMailFetched(id, i)				{id, fromName, fromAddress, toLine, ccLine, subject,
													 text, attachments, age (minutes since it
													 was sent, or nil), cut}, or nil
				HostMailFetchEnd(id)				the fetch forgotten

				HostMailSealPassword(text)			the password sealed for the store: a binary
													of class 'sealedPassword, or nil
				HostMailOpenPassword(password)		a sealed one's text, or nil when it cannot
													be opened here; a string is itself
				HostStoreWipeDeleted()				what deleted entries left in the internal
													store's file blanked: how many bytes, or nil

				An account is a frame {address, name, user, password,
				smtpHost, smtpPort, smtpAuth ('password, 'none, 'md5, ...), smtpSecurity ('tls, 'starttls or
				'plain), pin}, its password a string or sealed; a message {toList, ccList, bccList (arrays
				of addresses), subject, text}.

	Host only (DEVIATION, host addition).
*/

#include "HostMailNatives.h"
#include "HostMail.h"
#include "HostMailKey.h"
#include "HostSeal.h"
#include "HostTLS.h"
#include "HostUTF8.h"
#include "Frames.h"
#include "FlashStore.h"
#include "Soups.h"
#include "ObjectHeap.h"
#include "Interpreter.h"
#include "Compiler.h"
#include "NewtonExceptions.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern const char gHostMailSource[];		// HostMail.ns (HostMailSource.cpp, generated)
extern const char gHostMailPaperSource[];	// HostMailPaper.ns, likewise


static void
SetSlot(RefArg frame, const char* name, RefArg value)
{
	SetFrameSlot(frame, RefVar(Intern((char*) name)), value);
}


static Ref
Slot(RefArg frame, const char* name)
{
	if (!IsFrame(frame))
		return NILREF;
	return GetFrameSlot(frame, RefVar(Intern((char*) name)));
}


static int
Security(RefArg value)
{
	if (ISNIL(value) || !IsSymbol(value))
		return kHostMailTLS;
	if (strcmp(SymbolName(value), "starttls") == 0)
		return kHostMailStartTLS;
	if (strcmp(SymbolName(value), "plain") == 0)
		return kHostMailPlain;
	return kHostMailTLS;
}


// an account's 'smtpAuth: 'password (or none given), 'none, 'md5, 'apop,
// 'external, 'gssapi or 'ntlm
static int
Auth(RefArg value)
{
	static const struct { const char* name; int auth; } kAuths[] = {
		{ "none", kHostMailAuthNone }, { "md5", kHostMailAuthMD5 }, { "apop", kHostMailAuthAPOP },
		{ "external", kHostMailAuthExternal }, { "gssapi", kHostMailAuthGSSAPI }, { "ntlm", kHostMailAuthNTLM } };
	if (!ISNIL(value) && IsSymbol(value))
		for (const auto& a : kAuths)
			if (strcmp(SymbolName(value), a.name) == 0)
				return a.auth;
	return kHostMailAuthPassword;
}


static const char*
SecuritySymbol(int security)
{
	return security == kHostMailStartTLS ? "starttls" : security == kHostMailPlain ? "plain" : "tls";
}


// a password slot - a string, or sealed (HostMailKey.h) - as the engine
// wants it: whether it could be had ("" is nothing to open)
static bool
PasswordOf(RefArg value, char* out, size_t size)
{
	out[0] = 0;
	if (IsBinary(value) && !IsString(value))
	{
		// (opened from a copy: the key's reading allocates nothing here, but
		// a pointer into the heap is not to be trusted)
		unsigned char sealed[256 + kHostSealExtra];
		long length = Length(value);
		if (length > (long) sizeof(sealed))
			return false;
		memcpy(sealed, BinaryData(value), length);
		return HostMailOpenPassword(sealed, length, out, size);
	}
	HostUTF8Of(value, out, size);
	return true;
}


static void
AccountOf(RefArg frame, HostMailAccount* account)
{
	memset(account, 0, sizeof(*account));
	HostUTF8Of(RefVar(Slot(frame, "address")), account->fAddress, sizeof(account->fAddress));
	HostUTF8Of(RefVar(Slot(frame, "name")), account->fName, sizeof(account->fName));
	HostUTF8Of(RefVar(Slot(frame, "user")), account->fUser, sizeof(account->fUser));
	PasswordOf(RefVar(Slot(frame, "password")), account->fPassword, sizeof(account->fPassword));
	HostUTF8Of(RefVar(Slot(frame, "smtpHost")), account->fSMTP.fHost, sizeof(account->fSMTP.fHost));
	RefVar port(Slot(frame, "smtpPort"));
	// (an integer, or a number made from text: StringToNumber's real)
	account->fSMTP.fPort = ISINT(port) ? (int) RINT(port) : IsReal(port) ? (int) CoerceToDouble(port) : 465;
	account->fSMTP.fSecurity = Security(RefVar(Slot(frame, "smtpSecurity")));
	account->fSMTP.fAuth = Auth(RefVar(Slot(frame, "smtpAuth")));
	HostUTF8Of(RefVar(Slot(frame, "pin")), account->fPin, sizeof(account->fPin));
}


// a string as UTF-8 in a block of its own (free it)
static char*
NewUTF8(RefArg text)
{
	long length = IsString(text) ? Length(text) / 2 : 0;
	long size = length * 3 + 8;
	char* out = (char*) malloc(size);
	if (out != NULL)
		HostUTF8Of(text, out, size);
	return out;
}


// an array of addresses (strings) as one, separated by commas
static char*
NewAddressList(RefArg list)
{
	long size = 8;
	if (IsArray(list))
		for (long i = 0, n = Length(list); i < n; ++i)
		{
			RefVar one(GetArraySlot(list, i));
			if (IsString(one))
				size += Length(one) / 2 * 3 + 2;
		}
	char* out = (char*) malloc(size);
	if (out == NULL)
		return NULL;
	out[0] = 0;
	if (IsArray(list))
		for (long i = 0, n = Length(list); i < n; ++i)
		{
			RefVar one(GetArraySlot(list, i));
			if (!IsString(one))
				continue;
			char* address = NewUTF8(one);
			if (address == NULL)
				continue;
			if (out[0] != 0)
				strcat(out, ",");
			strcat(out, address);
			free(address);
		}
	return out;
}


static Ref
FHostMailAvailable(RefArg /*rcvr*/)
{
	return HostTLSAvailable() ? TRUEREF : NILREF;
}


static Ref
FHostMailSealPassword(RefArg /*rcvr*/, RefArg password)
{
	char text[256];
	unsigned char sealed[sizeof(text) + kHostSealExtra];
	HostUTF8Of(password, text, sizeof(text));
	size_t size = HostMailSealPassword(text, sealed, sizeof(sealed));
	memset(text, 0, sizeof(text));
	if (size == 0)
		return NILREF;
	RefVar binary(AllocateBinary(RefVar(Intern((char*) "sealedPassword")), (long) size));
	memcpy(BinaryData(binary), sealed, size);
	return binary;
}


static Ref
FHostMailOpenPassword(RefArg /*rcvr*/, RefArg password)
{
	if (ISNIL(password) || IsString(password))
		return password;
	char text[256];
	if (!PasswordOf(password, text, sizeof(text)))
		return NILREF;
	RefVar string(HostStringOfUTF8(text));
	memset(text, 0, sizeof(text));
	return string;
}


static Ref
FHostStoreWipeDeleted(RefArg /*rcvr*/)
{
	long wiped = HostWipeInternalStore(GetInternalStore());
	return wiped >= 0 ? MAKEINT(wiped) : NILREF;
}


static Ref
FHostMailKnownServers(RefArg /*rcvr*/, RefArg address)
{
	char text[256];
	HostUTF8Of(address, text, sizeof(text));
	HostMailServer smtp, imap;
	memset(&smtp, 0, sizeof(smtp));
	memset(&imap, 0, sizeof(imap));
	if (!HostMailKnownServers(text, &smtp, &imap))
		return NILREF;
	RefVar servers(AllocateFrame());
	SetSlot(servers, "smtpHost", RefVar(HostStringOfUTF8(smtp.fHost)));
	SetSlot(servers, "smtpPort", RefVar(MAKEINT(smtp.fPort)));
	SetSlot(servers, "smtpSecurity", RefVar(Intern((char*) SecuritySymbol(smtp.fSecurity))));
	SetSlot(servers, "imapHost", RefVar(HostStringOfUTF8(imap.fHost)));
	SetSlot(servers, "imapPort", RefVar(MAKEINT(imap.fPort)));
	return servers;
}


static Ref
FHostMailSend(RefArg /*rcvr*/, RefArg accountFrame, RefArg messageFrame)
{
	HostMailAccount account;
	AccountOf(accountFrame, &account);
	char* to = NewAddressList(RefVar(Slot(messageFrame, "toList")));
	char* cc = NewAddressList(RefVar(Slot(messageFrame, "ccList")));
	char* bcc = NewAddressList(RefVar(Slot(messageFrame, "bccList")));
	char* subject = NewUTF8(RefVar(Slot(messageFrame, "subject")));
	char* text = NewUTF8(RefVar(Slot(messageFrame, "text")));
	int id = 0;
	if (to && cc && bcc && subject && text)
	{
		HostMailMessage message = { to, cc, bcc, subject, text };
		id = HostMailSend(&account, &message);
	}
	free(to); free(cc); free(bcc); free(subject); free(text);
	memset(&account, 0, sizeof(account));
	return id > 0 ? MAKEINT(id) : NILREF;
}


static Ref
FHostMailSendState(RefArg /*rcvr*/, RefArg id)
{
	if (!ISINT(id))
		return NILREF;
	char error[512];
	int state = HostMailSendState((int) RINT(id), error, sizeof(error));
	if (state == 0)
		return Intern((char*) "busy");
	if (state > 0)
		return Intern((char*) "sent");
	return HostStringOfUTF8(error);
}


static Ref
FHostMailSendWaiting(RefArg /*rcvr*/, RefArg id)
{
	return ISINT(id) && HostMailSendWaiting((int) RINT(id)) ? TRUEREF : NILREF;
}


static Ref
FHostMailSendEnd(RefArg /*rcvr*/)
{
	HostMailSendEnd();
	return NILREF;
}


static Ref
FHostMailSendStop(RefArg /*rcvr*/)
{
	HostMailSendStop();
	return NILREF;
}


static Ref
FHostMailFetchStop(RefArg /*rcvr*/, RefArg id)
{
	if (ISINT(id))
		HostMailFetchStop((int) RINT(id));
	return NILREF;
}


static Ref
FHostMailCheck(RefArg /*rcvr*/, RefArg accountFrame)
{
	HostMailAccount account;
	AccountOf(accountFrame, &account);
	int id = HostMailCheck(&account);
	memset(&account, 0, sizeof(account));
	return id > 0 ? MAKEINT(id) : NILREF;
}


// the incoming server's check: the account's in* slots - inType ('imap
// or 'pop), inHost, inPort, inSecurity, inAuth, inUser, inPassword, inPin
static void
IncomingAccountOf(RefArg frame, HostMailAccount* account)
{
	AccountOf(frame, account);
	HostUTF8Of(RefVar(Slot(frame, "inHost")), account->fIMAP.fHost, sizeof(account->fIMAP.fHost));
	RefVar port(Slot(frame, "inPort"));
	account->fIMAP.fPort = ISINT(port) ? (int) RINT(port) : IsReal(port) ? (int) CoerceToDouble(port) : 993;
	account->fIMAP.fSecurity = Security(RefVar(Slot(frame, "inSecurity")));
	account->fIMAP.fAuth = Auth(RefVar(Slot(frame, "inAuth")));
	RefVar type(Slot(frame, "inType"));
	account->fInType = (IsSymbol(type) && strcmp(SymbolName(type), "pop") == 0) ? kHostMailPOP : kHostMailIMAP;
	HostUTF8Of(RefVar(Slot(frame, "inUser")), account->fUser, sizeof(account->fUser));
	PasswordOf(RefVar(Slot(frame, "inPassword")), account->fPassword, sizeof(account->fPassword));
	HostUTF8Of(RefVar(Slot(frame, "inPin")), account->fPin, sizeof(account->fPin));
}


static Ref
FHostMailCheckIncoming(RefArg /*rcvr*/, RefArg frame)
{
	HostMailAccount account;
	IncomingAccountOf(frame, &account);
	int id = HostMailCheckIncoming(&account);
	memset(&account, 0, sizeof(account));
	return id > 0 ? MAKEINT(id) : NILREF;
}


static Ref
FHostMailCheckState(RefArg /*rcvr*/, RefArg id)
{
	if (!ISINT(id))
		return NILREF;
	char error[512], fingerprint[96];
	int state = HostMailCheckState((int) RINT(id), error, sizeof(error), fingerprint, sizeof(fingerprint));
	if (state == 0)
		return Intern((char*) "busy");
	if (state > 0)
		return Intern((char*) "ok");
	RefVar result(AllocateFrame());
	SetSlot(result, "error", RefVar(HostStringOfUTF8(error)));
	SetSlot(result, "fingerprint", fingerprint[0] != 0 ? RefVar(HostStringOfUTF8(fingerprint)) : RefVar(NILREF));
	return result;
}


static Ref
FHostMailFetch(RefArg /*rcvr*/, RefArg frame, RefArg known, RefArg most)
{
	// the ids one to a line
	long size = 8;
	long n = IsArray(known) ? Length(known) : 0;
	for (long i = 0; i < n; ++i)
		size += 204;
	char* ids = (char*) malloc(size);
	if (ids == NULL)
		return NILREF;
	char* p = ids;
	for (long i = 0; i < n; ++i)
	{
		RefVar one(GetArraySlot(known, i));
		if (!IsString(one))
			continue;
		HostUTF8Of(one, p, 203);
		p += strlen(p);
		*p++ = '\n';
	}
	*p = 0;
	HostMailAccount account;
	IncomingAccountOf(frame, &account);
	int id = HostMailFetch(&account, ids, ISINT(most) ? (int) RINT(most) : 25);
	memset(&account, 0, sizeof(account));
	free(ids);
	return id > 0 ? MAKEINT(id) : NILREF;
}


static Ref
FHostMailFetchState(RefArg /*rcvr*/, RefArg id)
{
	if (!ISINT(id))
		return NILREF;
	char error[512], fingerprint[96];
	int count, left;
	int state = HostMailFetchState((int) RINT(id), &count, &left, error, sizeof(error), fingerprint, sizeof(fingerprint));
	if (state == 0)
		return Intern((char*) "busy");
	RefVar result(AllocateFrame());
	SetSlot(result, "ok", RefVar(MAKEBOOLEAN(state > 0)));
	SetSlot(result, "count", RefVar(MAKEINT(count)));
	SetSlot(result, "left", RefVar(MAKEINT(left)));
	SetSlot(result, "error", state > 0 ? RefVar(NILREF) : RefVar(HostStringOfUTF8(error)));
	SetSlot(result, "fingerprint", fingerprint[0] != 0 ? RefVar(HostStringOfUTF8(fingerprint)) : RefVar(NILREF));
	return result;
}


// UTF-8 text as a string, its lines ending as the Newton's do (\r)
static Ref
LinesOf(const char* utf8)
{
	RefVar string(HostStringOfUTF8(utf8));
	for (UniChar* p = GetCString(string); *p != 0; ++p)
		if (*p == '\n')
			*p = '\r';
	return string;
}


static Ref
FHostMailFetched(RefArg /*rcvr*/, RefArg id, RefArg index)
{
	HostMailReceived m;
	if (!ISINT(id) || !ISINT(index) || !HostMailFetched((int) RINT(id), (int) RINT(index), &m))
		return NILREF;
	RefVar result(AllocateFrame());
	SetSlot(result, "id", RefVar(HostStringOfUTF8(m.fId)));
	SetSlot(result, "fromName", RefVar(HostStringOfUTF8(m.fFromName)));
	SetSlot(result, "fromAddress", RefVar(HostStringOfUTF8(m.fFromAddress)));
	SetSlot(result, "toLine", RefVar(HostStringOfUTF8(m.fTo)));
	SetSlot(result, "ccLine", RefVar(HostStringOfUTF8(m.fCc)));
	SetSlot(result, "subject", RefVar(HostStringOfUTF8(m.fSubject)));
	SetSlot(result, "text", RefVar(LinesOf(m.fText)));
	SetSlot(result, "attachments", RefVar(LinesOf(m.fAttachments)));
	// (its age: the Newton's Time() is in its own zone.  Nothing is from the
	// future, nor from before this century)
	long long age = ((long long) time(NULL) - m.fWhen) / 60;
	SetSlot(result, "age", m.fWhen > 946684800LL && age < 0x0FFFFFFF ? RefVar(MAKEINT(age > 0 ? (long) age : 0)) : RefVar(NILREF));
	SetSlot(result, "cut", RefVar(MAKEBOOLEAN(m.fCut != 0)));
	return result;
}


static Ref
FHostMailFetchEnd(RefArg /*rcvr*/, RefArg id)
{
	if (ISINT(id))
		HostMailFetchEnd((int) RINT(id));
	return NILREF;
}


void
HostRegisterMailFunctions(void)
{
	RefVar functions(gFunctionFrame);
	SetSlot(functions, "HostMailAvailable", RefVar(MakeCFunction((void*) FHostMailAvailable, 0, nil)));
	SetSlot(functions, "HostMailKnownServers", RefVar(MakeCFunction((void*) FHostMailKnownServers, 1, nil)));
	SetSlot(functions, "HostMailSealPassword", RefVar(MakeCFunction((void*) FHostMailSealPassword, 1, nil)));
	SetSlot(functions, "HostMailOpenPassword", RefVar(MakeCFunction((void*) FHostMailOpenPassword, 1, nil)));
	SetSlot(functions, "HostStoreWipeDeleted", RefVar(MakeCFunction((void*) FHostStoreWipeDeleted, 0, nil)));
	SetSlot(functions, "HostMailSend", RefVar(MakeCFunction((void*) FHostMailSend, 2, nil)));
	SetSlot(functions, "HostMailSendState", RefVar(MakeCFunction((void*) FHostMailSendState, 1, nil)));
	SetSlot(functions, "HostMailSendWaiting", RefVar(MakeCFunction((void*) FHostMailSendWaiting, 1, nil)));
	SetSlot(functions, "HostMailSendEnd", RefVar(MakeCFunction((void*) FHostMailSendEnd, 0, nil)));
	SetSlot(functions, "HostMailSendStop", RefVar(MakeCFunction((void*) FHostMailSendStop, 0, nil)));
	SetSlot(functions, "HostMailFetchStop", RefVar(MakeCFunction((void*) FHostMailFetchStop, 1, nil)));
	SetSlot(functions, "HostMailCheck", RefVar(MakeCFunction((void*) FHostMailCheck, 1, nil)));
	SetSlot(functions, "HostMailCheckIncoming", RefVar(MakeCFunction((void*) FHostMailCheckIncoming, 1, nil)));
	SetSlot(functions, "HostMailCheckState", RefVar(MakeCFunction((void*) FHostMailCheckState, 1, nil)));
	SetSlot(functions, "HostMailFetch", RefVar(MakeCFunction((void*) FHostMailFetch, 3, nil)));
	SetSlot(functions, "HostMailFetchState", RefVar(MakeCFunction((void*) FHostMailFetchState, 1, nil)));
	SetSlot(functions, "HostMailFetched", RefVar(MakeCFunction((void*) FHostMailFetched, 2, nil)));
	SetSlot(functions, "HostMailFetchEnd", RefVar(MakeCFunction((void*) FHostMailFetchEnd, 1, nil)));
}


// a source evaluated, its frame kept in a global, and started
static void
StartSource(const char* source, const char* global)
{
	newton_try
	{
		RefVar fn(ParseString(RefVar(MakeString(source))));
		RefVar frame(InterpretBlock(fn, RefVar()));
		SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) global)), frame);
		NSSend(frame, RefVar(Intern((char*) "Start")));
	}
	newton_catch_all
	{
		fprintf(stderr, "[host] %s did not start: %s\n", global, CurrentException()->name);
	}
	end_try;
}


void
HostMailStart(void)
{
	StartSource(gHostMailSource, "Mail:host");
	StartSource(gHostMailPaperSource, "MailPaper:host");		// (the Notepad's Email page; it asks Mail:host for the accounts)
}
