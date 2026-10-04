#include "RemapTable.hpp"

#include "Core/Hotkeys/KeyNames.hpp"
#include "Platform/Windowing/Foreground.hpp"

namespace {
    const RemapTable::Rule* MatchScope(const RemapTable::Scope& scope, const std::string_view exe) {
        if (!exe.empty()) {
            if (const auto it = scope.Apps.find(exe); it != scope.Apps.end()) {
                return &it->second;
            }
        }
        if (scope.Global.has_value()) {
            return &*scope.Global;
        }
        return nullptr;
    }
} // namespace

const RemapTable::Rule* RemapTable::Find(const uint8_t vk, const uint64_t chord, const std::string_view exe) const {
    const Entry& entry = Keys[vk];
    if (!entry.Any) {
        return nullptr;
    }
    if (const auto it = entry.Chords.find(chord); it != entry.Chords.end()) {
        if (const Rule* rule = MatchScope(it->second, exe)) {
            return rule;
        }
    }
    const uint64_t single = SingleChord(vk);
    if (chord != single) {
        if (const auto it = entry.Chords.find(single); it != entry.Chords.end()) {
            return MatchScope(it->second, exe);
        }
    }
    return nullptr;
}

std::unique_ptr<RemapTable> RemapTable::Build(const std::span<const KeyRemap> rules) {
    auto table = std::make_unique<RemapTable>();
    for (const KeyRemap& rule : rules) {
        const uint64_t from = KeyNames::Parse(rule.From);
        const uint64_t to = KeyNames::Parse(rule.To);
        if (!IsTrigger(from) || !to) {
            continue;
        }

        const std::string app = Foreground::CanonicalApp(rule.App);
        if (to == from && app.empty()) {
            continue;
        }

        const uint8_t vk = LastKey(from);
        Entry& entry = table->Keys[vk];
        Scope& scope = entry.Chords[from];
        const bool single = SingleVk(from) != 0;
        const Rule parsed{.From = from, .To = to == from ? 0 : to, .Single = single};

        if (app.empty()) {
            if (scope.Global.has_value()) {
                continue;
            }
            scope.Global = parsed;
        } else {
            if (scope.Apps.find(app) != scope.Apps.end()) {
                continue;
            }
            scope.Apps.emplace(app, parsed);
            entry.Apps = true;
        }

        entry.Any = true;
        table->Any = true;
        table->Buttons |= HasMouseButton(from) || HasMouseButton(to);
    }
    return table;
}
