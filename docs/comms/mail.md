# Internet mail: the Mail transport (host addition)

The host sends e-mail from the Newton's own In/Out Box: anything an
application can route as text (a note, a Names card, a Dates day) is
mailed through **Mail** in the Action menu, as on the original MessagePad.
Mail is received into the In Box by IMAP or POP (below). This is a
**DEVIATION (host addition)**: the ROM's only mail transport is America
Online's, which dialled an AOL access number over the modem.

| piece | what |
| --- | --- |
| `src/comms/host/mail/HostMail.h`, `.cpp` | the engine: the message (RFC 5322, MIME) and SMTP over the host's sockets (`hal/host/HostSockets.h`) and TLS (`print/host/tls/HostTLS.h`), each sending on a thread of its own. Library `comms_host_mail`, built without the Newton include paths. |
| `src/host/HostMailNatives.cpp` | the natives `HostMail*` over it, and `HostMailStart` (newton.cpp, at boot) |
| `src/comms/host/HostMail.ns` | the transport, its routing slip and the Mail preferences panel, compiled into the host (`HostMailSource.cpp`, `EmbedText.cmake`); the global `Mail:host` |
| `src/comms/host/HostMailPaper.ns` | the Notepad's Email page and the page a message put away becomes, compiled in likewise (`HostMailPaperSource.cpp`); the global `MailPaper:host` |
| `tools/mail/fakemail.py` | a pretend mail server (SMTP, POP and IMAP) for the tests (`tools/mail/README.md`) |
| `tools/mail/mailcheck.py` | checks a message it received with Python's own mail parser |

## How it fits the ROM

The ROM already has everything around a mail transport, so the host adds
only the transport:

- **The transport group `'mail`.** The ROM's AOL transport (`mailSlip`,
  `romsrc/objects/slips/mailSlip.ns`) is in it; the Action menu shows one
  entry per group, with the group's title and icon (`groupTitle`,
  `groupIcon` @732 `routeMailBitmap`), and the routing slip's transport
  pop-up switches between the group's transports. `GetGroupTransport`
  (`romsrc/objects/system/builtinFunctions.ns`) takes the current one from
  the user configuration's `transportGroups`. The host's transport
  (`'|Mail:host|`, "Mail") joins the group, and the first time it
  starts it is made the group's current transport. The flag that records
  this is `groupChosen` in its own preferences entry, not in
  `transportGroups`, which the ROM reads. The AOL transport stays
  registered, as the ROM has it.
- **Addresses** are the Names file's e-mail addresses, the class
  `'|nameRef.email|` (the AOL transport's own;
  `romsrc/objects/system/globalHeapvarwannabes.ns`), picked in the slip's
  To and Cc lines (`protoAddressPicker` @259). A card's address is its
  `email` slot (or `emailAddrs`, `romsrc/objects/system/validSlots.ns`);
  `GetDataDefs('|nameRef.email|):Get(ref, 'email, nil)` reads it, and a
  group's members are each sent to.
- **The transport** is `protoTransport` @389 with `protoFullRouteSlip`
  @655, as the Newton Programmer's Guide 2.0 (chapter 22, "Transport
  Interface") describes, and as the host's Text Message transport
  (`comms/host/HostText.ns`) is made. `SendRequest` takes each Out Box item:
  - the subject is the slip's **Subject** (two lines; the slip is up to 300
    pixels wide for it), kept as the item's title. It
    starts as the note's title. Left blank, the subject is the start of the
    note's first line, as Apple's AOL mail did it (32 characters);
  - the text is its format's `TextScript`;
  - the recipients are the To, Cc (and Bcc) lines' addresses;
  - it is sent from the account chosen in the slip's From line.

  The item is completed `'sent`, or with the error `-54101`.
  `TranslateError` gives the server's own words. protoTransport's
  `ItemCompleted` then opens a "send now" item's slip again, as for any
  transport.
