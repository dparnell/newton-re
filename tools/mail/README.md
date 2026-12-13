# tools/mail - testing the host's Mail transport

Tools for testing the host's e-mail (`docs/comms/mail.md`). They never
touch a real mail server or account.

## fakemail.py - a pretend SMTP server

    python3 tools/mail/fakemail.py [--port 0] [--tls CERT.pem | --starttls CERT.pem]
                                   [--user U --password P] [--refuse-rcpt ADDR]
                                   [--per-connection N] [--greet-delay S] [--take-delay S]
                                   [--imap [--oversize N]] [--pop [--no-top]] [--mailbox DIR]
                                   [--out DIR] [-- program args...]

- **What it does.** Answers SMTP on 127.0.0.1 only, as a provider's
  submission server does:
  - `--tls`: TLS from the start (as port 465);
  - `--starttls`: plain, then STARTTLS (as port 587);
  - neither: plain throughout.
- **Login.** With `--user`/`--password` it wants a login (AUTH PLAIN,
  LOGIN or CRAM-MD5) before it takes mail; without them it takes mail with
  no login, as a relay does. A wrong one is refused over two lines, as
  Gmail refuses it. `--refuse-rcpt` refuses one recipient (550).
- **Connections.** The log says which message of which connection each one
  is ("message 2 on connection 5"). `--per-connection N` takes N on a
  connection, then answers 421 and hangs up.
- **A slow server.** `--greet-delay S` waits S seconds before the
  greetings, `--take-delay S` before saying a message is taken.
- **IMAP and POP.** With `--imap` and `--pop` it answers IMAP and POP
  too, each on a port of its own with the same security and login, given
  to the program as `NEWTON_MAIL_IMAP` and `NEWTON_MAIL_POP`. The
  logins are there (IMAP `LOGIN`, `AUTHENTICATE CRAM-MD5`; POP `USER`/`PASS`,
  `APOP`, `AUTH CRAM-MD5`; STARTTLS/STLS), for the Newton's Test: a wrong
  one is refused as Gmail does.
- **The IMAP Inbox** is the same mailbox as POP's, with UIDs 11, 21, 31, ...
  and `UIDVALIDITY` 7: `EXAMINE`, `UID SEARCH UID`, `FETCH` and `UID FETCH` (UID,
  `RFC822.SIZE`, `BODY.PEEK[]`, whole or in part). Anything that would mark a
  message read is refused. It puts news of another message between its
  answers, and the UID before or after the text, as servers may.
  `--oversize N` says each message is N bytes bigger than it is.
- **The POP mailbox** holds the `.eml` files of `--mailbox DIR`, by name, and
  after them what came by SMTP since the server started. It has `STAT`,
  `LIST`, `UIDL`, `RETR` and `TOP` (`--no-top` leaves `TOP` out: a server need
  not have it). Nothing is ever deleted from it. `samples/` has four made-up
  messages: quoted-printable, parts with an attachment, HTML alone, and one
  too long for a note.
- **What it saves.** Each message, in `--out`:
  - `mail-N.eml`: the message, dot-stuffing undone;
  - `mail-N.json`: the envelope (sender, recipients, who logged in, whether
    it came over TLS).
- **Logging.** It logs each command it receives, but never an AUTH line's
  contents.
- **Certificate.** Its key is the `.key` beside the certificate; use the
  test certificates `tools/print/testcerts/printer-a.pem` (tests only).
- **Running a program.** With a program after `--`, it runs the program
  with `NEWTON_MAIL_SERVER=127.0.0.1:<port>` and
  `NEWTON_MAIL_SECURITY=tls|starttls|plain`, passes on its output and
  answers its exit status. Without one, it serves until interrupted.

For example, the host's demo:

    python3 tools/mail/fakemail.py --tls tools/print/testcerts/printer-a.pem \
        --user newton@example.com --password tests-only --out mail-out \
        -- build/host/host/newton --display 320x480 --erase \
        --store mail.store --headless 150 --script src/host/demo/mail.ns

To try the Mail panel by hand, run it without a program, then on the
Newton:
- add an account with the server `127.0.0.1:<port>` (Security: TLS);
- tap Test, and Trust when the test certificate's fingerprint is shown.

## mailcheck.py - checks a message fakemail.py received

    python3 tools/mail/mailcheck.py DIR/mail-N.eml [--from ADDR] [--to ADDR]...
        [--cc ADDR]... [--bcc ADDR]... [--subject TEXT] [--text TEXT]...

It reads the message and its envelope with Python's own `email` parser.
The Newton's message is checked by an implementation other than the one
that wrote it. It checks:
- the headers a message must have, and that the Date parses;
- the From address and the envelope's sender;
- the To and Cc addresses, in their headers and the envelope;
- the Bcc addresses, in the envelope and in no header;
- the decoded Subject and text.

`\uXXXX` in `--subject`/`--text` stands for a character outside ASCII.
It prints `mailcheck: ... passed`, or each thing that is wrong and exits
1.

## Used by

ctests:
- `comms.HostMailTLS`, `comms.HostMailStartTLS`, `comms.HostMailPlain`
  (`src/comms/tests/test_HostMail.cpp`);
- `host.NewtonMail` and `host.NewtonMail.check` (`src/host/demo/mail.ns`).
