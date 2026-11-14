# Review follow-up

Work file, not a project doc. Each phase: implement, `.\build.ps1 -Test`, self-review of the diff, commit,
fill in the result. One swarm review at the end.

# Review 2026-10-03 (base 3cb8db8)

Binary size is out of scope now (Z1-Z6 dropped). Low items only when free.
A bug-hunt swarm reviews the two newest commits (3cb8db8, 2e6e573) in the background; what it proves joins Phase 1.

## Phase 1 - bugs
- [x] B1 `SwitchNext` through `SwitchTo`: FORWARD made Windows take the next installed layout, not the ring's.
  Manual check: 3 layouts, ring "en, ru", the Win+R box
- [x] B2 audio duration message read "3.000000 seconds"
- [x] B3 UIAccess: poll for the injected window instead of one look after a fixed 100 ms
- [x] B4 + S3 one atomic UI target in Dispatcher; Overlay and Tray post their own messages; `_postTarget` and
  both hook pointers go
- [x] S7 one `Foreground::Raise` for the context menu and the launcher; the launcher gains the hung-window guard

Result: `src/` -15 lines. The layout ring switches to the ring's next layout in every window, where FORWARD made a
classic Win32 window take the next installed one and the overlay show another. "On top" no longer stays off when the
injected window takes over 100 ms (up to 500 ms, then logged). The UI target is one atomic set once: no data race with
module threads that start first, and nothing is posted before the frame exists. Launching no longer attaches our
worker to a hung foreground app's input queue. KeyboardUiTest now links `Dispatcher.cpp`. Checks: unit tests and
detection bench. Not run live: B1 (it switches the layout), the UIAccess wait, the context menu and launcher raise.

## Phase 1b - bug-hunt swarm over 3cb8db8 and 2e6e573 (3 confirmed, 2 distinct; checked against the code)
- [x] SliderPopup stayed on screen after a click into another app: WM_ACTIVATE is sent inside GetMessageW, which
  waited on for a posted message that an idle app may not get for minutes. It now posts WM_NULL.
- [x] A taught rule overrode the user's when only the case flag differed: a taught never `foo` (taught rules ignore
  case) beside a case-sensitive always `Foo` passed `Conflict`, and never-first lookup then won. The texts now compare
  ignoring case when either rule does.

Checks: UserRulesTest gained two cases; both fail on the old code. The popup was not run live (it takes the
foreground).

## Phase 2 - structure
- [x] S6 version numbers in `Resource.h` for the .rc and the code; the tag parser moves into `UpdateManager`;
  `Version.*` and version.dll go
- [x] S2 one `File::ExePath()` (UAC, update, autostart, `NextToExe`)
- [x] S1 list primitives in `Controls`: a report list with its columns, the selected row, select a row
- [x] S4 Logger a namespace with its state in the .cpp and an argument-free event; `CHECK_HR` into Wasapi,
  braced; UACService includes `<wrl/client.h>` itself

Result: `src/` -115 lines, 2 files and one DLL dependency fewer. The version is written once (`Resource.h`): the .rc
builds its VERSIONINFO from it (the exe reads 1.3.0.0 in both fields) and the update check compares the tag with it,
with no `version.dll` load at runtime. The exe path is read in one place; `NextToExe` no longer builds a path from a
truncated one. The five list views (Actions, Hotkeys, Rules, Excluded apps, Desktops) are made by `Controls::List`;
a moved or added row is scrolled into view on the Actions page too. S1 saved ~40 lines, not the ~100 the review
guessed: each panel's buttons and messages differ too much to share. Logger keeps no state in its header, and its
event no longer formats arguments nobody reads. Platform includes no root header. Checks: unit tests, including the
Keyboard and Actions UI tests (cells, columns, selection); a harness over the real tag parser (10 tags).

