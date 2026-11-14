---
paths:
  - "src/Core/Input/**"
  - "src/Core/Hotkeys/**"
  - "src/Features/Keyboard/Autocorrect/Tracker/**"
  - "tests/Input/**"
---

# Input pipeline

## Model

- One input thread (message-only loop, `THREAD_PRIORITY_HIGHEST`) owns the hooks, the router and every
  stage's state; `Input::Post` hands work to it.
- A consumer is a stage with an `Order`. Verdicts: `Next`, `Deliver` (to the app, skipping later stages),
  `Consume`, `Suppress` (drops this one event, an up too, and claims nothing: the stage keeps the app's
  picture of the key itself).
- Hooks on demand: `WH_KEYBOARD_LL` only while an enabled stage wants keys, `WH_MOUSE_LL` only for
  buttons. Moves and the wheel go straight to `CallNextHookEx`.
- `OnKey` is O(1) and allocates only to hand work off. Slow work goes to the stage's pre-created
  `PTP_WORK` and comes back through `Post`. Never `GetAsyncKeyState`: a stage tracks modifiers from its
  own stream.

## Routing

- `dwExtraInfo` holds a signature and a level, the sending stage's index + 1. Our event at level L
  reaches only the stages after L; physical and foreign injected input starts at the first. Edits and
  replays carry `EditLevel` (0xFF) and reach no stage. This is AutoHotkey's SendLevel: a remap to
  Backspace must still reach the word buffer.
- A stage that consumes a down owns that vk until its up; a stage never gets an up without its down.
- A `Consume` on a down the app already saw (stage enabled or router reset while the key was held)
  swallows that event only and takes no ownership, so the up reaches the app.
- `SendInput` from inside the proc re-enters the hook before it returns: update state before `Send`.
- A hook set change or a desktop switch (lock, UAC) resets the router and calls every `OnReset`, and so
  does `Input::Stop` before the hooks go: a stage releases what it holds. Owners are cleared after the
  calls, so what a stage sends while resetting still meets the stage that ate the key.

## Hold and edits

- `Input::Edit(work, landed)` holds delivery (ring of 64: keys and buttons, moves pass) and runs `work`
  on the threadpool, which posts `Commit(id, edit)`: one `SendInput` of edit + replay. One hold at a time.
- The hold ends only once every event it sent came back through our hook. A 150 ms timeout or a full
  ring replays without an edit.
- Edits never queue on `Dispatcher`: its worker runs slow COM and WASAPI calls. The multi-press wait is
  `HotkeyService`'s own timer, resolved on the input thread; `Dispatcher` is a plain queue.
- Replayed input is injected: apps that reject injection must be excluded from text features.
- An `ActionFlags::EditsText` action starts its edit in-proc when the hotkey fires; its sound and
  notification run only if `Commit` sent text.

## Stages

| Id | Order | Owner | Enabled while |
|---|---|---|---|
| `hotkeys.capture` | 0 | `Core/Hotkeys` | a dialog captures keys (it eats input; a plain left or right click goes through and binds nothing, unless the dialog asked for it as a remap target) |
| `remap` | 100 | `Features/Remap` | a remap rule parses |
| `hotkeys` | 200 | `Core/Hotkeys` | a hotkey is registered |
| `kbd.text` | 300 | `Features/Keyboard` | convert is bound, autocorrect is on or a snippet exists |

`remap` consumes the down and sends the target keys at its own level, so hotkeys and `kbd.text` see the
result, never the physical key. A rule's trigger is a key alone, which fires under any held keys and lets
them go along (`H -> J`: Ctrl+H sends Ctrl+J), or a combination, which fires only on exactly its keys as
tracked from its own stream (`RemapState`: the physical keys let through, in the order pressed, so a release
anywhere leaves the rest). A combination's other keys the app holds are sent up first (lifted), their repeats
dropped, and given back, if still held, once the last target is up; a tap of the unassigned `0xE8` beside
both keeps a lone Alt or Win release from opening a menu or Start. A combination wins over the key alone,
then an app's rule over the global one; a rule onto itself in an app cancels the global rule there. Mouse
buttons count as keys on both sides, except that a plain left or right click is never a trigger (as a target
it is sent); the stage asks for the mouse hook while a trigger or a target names a button, so a physical
click and a sent one share the button. A sent click lands under the cursor and never repeats (a second down
reads as a double click).

It tracks per key what the app was told: a target goes up only once no source and no physical press holds it
(`F1 -> Ctrl` and `F2 -> Ctrl` held together, or a real Ctrl under them), and a physical edge the app already
has or must not see is `Suppress`ed, the key's up then sent by the stage. Repeats send the target's last key
and the up releases what that key pressed, whatever app is in front by then. Per-app rules read
`Foreground::Current()` only for a key that has one; rules are looked up by hash, not scanned. It releases
what it holds and gives back what it lifted on `OnReset` (so on `Input::Stop` too) and before a new table
lands; the settings window suspends it (`Lifecycle`).

## Test and open

- `tests/Input/RouterTest.cpp` drives the router and hold with synthetic events, `tests/Remap/RemapStateTest.cpp`
  the remap stage under the real router with the app's key state in memory; `.\tests\Input\HotkeyProbe.ps1
  [-Autocorrect]` and `.\tests\Remap\RemapProbe.ps1` drive the real hooks on MinSizeRel.
- Measure the hold timeout and the thread priority; is `GetKeyState(VK_CAPITAL)` right on this thread.
