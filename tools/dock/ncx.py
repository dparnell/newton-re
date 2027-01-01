#!/usr/bin/env python3
"""A stand-in for Newton Connection for Mac OS X (NCX), over plain TCP.

Purpose
    NCX listens, a Newton with a TCP dock module (Dock TCP) calls it, and then
    the desktop speaks first, whenever its user presses a button.  This plays
    that desktop, in the order NCX 3.0.2 was seen to send its commands
    (2027-01-01), against a newton whose docker is connected over the host's
    TCP tool (src/host/demo/dock-ncx.ns; ctests host.NewtonDockNCX):

    - the introduction, then a command once the Newton idles: it must see it
      come ('sbav, comms/host/HostTCPTool.cpp);
    - a backup of a soup, changes made on the Newton, and a second backup: what
      changed is sent, the ids of the rest;
    - a restore, the connection closed in the middle of an entry: the Newton
      keeps what it has and docks again;
    - the whole restore: the soup as it was backed up, ids and all.

Usage
    python tools/dock/ncx.py --spawn <newton and its arguments...>

Inputs / outputs
    Listens on a free port of 127.0.0.1, which the newton finds in the
    environment variable DOCK_PORT.  Prints each step; exits 1 (and stops the
    newton) at the first that is not as it should be.  Every step waits for the
    one before, none for a time: the limits are for a Newton that no longer
    answers.
"""

import argparse
import os
import socket
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dock import DockSession  # noqa: E402
import newtondes  # noqa: E402
import nsof  # noqa: E402
from nsof import Symbol  # noqa: E402

SOUP = "ncx.py test"
ENTRIES = 20
RESTORED = 8                    # the entries restored before the cut
TIMEOUT = 100                   # seconds the Newton may take to answer, however busy the host


class TCPLink:
    def __init__(self, sock):
        self.sock = sock
        sock.settimeout(TIMEOUT)
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)

    def receive(self):
        data = self.sock.recv(65536)
        if not data:
            raise EOFError("the Newton closed the connection")
        return data

    def send(self, data):
        self.sock.sendall(data)


def check(ok, what):
    print("ncx.py: %s%s" % (what, "" if ok else ": WRONG"), flush=True)
    if not ok:
        raise RuntimeError(what)


