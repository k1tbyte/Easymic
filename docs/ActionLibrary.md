# Action library

One place defines what an action does and with which arguments. Hotkeys and the actions menu only point at it.

## Why

A hotkey action and a menu action are the same thing: resolve what it works on, then do it. Today they are two registries
(`ActionDesc`, `ContextAction`) with two config shapes. Only hotkeys take arguments and user-made entries, and
`vd.remember_window` / `desktops.remember_window` already duplicate each other.

## Model

| Layer | Where | What |
|---|---|---|
| Verb | code, `ActionDesc` | `Id`, `Title`, `Context`, `Make` / `MakeOn`, optional `Label` and slider (`Min/Max/Get/Set`) |
| Context | code, `ContextKind` | what a verb works on: `""` global, `window` now, `folder`, `text` later. `Resolve()` reads the target at the press |
| Action | config `Actions[]` | `Id`, `Name`, `Verb`, `Args`, `Sound`, `SoundVolume`, `Notification`, `ShowNotification`, `InMenu` |
| Binding | config `Bindings[]` | `Action` (an `Actions[].Id`) and `Trigger` (keys, presses, release, tap-only, block, app) |

- Args stay one string; `{token}`s expand as they do now. Every current verb takes zero or one argument.
- A verb with a `Context` has `MakeOn(ctx) -> bool(ContextTarget)`; one without has `Make(ctx) -> void()`.
- The sound and notification belong to the action, so a menu pick and a hotkey press give the same feedback.
- The menu is the actions with `InMenu` whose context resolved. Its order is the library order.
- Replaces `ContextSettings` (`Hidden`, `Order`), `ContextAction`, `ContextActions::All`.

## Runtime

- `Core/Contexts` - `ContextKind`, `Kinds`, `Find`, `Register()` (adds `window`).
- `Core/ActionLibrary` - `Find`, `NewId`, `Seed`, `Handler`, `Menu`.
- `Handler(desc, ctx, name, target = 0)` is the one place a verb becomes a runnable. A `Make` verb ignores the target. A `MakeOn` verb uses a given target as is (a menu pick: the menu already took the foreground, so resolving again would find our own window) or, with none, resolves it on the worker at the press (a hotkey). A target that is gone does nothing; a `MakeOn` that returns false posts `<name> failed`. The caller wraps sound and notification, so both paths give the same feedback.
- `Bindings::Apply(cfg, fb)` walks `Bindings`, finds the action, then its verb, and wraps `Handler`'s result as it does today (edit lane, release).
- `ctx.menu` (Args = context id, empty = all) calls `ActionLibrary::Menu` on the worker; `UI/ContextMenu` shows it. A slider entry (verb has `Set`, args empty) opens `SliderPopup`; with args the verb applies them (`window.opacity`: `50`, `+10`, `-10`).

## Seeding

A fresh config has no actions, so the first sight of a verb adds one ready-made action (`Id` = verb id, `Name` = title, `InMenu` on when the verb has a context). `AppConfig::SeededVerbs` remembers the ids already offered: a deleted action stays deleted, a verb added in a later version shows up once. Verbs flagged `NeedsArgs` (`launcher.run`, `vd.switch`, `vd.move_window`, `vd.move_window_follow`) are not seeded.

## UI

- **Actions** page: tabs `Global | Window | ...` (one per context). A list of the tab's actions (`Name`, `Args`, a tick for the menu on context tabs), Add (verbs of that context), Edit, Delete, Up, Down. Deleting an action drops the bindings that use it.
- **Hotkeys** page: a list of bindings (`Action`, `Hotkey`). Add offers library actions by context, then `New action` with every verb. Double-click edits the trigger only.
- `ActionDialog` is one template in two modes: the action (name, args or command, sound, notification) and the trigger (hotkey, app, presses, release, tap-only, block).

## Status

Done: verb model (`Contexts`, `ActionDesc` fields; window, desktops and menu verbs moved over, `desktops.remember_window` folded into `vd.remember_window`), library (`Actions[]`, `Seed`, `Handler`, `Menu`, `Bindings::Apply(config, fb)`), UI (dialog halves, `ActionEditor`, Actions page with tabs, Hotkeys page on references), docs.

Tests: `ActionLibraryTest` (seed, ids, menu, handler) and `ActionUiTest` (both pages and both dialog halves on a private desktop; `--screenshots` saves them). The live probes in `tests/*/*Probe.ps1` use the new config shape but were not run: they need an idle desktop and no other EasyLauncher.

## Out of scope

- A `folder` or `text` context (the model takes them; the first one is its own task).
- Typed argument schemas, several triggers per binding, other invokers (tray, CLI).
- Config migration: nothing was pushed, so old `Bindings` simply do not load into the new shape.
