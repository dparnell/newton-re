#!/usr/bin/env python3
"""fakemail.py - a pretend mail server, for testing the host's Mail transport.

It answers SMTP (RFC 5321) on 127.0.0.1, as a provider's submission server
does: with TLS from the start (--tls, as port 465), or plain and then
STARTTLS (--starttls, as port 587), or plain throughout (neither: the host
sends without TLS to its own loopback address only).  With --user and
--password it wants a login (AUTH PLAIN or AUTH LOGIN) before it takes
mail, and refuses a wrong one as Gmail does, over two lines ("535-5.7.8
Username and Password not accepted. For more information, go to", then
"535 5.7.8  https://support.google.com/...").

With --per-connection N it takes N messages on one connection and answers
the next 421 and hangs up, as some providers do.  With --greet-delay S the
SMTP, IMAP and POP sides wait S seconds before their greeting, as Comcast's does; with
--take-delay S, S seconds before it says it has a message.

Each message it takes is saved in --out as mail-N.eml (the message as it
came, dot-stuffing undone) and mail-N.json (the envelope: the sender, the
recipients, who logged in).  tools/mail/mailcheck.py checks one.

    tools/mail/fakemail.py [--port 0] [--tls CERT.pem | --starttls CERT.pem]
                           [--user U --password P] [--refuse-rcpt ADDR]
                           [--per-connection N] [--greet-delay S] [--take-delay S]
                           [--imap [--oversize N]] [--pop [--no-top]] [--mailbox DIR]
                           [--out DIR] [-- program args...]

The certificate's key is the file beside it with .key (the test
certificates in tools/print/testcerts/: tests only).  With a program after
--, the program is run with NEWTON_MAIL_SERVER=127.0.0.1:<port> and
NEWTON_MAIL_SECURITY=tls|starttls|plain in its environment, its output
passed on, and its exit status answered; without one the server runs
until interrupted.

With --imap and --pop it answers IMAP and POP too, each on a port of its
own with the same security and login (NEWTON_MAIL_IMAP, NEWTON_MAIL_POP):
USER/PASS, APOP, LOGIN and CRAM-MD5.  Both have a mailbox: the .eml files of --mailbox DIR
(tools/mail/samples), by name, and after them what came by SMTP since the
server started, so that mail sent to it arrives.  It is looked at anew by
each connection; nothing is ever deleted from it.  --no-top leaves out the
TOP command, which a server need not have.

Never a real mail server: it delivers nothing, and listens on the loopback
address alone.  Used by ctests comms.HostMail and host.NewtonMail*
(docs/comms/mail.md).
"""

import argparse
import base64
import hashlib
import hmac
import json
import os
import socket
import ssl
import subprocess
import sys
import threading
import time


def log(text):
    sys.stdout.write("fakemail: %s\n" % text)
    sys.stdout.flush()


class Server:
    def __init__(self, args):
        self.args = args
        self.tls = None
        self.count = 0
        self.connections = 0
        self.lock = threading.Lock()


