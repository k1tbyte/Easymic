#include "RemapState.hpp"

#include <algorithm>
#include <utility>

#include "Platform/Windowing/Foreground.hpp"

namespace {

    /// Unassigned: tapped beside a lifted or restored key, so a lone Alt or Win release opens no menu or Start.
    constexpr uint8_t MaskKey = 0xE8;
    constexpr size_t MaxChord = 7;

    template <class Each>
    void EachKey(const uint64_t mask, Each each) {
        for (const Modifier& modifier : Modifiers) {
            if (mask & modifier.Bit) {
                each(modifier.Vk);
            }
        }
        for (const uint8_t vk : KeysOf(mask)) {
            each(vk);
        }
    }

    template <class Keep>
    uint64_t Filter(const uint64_t mask, Keep keep) {
        KeyChord kept;
        EachKey(mask, [&](const uint8_t vk) {
            if (keep(vk)) {
                kept.Press(vk);
            }
        });
        return kept.Mask;
    }

    /// One SendInput per transition, so no physical key lands in the middle of one.
    template <size_t Capacity>
    struct Batch {
        std::array<INPUT, Capacity> Inputs;
        size_t Count = 0;

        void Key(const uint8_t vk, const bool up) {
            if (Count < Capacity) {
                Inputs[Count++] = Input::KeyInput(vk, up);
            }
        }

        void Mask() {
            Key(MaskKey, false);
            Key(MaskKey, true);
        }

        /// Modifiers go down first and up last.
        void Keys(const uint64_t mask, const bool up) {
            if (!up) {
                EachKey(mask, [this](const uint8_t vk) { Key(vk, false); });
                return;
            }
            const KeyList keys = KeysOf(mask);
            for (size_t i = keys.Count; i-- > 0;) {
                Key(keys.Vk[i], true);
            }
            EachKey(mask & 0xFF, [this](const uint8_t vk) { Key(vk, true); });
        }

        void Send() {
            if (Count) {
                Input::Send({Inputs.data(), Count}, RemapState::StageId);
            }
        }
    };
}

uint64_t RemapState::Chord(const uint8_t vk) const {
    const bool extra = !ModifierBits[vk] && !_keys[vk].Physical;
    if (_count + extra > MaxChord) {
        return 0;
    }
    KeyChord chord;
    for (const Modifier& modifier : Modifiers) {
        if (_keys[modifier.Vk].Physical) {
            chord.Press(modifier.Vk);
        }
    }
    for (uint16_t i = 0; i < _count; ++i) {
        chord.Press(_order[i]);
    }
    if (extra) {
        chord.Press(vk);
    }
    return chord.Mask;
}

const RemapTable::Rule* RemapState::Find(const uint8_t vk) const {
    if (!_table || !_table->Keys[vk].Any) {
        return nullptr;
    }
    const uint64_t chord = Chord(vk);
    if (!_table->Keys[vk].Apps) {
        return _table->Find(vk, chord, {});
    }
    // Current() takes a lock, so only a key with a per-app rule reads it
    const auto snapshot = Foreground::Current();
    const bool known = snapshot && snapshot->Window == GetForegroundWindow();
    return _table->Find(vk, chord, known ? std::string_view{snapshot->Exe} : std::string_view{});
}

void RemapState::Physical(const uint8_t vk, const bool down) {
    Key& key = _keys[vk];
    if (key.Physical == down) {
        return;
    }
    key.Physical = down;
    if (ModifierBits[vk]) {
        return;
    }
    if (down) {
        _order[_count++] = vk;
        return;
    }
    const auto end = _order.begin() + _count;
    const auto at = std::find(_order.begin(), end, vk);
    std::move(at + 1, end, at);
    --_count;
}

bool RemapState::Output(const uint8_t vk, const bool down, const bool synthetic) {
    Key& key = _keys[vk];
    if (key.Output == down) {
        return false;
    }
    key.Output = down;
    key.Synthetic = down && synthetic;
    return true;
}

void RemapState::Repeat(const uint8_t vk) const {
    // A second button down would read as a double click
    if (vk && !IsMouseButton(vk)) {
        INPUT input = Input::KeyInput(vk, false);
        Input::Send({&input, 1}, StageId);
    }
}