class NCXSession(DockSession):
    def read_command(self):
        while True:
            cmd, data = super().read_command()
            if cmd != b"helo":          # (the Newton's keep-alive)
                return cmd, data

    def ok(self, cmd, data=b""):
        """A command answered by 'dres' 0."""
        self.write_command(cmd, data)
        result = struct.unpack(">i", self.expect(b"dres")[:4])[0]
        if result != 0:
            raise RuntimeError("%s: the Newton says %d" % (cmd.decode(), result))

    def call(self, function, *args):
        self.write_command(b"cgfn", nsof.encode({Symbol("function"): Symbol(function), Symbol("args"): list(args)}))
        return nsof.decode(self.expect(b"cres"))

    def since(self, minutes):
        """The time of the last backup ('stme').  ==> the Newton's time now"""
        self.write_command(b"stme", struct.pack(">I", minutes))
        return struct.unpack(">I", self.expect(b"time")[:4])[0]

    def introduction(self):
        """'rtdk' to the desktop's password, as Newton Connection Utilities
        (nothing asked for yet: a session of kind 0), then, the Newton
        idling, the stores, the user's button ('ssyn', 'gsyn') and the store."""
        self.expect(b"rtdk")
        self.write_command(b"dock", struct.pack(">I", 0))
        self.expect(b"name")
        challenge = (0x12345678, 0x9abcdef0)
        self.write_command(b"dinf", struct.pack(">6I", 10, 1, *challenge, 1, 1) + nsof.encode([{
            Symbol("name"): "Newton Connection Utilities", Symbol("id"): 2, Symbol("version"): 1}]))
        theirs = struct.unpack(">3I", self.expect(b"ninf")[:12])[1:]
        self.ok(b"wicn", struct.pack(">I", 63))
        self.write_command(b"stim", struct.pack(">I", 100))
        key = newtondes.char_to_key("")
        if newtondes.decode_nonce(key, struct.unpack(">2I", self.expect(b"pass")[:8])) != challenge:
            raise RuntimeError("the Newton's password is not ours")
        self.write_command(b"pass", struct.pack(">2I", *newtondes.encode_nonce(key, theirs)))
        # (a session of kind 0: no 'dres' to the password.  A command on its
        # heels would be read with it into the docker's pipe, where the idling
        # Newton does not look - BytesAvailable asks the tool alone - so its
        # keep-alive is waited for, which the demo sends once it is connected.)
        while super().read_command()[0] != b"helo":
            pass
        self.write_command(b"gsto")
        store = nsof.decode(self.expect(b"stor"))[0]
        check(True, "the idling Newton heard the desktop")
        self.ok(b"ssyn")
        self.write_command(b"gsyn")
        self.expect(b"sopt")
        self.ok(b"ssto", nsof.encode({Symbol(k): store[Symbol(k)] for k in ("name", "kind", "signature")}))

    def set_soup(self):
        self.ok(b"ssou", (SOUP + "\0").encode("utf-16-be"))

    def make_soup(self):
        name = (SOUP + "\0").encode("utf-16-be")
        self.ok(b"csop", struct.pack(">I", len(name)) + name + b"\0" * (-len(name) % 4) + nsof.encode([]))
        self.set_soup()

    def backup(self, since):
        """==> the entries sent, by id, and the ids of those that have not
        changed (None: the soup has not, 'ndir')."""
        self.set_soup()
        self.since(since)
        self.write_command(b"bksp", struct.pack(">I", 0x7fffffff))
        entries, ids, base = {}, set(), 0
        while True:
            cmd, data = self.read_command()
            if cmd == b"bsdn":
                return entries, ids
            if cmd == b"ndir":
                return entries, None
            if cmd == b"entr":
                entry = nsof.decode(data)
                entries[entry[Symbol("_uniqueID")]] = entry
            elif cmd == b"base":
                base = struct.unpack(">I", data)[0]
            elif cmd == b"bids":
                last = None
                for half in struct.unpack(">%dh" % (len(data) // 2), data)[:-1]:
                    run = range(last + 1, last - half + 1) if half < 0 else [base + half]
                    ids.update(run)
                    last = run[-1]
            else:
                raise RuntimeError("%r in a backup" % cmd)

    def restore(self, entries, cut=None):
        """The soup made anew and the entries put back with their ids; cut:
        the connection closed in the middle of the entry after that many."""
        self.ok(b"rrst")
        self.ok(b"sver", struct.pack(">III", 2, 0x01000000, 0x10003000))
        self.set_soup()
        self.ok(b"dsou")
        self.make_soup()
        self.ok(b"sinf", nsof.encode({Symbol("NCKLastBackupTime"): 1}))
        self.ok(b"ssos", struct.pack(">I", 1234567))
        for i, entry in enumerate(entries.values()):
            if i == cut:
                data = nsof.encode(entry)
                self.link.send(b"newtdockauni" + struct.pack(">I", len(data)) + data[:len(data) // 2])
                self.link.sock.close()
                return
            self.ok(b"auni", nsof.encode(entry))


def sessions(listener):
    """The two connections.  (The socket is closed at the cut; the second is
    the Newton docking again.)"""
    def accept():
        session = NCXSession(TCPLink(listener.accept()[0]))
        session.introduction()
        return session

    newton = accept()
    newton.make_soup()
    for i in range(ENTRIES):
        newton.write_command(b"adde", nsof.encode({Symbol("n"): i, Symbol("text"): "entry %d \u00e9" % i}))
        newton.expect(b"adid")
    saved, unchanged = newton.backup(0)
    check(len(saved) == ENTRIES and not unchanged, "the first backup: %d entries sent" % len(saved))

    # ten minutes later one entry is changed, one removed and one added
    now = newton.since(0)
    newton.call("SetTime", now + 10)
    changed, removed, added = newton.call("DockNCXChange", SOUP)
    sent, unchanged = newton.backup(now + 1)
    check(set(sent) == {changed, added} and sent[changed][Symbol("text")] == "changed"
          and unchanged == set(saved) - {changed, removed},
          "the second backup: %d entries sent, %d unchanged, one gone" % (len(sent), len(unchanged)))
    saved.update(sent)
    del saved[removed]
    sent, unchanged = newton.backup(now + 1000)
    check(not sent and unchanged == set(saved), "the third backup: nothing has changed")

    newton.restore(saved, cut=RESTORED)
    print("ncx.py: cut in the middle of the restore", flush=True)
    newton = accept()
    there, _ = newton.backup(0)
    check(list(there.items()) == list(saved.items())[:RESTORED], "docked again: %d entries are there" % len(there))
    newton.restore(saved)
    there, _ = newton.backup(0)
    check(there == saved, "the whole restore: %d entries as they were backed up" % len(there))
    newton.write_command(b"disc")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--spawn", nargs=argparse.REMAINDER, required=True, help="the newton to run, and its arguments")
    args = ap.parse_args()
    with socket.create_server(("127.0.0.1", 0)) as listener:
        listener.settimeout(TIMEOUT)
        newton = subprocess.Popen(args.spawn, env=dict(os.environ, DOCK_PORT=str(listener.getsockname()[1])))
        try:
            sessions(listener)
            status = newton.wait(timeout=TIMEOUT)
        except (EOFError, OSError, RuntimeError, subprocess.TimeoutExpired) as e:
            print("ncx.py: FAILED: %s: %s" % (type(e).__name__, e), flush=True)
            status = 1
        finally:
            if newton.poll() is None:
                newton.kill()
                newton.wait()
    print("ncx.py: done (%d)" % status)
    sys.exit(1 if status else 0)


if __name__ == "__main__":
    main()