class Session:
    """One client's connection."""

    def __init__(self, server, sock):
        self.server = server
        self.args = server.args
        self.sock = sock
        self.buffer = b""
        self.secure = False
        self.user = None
        self.taken = 0

    def send(self, line):
        self.sock.sendall(line.encode("utf-8") + b"\r\n")

    def readline(self):
        while b"\n" not in self.buffer:
            data = self.sock.recv(65536)
            if not data:
                return None
            self.buffer += data
        line, _, self.buffer = self.buffer.partition(b"\n")
        return line.rstrip(b"\r")

    def start_tls(self):
        self.sock = self.server.tls.wrap_socket(self.sock, server_side=True)
        self.buffer = b""
        self.secure = True

    def run(self):
        args = self.args
        if args.tls:
            try:
                self.start_tls()
            except (ssl.SSLError, OSError) as e:
                log("TLS refused by the client: %s" % e)
                return
        with self.server.lock:
            self.server.connections += 1
            self.number = self.server.connections
        time.sleep(args.greet_delay)
        self.send("220 fakemail ESMTP ready (tests only)")
        sender = None
        recipients = []
        while True:
            raw = self.readline()
            if raw is None:
                return
            line = raw.decode("utf-8", "replace")
            verb = line.split(" ", 1)[0].upper()
            rest = line[len(verb):].strip()
            # (the password never written to the log)
            shown = line if not verb.startswith("AUTH") else verb + " ..."
            log("<- %s" % shown)
            if verb in ("EHLO", "HELO"):
                lines = ["fakemail"]
                if args.starttls and not self.secure:
                    lines.append("STARTTLS")
                if args.user and (self.secure or not args.starttls):
                    lines.append("AUTH PLAIN LOGIN CRAM-MD5")
                lines.append("8BITMIME")
                for i, l in enumerate(lines):
                    self.send("250%s%s" % ("-" if i < len(lines) - 1 else " ", l))
            elif verb == "STARTTLS":
                if not args.starttls or self.secure:
                    self.send("502 5.5.1 Unrecognized command")
                    continue
                self.send("220 2.0.0 Ready to start TLS")
                try:
                    self.start_tls()
                except (ssl.SSLError, OSError) as e:
                    log("TLS refused by the client: %s" % e)
                    return
            elif verb == "AUTH":
                if args.starttls and not self.secure:
                    self.send("530 5.7.0 Must issue a STARTTLS command first")
                    continue
                self.auth(rest)
            elif verb == "MAIL":
                if args.starttls and not self.secure:
                    self.send("530 5.7.0 Must issue a STARTTLS command first")
                elif args.user and not self.user:
                    self.send("530 5.7.0 Authentication Required")
                elif args.per_connection and self.taken >= args.per_connection:
                    self.send("421 4.7.0 Too many messages on this connection")
                    return
                else:
                    sender = rest.partition(":")[2].strip().strip("<>")
                    recipients = []
                    self.send("250 2.1.0 OK")
            elif verb == "RCPT":
                address = rest.partition(":")[2].strip().strip("<>")
                if sender is None:
                    self.send("503 5.5.1 MAIL first")
                elif args.refuse_rcpt and address.lower() == args.refuse_rcpt.lower():
                    self.send("550 5.1.1 The email account that you tried to reach does not exist")
                else:
                    recipients.append(address)
                    self.send("250 2.1.5 OK")
            elif verb == "DATA":
                if not recipients:
                    self.send("503 5.5.1 RCPT first")
                    continue
                self.send("354 Go ahead")
                lines = []
                while True:
                    raw = self.readline()
                    if raw is None:
                        return
                    if raw == b".":
                        break
                    if raw.startswith(b"."):
                        raw = raw[1:]
                    lines.append(raw)
                time.sleep(args.take_delay)
                self.save(sender, recipients, b"\r\n".join(lines) + b"\r\n")
                sender = None
                recipients = []
                self.send("250 2.0.0 OK queued")
            elif verb == "RSET":
                sender = None
                recipients = []
                self.send("250 2.0.0 OK")
            elif verb == "NOOP":
                self.send("250 2.0.0 OK")
            elif verb == "QUIT":
                self.send("221 2.0.0 closing connection")
                return
            else:
                self.send("502 5.5.1 Unrecognized command")

    def auth(self, rest):
        args = self.args
        parts = rest.split()
        method = parts[0].upper() if parts else ""
        if method == "PLAIN":
            if len(parts) > 1:
                answer = parts[1]
            else:
                self.send("334 ")
                answer = (self.readline() or b"").decode()
            try:
                _, user, password = base64.b64decode(answer).decode("utf-8").split("\0")
            except ValueError:
                self.send("501 5.5.2 Cannot decode")
                return
        elif method == "CRAM-MD5":
            # (RFC 2195: a challenge; the answer the user and its HMAC-MD5
            # keyed by the password)
            challenge = "<%d.fakemail@127.0.0.1>" % os.getpid()
            self.send("334 " + base64.b64encode(challenge.encode()).decode())
            try:
                user, digest = base64.b64decode(self.readline() or b"").decode("utf-8").rsplit(" ", 1)
            except ValueError:
                self.send("501 5.5.2 Cannot decode")
                return
            wanted = hmac.new((args.password or "").encode(), challenge.encode(), hashlib.md5).hexdigest()
            password = args.password if hmac.compare_digest(digest, wanted) else None
        elif method == "LOGIN":
            self.send("334 VXNlcm5hbWU6")
            user = base64.b64decode(self.readline() or b"").decode("utf-8")
            self.send("334 UGFzc3dvcmQ6")
            password = base64.b64decode(self.readline() or b"").decode("utf-8")
        else:
            self.send("504 5.5.4 Unrecognized authentication type")
            return
        if user == args.user and password == args.password:
            self.user = user
            log("logged in as %s (%s)" % (user, method))
            self.send("235 2.7.0 Accepted")
        else:
            log("refused the login of %s (%s)" % (user, method))
            # (over two lines, as Gmail answers)
            self.send("535-5.7.8 Username and Password not accepted. For more information, go to")
            self.send("535 5.7.8  https://support.google.com/mail/?p=BadCredentials")

    def save(self, sender, recipients, message):
        server = self.server
        with server.lock:
            server.count += 1
            n = server.count
        self.taken += 1
        os.makedirs(self.args.out, exist_ok=True)
        base = os.path.join(self.args.out, "mail-%d" % n)
        with open(base + ".eml", "wb") as f:
            f.write(message)
        with open(base + ".json", "w") as f:
            json.dump({"from": sender, "to": recipients, "user": self.user,
                       "tls": self.secure}, f, indent=1)
        log("received mail-%d from %s for %s (%d bytes%s, message %d on connection %d)" % (n, sender,
            ", ".join(recipients), len(message), ", over TLS" if self.secure else "", self.taken, self.number))


