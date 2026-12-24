#!/usr/bin/env python3
"""Play the browser's part to newton's web debugger.

Purpose
    The ctest host.NewtonDebuggerWeb: the debugger's web server
    (src/host/HostDebugWeb.cpp) asked what its page (HostDebugger.html)
    asks, while src/host/demo/debuggerweb.ns goes wrong in one way after
    another.

Usage
    python tools/host/debugweb.py -- newton [args...] --debugger web:0 --script src/host/demo/debuggerweb.ns

Inputs / outputs
    The program is run and its output passed on; its address and key are
    read from the line it prints ("[host] the debugger: http://...#key").
    Each check prints "debugweb: <what>: ok" or "... FAILED"; the exit
    status is 0 when all held and the program ended by itself.

    What a check needs is waited for, never a fixed time.  (The page that
    goes away is found out by the server's heartbeat and the wait
    HostDebugger.cpp's kWebGoneSeconds gives it, some 20 seconds.)
"""

import http.client
import json
import os
import re
import subprocess
import sys
import threading
import urllib.parse

WAIT = 60


class Failed(Exception):
    pass


class Page:
    """The page: its stream of states, and what it asks."""

    def __init__(self, port, key):
        self.port, self.key = port, key
        self.stream = http.client.HTTPConnection("127.0.0.1", port, timeout=WAIT)
        self.stream.request("GET", "/events", headers={"X-Debugger-Key": key})
        self.events = self.stream.getresponse()

    def state(self, wanted):
        """The next event with that state waited for."""
        while True:
            line = self.events.readline()
            if not line:
                raise Failed("the stream ended before state %d" % wanted)
            if line.startswith(b"data: ") and json.loads(line[6:])["state"] == wanted:
                return

    def leave(self):
        self.events.close()
        self.stream.close()

    def ask(self, verb, **fields):
        status, answer = post(self.port, self.key, dict(fields, verb=verb))
        if status != 200:
            raise Failed("%s: %d %s" % (verb, status, answer))
        return answer


def post(port, key, fields, headers=None):
    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=WAIT)
    try:
        connection.request("POST", "/ask", urllib.parse.urlencode(fields),
                           headers=headers if headers is not None else {"X-Debugger-Key": key})
        response = connection.getresponse()
        return response.status, json.loads(response.read())
    finally:
        connection.close()


def get(port, path, headers):
    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=WAIT)
    try:
        connection.request("GET", path, headers=headers)
        response = connection.getresponse()
        return response.status, dict(response.getheaders()), response.read() if path != "/events" or response.status != 200 else b""
    finally:
        connection.close()