- **The Action menu.** Before, Mail was not in a note's Action menu: the
  AOL transport's group entry did not show there. With this transport it
  is, a row above Duplicate (ctest `host.NewtonWalkthrough2` taps
  Duplicate a row lower for it).
- **The Prefs list.** The Prefs roll shows as many rows as fit (12 on a
  320x480 screen) and scrolls for the rest; panels are listed in their
  symbols' order. `Mail:host` comes before `NetworkPrinters:host`, so on a
  small screen Network Printers is now below the fold. The demos' helper
  `tapPrefsItem` (`src/host/demo/apphelpers.ns`) scrolls the list to find
  a panel.
- **Pitfall:** protoTransport has a `lastError` slot of its own (the error
  code: `HandleError` sets it before calling `TranslateError`). The
  transport keeps the server's message in `mailError` instead.

## Sending (SMTP)

- **Connections.** TLS from the start (port 465) or STARTTLS (port 587).
  A server's certificate is trusted when the system's store vouches for it
  and its name (`HostTLSSystemTrusts`), or when it is the one pinned for the
  account (`pin`: its SHA-256 fingerprint, set by the panel's Test, below).
  Plain SMTP is refused except to the host's own loopback address, for the
  tests.
- **Several messages.** Those of one account go one after another over one
  connection, as a server may take seconds to greet (Comcast's 5 to 10).
  The engine keeps it until the Out Box has no more (`HostMailSendEnd`), or
  for 15 seconds without another message.
  - One message refused does not stop the rest (`RSET`).
  - The log says how long the server took to be ready, and over each
    message.
  - A server that takes no more on a connection (421, or a refusal of
    `MAIL`), or has closed it, is connected to again, once for that message.
    A message already handed over is never sent again, as it could arrive
    twice.
  - A server that cannot be reached, or refuses the login, is not tried
    again for the others: each is kept with the same reason.
- **The status slip** says "Waiting for the mail server…" until the server
  has greeted and taken the login (`HostMailSendWaiting`), then "Sending…";
  a message over a connection already there says "Sending…" at once.
- **Stop**, on the status slip (`CancelRequest`; also when the Newton is
  turned off), ends sending and receiving at once, whatever is being waited
  for (`HostMailSendStop`, `HostMailFetchStop`).
  - What has not gone stays in the Out Box; a message sent with Now gets its
    routing slip again, as the ROM does for a cancelled item
    (`kCommErrRequestCanceled`, no error shown).
  - A message wholly handed over cannot be called back: the server's answer
    to it is waited for (up to 30 seconds), and it is completed as sent or
    refused.
  - Receiving keeps the messages that had come whole. The others are still
    new the next time.
- **Login.** The account's login method: `AUTH PLAIN`, or `AUTH LOGIN`
  when the server offers only that; `AUTH CRAM-MD5`; or none. A password
  goes only over TLS, and is never written to the log.
- **The message.** Headers: Date (in the host's zone), From ("Name
  <address>": quoted or RFC 2047-encoded as needed), To, Cc, Subject
  (RFC 2047 UTF-8 words when not ASCII), Message-ID, MIME-Version. The body
  is `text/plain; charset=UTF-8`, quoted-printable. Bcc goes only into the
  envelope. A header value never holds a newline (CR and LF become spaces),
  so a title cannot add a header.
- **Errors.** A server's refusal is reported in its own words, its
  multi-line answer joined into one line:
  "smtp.gmail.com would not take the login (you@gmail.com): 535 5.7.8
  Username and Password not accepted. For more information, go to
  https://...". The engine gives up on a server that stays silent for
  30 seconds.

## Accounts, the Mail panel and the account slip

Accounts are kept in the transport's entry in the System soup
(`GetAppPrefs('|Mail:host|)`, its `accounts` slot), each a frame:

    {address, name,
     inType ('imap | 'pop), inHost, inPort, inSecurity, inAuth, inUser, inPassword,
     smtpHost, smtpPort, smtpSecurity, smtpAuth, smtpSameLogin, user, password,
     pin, inPin}

- **Security** is `'tls` (TLS/SSL from the start), `'starttls` or `'plain`
  (none). A password is never sent without TLS, except to the host itself
  (the tests): with security None, only an outgoing server with login None
  is reached.
- **Login** (`inAuth`, `smtpAuth`): `'password` (SMTP AUTH PLAIN or LOGIN,
  whichever the server offers), `'md5` (MD5 challenge-response, CRAM-MD5,
  RFC 2195), `'none` (outgoing only: a relay), `'apop` (POP only),
  `'external` (a TLS client certificate), `'gssapi` (Kerberos 5) and
  `'ntlm`. The last three are offered but NOT YET made: Test says so.
- **The outgoing login** is the incoming one while `smtpSameLogin` is set
  ("Same user name and password as incoming"); `SendingAccount` gives the
  engine the account with it filled in. Otherwise `user`/`password` are
  the outgoing server's own.
- An account kept before these settings (2026-12-04: `imapHost`,
  `imapPort` and one login) is brought to this shape when it is read
  (`Normalize`).

The **Mail** preferences panel (Prefs; `RegPrefs`) shows one account in
brief: an Account picker (with New account), what it receives from and
sends through, and **Settings…** and **New account**, which open the
**account slip** over the whole application area (`GetAppParams`):

- Email address (the whole address, name@comcast.net: the From of what is
  sent, and what the servers are filled in from) and Your name.
- Incoming mail: Type (IMAP or POP), Server and Port, Security, Login,
  User name, Password.
- Outgoing mail (SMTP): Server and Port, Security, Login, the same-login
  checkbox, and User name and Password when it is unchecked.
- Keyboard, Test, Save and Close, and Remove apart from them at the
  right edge, which asks "Remove the account ...?" first
  (`AsyncConfirm`). Keyboard opens the keyboard for the field with the
  caret, or for Email address when none has it. The ROM's own way, a
  double tap on a field, is not one a user finds; on the reMarkable
  there is no other way to type without the type folio.
- Choosing a security puts in its usual port (SMTP 465, 587 or 25; IMAP
  993 or 143; POP 995 or 110) when the port was another usual one;
  choosing POP puts in the provider's POP server (`pop.gmail.com`,
  `pop3.comcast.net`, ...).

A new account's servers come from its address
(`HostMailKnownServers`): Gmail (`smtp.gmail.com` 465 / `imap.gmail.com`),
Xfinity (`comcast.net`, `xfinity.com`: `smtp.comcast.net` 465 /
`imap.comcast.net`), Yahoo, iCloud (587 STARTTLS) and Fastmail. Any other
address gets `smtp.<domain>`, which can be changed. The name comes from
the owner's card.

**Test** opens the **Test window** (`testSlip`) on the account as the
fields say it, and tries both servers at once: the outgoing one
(`HostMailCheck`: SMTP's login) and the incoming one
(`HostMailCheckIncoming`: IMAP's `LOGIN` or `AUTHENTICATE CRAM-MD5`, or
POP's `USER`/`PASS`, `APOP` or `AUTH CRAM-MD5`, then logging out; nothing
is read). For each it shows the server, port and security, then
"Connecting and logging in...", then "Works: ..." or "Not working: " with
the server's own words. A
server that cannot be found, of a provider that is known, gets the right name
suggested ("Did you mean imap.gmail.com?"). The incoming one is above, as in the
account slip. A last line sums both up. The window stays until
Close; Test again tries both again.

When a certificate is not one the system vouches for (a server of one's
own), the Test window shows its fingerprint and asks whether to trust it
(`AskTrust`; as Network Printers does for an ipps printer). Trust pins it
to the account (`pin` for the outgoing server, `inPin` for the incoming)
and tries that server again.

**The password.** It is kept sealed in the System soup: encrypted with
AES-256-GCM by the host's own library (`print/host/tls/HostSeal.h`: OpenSSL,
or BCrypt on Windows), with a key made the first time one is needed and kept
in a file beside the store, `<store>.key`, readable by its user alone
(`comms/host/mail/HostMailKey.h`).

- In an account, `inPassword` and `password` are strings only while being
  written. `SaveAccount` seals them into binaries of class `'sealedPassword`
  (`HostMailSealPassword`), and the natives open them as a connection is
  made.
- **What it protects:** a copy of the store file alone (a backup, or the
  copies the reMarkable's `run.sh` makes) does not give the password. A copy
  of the store and its key does, and so does the running Newton: Show
  displays it. There is no passcode.
- **A store without its key** (copied alone, the key deleted) cannot open its
  passwords: the account slip, Test, sending and receiving say to write the
  password again (`PasswordTrouble`). `--erase` removes the key with the store.
  Back up both files to keep the accounts' logins.
- **Accounts kept before 2026-12-13** had the password as typed. They are
  sealed at the next start (`SealAccounts`).
- **What is left in the file.** The ROM's flash store only marks a replaced
  or deleted object, and its bytes stay until the block is compacted, so an old
  password could still be read in the store's file. After each change to the
  accounts `HostStoreWipeDeleted` blanks deleted objects' bytes
  (`stores/flash/host/HostWipe.cpp`). Copies of the store made earlier are
  not touched: they still hold the password as typed.

In the account slip a kept password shows as `*****`, with a **Show** button
that displays it (then Hide). One being written is seen as it is written: the
stars go at the first character (`PasswordChanged`, `WithoutMask`), and
are back once it is saved. An emptied line keeps the old password.

The password is never put on the owner's card. The ROM's AOL transport did
put it there (`emailPassword`), but the card is beamed, printed and
synchronised.
With Gmail, use an **app password** (Google account → Security → 2-Step
Verification → App passwords): Gmail refuses the account's own password
over SMTP, and an app password can be revoked alone. Xfinity wants
**third-party access** turned on in its webmail settings (Settings →
Security).

## The Notepad's Email page

`comms/host/HostMailPaper.ns` (a host addition, started by `HostMailStart`)
adds **Email** to the Notepad's New menu: To, From, CC and Subject lines, a
solid line, and a ruled page for the message. It is built as the ROM's
Recorded Note is: a data definition (`'|Email:host|`, superSymbol `'notes`), an
editor whose lines stand over the note's own text, and routing formats. The
entry is an ordinary note; its lines are in its `|Email:host|` slot, as
`{toLine, fromLine, ccLine, subject, picked}`.

- **To, CC**: e-mail addresses, "Bob <bob@example.org>", or names, with commas
  between. A tap on the label opens the people in Names; those chosen are added
  to the line, and `picked` keeps which card and address each was.
- **From**: the default account; a tap on the label lists the accounts.
- **Tab** moves the caret To, From, CC, Subject, message, and Shift-Tab back, to
  the end of what is there; in the message Tab itself is written. (The ROM's own
  order, `NextKeyView`, passes over the read-only From line.)
- **Mail** in the Action button's menu fills the routing slip from the lines
  (`emailFormat`'s `SetupItem`). A name that was not picked is looked up in
  Names; one with no address there is told of in an alert and left out. The
  message alone is the text sent.
- Other transports that take text get the lines above the message. Print and
  Fax use the Notepad's plain format, which has the **message only**.

### A message put away

Put Away in the In Box files a message in the Notepad as a page of the same
kind, class `'|EmailReceived:host|`: From, Date, To, CC and Subject read only (a
tap on one too long for the page shows all of it), the message below. The
transport's `ItemPutAway` looks for the Note the Notepad has just filed and
takes the lines off its text (`PutAwayPage`, `TakeHeader`); one whose lines were
changed in the In Box stays a Note. The item in the In Box is not touched, so it
is as it was when "Delete from inbox" is not checked. Mail on such a page passes
it on: the slip has the subject and no To, and the text keeps the lines.

The message's ruled lines are 25 pixels apart: the ROM keeps a wrapped paragraph
to the ruling only when that is three more than the font's height
(`LineLoop::GetPseudoSpacing`).

## Receiving

Receive, in the In Box, asks every account that has an incoming server
(`ReceiveRequest`; the engine's `HostMailFetch`). Nothing is fetched
unless it is tapped.

- **IMAP** opens the Inbox to look only (`EXAMINE`) and reads with
  `BODY.PEEK[]`, so nothing there is marked read. Only the Inbox is read,
  no other folder.
- **What is new, by IMAP.** A message's id is the mailbox's `UIDVALIDITY` and
  its `UID` (`imap:7.31`). UIDs only go up and are not used again, so new is
  what is above the highest one had, even when that one has been deleted.
  Another `UIDVALIDITY` is another mailbox: the newest 25, as the first time.
- **An account changed from POP to IMAP**, or back, starts as the first time:
  its newest 25 messages come again, as the two kinds of id have nothing in
  common.
- **What is new, by POP.** The server's ids (`UIDL`) of the last 60 messages had are
  kept with the accounts (the entry's `received` slot: `[{address, ids}]`).
  What comes after the last of them in the mailbox is new. The first time,
  or when none of them is there any more, the newest 25 messages are. An id
  is kept only once its message is in the In Box.
- **At most 25 at a go**, the oldest first. The notice at the end says how
  many are left; Receive again goes on from there.
- **Nothing is deleted on the server** (no `DELE`), **nor marked read** by IMAP.
- **Large mail.** A message over 512 KB is fetched only as far as its first
  400 lines (`TOP`; its first 128 KB by IMAP), so its attachments do not come
  over.
- **Reading a message** (`comms/host/mail/MailMessage.h`, tested without a
  network): RFC 2047 names and subjects; quoted-printable and base64; UTF-8,
  Latin 1, Latin 9 and Windows-1252 (a charset not known is read as UTF-8 if
  it is that, else as Windows-1252); flowed text; plain text before HTML,
  HTML with its tags taken out; attachments only named. Text over 8000
  characters is cut, and says so. Limits on parts, depth and sizes, as what
  comes in is anybody's.
- **In the In Box** it is a Note: From, Date, To, Cc and Subject, the text,
  what is attached. The sender is the Names card with that address, when
  there is one. It stays there until Put Away files it in the Notepad ("A
  message put away", above): the Notepad takes received Notes at once, so
  the transport sets the In Box's own `'dontAutoPutAway` to `'never`.

## Tests

| ctest | what |
| --- | --- |
| `comms.HostMail` | `test_HostMail` alone: base64 (RFC 4648 and RFC 4616's AUTH PLAIN example), CRAM-MD5 (RFC 2195's example), quoted-printable, the headers (an encoded Subject and name, the Date in a zone, Bcc never in them, a newline in a Subject not making a header), the providers' servers; Stop while a server that never greets is waited for, sending and receiving |
| `comms.MailMessage` | `test_MailMessage`: received mail read - everything in "Reading a message" above, and messages badly made: cut short at every byte, parts nested without end, every byte value in headers and HTML |
| `comms.HostMailKey` | passwords sealed and opened: AES-256-GCM against a published vector, the key's file and its permissions, another key, changed and cut bytes |
| `comms.HostMailBig` | IMAP messages over 512 KB: only their beginning asked for, and said to be cut |
| `comms.HostMailTLS`, `.StartTLS`, `.Plain` | `test_HostMail send` against `fakemail.py`: sent with a login, the check alone, CRAM-MD5 right and wrong, the IMAP and POP logins (password, CRAM-MD5, APOP) right and wrong and an unpinned certificate refused, no login refused by a server that wants one, NTLM refused as not made yet, a wrong password refused in the server's words (Gmail's two lines in one), over TLS a certificate not pinned refused with its fingerprint, plain SMTP refused to anywhere but this host; five messages at once over one connection, one refused in the middle, and a second connection when the server takes no more (`--per-connection 3`); a wrong password tried once for two messages; receiving by POP: the newest first time, those after a known one, some left, nothing new, a wrong password, an unpinned certificate; and by IMAP: the same, the last known one deleted since, another `UIDVALIDITY`, CRAM-MD5, other messages' news between the answers |
| `host.NewtonMail` | `src/host/demo/mail.ns`, which covers: <br>• the transport is the `'mail` group's; <br>• the providers' servers come from an address; <br>• a Note is mailed to a Names card's address, with a Cc, the status slip waiting for the server and then sending (`--greet-delay`, `--take-delay`; snapshot `mail-waiting.pgm`); <br>• a wrong password reopens the slip with the server's words; <br>• the routing slip (snapshot `mail-slip.pgm`); <br>• the panel sums the account up (snapshot `mail-prefs.pgm`); <br>• the account slip fills the screen; its Keyboard button opens a keyboard for the field with the caret; a Gmail account is saved with its servers and one login, the password kept sealed, starred, shown and hidden by its button, a new one typed over the stars, one kept as typed sealed, one sealed with another key refused; POP's server and port, STARTTLS's port, a separate MD5 login for sending; removed (snapshot `mail-account.pgm`); <br>• an account kept in the older shape brought up to date; <br>• Test's window: the outgoing server's certificate trusted when asked (snapshot `mail-trust.pgm`), then both servers' logins taken (fakemail's IMAP side) and summed up (snapshot `mail-test.pgm`), and the right names suggested for ones that cannot be found (snapshot `mail-suggest.pgm`); <br>• the slip's Subject line changed and sent; <br>• receiving by POP from fakemail's mailbox into the In Box, each message once (snapshot `mail-inbox.pgm`), and two put away in the Notepad as pages, one of them passed on (snapshot `mail-putaway.pgm`); the same mailbox by IMAP, each once; <br>• three waiting in the Out Box sent by its Send over one connection, the one refused kept; <br>• Stop tapped while receiving, while waiting for the server (nothing sent), while a message is with the server (that one sent, the next kept), and for one sent Now (its slip again, snapshot `mail-stopped-now.pgm`) |
| `host.NewtonMail.check` | `mailcheck.py` on the message `host.NewtonMail` sent: headers, addresses, the decoded subject and text |

The TLS tests use `tools/print/testcerts/printer-a.pem` (tests only). No
real account or real mail is in any test.

`host.NewtonMailPaper[.check]` (`demo/mailpaper.ns`) picks Email from the New
menu, writes the page, picks a name, takes Mail from the Action menu and checks
the slip and the message sent.

## Hosts

- Every host with TLS has the transport: Windows (Schannel), Linux and
  macOS (OpenSSL), and the reMarkable, whose newton is linked against the
  tablet's own OpenSSL 3 (`docs/host-remarkable.md`, "TLS on the tablet").
- On a build without TLS (the 32-bit x86 build under WSL),
  `HostMailAvailable()` answers nil. The panel's Test says there is no TLS,
  and sending fails with that reason.
- The ESP32 build's source list (`src/host/esp32/main/newton_sources.cmake`)
  is generated by `tools/tdeck/idf_sources.py` from a 32-bit build. It
  must be regenerated to take in `host/HostMailNatives.cpp`,
  `comms/host/mail/HostMail.cpp` and `MailMessage.cpp` before that build links
  again (NOT YET: `docs/next-steps.md`). Its `CMakeLists.txt` embeds the two
  `.ns` files already.