class IncomingSession(Session):
    """One client's connection to the IMAP or POP side."""

    def login_ok(self, user, password):
        args = self.args
        ok = user == args.user and password == args.password
        log("%s the %s login of %s" % ("took" if ok else "refused", self.kind, user))
        return ok

    def cram(self, prompt):
        """CRAM-MD5: a challenge sent with `prompt`, the answer checked:
        ==> the user, or None"""
        challenge = "<%d.fakemail@127.0.0.1>" % os.getpid()
        self.send(prompt + base64.b64encode(challenge.encode()).decode())
        try:
            user, digest = base64.b64decode(self.readline() or b"").decode("utf-8").rsplit(" ", 1)
        except ValueError:
            return None
        wanted = hmac.new((self.args.password or "").encode(), challenge.encode(), hashlib.md5).hexdigest()
        ok = user == self.args.user and hmac.compare_digest(digest, wanted)
        log("%s the %s CRAM-MD5 login of %s" % ("took" if ok else "refused", self.kind, user))
        return user if ok else None


    def mailbox(self):
        """The messages: [(id, the bytes)]"""
        files = []
        if self.args.mailbox:
            files += [os.path.join(self.args.mailbox, n) for n in sorted(os.listdir(self.args.mailbox)) if n.endswith(".eml")]
        files += [os.path.join(self.args.out, "mail-%d.eml" % (n + 1)) for n in range(self.server.count)]
        out = []
        for name in files:
            with open(name, "rb") as f:
                # (CRLF, however the file was checked out)
                data = f.read().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
                out.append((os.path.basename(name)[:-4], data))
        return out