void RemapState::Fire(const uint8_t vk, const RemapTable::Rule& rule) {
    _keys[vk].Target = rule.To;
    ++_sources;

    // A key alone lets what is held go along; a combination takes its other keys from the app meanwhile
    const uint64_t lift = rule.Single ? 0 : Filter(rule.From, [&](const uint8_t from) {
        Key& key = _keys[from];
        if (from == vk || !key.Physical || key.Lifted || Contains(rule.To, from)) {
            return false;
        }
        key.Lifted = true;
        return !key.Owners && Output(from, false);
    });
    const uint64_t press = Filter(rule.To, [&](const uint8_t to) {
        ++_keys[to].Owners;
        return Output(to, true);
    });

    Batch<64> batch;
    if (lift) {
        batch.Mask();
        batch.Keys(lift, true);
    }
    batch.Keys(press, false);
    batch.Send();
}

void RemapState::Release(const uint8_t vk) {
    const uint64_t target = std::exchange(_keys[vk].Target, 0);
    const bool last = --_sources == 0;
    // A lifted key is up for the app already, even while a target of another source names it
    const uint64_t release = Filter(target, [&](const uint8_t to) {
        Key& key = _keys[to];
        return --key.Owners == 0 && (!key.Physical || key.Lifted) && Output(to, false);
    });

    Batch<64> batch;
    batch.Keys(release, true);
    if (last) {
        bool restored = false;
        const auto restore = [&](const uint8_t key) {
            if (std::exchange(_keys[key].Lifted, false) && _keys[key].Physical && Output(key, true, false)) {
                batch.Key(key, false);
                restored = true;
            }
        };
        for (const Modifier& modifier : Modifiers) {
            restore(modifier.Vk);
        }
        for (uint16_t i = 0; i < _count; ++i) {
            restore(_order[i]);
        }
        if (restored) {
            batch.Mask();
        }
    }
    batch.Send();
}

Input::Verdict RemapState::Down(const uint8_t vk, const bool repeat) {
    Key& key = _keys[vk];
    if (repeat) {
        if (key.Lifted && !key.Owners) {
            return Input::Verdict::Suppress;
        }
        if (key.Synthetic) {
            Repeat(vk);
            return Input::Verdict::Suppress;
        }
        return Input::Verdict::Next;
    }

    if (const RemapTable::Rule* rule = Find(vk); rule && rule->To) {
        Fire(vk, *rule);
        return Input::Verdict::Consume;
    }
    Physical(vk, true);
    // A source holds it down already: the app keeps that down
    if (key.Output) {
        return Input::Verdict::Suppress;
    }
    key.Output = true;
    key.Synthetic = false;
    return Input::Verdict::Next;
}

Input::Verdict RemapState::Up(const uint8_t vk) {
    Key& key = _keys[vk];
    if (!key.Physical) {
        return Input::Verdict::Next;
    }
    Physical(vk, false);
    key.Lifted = false;
    if (!key.Output) {
        return Input::Verdict::Suppress;
    }
    if (key.Owners) {
        return Input::Verdict::Suppress;
    }
    const bool synthetic = key.Synthetic;
    Output(vk, false);
    if (!synthetic) {
        return Input::Verdict::Next;
    }
    Batch<2> batch;
    batch.Key(vk, true);
    batch.Send();
    return Input::Verdict::Suppress;
}

Input::Verdict RemapState::OnKey(const Input::KeyEvent& event) {
    const Key& key = _keys[event.Vk];
    if (key.Target) {
        if (!event.Down) {
            Release(event.Vk);
        } else {
            Repeat(LastKey(key.Target));
        }
        return Input::Verdict::Consume;
    }
    return event.Down ? Down(event.Vk, event.Repeat) : Up(event.Vk);
}

void RemapState::Install(std::unique_ptr<RemapTable> table) {
    Reset();
    _table = std::move(table);
}

void RemapState::Reset() {
    Batch<260> batch;
    for (size_t vk = 1; vk < _keys.size(); ++vk) {
        if (!ModifierBits[vk] && _keys[vk].Output && !_keys[vk].Physical) {
            batch.Key(static_cast<uint8_t>(vk), true);
        }
    }
    for (const Modifier& modifier : Modifiers) {
        if (_keys[modifier.Vk].Output && !_keys[modifier.Vk].Physical) {
            batch.Key(modifier.Vk, true);
        }
    }
    // A key still held that the app was told is up: the router forgot it, so its up would arrive unmatched
    bool restored = false;
    const auto restore = [&](const uint8_t vk) {
        if (_keys[vk].Physical && !_keys[vk].Output) {
            batch.Key(vk, false);
            restored = true;
        }
    };
    for (const Modifier& modifier : Modifiers) {
        restore(modifier.Vk);
    }
    for (uint16_t i = 0; i < _count; ++i) {
        restore(_order[i]);
    }
    if (restored) {
        batch.Mask();
    }
    // State first: Send re-enters the hook before it returns
    _keys = {};
    _count = 0;
    _sources = 0;
    batch.Send();
}
