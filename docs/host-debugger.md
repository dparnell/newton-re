# The debugger on the screen

An error that no NewtonScript handler takes can stop the script where it is
and open a window on it, as Smalltalk's and Common Lisp's debuggers do.  The
script is still there: its calls can be looked at, its variables changed, a
function replaced, and the script then goes on from the call chosen.

## Switching it on

Any of:

- Prefs, Developer, "Debugger at errors";
- `newton --debugger screen`, or `NEWTON_DEBUGGER=1` in the environment (on
  from the boot);
- `|HostDebugger:host|:Switch(true)` from a script (`nil` for off;
  `HostDebuggerOn()` asks).

It is not kept over a restart, as nothing on the Developer page is.  While it
is on the interpreter runs its slow loop, so that the stack is exact, and the
machine is slower for it.

## The window

- What went wrong, in words, with the exception's name and number.
- **The calls**, the innermost first, each with what it is in the middle of
  (`myApp:total  at Length`).  A tap chooses one.
- **Variables** of the call chosen: `self`, its arguments and locals, and a
  closure's outer ones.  A frame or array tapped is looked into, a level at a
  time; the heading tapped goes back.  A plain value tapped is put in the line
  below as an assignment, to be changed.
- **Do**: a line of NewtonScript, run in the call chosen when Run is tapped or
  Return pressed.  The call's variables and `self` are the line's, and what it
  sets is set in the call.  `self.total := func(x) ...` replaces a method.
- **Continue**: the error goes where it would have gone without the debugger.
- **Restart**: the call chosen is made again, with its arguments as they are
  now, by the function in its place now.
- **Return**: the call chosen answers the value of the line instead.
- **Stop**: the script is abandoned, with no error reported.
- "Do not stop here for this error again" lets that error at that place by
  until the debugger is next switched on.

`Debugger()` in a script opens the window there; Continue goes on after it.
`BreakLoop()` and breakpoints come to the window too while it is on, and with
`breakOnThrows := true` so do exceptions that a handler would take.

## In a web browser

The debugger can be a page in a browser instead of a window on the Newton.  The
Newton's screen is then left as the script had it - half drawn, when a
`viewDrawScript` went wrong - and a real keyboard is to hand for a machine that
has none.  Any of:

- Prefs, Developer, "in a web browser", under "Debugger at errors"; "Let other
  computers connect" lets a browser on another machine in;
- `newton --debugger web[:port]` for a browser on this computer, or
  `--debugger lan[:port]` for one on any that can reach it (port 8086 unless
  one is given; if something is there already, one of the next nine; 0 for any
  free one);
- `NEWTON_DEBUGGER=web` or `lan`, the same with a port;
- `|HostDebugger:host|:SwitchWeb(true, others, port)` from a script.

The address is printed where newton was started, with the key the page wants
after a `#`:

```
[host] the debugger: http://127.0.0.1:8086/#qs4urszt
```

and is on the Developer page, address and key apart; the page asks for a key it
was not given.  **Keep the page open**: it waits, and shows a script as it stops.
It has what the window has, with values opened in place as a tree, and

- the lines run so far with their answers (the up arrow brings a line back);
- **Open views**: the views on the screen, each with its place and size.  The
  arrow opens the views in it, its name shows its slots.

When no page is open the debugger opens on the Newton's screen as before, and
so it does when the page has been gone for 20 seconds while a script waits: a
stopped script always has somebody who can let it go.

While a script waits for a browser the Newton does not answer the pen; its
window still closes, and its other tasks run.

### Who can use it

The page runs any NewtonScript it is given, so the server is careful of who
asks:

- it is off until it is switched on, and nothing keeps it on over a restart;
- it listens to this computer alone unless others are asked for;
- each request but the empty page itself must carry the key, eight characters
  made anew each time the server starts, in a header of its own - which a page
  of another site cannot send.

It is plain HTTP: on a network where others can listen in they can read the
key.  Let other computers connect only on one you trust.

## What it does not do

- It shows no source and does not step: a function carries its bytecode and
  its variables' names, not its source.
- One script is debugged at a time.  An error made while the window is open,
  by the line or by anything else, is handled as it is without the debugger.
- Restart does not undo what the call had already done.
- The T-Deck's build leaves it out (`host/esp32`), and its Developer page has
  no switch.

## How it works

`TInterpreter::HandleException` calls `gDebuggerHook` (`frames/Interpreter.h`)
before anything is unwound, when no handler of the script's would take the
exception (`WillHandle`).  The hook (`host/HostDebugger.cpp`) opens
`host/HostDebugger.ns`'s window with `view:ModalDialog()`, so the script waits
inside the ROM's own fork of the newt world, which runs the machine on another
interpreter; the natives look at the stopped one through `TNSDebugAPI`.

Restart and Return cut the stacks back to the call.  When that call belongs to
an outer run of the interpreter (the script went through C++, `Perform` or a
view's script), `evt.ex.host.debugger.unwind` is thrown as far as that run.  It
is an `evt.ex` so that the C++ between cleans up after itself; no NewtonScript
handler is shown it and `ExceptionNotify` does not report it.

Three things the window needs that an ordinary dialog does not:

- room on a full stack: a recursion without an end stops at the limit, so the
  stacks have 4096 refs beyond it (`DebuggerRoom`) for the debugger;
- a port of its own: a script stopped in a `viewDrawScript` has the port
  clipped to its view;
- the screen drawn again afterwards: the update that such a script is inside
  loses what the closing window uncovers.

In a browser there is no dialog and no fork: `Stopped` answers the page's
questions one after another (`StoppedOnWeb`), and the newt task sleeps between
them, as the terminal's break loop does.  The server (`host/HostDebugWeb.cpp`)
is a thread outside the Newton over `hal/host/HostSockets.h`; it passes a
question to the newt task and its answer back, and tells the pages through a
stream (`/events`) when a script stops, which is also how it knows whether one
is open.  `ReleaseScreenLock` lets what a stopped drawing has drawn so far be
seen.  The page is `host/HostDebugger.html`, built into `newton`.

## Tests

`src/host/demo/debugger.ns`, ctests `host.NewtonDebugger.<size>` at 240x320,
320x480, 480x320 and 810x1080: the pen and the keys, a function replaced,
Restart and Return in and through C++, Continue, `breakOnThrows`,
`Debugger()`, an error passed by, a recursion without an end, Stop, and an
error in a `viewDrawScript`.  `host.NewtonDebuggerAtBoot` is `NEWTON_DEBUGGER`,
`host.NewtonDebuggerWeb` the web server (`tools/host/debugweb.py` plays the
browser, `demo/debuggerweb.ns` goes wrong for it), and
`host.NewtonDeveloperPanel` the switches.
