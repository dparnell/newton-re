# The lock screen: notifications and sleep

A host addition (the ROM has no lock screen): a screen that covers
everything with the time, the date, the notifications applications have
left on it, and a slider dragged across to unlock.  It began as the T-Deck
Pro's (locked from its quick sheet, a finger pulled down from the top
edge); since 2026-10-25 it is installed on every host, it locks by itself
when the machine has been left alone for a time chosen on the Host
preferences page, and **any application can ask whether the screen is
locked and leave a notification on it** - the interface below.  Messages
and Mesh use it.

Sources: `src/host/HostQuickSheet.ns` (the lock screen, the notifications,
the lock before a sleep, the global functions), `src/host/HostQuickSheet.cpp`
/ `.h` (the natives, `HostQuickSheetSetLockSleeps`), the activity count
(`HostNoteUserActivity`, `src/hal/host/HostPower.h`).  Ctest
`host.NewtonLockScreen` (`src/host/demo/lockscreen.ns`); the
applications' use in `host.NewtonMessages.*` and `host.NewtonMesh.*`.

## What the user sees

![The lock screen with notifications](images/lockscreen-notes.png)

- **Locking.** By hand from the T-Deck Pro's quick sheet ("Lock screen"),
  from a script or an application (`ScreenLockNow()`), or by the
  machine's own sleep - the power switch, or Prefs' **Sleep** time, which
  is the auto-lock: the screen is locked before the machine sleeps.
- **Unlocking.** The knob dragged from the slider's left end to its right.
  A press that does not start on the knob does nothing and a knob let go
  short of the end goes back, so a tap anywhere cannot unlock it.
- **Notifications.** Between the date and the slider, newest first, each a
  frame with its title in bold, the time it came at the right (the date if
  not today) and its text below in at most two lines (cut short with
  "..."); as many as fit the screen, then "and N more".  A tap on one
  **chooses** it (its frame drawn thick, "Unlock to open" where the time
  was); a tap on it again leaves it.  At the unlock every notification is
  taken off the lock screen and handed back to its application: the
  chosen one is *opened* (the application shows what it is about), the
  rest are *unlocked* (the application shows what it would have shown had
  the screen not been locked - Messages and Mesh their alert slip).

## The interface