def drive(port, key, check, opened):
    status, headers, page = get(port, "/", {})
    check("the page", status == 200 and b"Newton debugger" in page and "Content-Security-Policy" in headers)
    check("no key, no stream", get(port, "/events", {})[0] == 403)
    check("a wrong key", post(port, "x" * 8, {"verb": "run", "text": "1"})[0] == 403)
    check("the key's beginning", post(port, key[:4], {"verb": "run", "text": "1"})[0] == 403)
    check("nothing else there", get(port, "/../newton", {"X-Debugger-Key": key})[0] == 404)

    # (the first script waits for a page: nothing is stopped until there is one)
    check("nothing stopped", post(port, key, {"verb": "stopped"})[0] == 409)
    page = Page(port, key)
    page.state(1)
    s = page.ask("stopped")
    here = s["index"]
    named = {c["index"]: c for c in s["calls"]}
    check("what went wrong", "-48418" in s["text"])
    check("the call that failed", named[here]["name"] == "dwThing:total" and named[here - 1]["name"] == "dwThing:outer")
    rows = {r["label"]: r for r in page.ask("variables", index=here)["rows"]}
    check("its variables", rows["x"]["text"] == "8" and rows["n"]["set"] == "n := 7")
    inside = {r["label"]: r for r in page.ask("open", id=rows["self"]["id"])["rows"]}
    check("a value opened", inside["names"]["text"] == "nil" and inside["names"]["set"] == "self.names := nil")
    # (every kind of character there and back: quoted, escaped, beyond Latin-1 and beyond 16 bits)
    text = "\"\\ é “ \U0001F600"
    r = page.ask("run", index=here, text='"\\"\\\\ é “ \U0001F600"')["row"]
    check("text there and back", r["text"] == '"' + text + '"')
    check("a line that fails", "-48418" in page.ask("run", index=here, text="Length(nil)")["error"])
    check("a line that cannot be read", "syntax" in page.ask("run", index=here, text="x +")["error"])
    check("no such call", "error" in page.ask("variables", index=99999))
    check("a call that cannot be restarted", "error" in page.ask("restart", index=s["count"] - 1))
    page.ask("run", index=here, text="n := 100")
    rows = {r["label"]: r for r in page.ask("variables", index=here)["rows"]}
    check("a variable set", rows["n"]["text"] == "100")
    page.ask("run", index=here, text="self.names := [1, 2]")
    check("restarted", page.ask("restart", index=here).get("going"))
    page.state(0)

    page.state(1)
    s = page.ask("stopped")
    check("a value answered", page.ask("answer", index=s["index"], text="x div 4").get("going"))

    page.state(0)
    page.state(1)
    s = page.ask("stopped")
    more = page.ask("calls", **{"from": s["count"] - 101})["calls"]
    check("a deep stack, a hundred at a time", s["count"] > 1000 and len(s["calls"]) == 100 and more[0]["index"] == s["count"] - 101)
    page.ask("answer", index=s["index"], text="7")

    page.state(0)
    page.state(1)
    page.ask("stop")

    page.state(0)
    page.state(1)
    s = page.ask("stopped")
    named = {c["index"]: c["name"] for c in s["calls"]}
    check("a view's drawing", named[s["index"]].endswith("viewDrawScript"))
    views = {r["label"]: r for r in page.ask("views")["rows"]}
    check("the open views", "dwView" in views and "180 x 60" in views["dwView"]["text"])
    slots = {r["label"]: r for r in page.ask("open", id=views["dwView"]["id"])["rows"]}
    check("a view's slots", "viewCObject" in slots)
    page.ask("run", index=s["index"], text='self.label := "drawn"')
    page.ask("restart", index=s["index"])

    page.state(0)
    page.state(1)
    page.leave()
    page = Page(port, key)          # (come back, perhaps in time ...)
    page.leave()                    # (... and gone for good)
    if not opened.wait(WAIT):
        raise Failed("no window opened on the Newton")
    page = Page(port, key)
    page.state(2)
    check("on the Newton's screen instead", post(port, key, {"verb": "stopped"})[0] == 409)
    page.leave()


def main():
    if "--" not in sys.argv:
        print(__doc__)
        return 2
    program = sys.argv[sys.argv.index("--") + 1:]
    if os.path.exists(program[0]):              # (Windows finds no relative path with forward slashes)
        program[0] = os.path.abspath(program[0])
    process = subprocess.Popen(program, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    found = threading.Event()
    opened = threading.Event()
    address = []

    def output():
        for line in process.stdout:
            line = line.decode("utf-8", "replace").rstrip()
            print(line, flush=True)
            m = re.search(r"the debugger: http://127\.0\.0\.1:(\d+)/#(\w+)", line)
            if m:
                address.extend((int(m.group(1)), m.group(2)))
                found.set()
            if "the debugger is on the Newton's screen" in line:
                opened.set()

    reader = threading.Thread(target=output, daemon=True)
    reader.start()
    failed = []

    def check(what, ok):
        print("debugweb: %s: %s" % (what, "ok" if ok else "FAILED"), flush=True)
        if not ok:
            failed.append(what)

    try:
        if not found.wait(WAIT):
            raise Failed("no address printed")
        drive(address[0], address[1], check, opened)
        process.wait(WAIT)
        reader.join(WAIT)
    except (Failed, OSError, http.client.HTTPException, subprocess.TimeoutExpired, KeyError, ValueError) as e:
        check("%s: %s" % (type(e).__name__, e), False)
        process.kill()
    print("debugweb: %s" % ("done" if not failed else "%d FAILED" % len(failed)), flush=True)
    return 1 if failed or process.returncode != 0 else 0


if __name__ == "__main__":
    sys.exit(main())
