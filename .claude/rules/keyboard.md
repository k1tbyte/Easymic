---
paths:
  - "src/Features/Keyboard/**"
  - "tests/Keyboard/**"
  - "tools/Keyboard/**"
---

# Keyboard: conversion and autocorrect

## Files

- `Autocorrect/` - the text stage:
  - `Tracker/` - stage `kbd.text`: `WordTracker` (the word as key positions, never characters: Space,
    mid-word fixes, learning signals), `WordHold` (the hold: verdict, fix, convert, undo), `TypedWord`
    (the word, the run), `WordEdit` (Backspaces, Unicode text, held modifiers), `AppFilter`,
    `Accessibility` (password field over MSAA).
  - `Judge` - `Autocorrect::Decide`/`Early` on the threadpool while the word is typed. Never on the input
    thread: a page fault in the mapped pack would stall desktop input.
  - `Runtime` (tables, packs, rules, settings), built on Restore and reused while the settings it reads and
    the installed layouts are unchanged; `Decide`, `AutocorrectLog`, `Autocorrect` (verdicts, feedback).
  - `Rules/` - `UserRules` (the user's rules, compiled for the judge), `Learning`.
- `Snippets/` - `Snippets`: the user's triggers and texts (`Keyboard.Snippets`), compiled for the input thread.
- `Settings/` - the Keyboard page, its Excluded apps, Rules and Snippets tabs, their dialogs.
- `Convert/` - the engine, shared with `tools/Keyboard/langpack`: `LayoutTable`, `Pack` (with its
  `Alphabet`), `Rules`, `Detector`.
- `Layout/` - `InputLanguage`, `LayoutLayer`.
- Root: `Keyboard` (module), `KeyboardPacks`, `KeyboardExclusions`.

## Flow

- A key that changes the word wakes the judge. Space with a ready keep is not held. A fix, or no
  verdict yet: `Input::Edit` holds, the lane checks for a password field (`SkipPasswords`) and decides,
  the input thread switches the layout and commits Backspaces plus the other rendering as Unicode.
  `apply` drops unless the hold, focus and foreground are unchanged.
- Mid-word (`MidWord`), once per word: the first 4 letters start no word of the typed language
  (`Pack::Begins`), and with frequency analysis the converted start begins a word of the other side, its
  ngram wins by 1+, and 4+ keys or a Punto `B`/`A` rule; a start ending in a doubled letter waits a key
  (`ыы`). The word is then pinned.
- `Detect`: learned > token/known-word guards > rules > dictionary > ngram. Digits and leading `-` stay.
  A word both dictionaries know stays and waits for the next word (the run), whose sure fix converts
  both; with frequency analysis so does one letter (`d ljvt` = в доме), two can switch on a dictionary
  or targeted rule, and a letter typed thrice (`дааа`) switches only on the dictionary.
  The ngram decides only single words of 5+ letters.
- Plausible result (`Implausible`, rule and ngram fixes, mid-word too): the fixed text must be able to be a word of
  the other side - no sign standing for a typed letter (`[fnf` = хата; only a closing `.`/`,` is punctuation), no
  trigram missing from its pack (`Pack::Unseen`), and a text up to 4 letters (or a start) begins a known word
  (`гпт` is not `ugn`). A word of the other dictionary skips it. Rules only propose a fix, the pack vets it.
- Rule guards: a known source wins ties too. With frequency analysis, anywhere rules and rules on 5+
  letters need a positive margin. Signs need the dictionary unless they are letters of the other side
  (`bv,f` = имба; `e.g`, `:p`, `ofc.` stay). Same-script pairs skip rules.
- The pair is two layouts by KLID. A third layout of a side's script (uk next to ru) is never judged,
  only converted by hand; a conversion always goes to the pair's other layout.
- User rules (`Keyboard.Learned.Rules`, the Rules tab): text as typed, signs kept (`,he[` = брух), whole
  word / starts with / contains, optional case; Never beats Always and both beat detection on Space.
  An opt-in Always + starts with applies on the prefix even in Space mode. A word that may still hit a
  Never waits; a Contains Never makes every word wait.
- Learning writes the same rules. Plain convert and undo (`kbd.convert_word`, `kbd.undo_auto_convert`) teach
  nothing; `kbd.convert_remember` teaches Always (Never when it reverts a fix, even without a verdict) and
  `kbd.undo_remember` Never (an undone mid-word fix: a Never start). Erasing and retyping teaches too.
- A taught rule never overrides the user: the same text with the other answer, or an Always under a Never
  that covers it, is dropped with a notification (`UserRules::Conflict`, `Learning::_file`).
- Snippets (`Keyboard.Snippets`, the Snippets tab): a word whose text on the current layout equals a trigger
  (whole word, ignoring case, one-line text) is replaced by the text when the expand key follows: Space
  (`ExpandOn`, default; the Space is kept) or Tab (the stage consumes it). The match is `Compiled::Find`
  on the input thread without allocation; the hold then runs the password check (`Guarded`) and commits
  `WordEdit::Replace`. A snippet wins over autocorrect for its word, works with autocorrect off, and
  needs the conversion pair to resolve (two installed layouts). A Tab the hold ate comes back when
  nothing expanded. Shift+Tab, chords, repeats and excluded apps never expand. Expansions teach
  nothing and have no undo; MidWord can still convert a trigger before its key.
- Undo returns the fix and what was typed after it; a caret move, chord, layout switch or next fix ends
  it. Not tracked: excluded apps, fullscreen windows, an unresolved foreground app.

## Data: `packs/` next to the exe, never in git

- `<iso 639-1>.pack`: alphabet (up to 64 symbols), a bloom of words and of every 2-4 letter start,
  bigrams, trigrams, threshold. "Auto" is the layout's language.
- A changed file in `packs/` is read again after a restart, or when the settings or the installed layouts change.
- `*.rules`: UTF-8 `[_FLAGS ]pattern`, written as typed (`_B ghb` = при). `P` whole word, `B` begin,
  none or `A` anywhere, `E` never switch, `C` case-sensitive, `D` skipped; a space at an edge anchors.
- `langpack pack <words.txt> <iso> <out.pack>`: one word per line; common words beat a huge list.
  `langpack rules <out> <ps.dat> [triggers.dat]` converts Punto's (XOR 0xAA, CP1251).
- CMake `langpack_en` (`-DLANGPACK_EN_INPUT`: [hackerb9/gwordlist](https://github.com/hackerb9/gwordlist),
  CC BY 3.0, top 25k) and `langpack_ru` (`-DLANGPACK_RU_INPUT`:
  [danakt/russian-words](https://github.com/danakt/russian-words), MIT, converted to UTF-8) merge the
  original slang/tech supplements in `tools/Keyboard/langpack/words/{en,ru}.txt`. No Punto data in them.
- `langpack --packs <dir> --pair en,ru` is the detection console; `tools/Keyboard/langpack/bench.ps1`
  (`-Rules punto.rules`: end and mid-word errors) and `tools/Keyboard/punto/Sim.ps1` measure accuracy,
  `regress.ps1` replays `tests/Keyboard/AutocorrectCases.tsv` (words from the log, held-out, runs).
  `LogDecisions` writes every verdict to `easylauncher.log`.

## Decided

- No language context: it could only brake fixes and prevented no false fix.
- Punto's rules keep our guards: without them rare English words flip (`ashtray` -> `фырекфн`).
- The result is vetted by our pack, not by Punto's rules run on it (held-out words: the reverse rules let 0.9% of
  Russian typos and 25% of key mash switch, the pack's trigrams 0.1% and 2%). Punto's rules stay the trigger.
- Punto fixes on the key that completes a rule: eats it, erases, switches, retypes as VKs. Its per-app
  modes (clipboard for Telegram, games unhooked) are not copied.

## Accepted limits

- Backspace cannot prove the caret is still at the word's end; a browser's inline autocomplete takes
  the first one.
- Elevated windows: the hooks see nothing and `SendInput` fails silently.
- Same-script pairs (EN/DE) and AltGr characters are out of reach; Punto's Latin rules assume US keys.
- A password field without MSAA state is not detected: exclude the app.

## Open

- Real-text bench: `langpack` replays the decision log and what followed each decision (undo, convert,
  erase-retype) as the corpus.
- Live check in Chromium, an Electron app and Windows Terminal. Are fixes dropped there (the password
  check against the 150 ms hold)? The log says `fix landed|dropped after N ms`.
- Supplements cover common colloquial forms, not arbitrary typos; a CJK IME is not detected. Mid-word
  detection cannot foresee a later digit or punctuation. A word of both, or one letter, at the end of a
  message stays: no next word decides it.