Global functions, defined at boot by the lock screen's `Start` on every
host.  A package that may also run on a real MessagePad (or an older
build) checks for them first: `GetGlobalFn('ScreenLockIsLocked)`.  (The
ROM's own `LockScreen` and `ReleaseScreenLock` are something else -
QuickDraw's screen-update locks - hence the `ScreenLock` prefix.)

| function | returns | what it does |
|---|---|---|
| `ScreenLockIsLocked()` | `true` or `nil` | whether the lock screen is up |
| `ScreenLockNow()` | `true` | locks the screen now (already locked: nothing) |
| `ScreenLockNotify(appSymbol, notification)` | `true`, or `nil` | leaves a notification on the lock screen - `nil`, and nothing kept, when the screen is not locked or the arguments will not do |
| `ScreenLockWithdraw(appSymbol, key)` | how many were taken off | takes the application's notification with that key off the lock screen; `key` `nil`: all of the application's |
| `ScreenLockNotifications()` | an array, newest first | what the lock screen holds: frames `{appSymbol, key, title, text, time, chosen}` (copies: changing them changes nothing) |
| `RegScreenLockChange(callbackID, fn)` | `true` | `fn` called with `true` after the screen locks and `nil` after it unlocks (after the notifications have been handed back); one per `callbackID` (a symbol), a second replacing the first |
| `UnRegScreenLockChange(callbackID)` | `true` | ... no longer |

### The notification frame

```
{key:      'unread,                      // optional: one notification per application and key
 title:    "Text from Ada",              // a string, shown in bold on one line
 text:     "See you at eight",           // a string, wrapped to two lines at most
 time:     Time(),                       // optional: minutes, as Time() gives; now if left out
 Opened:   func() ...,                   // optional: chosen on the lock screen, at the unlock
 Unlocked: func() ...,                   // optional: not chosen, at the unlock
 actions:  [{text: "Answer",             // optional: buttons along the notification's foot
             primary: true,              //   drawn black
             unlock: true,               //   unlock first (the notification then taken off)
             Chosen: func() ...}]}       //   run when tapped
```

- `key` is compared as `=` compares (strings by their characters).
  Notifying again with the same `appSymbol` and `key` **replaces** the
  notification - its words, its time and its place at the top (whether it
  was chosen is kept) - which is how a count of unread messages stays one
  notification.  Different keys make separate notifications.
- `Opened` and `Unlocked` are sent to the frame itself (`note:?Opened()`),
  each inside its own exception handler, so a notification that throws
  does not stop the others being handed back.  Only one of them is ever
  sent, once, and only if the notification is still on the lock screen at
  the unlock (withdrawn: neither).  The chosen notification's `Opened` is
  sent last, so that what it opens is on top.
- `actions` (2026-11-27, for Phone's Decline and Answer) are buttons side
  by side along the notification's foot, the `primary` one black.  A tap on
  one sends its `Chosen` (`action:?Chosen()`, in its own exception
  handler) at once, while the screen stays locked - unless the action says
  `unlock`: then the notification is taken off (neither its `Opened` nor
  its `Unlocked` is sent), the screen unlocks as by the slider (the others
  handed back), and `Chosen` is sent after.  An application withdraws the
  notification itself when what it offered is over (a call no longer
  ringing).
- The lock screen keeps at most 20 notifications; past that the oldest is
  dropped (without `Unlocked`).
- Nothing is queued while the screen is not locked: `ScreenLockNotify`
  answers `nil` and the application tells the user its usual way.

### How an application uses it

The pattern Messages and Mesh follow (`src/comms/host/HostMessages.ns`,
`HostMesh.ns`, "The lock screen"):

```
// news for the user
if GetGlobalFn('ScreenLockIsLocked) and ScreenLockIsLocked()
   and ScreenLockNotify(kAppSymbol, {key: 'news, title: title, text: body,
        Opened:   func() GetGlobalVar('|MyApp:me|):OpenAtNews(),
        Unlocked: func() GetGlobalVar('|MyApp:me|):ShowNewsSlip()}) then
    nil                                   // on the lock screen
else
    :ShowNewsSlip();                      // as before
PlaySound(...);                           // a beep either way

// the news seen some other way (the application opened): taken off
if GetGlobalFn('ScreenLockWithdraw) then
    call GetGlobalFn('ScreenLockWithdraw) with (kAppSymbol, 'news);
```

- Don't treat what came while the screen was locked as seen, even if the
  view that shows it is open behind the lock screen: the user cannot see
  it.  (Messages and Mesh leave such a message unread, and mark it read at
  the unlock when its conversation is the one open.)
- The `Opened`/`Unlocked` closures should find the application through its
  global (as above), not hold on to views that may have closed meanwhile.
- `RegScreenLockChange` is for an application that wants to do something
  itself as the screen locks or unlocks (stop a display that nobody can
  see, refresh one when it can be seen again); notifications do not need
  it.

### Messages and Mesh

While the screen is locked, a text (Messages) or a mesh message (Mesh)
that would have opened or updated the application's alert slip leaves one
notification on the lock screen instead (key `'unread`), updated as the
slip is: the first message's sender and text, then "Messages: 2 unread" /
"Mesh: 2 unread messages" and the latest.  This happens whether or not the
application is open (open, it would otherwise only beep).  At the unlock:

- **chosen** on the lock screen: the application opens at the conversation
  (or the list, when the messages came from more than one) - the slip's
  Show;
- **not chosen**, the application closed: its alert slip comes up saying
  what the notification said;
- **not chosen**, the application open: the conversation open takes in
  what came (read now, if it is the one they came to); no slip.

Opening the application some other way withdraws the notification.

## The lock before a sleep (the auto-lock)

The machine's own sleep locks the screen first, on every host: the lock
screen's power-off function (`RegPowerOff('|QuickSheet:host|, ...)`,
`PowerOffAsked`) locks and draws it when the ROM asks `'okToPowerOff` -
so the power switch and the **idle timer** (Extras, Prefs, **Sleep**: the
ROM's own sleep time, which is the auto-lock; the host has no setting of
its own since 2026-11-02) both leave the lock screen up, and the machine
wakes to it.  (The ROM's idle timer sleeps only on a battery, or with
"sleep on AC power" set.)

| native | |
|---|---|
| `HostUserActivity()` | the count of the user's pen samples and keys (an integer that wraps: only a change of it means anything) - `HostNoteUserActivity`, called by the tablet's and the keyboard's entry points; the locked machine's re-sleep watches it |

On the T-Deck Pro the lock screen also tells the board
(`HostScreenLocked` → `HostDeviceSetLocked`): the keyboard's presses are
left out and its light is off while it is locked.

## Sleep

A host whose screen keeps its picture for nothing - the T-Deck Pro's
e-paper - has the machine **sleep while the screen is locked**
(`HostQuickSheetSetLockSleeps(true)`, `HostLockSleeps()` in NewtonScript;
and the reMarkable with the panel newton's own, `docs/host-remarkable.md`,
"Sleep"; other hosts answer nil and nothing below happens there):

- **The lock sleeps.** `Lock` puts the machine to sleep 1.5 seconds later
  (`SleepLocked`: the root's `GotoSleep`, as the power switch does - the
  ROM's whole power off, the applications' power-off functions asked), the
  lock screen drawn first; the screen keeps showing it
  (`gHostScreenKeepsPicture`, `hal/host/HostScreen.h`: powered off, the
  display is not blanked - DEVIATION, a MessagePad's LCD is dark).  A
  sleep asked for before a later one is not done again (`HostSleepCount`).
- **The machine's own sleep locks the screen.** The lock screen's
  power-off function (`RegPowerOff('|QuickSheet:host|, ...)`,
  `PowerOffAsked`) locks and draws the screen when asked
  `'okToPowerOff` - so the power switch (the T-Deck Pro's BOOT button) and
  the idle timer (Prefs' sleep time) both leave the lock screen up.
- **What wakes it**: a tap or a key (the stroke or the key goes no
  further: the lock screen is still up, and its slider unlocks it); the
  power switch; a message or a call on the 4G module, or a message on the
  mesh (`gHostCellularNews`, `gHostMeshNews` →
  `HostPowerWake(kPowerEventSerialGPI)`: the serial port's ring line, as a
  MessagePad's modem woke it - the ROM's root then sleeps again 45 seconds
  later unless the user does something); an alarm.
- **Asleep again.** Woken while locked, the machine sleeps again once
  the user has left it alone `kAwakeLocked` (20) seconds (`LockedIdle`,
  from the lock screen's idle: the count of the user's activity and of
  the sleeps watched - a wake starts the count again).
- **The wait.** Asleep, the Newton's task waits in
  `PlatformPowerOffSystem`; a device gives it a wait the wake cuts short
  (`gHostSleepWait`, `gHostSleepWake`, `hal/host/Host.h`; the T-Deck
  Pro's a semaphore) so that its processor sleeps too - the host's own
  looks every 10 ms.

On the T-Deck Pro, locked and asleep with every radio on, the board draws
46 mA from its battery against 54 awake (docs/host-tdeck-pro.md, "Battery
life"; `tools/tdeck/powermeter.py --usb-away --locked`).

## Shutting down

**Shut down** ends the machine on every host (2026-11-04, at the owner's
request). It is the last button on the Host preferences page, which every host
has, and it is beside Lock screen on the quick sheet, on the hosts that can open
that. A MessagePad has no off but sleep, so this is a host addition (DEVIATION).

`ShutDown` in `host/HostQuickSheet.ns` runs the ROM's own `PowerOff('user)`, so
that a shut down is as careful as a sleep: every `RegPowerOff` function is asked
`'okToPowerOff` and told `'powerOff`, and one can hold it with
`'holdYourHorses`. The lock screen's own function stands aside. Where the ROM
would sleep, `FPowerOff` calls the host's hook instead
(`HostPowerInsteadOfSleep`, `hal/host/HostPower.h`):

| host | the hook | started again by |
|---|---|---|
| Windows, Linux, macOS | newton's run ends and the window closes, as `HostQuit` ends it (no restart) | running newton |
| reMarkable | the same; AppLoad takes the window away and xochitl is back | AppLoad's launcher |
| Android | the same; the process ends (`AndroidMain.cpp`'s `_exit`) | the launcher |
| T-Deck Max | the charger's BATFET opened (`docs/host-tdeck-max.md`); on USB it cannot, and says so | the side button, or USB |
| T-Deck Pro | the chip in deep sleep (`docs/host-tdeck-pro.md`, "Shut down") | the side button |

A headless newton ends the same way. Both T-Decks leave a screen saying the
device is off and how to start it (`HostPowerOffHint`), since an e-paper looks
the same off as on; both tell the 4G module first (`AT+CPOF`,
`HostCellularPowerGoing`), which comes on again at the next start.

`ShutDownLooked` watches the ROM's `PoweringOff`, every half second, until the
power off is over. If the machine is still up then, the shut down is taken back
and a slip says why: an application said no, or the board would not go.

**Shutdown Newton** on the Extras Drawer's "i" button is a third way to it
(`AskToShutDown`). That one asks "Shutdown Newton?" first, and
once told yes puts up a box saying "End Of Line" for a second and a half before
`ShutDown`; the box goes again if the shut down is taken back. The drawer itself
is unchanged: it adds the global `LicenseeInfoItem` (`{item, action}`), one item
a licensee could give, to the button's menu when it opens
(`romsrc/objects/apps/extrasdrawer.ns`). There is room for one, so if a package
set it first, the host leaves it alone. Ctest `host.NewtonShutDown.menu`
(`demo/shutdownmenu.ns`).

Ctests `host.NewtonShutDown` and `.window` (`demo/shutdown.ns`): the button on
both, a function that refuses, one that holds it, and the run ending.

## Not yet

- The lock screen keeps its layout if the screen is turned while it is up.
- No passcode: the slider is the only way through.