class IMAPSession(IncomingSession):
    kind = "IMAP"
    VALIDITY = 7

    def select(self, tag, verb):
        """The Inbox opened: its messages [(uid, the bytes)], the UIDs going
        up with gaps, as they do once mail has been deleted"""
        mail = [(i * 10 + 11, data) for i, (_, data) in enumerate(self.mailbox())]
        self.send("* FLAGS (\\Seen \\Deleted)")
        self.send("* %d EXISTS" % len(mail))
        self.send("* 0 RECENT")
        self.send("* OK [UIDVALIDITY %d] UIDs valid" % self.VALIDITY)
        self.send("%s OK [%s] %s completed" % (tag, "READ-ONLY" if verb == "EXAMINE" else "READ-WRITE", verb))
        return mail

    @staticmethod
    def chosen(text, numbers):
        """The numbers a sequence set ("3", "1,4", "5:*") names; a range's
        ends may be either way round, and * is the last (so 99:* is the
        last message, when there is none from 99 on)"""
        top = max(numbers) if numbers else 0
        out = set()
        for part in text.split(","):
            ends = [top if e == "*" else int(e) for e in part.split(":")]
            out |= {n for n in numbers if min(ends) <= n <= max(ends)}
        return out

    def fetch(self, tag, mail, by_uid, rest):
        which, _, items = rest.partition(" ")
        items = items.upper()
        uids = [uid for uid, _ in mail]
        wanted = self.chosen(which, uids if by_uid else list(range(1, len(mail) + 1)))
        for i, (uid, data) in enumerate(mail):
            if (uid if by_uid else i + 1) not in wanted:
                continue
            if "BODY.PEEK[]" in items:
                section = "BODY[]"
                if "BODY.PEEK[]<" in items:
                    start, count = items.partition("BODY.PEEK[]<")[2].partition(">")[0].split(".")
                    data = data[int(start):int(start) + int(count)]
                    section += "<%s>" % start
                # (news of another message may come between; and the UID
                # before the message or after it)
                self.send("* %d FETCH (FLAGS (\\Seen) UID %d)" % (len(mail), uids[-1]))
                before = i % 2 == 0
                self.send("* %d FETCH (%s%s {%d}" % (i + 1, "UID %d " % uid if before else "", section, len(data)))
                self.sock.sendall(data)
                self.send(")" if before else " UID %d)" % uid)
            else:
                self.send("* %d FETCH (UID %d RFC822.SIZE %d)" % (i + 1, uid, len(data) + self.args.oversize))
        self.send(tag + " OK FETCH completed")

    def run(self):
        args = self.args
        if args.tls:
            try:
                self.start_tls()
            except (ssl.SSLError, OSError) as e:
                log("TLS refused by the client: %s" % e)
                return
        time.sleep(args.greet_delay)
        self.send("* OK fakemail IMAP4rev1 ready (tests only)")
        logged = False
        mail = None             # the Inbox, once opened
        while True:
            raw = self.readline()
            if raw is None:
                return
            line = raw.decode("utf-8", "replace")
            tag, _, rest = line.partition(" ")
            verb, _, rest = rest.partition(" ")
            verb = verb.upper()
            log("<- IMAP %s %s" % (tag, verb if verb in ("LOGIN", "AUTHENTICATE") else line[len(tag) + 1:]))
            if verb == "CAPABILITY":
                caps = "IMAP4rev1 AUTH=CRAM-MD5" + (" STARTTLS" if args.starttls and not self.secure else "")
                self.send("* CAPABILITY " + caps)
                self.send(tag + " OK CAPABILITY completed")
            elif verb == "STARTTLS" and args.starttls and not self.secure:
                self.send(tag + " OK Begin TLS negotiation now")
                try:
                    self.start_tls()
                except (ssl.SSLError, OSError) as e:
                    log("TLS refused by the client: %s" % e)
                    return
            elif verb == "LOGIN":
                user, password = self.astrings(rest)
                if self.login_ok(user, password):
                    logged = True
                    self.send(tag + " OK LOGIN completed")
                else:
                    # (as Gmail answers)
                    self.send(tag + " NO [AUTHENTICATIONFAILED] Invalid credentials (Failure)")
            elif verb == "AUTHENTICATE" and rest.upper() == "CRAM-MD5":
                if self.cram("+ "):
                    logged = True
                    self.send(tag + " OK AUTHENTICATE completed")
                else:
                    self.send(tag + " NO [AUTHENTICATIONFAILED] Invalid credentials (Failure)")
            elif verb == "LOGOUT":
                self.send("* BYE fakemail logging out")
                self.send(tag + " OK LOGOUT completed")
                return
            elif verb == "NOOP":
                self.send(tag + " OK NOOP completed")
            elif verb == "EXAMINE" and logged and rest.strip('"').upper() == "INBOX":
                mail = self.select(tag, verb)
            elif mail is not None and verb in ("UID", "FETCH"):
                by_uid = verb == "UID"
                if by_uid:
                    verb, _, rest = rest.partition(" ")
                    verb = verb.upper()
                # (only what marks nothing read: a plain BODY[] would)
                if verb == "FETCH" and "BODY[" not in rest.upper():
                    self.fetch(tag, mail, by_uid, rest)
                elif verb == "SEARCH" and by_uid and rest.upper().startswith("UID "):
                    found = sorted(self.chosen(rest[4:], [uid for uid, _ in mail]))
                    self.send("* SEARCH" + "".join(" %d" % n for n in found))
                    self.send(tag + " OK SEARCH completed")
                else:
                    self.send(tag + " BAD Not here")
            else:
                self.send(tag + " BAD Unknown command")

    @staticmethod
    def astrings(text):
        """LOGIN's two arguments: quoted strings (\\ and " escaped) or atoms"""
        out = []
        i = 0
        while i < len(text) and len(out) < 2:
            if text[i] == " ":
                i += 1
            elif text[i] == '"':
                i += 1
                word = ""
                while i < len(text) and text[i] != '"':
                    if text[i] == "\\" and i + 1 < len(text):
                        i += 1
                    word += text[i]
                    i += 1
                out.append(word)
                i += 1
            else:
                end = text.find(" ", i)
                end = len(text) if end < 0 else end
                out.append(text[i:end])
                i = end
        while len(out) < 2:
            out.append("")
        return out