## Phase 3 - free cleanups
- [x] S13 `Placement/Target.*` up to `Desktops/`
- [x] P7 `.rules` load hashes a case-sensitive line without copying it
- [x] `IDI_MIC` unused; `_sameMachine` into its one caller; tab control id 900 named

Result: free items only. S10 turned out not free and moved to Skipped. Checks: unit tests, detection bench, langpack builds.

## Final review swarm (quality, bug-hunt, architecture over 3cb8db8..cbbe635)
Bug-hunt and architecture confirmed nothing. Quality confirmed 2 unused includes (`<string>` in SettingsWindow after
the version change, `<algorithm>` in ActionsPage from before): removed. The two later fixes (c35b90a) were
self-reviewed; their tests fail on the old code.

## Skipped
- P1 desktop index and name from the registry: a pool thread pays a few ms per switch, and it would be a second
  source of truth beside `VirtualDesktops::Current()`.
- P2, P3: under a microsecond per word; the fix changes `Convert::Early` (shared with langpack) or adds hold state.
- P4 (a config save per volume key), P5 (MicLayer polls in a non-default mode), P6 (editor repaint), P7 learning
  (a rare user action, changes `UserRules::Conflict`): Low and not free.
- S10 `Str` converters on views: 87 call sites, and a view converts embedded NULs where `-1` stopped at the first,
  so every buffer passed in needs checking; it saves a few temporaries off the hot paths.
- S5 include roots: renames ~100 includes, removes no code. S8 popup builders, S9 shell classes (two lists, two
  purposes), S11 int widths (a size item), S12 sound picker, `Settings/Actions/` folder: Low, move-only.

# Review 2026-09-29 (done)

Baseline (MinSizeRel, no UPX): exe 1,245,696 bytes, clean build 21 s (12 cores), 16,709 lines in `src/`.

## Phase 1 - build and Platform
- [x] P1 drop UPX from CMake
- [x] S13 drop MinGW (CMake branch, `__MINGW32__` blocks), duplicate `/MT` flags
- [x] S14 `UIAccessManager` class -> namespace; `Win32Hook` -> two `HHOOK`s in `Input.cpp`
- [x] S8 delete `RateLimiter.hpp`
- [x] S7 delete `Resource.hpp`, play bundled sounds with `SND_RESOURCE`
- [x] Bug 5 `Version` parses `-1` suffix as negative
- [x] Bug 7 autostart path unquoted, unchecked at `MAX_PATH`

Result: exe 1,245,696 -> 1,244,672 bytes; `src/` 16,709 -> 16,543 lines (-166), 3 Platform headers gone.
UPX no longer turns the image into private memory for the day. Autostart survives paths with spaces;
a `-1` pre-release tag no longer reads as build -1. Review: 0 findings.

## Phase 2 - config and iostreams (size)
- [x] S2 `AppConfig.cpp`: glaze, `Load`/`Save`, meta in one TU
- [x] Bug 6 wide paths for config and log (no `path::string()`)
- [x] P4 one Win32 file helper; no iostreams in Logger, UpdateManager, AudioFileValidator, Rules, glaze I/O
- [x] S4 CrashHandler: dead handler chains, one catch, `snprintf` into a static buffer

Result: exe 1,244,672 -> 1,133,056 bytes (-109 KB, no iostream/locale code left); clean build 21 -> 12 s,
since glaze now compiles in one TU instead of every includer of `AppConfig.hpp`. `src/` 16,543 -> 16,374
lines; CrashHandler went from ~390 to ~150 lines. Config and log paths work under non-ASCII folders. A cut
update download now counts as a failure, where it used to go on to be installed. The WAV check reads only
the first 1 MB. A crash inside the crash log call, or two threads crashing at once, no longer garbles the
report or recurses. Review: self-review (swarms skipped from here on).

## Phase 3 - input and hotkeys
- [x] S1 multi-press wait only in HotkeyService's timer; `Dispatcher` a plain queue
- [x] S14 one modifier table for `KeyChord` and `KeyNames`; early return for mouse moves

