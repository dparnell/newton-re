# The debugger on the screen

An error that no NewtonScript handler takes can stop the script where it is
and open a window on it, as Smalltalk's and Common Lisp's debuggers do.  The
script is still there: its calls can be looked at, its variables changed, a
function replaced, and the script then goes on from the call chosen.

## Switching it on

Any of:

- Prefs, Developer, "Debugger at errors";
- `NEWTON_DEBUGGER=1` in the environment (on from the boot);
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

## Tests

`src/host/demo/debugger.ns`, ctests `host.NewtonDebugger.<size>` at 240x320,
320x480, 480x320 and 810x1080: the pen and the keys, a function replaced,
Restart and Return in and through C++, Continue, `breakOnThrows`,
`Debugger()`, an error passed by, a recursion without an end, Stop, and an
error in a `viewDrawScript`.  `host.NewtonDebuggerAtBoot` is `NEWTON_DEBUGGER`,
and `host.NewtonDeveloperPanel` the switch.