class POPSession(IncomingSession):
    kind = "POP"

    def lines(self, data):
        """A multi-line answer's lines, dot-stuffed, and the dot that ends it"""
        for line in data.split(b"\r\n"):
            self.sock.sendall((b"." if line.startswith(b".") else b"") + line + b"\r\n")
        self.send(".")

    def run(self):
        args = self.args
        mail = None             # the mailbox, once logged in
        if args.tls:
            try:
                self.start_tls()
            except (ssl.SSLError, OSError) as e:
                log("TLS refused by the client: %s" % e)
                return
        stamp = "<%d.%d@fakemail>" % (os.getpid(), id(self))
        time.sleep(args.greet_delay)
        self.send("+OK fakemail POP3 ready (tests only) " + stamp)
        user = None
        while True:
            raw = self.readline()
            if raw is None:
                return
            line = raw.decode("utf-8", "replace")
            verb, _, rest = line.partition(" ")
            verb = verb.upper()
            log("<- POP %s" % (verb if verb in ("PASS", "APOP", "AUTH") else line))
            refused = "-ERR [AUTH] Username and password not accepted."
            if verb == "CAPA":
                self.send("+OK Capability list follows")
                for c in ["USER", "SASL CRAM-MD5"] + (["STLS"] if args.starttls and not self.secure else []):
                    self.send(c)
                self.send(".")
            elif verb == "STLS" and args.starttls and not self.secure:
                self.send("+OK Begin TLS negotiation")
                try:
                    self.start_tls()
                except (ssl.SSLError, OSError) as e:
                    log("TLS refused by the client: %s" % e)
                    return
            elif verb == "USER":
                user = rest
                self.send("+OK send PASS")
            elif verb == "PASS":
                ok = self.login_ok(user, rest)
                mail = self.mailbox() if ok else None
                self.send("+OK logged in" if ok else refused)
            elif verb == "APOP":
                name, _, digest = rest.rpartition(" ")
                wanted = hashlib.md5((stamp + (args.password or "")).encode()).hexdigest()
                ok = name == args.user and hmac.compare_digest(digest, wanted)
                log("%s the POP APOP login of %s" % ("took" if ok else "refused", name))
                mail = self.mailbox() if ok else None
                self.send("+OK logged in" if ok else refused)
            elif verb == "AUTH" and rest.upper() == "CRAM-MD5":
                ok = self.cram("+ ")
                mail = self.mailbox() if ok else None
                self.send("+OK logged in" if ok else refused)
            elif verb == "QUIT":
                self.send("+OK bye")
                return
            elif verb == "NOOP":
                self.send("+OK")
            elif mail is None and verb in ("STAT", "LIST", "UIDL", "RETR", "TOP"):
                self.send("-ERR log in first")
            elif verb == "STAT":
                self.send("+OK %d %d" % (len(mail), sum(len(m) for _, m in mail)))
            elif verb in ("LIST", "UIDL") and not rest:
                self.send("+OK")
                for i, (name, data) in enumerate(mail):
                    self.send("%d %s" % (i + 1, name if verb == "UIDL" else len(data)))
                self.send(".")
            elif verb in ("RETR", "TOP") and not (verb == "TOP" and args.no_top):
                numbers = rest.split()
                if not numbers or not numbers[0].isdigit() or not 1 <= int(numbers[0]) <= len(mail):
                    self.send("-ERR no such message")
                    continue
                data = mail[int(numbers[0]) - 1][1]
                if data.endswith(b"\r\n"):
                    data = data[:-2]
                if verb == "TOP":
                    head, _, body = data.partition(b"\r\n\r\n")
                    data = head + b"\r\n\r\n" + b"\r\n".join(body.split(b"\r\n")[:int(numbers[1])])
                self.send("+OK")
                self.lines(data)
            else:
                self.send("-ERR unknown command")