Result: `src/` 16,374 -> 16,277 lines; exe 1,133,056 -> 1,131,008 bytes. One timer and one pending
press replace Defer/FlushDeferred/CancelDeferred plus a separate edit timer; the worker loop is a plain
wait. Modifier names and bits live in one table. A hand-written `0x10` now reads back as `0x10`, where
it used to print as `Shift` and come back as the modifier. Checks: unit tests, plus scratch harnesses
driving the real HotkeyService (11 multi-press cases) and KeyNames round trips; not run live.

## Phase 4 - Keyboard
- [x] S11 `Keyboard/Autocorrect/` subfolder
- [x] S10 `InputLanguage.hpp` -> `.cpp`
- [x] P5 `Alphabet` built once per pack, text lowered once
- [x] P7 `Rules::_match` without heap strings
- [x] Bug 1 Backspace into a kept word leaves its layout pinned: never judged again

Result: per-call detection cost on the real packs (micro-benchmark, old -> new): `Pack::Score` 490 -> 195 ns,
`Pack::Unseen` 388 -> 151 ns, `Rules::Find` 3.4 -> 3.0 us. `Ngram.*` folded into `Pack` (-2 files). Keyboard
root 21 -> 13 entries. `src/` 16,277 -> 16,264 lines. An edited kept word (`hello` Space Backspace `p`) is
judged again, and erase-retype learning still sees its layout. Checks: unit tests; `regress.ps1` 0 bad with
and without Punto rules; `bench.ps1 -Rules` output byte-identical to the Phase 3 build. Bug 1 not run live.

## Phase 5 - Microphone
- [x] S9 one `QueryInterface` in `ComObject`, moved under `Microphone/Wasapi`
- [x] S10 `AudioDeviceController.hpp` -> `.cpp`
- [x] Bug 2 `GetVolumePercent`: `lround`, clamp, no UB at -1
- [x] Bug 3 volume hotkeys move the kept level
- [x] Bug 4 volume callback never holds the last controller reference

Result: `ComObject` and the four handlers are one `Wasapi/Callbacks.hpp` (5 files -> 1, one `QueryInterface`).
`src/` 16,264 -> 16,196 lines; exe 1,131,008 -> 1,129,984 bytes. The volume callback keeps mute and level
on its own COM object, so it never locks the controller: no weak_ptr, and no last release inside
`OnNotify`. Volume steps no longer drift (+10 from 30% gave 41%, now 40%). With no device the level
reads 0, not UB. A volume hotkey with KeepVolume on now moves and saves the kept level, where the old one
was put back at once. Checks: unit tests; a harness over the real sources covers QueryInterface and refcount,
the volume callback's state and event, and reads of the real mic (read-only). Hotkeys not run live.

## Phase 6 - Desktops, Launcher, Foreground
- [x] S6 drop `WindowList` pass-throughs; `ExeName` into `WindowCatalog`
- [x] P8 one `GetDesktops` per batch
- [x] P6 `Foreground`: same window keeps its resolved snapshot
- [x] S10 `CommandRunner`, `ShellContext`, `ShellLaunch` -> `.cpp`

Result: `src/` 16,196 -> 16,251 lines (+55: the three Launcher headers now declare, and `Names()` is new);
exe 1,129,984 -> 1,131,520 bytes. Looking a desktop up by name, and the settings page's list, fetch the
list once instead of once per desktop (N+1 -> 1 cross-process `GetDesktops`); renames go in one batch
(Arrange now, new-window growth, settings OK). Arrange's per-window moves stay one call each. A window
coming to the foreground again keeps its resolved app, so per-app hotkeys no longer fall back to the
global ones until the re-resolve lands. `WindowList` is down to its own geometry; `ExeName` lives in
`WindowCatalog`. Checks: unit tests; a read-only harness on the live shell (3 desktops) shows `Names()`
equal to `Name(i)` and 16/16 app windows resolving an exe. Not run live: rename, Arrange, foreground refocus.

