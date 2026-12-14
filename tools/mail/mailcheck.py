#!/usr/bin/env python3
"""mailcheck.py - checks a message tools/mail/fakemail.py received.

    tools/mail/mailcheck.py DIR/mail-N.eml [--from ADDR] [--to ADDR]...
                            [--cc ADDR]... [--bcc ADDR]... [--subject TEXT]
                            [--text TEXT]...

It reads the message (mail-N.eml) and its envelope (mail-N.json, beside it)
with Python's own email parser, so the Newton's message is judged by an
implementation other than the one that wrote it:

  * the headers a message must have (Date, From, Message-ID) and that they
    parse (the date as RFC 5322 has it);
  * --from: the From address and the envelope's sender;
  * --to / --cc: in that header and among the envelope's recipients;
  * --bcc: among the envelope's recipients and in no header;
  * --subject: the decoded Subject (RFC 2047 words undone);
  * --text: in the decoded body (quoted-printable and UTF-8 undone).

--subject and --text take \\uXXXX for a character outside ASCII (a ctest's
command line stays ASCII on every host).

Prints "mailcheck: passed" or what was wrong ("mailcheck: FAILED ...", exit
status 1).  Used by the host.NewtonMail* ctests (docs/comms/mail.md).
"""

import argparse
import email
import email.policy
import email.utils
import json
import os
import re
import sys


def main(argv=None):
    ap = argparse.ArgumentParser(description="check a message fakemail.py received")
    ap.add_argument("message")
    ap.add_argument("--from", dest="sender")
    ap.add_argument("--to", action="append", default=[])
    ap.add_argument("--cc", action="append", default=[])
    ap.add_argument("--bcc", action="append", default=[])
    ap.add_argument("--subject")
    ap.add_argument("--text", action="append", default=[])
    args = ap.parse_args(argv)
    unescape = lambda t: re.sub(r"\\u([0-9a-fA-F]{4})", lambda m: chr(int(m.group(1), 16)), t)
    if args.subject is not None:
        args.subject = unescape(args.subject)
    args.text = [unescape(t) for t in args.text]

    problems = []
    try:
        with open(args.message, "rb") as f:
            raw = f.read()
        with open(os.path.splitext(args.message)[0] + ".json") as f:
            envelope = json.load(f)
    except OSError as e:
        print("mailcheck: FAILED: %s" % e)
        return 1
    message = email.message_from_bytes(raw, policy=email.policy.default)

    for name in ("Date", "From", "Message-ID", "MIME-Version"):
        if message[name] is None:
            problems.append("no %s header" % name)
    if message["Date"] is not None and email.utils.parsedate_to_datetime(str(message["Date"])) is None:
        problems.append("the Date does not parse: %r" % str(message["Date"]))
    for line in raw.split(b"\r\n"):
        if len(line) > 998:
            problems.append("a line longer than 998 characters")

    def addresses(header):
        values = message.get_all(header) or []
        return [a.lower() for _, a in email.utils.getaddresses([str(v) for v in values])]

    rcpts = [r.lower() for r in envelope.get("to", [])]
    if args.sender:
        if args.sender.lower() not in addresses("From"):
            problems.append("From is %r, not %s" % (str(message["From"]), args.sender))
        if (envelope.get("from") or "").lower() != args.sender.lower():
            problems.append("the envelope's sender is %r, not %s" % (envelope.get("from"), args.sender))
    for header, wanted in (("To", args.to), ("Cc", args.cc)):
        for a in wanted:
            if a.lower() not in addresses(header):
                problems.append("%s has no %s (it is %r)" % (header, a, str(message[header])))
            if a.lower() not in rcpts:
                problems.append("%s is not among the envelope's recipients %r" % (a, rcpts))
    for a in args.bcc:
        if a.lower() not in rcpts:
            problems.append("bcc %s is not among the envelope's recipients %r" % (a, rcpts))
        if a.lower() in raw.decode("utf-8", "replace").lower():
            problems.append("bcc %s is in the message itself" % a)
    if args.subject is not None and str(message["Subject"]) != args.subject:
        problems.append("the Subject is %r, not %r" % (str(message["Subject"]), args.subject))
    body = message.get_body(("plain",))
    text = body.get_content() if body is not None else ""
    for t in args.text:
        if t not in text:
            problems.append("the text has no %r (it is %r)" % (t, text[:300]))

    if problems:
        for p in problems:
            print("mailcheck: FAILED: %s" % p)
        return 1
    print("mailcheck: %s from %s, %r: passed" % (os.path.basename(args.message),
          envelope.get("from"), str(message["Subject"])))
    return 0


if __name__ == "__main__":
    sys.exit(main())
