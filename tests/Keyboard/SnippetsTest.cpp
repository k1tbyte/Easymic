#include <cstdio>
#include <span>
#include <string>
#include <vector>

#include "../Check.hpp"
#include "Core/AppConfig.hpp"
#include "Features/Keyboard/Snippets/Snippets.hpp"
#include "TypedWordFixture.hpp"

namespace {

    using Test::Check;

    Snippet _snippet(const char* trigger, const char* text = "text") {
        return {.Trigger = trigger, .Text = text};
    }

    void _normalize() {
        Snippet snippet = _snippet("  gitrb \t", "git fetch && git rebase");
        Check(Snippets::Normalize(snippet) && snippet.Trigger == "gitrb", "outer whitespace of the trigger trims");
        for (const Snippet& bad : {_snippet(""), _snippet("   "), _snippet("a b"), _snippet("ab", ""),
                                   _snippet("ab", "one\ntwo"), _snippet("ab", "tab\there"),
                                   _snippet(std::string(65, 'a').c_str()),
                                   _snippet("ab", std::string(Snippets::MaxText + 1, 'a').c_str())}) {
            snippet = bad;
            Check(!Snippets::Normalize(snippet), "an empty, spaced, multi-line or oversized snippet is refused");
        }
        snippet = _snippet(std::string(64, 'a').c_str(), std::string(Snippets::MaxText, 'b').c_str());
        Check(Snippets::Normalize(snippet), "the limits themselves fit");
    }

    void _put() {
        std::vector<Snippet> list;
        Check(Snippets::Put(list, _snippet("gitrb", "one")) && list.size() == 1, "a new snippet is added");
        Check(!Snippets::Put(list, _snippet("gitrb", "one")) && list.size() == 1, "the same snippet changes nothing");
        Check(Snippets::Put(list, _snippet("GitRb", "two")) && list.size() == 1 && list[0].Trigger == "GitRb"
                  && list[0].Text == "two",
              "a trigger differing in case only is the same row, replaced");
        Check(Snippets::Put(list, _snippet("mail", "a@b.c")) && list.size() == 2, "another trigger is a new row");
        Check(Snippets::Put(list, _snippet("GITRB", "three"), 1) && list.size() == 1 && list[0].Text == "three",
              "editing a row onto another trigger takes that row over");
        Check(Snippets::Put(list, _snippet("mail", "x"), 0) && list.size() == 1 && list[0].Trigger == "mail",
              "editing renames the row");
        Check(!Snippets::Put(list, _snippet("", "x")) && list.size() == 1, "an invalid snippet is not stored");
    }

    void _find() {
        HKL installed[32]{};
        const int count = GetKeyboardLayoutList(32, installed);
        const auto layout = [&](const WORD language) -> HKL {
            for (int i = 0; i < count; ++i) {
                if (LOWORD(reinterpret_cast<UINT_PTR>(installed[i])) == language) return installed[i];
            }
            return nullptr;
        };
        if (!layout(0x0409) || !layout(0x0419)) {
            Check(false, "snippets need the en-US and ru-RU layouts installed");
            return;
        }
        const Convert::LayoutTable en(layout(0x0409)), ru(layout(0x0419));

        const std::vector<Snippet> list = {_snippet("gitrb", "git rebase"), _snippet("\xd0\x9f\xd0\xbe\xd1\x87\xd1\x82\xd0\xb0", "mail"),
                                           _snippet("bad", "one\ntwo")};
        const Snippets::Compiled snippets(list, SnippetKey::Space);
        const auto find = [&](const Convert::LayoutTable& table, const char* keys) {
            const auto word = Fixture::Word(keys);
            return snippets.Find(table, {word.Keys.data(), word.Count});
        };

        const std::wstring* text = find(en, "GITRB");
        Check(text && *text == L"git rebase", "the word typed in the trigger's layout expands");
        Check(!find(ru, "GITRB"), "the same keys in another layout spell another word");
        Check(!find(en, "GITR") && !find(en, "GITRBS") && !find(en, "GIT"), "only the whole word matches");
        Check(!find(en, "BAD"), "a snippet the dialog would refuse is not compiled");

        auto shifted = Fixture::Word("GITRB");
        shifted.Keys[0].Shift = true;
        shifted.Keys[3].Shift = true;
        Check(snippets.Find(en, {shifted.Keys.data(), shifted.Count}), "the case of the typed word does not matter");
        auto caps = Fixture::Word("GITRB");
        for (auto& key : std::span(caps.Keys.data(), caps.Count)) {
            key.Caps = true;
        }
        Check(snippets.Find(en, {caps.Keys.data(), caps.Count}), "nor does Caps Lock");

        text = find(ru, "GJXNF");
        Check(text && *text == L"mail", "a Cyrillic trigger is found by what the layout types, ignoring case");
        Check(!find(en, "GJXNF"), "and not on the other layout");
        Check(!snippets.Find(en, {}), "no keys, no snippet");
        Check(!Snippets::Compiled().Find(en, {Fixture::Word("GITRB").Keys.data(), 5}), "nothing compiled finds nothing");

        Check(!snippets.OnTab() && Snippets::Compiled(list, SnippetKey::Tab).OnTab(), "the expand key is kept");
        Check(Snippets::Compiled({_snippet("ab", "a\nb")}, SnippetKey::Space).Empty(), "an all-invalid list is empty");
    }
}

int main() {
    _normalize();
    _put();
    _find();
    if (Test::Failures) {
        return 1;
    }
    std::puts("snippets checks passed");
}