def serve(server, listener, session=Session):
    while True:
        try:
            sock, _ = listener.accept()
        except OSError:
            return

        def run(sock=sock):
            try:
                session(server, sock).run()
            except (OSError, ssl.SSLError) as e:
                log("connection ended: %s" % e)
            finally:
                try:
                    sock.close()
                except OSError:
                    pass
        threading.Thread(target=run, daemon=True).start()


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    program = []
    if "--" in argv:
        i = argv.index("--")
        argv, program = argv[:i], argv[i + 1:]
    ap = argparse.ArgumentParser(description="a pretend SMTP server, for tests")
    ap.add_argument("--port", type=int, default=0)
    ap.add_argument("--out", default=".")
    group = ap.add_mutually_exclusive_group()
    group.add_argument("--tls", metavar="CERT.pem", help="TLS from the start (as port 465)")
    group.add_argument("--starttls", metavar="CERT.pem", help="plain, then STARTTLS (as port 587)")
    ap.add_argument("--user", help="the login wanted")
    ap.add_argument("--password", help="its password")
    ap.add_argument("--refuse-rcpt", metavar="ADDR", help="a recipient refused (550)")
    ap.add_argument("--per-connection", type=int, metavar="N", help="messages taken on one connection, then 421")
    ap.add_argument("--greet-delay", type=float, default=0, metavar="S", help="seconds before the greetings")
    ap.add_argument("--take-delay", type=float, default=0, metavar="S", help="seconds before a message is said to be taken")
    ap.add_argument("--oversize", type=int, default=0, metavar="N", help="IMAP says each message is N bytes bigger than it is")
    ap.add_argument("--imap", action="store_true", help="an IMAP server too, the same security")
    ap.add_argument("--pop", action="store_true", help="a POP server too, the same security")
    ap.add_argument("--mailbox", metavar="DIR", help="the IMAP and POP servers' messages: DIR's .eml files")
    ap.add_argument("--no-top", action="store_true", help="a POP server without the TOP command")
    args = ap.parse_args(argv)

    server = Server(args)
    cert = args.tls or args.starttls
    if cert:
        key = os.path.splitext(cert)[0] + ".key"
        server.tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        server.tls.load_cert_chain(cert, key)
        with open(cert) as f:
            der = ssl.PEM_cert_to_DER_cert(f.read())
        digest = hashlib.sha256(der).hexdigest().upper()
        log("its certificate %s, SHA-256 %s" % (os.path.basename(cert),
            ":".join(digest[i:i + 2] for i in range(0, 64, 2))))
    def listen(port):
        listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.bind(("127.0.0.1", port))
        listener.listen(8)
        return listener
    try:
        listener = listen(args.port)
        others = []
        if args.imap:
            others.append(("IMAP", "NEWTON_MAIL_IMAP", listen(0), IMAPSession))
        if args.pop:
            others.append(("POP", "NEWTON_MAIL_POP", listen(0), POPSession))
    except OSError as e:
        log("cannot listen: %s" % e)
        return 1
    port = listener.getsockname()[1]
    security = "tls" if args.tls else "starttls" if args.starttls else "plain"
    log("an SMTP server at 127.0.0.1:%d (%s)" % (port, security))
    env = dict(os.environ, NEWTON_MAIL_SERVER="127.0.0.1:%d" % port, NEWTON_MAIL_SECURITY=security)
    for kind, name, other, session in others:
        log("an %s server at 127.0.0.1:%d (%s)" % (kind, other.getsockname()[1], security))
        env[name] = "127.0.0.1:%d" % other.getsockname()[1]
        threading.Thread(target=serve, args=(server, other, session), daemon=True).start()
    thread = threading.Thread(target=serve, args=(server, listener), daemon=True)
    thread.start()
    if not program:
        try:
            thread.join()
        except KeyboardInterrupt:
            pass
        return 0
    if os.path.exists(program[0]):
        program[0] = os.path.abspath(program[0])		# (Windows will not run a relative path with slashes)
    proc = subprocess.Popen(program, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env)
    for raw in proc.stdout:
        sys.stdout.buffer.write(raw)
        sys.stdout.buffer.flush()
    status = proc.wait()
    listener.close()
    log("%d message(s); the program answered %d" % (server.count, status))
    return status


if __name__ == "__main__":
    sys.exit(main())