## Phase 7 - kernel and UI
- [x] S5 feature tokens registered by their feature
- [x] S3 no ViewModel layer; settings pages table in `SettingsPages.cpp`; no `MainWindow*` cast
- [x] S12 update check returns a status, no `"is skipped"` match

Result: `src/` 16,251 -> 16,005 lines; exe 1,131,520 -> 1,125,888 bytes. `MainWindow` and `SettingsWindow` hold
what their view models did, so `ViewModel.hpp`, `AttachViewModel`, the seven `std::function` bridges on
`MainWindow` and three on `SettingsWindow` are gone. The settings window owns the config snapshot and
routes page input to the rows itself, and it no longer reaches its parent through a `MainWindow*` cast:
the frame lifts click-through itself. The frame's pages live in `SettingsPages.cpp`, and the Hotkeys
table in `ActionList.cpp`. It subclasses its page for the list's notifications, so the frame knows no page.
The log box unsubscribes when it is destroyed. The font preview writes the text pill directly.
`OverlaySurface` takes a `BaseWindow*` and owns the overlay's window styles, which breaks the
`MainWindow` <-> `OverlaySurface` include cycle. `{volume}`, `{mic}`, `{bell}`, `{stdout}` and `{dir}` are
added by their feature's `Register`, and `Core/Tokens.hpp` keeps only `{name}` and `{key}`. A skipped
release is "no update", not an error string matched in `main`.
Fixed on the way:
- The About log box cut the newest lines off a log over 30,000 characters (the edit's default limit).
- A settings-closed message that arrived after a new window had opened would have destroyed that new window.
Checks: unit tests. A settings probe (window messages only, no input) confirmed:
- every page renders;
- the Hotkeys list has bindings + 1 rows, 3 columns and the command row tinted;
- a font change widens the overlay with the sample (32 -> 105 px), and Cancel hides it again;
- Cancel leaves `config.json` untouched;
- a second open builds a fresh window;
- the log box holds the whole file (31,966 chars).
Not run: a double-click edit (it opens a modal dialog).

## Phase 8 - structure and docs
- [x] S11 single-owner `Platform/` files to their owner (grouping the rest dropped: it would only rename includes)
- [x] AGENTS.md and `.claude/rules` match the new layout

Result: `src/` 16,005 -> 15,996 lines; exe 1,125,888 -> 1,126,400 bytes (+512, one PE section alignment step).
`Platform/` root is down from 26 entries to 19, and what is left there has two owners or more. Moved:
- `Accessibility` went to `Keyboard/Autocorrect/`, its only user.
- `UIAccess/` went to `UI/Overlay/`, next to the surface that makes the shadow window.
- The autostart registry calls went into `SettingsPages.cpp`, its only caller; `Registry.hpp` is gone.

AGENTS.md now states the Platform rule and names the frame, `SettingsPages` and `UIAccess/`; `keyboard.md` lists
`Accessibility`. A scan of the docs for names the code no longer has finds none. Checks: tests pass, and tools build.

## Final review swarm (quality, bug-hunt, architecture over f30b7fb..7c20c04)
Bug-hunt and architecture confirmed nothing; quality confirmed 4 findings, judged against the code:
- Fixed: a settings window that fails to open now raises OnExit, so the app resumes instead of staying suspended.
  This was already broken before the branch.
- Fixed: a replaced mic controller is detached. A holder keeping it alive no longer lets its volume callback raise
  the manager's events for the old device.
- Not a defect: volume hotkeys start no kept level when `Volume` is -1, which means "leave the device alone".
- Not a regression: `Rename` skips empty names, as the old per-index code did. Names past the last desktop fail
  as before.
- Left as is, and it predates the branch: the volume callback raises its event in place (Event's mutex, then a
  `ToUi` post). The rules say "atomics only". Either hop to the threadpool or narrow the rule; that is your call.
