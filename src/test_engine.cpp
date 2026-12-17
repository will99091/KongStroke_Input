#include "engine.h"

#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>

static ks::KeyEvent MakeCharKey(char c, bool shift = false, bool caps = false) {
    ks::KeyEvent ev;
    ev.shift = shift;
    ev.caps_lock = caps;
    if (c >= 'a' && c <= 'z') {
        ev.vk = (uint32_t)(c - 'a' + 'A');
        ev.ch = shift ? (char)(c - 'a' + 'A') : c;
    } else if (c >= 'A' && c <= 'Z') {
        ev.vk = (uint32_t)c;
        ev.ch = c;
        ev.shift = true;
    } else if (c >= '0' && c <= '9') {
        ev.vk = (uint32_t)c;
        ev.ch = c;
    } else {
        ev.ch = c;
    }
    return ev;
}

static ks::KeyEvent MakeVk(uint32_t vk, bool shift = false, bool caps = false, bool numpad = false) {
    ks::KeyEvent ev;
    ev.vk = vk;
    ev.shift = shift;
    ev.caps_lock = caps;
    ev.is_numpad = numpad;
    return ev;
}

static bool HasCandidate(const ks::KeyResult& r, const std::string& text) {
    for (const auto& c : r.page_cands) {
        if (c.text == text) return true;
    }
    return false;
}

int main(int argc, char** argv) {
    ks::DataStore store;
    bool loaded = false;
    if (argc > 1) {
        loaded = store.Load(argv[1]);
    } else {
        loaded = store.Load("dist/kongstroke.dat") ||
                 store.Load("assets/kongstroke.dat");
    }
    assert(loaded);
    std::cout << "[OK] Loaded kongstroke.dat (" << store.DictCodeCount() << " stroke codes)\n";

    std::remove("/tmp/ks_test_freq.tsv");
    ks::Engine eng;
    assert(eng.Init(&store, "/tmp/ks_test_freq.tsv"));

    // 1. Basic HK ranking: "u" -> 一, "i" -> 係/上/..., "o" -> 人/我/的...
    auto r = eng.ProcessKey(MakeCharKey('u'));
    assert(r.handled && r.show_candidates && !r.page_cands.empty());
    assert(r.page_cands[0].text == "一");
    assert(r.header_text == "一");
    std::cout << "[OK] 'u' -> top1=" << r.page_cands[0].text << " (" << r.total_pages << " pages)\n";

    // 2. Bulletproof Esc (including CapsLock ON!)
    r = eng.ProcessKey(MakeVk(0x1B, false, true)); // Esc + CapsLock
    assert(r.handled && !r.show_candidates && r.preedit_text.empty() && !eng.IsComposing());
    // Esc when idle passes through
    r = eng.ProcessKey(MakeVk(0x1B));
    assert(!r.handled);
    std::cout << "[OK] Bulletproof Esc (composing+CapsLock clears; idle passes through)\n";

    // 3. Cao radical tolerance: uiou -> 著/觀/廿... and uiouoiok -> 花!
    for (char c : std::string("uiou")) r = eng.ProcessKey(MakeCharKey(c));
    assert(r.show_candidates && HasCandidate(r, "著"));
    for (char c : std::string("oiok")) r = eng.ProcessKey(MakeCharKey(c));
    assert(r.show_candidates && r.page_cands[0].text == "花");
    std::cout << "[OK] 'uiou' -> includes 著; 'uiouoiok' -> top1=" << r.page_cands[0].text << "\n";
    eng.ResetState();

    // 4. Radical Mode ON + uiou -> 1. 艹 (草花頭)
    ks::Config cfg = eng.GetConfig();
    cfg.radical_mode = true;
    eng.SetConfig(cfg);
    for (char c : std::string("uiou")) r = eng.ProcessKey(MakeCharKey(c));
    assert(r.show_candidates && r.page_cands[0].is_rad && r.page_cands[0].text == "艹");
    // Lock radical by pressing '1'
    r = eng.ProcessKey(MakeCharKey('1'));
    assert(r.handled && r.show_candidates && r.header_text == "艹+");
    std::cout << "[OK] Radical mode 'uiou' -> 1: 艹 (草花頭), lock -> header='" << r.header_text << "'\n";
    cfg.radical_mode = false;
    eng.SetConfig(cfg);
    eng.ResetState();

    // 5. Wildcard 'l' (＊): "ul" -> matches 一 + any second stroke
    eng.ProcessKey(MakeCharKey('u'));
    r = eng.ProcessKey(MakeCharKey('l'));
    assert(r.show_candidates && !r.page_cands.empty() && r.header_text == "一＊");
    std::cout << "[OK] Wildcard 'ul' -> top1=" << r.page_cands[0].text << " (" << r.total_pages << " pages)\n";
    eng.ResetState();

    // 6. HK Associations (up to 36 items = 4 pages!) + g/h paging + BackSpace undo
    // Verify HK Cantonese association triggers exist in binary store
    assert(store.FindAssoc("唔") != nullptr && store.FindAssoc("唔")->count >= 30);
    assert(store.FindAssoc("茶") != nullptr && store.FindAssoc("茶")->count >= 30);
    assert(store.FindAssoc("尖") != nullptr && store.FindAssoc("尖")->count >= 30);
    r = eng.ProcessKey(MakeCharKey('u'));
    r = eng.ProcessKey(MakeCharKey('1')); // commits "一" -> opens Assoc mode!
    assert(r.commit_text == "一");
    assert(r.show_candidates && r.header_text == "候選" && r.total_pages >= 2);
    std::string p0_first = r.page_cands[0].text;
    // Page next with 'h'
    r = eng.ProcessKey(MakeCharKey('h'));
    assert(r.handled && r.page_no == 1 && r.page_cands[0].text != p0_first);
    // BackSpace undoes 'h' back to page 0!
    r = eng.ProcessKey(MakeVk(0x08));
    assert(r.handled && r.page_no == 0 && r.page_cands[0].text == p0_first);
    std::cout << "[OK] HK Associations on '一' (" << r.total_pages << " pages, top1=" << p0_first << ") + h/BackSpace paging\n";
    eng.ResetState();

    // 7. Mixed English typing: "john" -> commits "john"!
    eng.ProcessKey(MakeCharKey('j'));
    eng.ProcessKey(MakeCharKey('o'));
    eng.ProcessKey(MakeCharKey('h')); // paging
    r = eng.ProcessKey(MakeCharKey('n'));
    assert(r.handled && r.commit_text == "john" && !eng.IsComposing());
    std::cout << "[OK] Mixed English 'john' -> '" << r.commit_text << "'\n";

    // 8. Selection Memory + Association Memory ON/OFF
    // Pick slot 3 of "u" twice so its count (2) beats "一" (1 from test 6) -> becomes #1 when ON, reverts when OFF!
    r = eng.ProcessKey(MakeCharKey('u'));
    std::string third = r.page_cands[2].text;
    eng.ProcessKey(MakeCharKey('3')); // count = 1
    eng.ResetState();
    eng.ProcessKey(MakeCharKey('u'));
    eng.ProcessKey(MakeCharKey('2')); // count = 2 (was boosted from slot 3 to slot 2 after count=1)
    eng.ResetState();
    r = eng.ProcessKey(MakeCharKey('u'));
    assert(r.page_cands[0].text == third);
    // Turn selection memory OFF -> reverts to "一"!
    cfg.memory_mode = false;
    eng.SetConfig(cfg);
    eng.ResetState();
    r = eng.ProcessKey(MakeCharKey('u'));
    assert(r.page_cands[0].text == "一");
    std::cout << "[OK] Selection Memory ON boosts '" << third << "' to #1; OFF restores '一'\n";
    cfg.memory_mode = true;
    eng.SetConfig(cfg);
    eng.ResetState();

    // Association memory: commit "一", pick slot 5 of assoc -> next time slot 5 becomes slot 1!
    r = eng.ProcessKey(MakeCharKey('u'));
    r = eng.SelectSlot(2); // wait: "一" might now be slot 2 because third is slot 1; find "一"
    eng.ResetState();
    cfg.memory_mode = false;
    eng.SetConfig(cfg);
    eng.ProcessKey(MakeCharKey('u'));
    r = eng.SelectSlot(1); // commits "一", opens assoc
    assert(r.commit_text == "一" && r.page_cands.size() >= 5);
    std::string assoc5 = r.page_cands[4].text;
    r = eng.SelectSlot(5); // commits assoc5 and records a:一 -> assoc5
    assert(r.commit_text == assoc5);
    eng.ResetState();
    eng.ProcessKey(MakeCharKey('u'));
    r = eng.SelectSlot(1); // commits "一" again -> assoc5 is now #1!
    assert(r.page_cands[0].text == assoc5);
    // Turn assoc memory OFF -> assoc5 is no longer forced to #1!
    cfg.assoc_memory_mode = false;
    eng.SetConfig(cfg);
    eng.ResetState();
    eng.ProcessKey(MakeCharKey('u'));
    r = eng.SelectSlot(1);
    assert(r.page_cands[0].text != assoc5);
    std::cout << "[OK] Association Memory ON boosts '一->" << assoc5 << "' to #1; OFF restores HK default\n";

    // 9. Punctuation modes & quotes
    eng.ResetState();
    r = eng.ProcessKey(MakeCharKey(','));
    assert(r.handled && r.commit_text == "，");
    r = eng.ProcessKey(MakeCharKey('\''));
    assert(r.handled && r.commit_text == "「");
    r = eng.ProcessKey(MakeCharKey('\''));
    assert(r.handled && r.commit_text == "」");
    cfg.punct_mode = "always_half";
    eng.SetConfig(cfg);
    r = eng.ProcessKey(MakeCharKey(','));
    assert(r.handled && r.commit_text == ",");
    std::cout << "[OK] Punctuation auto/always_half + alternating 「/」\n";

    // 10. 09876 selection keys + Numpad stroke layout
    cfg.sel_keys = "09876";
    cfg.stroke_layout = "numpad";
    eng.SetConfig(cfg);
    eng.ResetState();
    r = eng.ProcessKey(MakeVk(0x61, false, false, true)); // VK_NUMPAD1 -> 'u'
    assert(r.handled && r.show_candidates && r.page_cands[0].label == "0." && r.page_cands[1].label == "9.");
    r = eng.ProcessKey(MakeVk(0x60, false, false, true)); // VK_NUMPAD0 -> slot 1 ("一")
    assert(r.handled && r.commit_text == "一");
    std::cout << "[OK] 09876 labels + Numpad stroke layout (KP_1='u', KP_0=slot 1)\n";

    // 11. 0-candidate stroke input + Esc clears cleanly!
    cfg.stroke_layout = "uiojkl";
    eng.SetConfig(cfg);
    eng.ResetState();
    for (int i = 0; i < 12; ++i) r = eng.ProcessKey(MakeCharKey('k'));
    assert(!r.show_candidates && r.preedit_text == "kkkkkkkkkkkk");
    r = eng.ProcessKey(MakeVk(0x1B)); // Esc
    assert(r.handled && r.preedit_text.empty() && !eng.IsComposing());
    std::cout << "[OK] 0-candidate 12-stroke input + Esc deletes all letters cleanly\n";

    // 12. Caps Lock ON: Chinese stroke typing, selection, g/h paging, AND uppercase preedit letters!
    eng.ResetState();
    for (char c : std::string("uiou")) r = eng.ProcessKey(MakeCharKey(c, false, true));
    assert(r.handled && r.show_candidates && HasCandidate(r, "著") && r.preedit_text == "UIOU");
    r = eng.ProcessKey(MakeCharKey('h', false, true)); // page next with Caps Lock ON
    assert(r.handled && r.page_no == 1 && r.preedit_text == "UIOUH");
    r = eng.ProcessKey(MakeVk(0x08, false, true)); // BackSpace undoes 'H'
    assert(r.handled && r.page_no == 0 && r.preedit_text == "UIOU");
    r = eng.ProcessKey(MakeCharKey('g', false, true)); // page prev with Caps Lock ON
    assert(r.handled && r.page_no == 0 && r.preedit_text == "UIOUG");
    r = eng.ProcessKey(MakeCharKey('1', false, true)); // select 1st candidate with Caps Lock ON
    assert(r.handled && !r.commit_text.empty());
    // Mixed English with Caps Lock ON: "JOHN" -> commits "JOHN"!
    eng.ResetState();
    eng.ProcessKey(MakeCharKey('j', false, true));
    eng.ProcessKey(MakeCharKey('o', false, true));
    eng.ProcessKey(MakeCharKey('h', false, true));
    r = eng.ProcessKey(MakeCharKey('n', false, true));
    assert(r.handled && r.commit_text == "JOHN");
    // And Shift+U still passes through / bypasses strokes cleanly
    eng.ResetState();
    r = eng.ProcessKey(MakeCharKey('u', true, false));
    assert(!r.handled);
    std::cout << "[OK] Caps Lock ON shows uppercase preedit ('UIOU'/'UIOUH'), commits 'JOHN', and types Chinese\n";

    // 13. Smart punctuation mode ("smart"): switches full/half based on letter before punctuation!
    cfg = eng.GetConfig();
    cfg.punct_mode = "smart";
    cfg.sel_keys = "12345";
    cfg.stroke_layout = "uiojkl";
    eng.SetConfig(cfg);
    eng.SetAsciiMode(false, false);
    eng.ResetState();
    // 13a. After Chinese character '一' -> comma outputs full-width '，'
    eng.ProcessKey(MakeCharKey('u'));
    r = eng.ProcessKey(MakeCharKey('1')); // commits '一'
    assert(r.commit_text == "一");
    r = eng.ProcessKey(MakeCharKey(','));
    assert(r.handled && r.commit_text == "，");
    // 13b. After English letter (mixed English 'john') -> period outputs half-width '.'
    eng.ProcessKey(MakeCharKey('j'));
    eng.ProcessKey(MakeCharKey('o'));
    eng.ProcessKey(MakeCharKey('h'));
    r = eng.ProcessKey(MakeCharKey('n'));
    assert(r.commit_text == "john");
    r = eng.ProcessKey(MakeCharKey('.'));
    assert(r.handled && r.commit_text == ".");
    // 13c. While composing English preedit 'ui' + ',' -> outputs "ui," (half-width!)
    eng.ProcessKey(MakeCharKey('u'));
    eng.ProcessKey(MakeCharKey('i'));
    r = eng.ProcessKey(MakeCharKey(','));
    assert(r.handled && r.commit_text == "ui,");
    // 13d. After full-width punctuation ('，') -> next punctuation stays full-width ('！')
    eng.SetContextBeforeCaret(ks::Engine::ClassifyCodepoint(0xFF0C)); // ，
    r = eng.ProcessKey(MakeCharKey('!'));
    assert(r.handled && r.commit_text == "！");
    // 13e. After number / space / empty (Unknown) / emoji in Chinese mode -> DEFAULT half-width!
    eng.SetAsciiMode(false, false);
    eng.SetContextBeforeCaret(ks::Engine::ClassifyCodepoint('5'));
    r = eng.ProcessKey(MakeCharKey('.'));
    assert(r.handled && r.commit_text == ".");
    eng.SetContextBeforeCaret(ks::Engine::ClassifyCodepoint(' '));
    r = eng.ProcessKey(MakeCharKey(','));
    assert(r.handled && r.commit_text == ",");
    eng.SetContextBeforeCaret(ks::Engine::ContextKind::Unknown);
    r = eng.ProcessKey(MakeCharKey(','));
    assert(r.handled && r.commit_text == ",");
    eng.SetContextBeforeCaret(ks::Engine::ClassifyCodepoint(0x1F600)); // emoji
    r = eng.ProcessKey(MakeCharKey('!'));
    assert(r.handled && r.commit_text == "!");
    // 13f. In English mode (英): ALWAYS English + half-width punctuation (even if punct_mode is 'smart' or after Chinese!)
    eng.SetInputMode(ks::InputMode::English, false);
    eng.SetContextBeforeCaret(ks::Engine::ContextKind::Chinese);
    r = eng.ProcessKey(MakeCharKey('.'));
    assert(!r.handled);
    eng.SetContextBeforeCaret(ks::Engine::ContextKind::English);
    r = eng.ProcessKey(MakeCharKey('.'));
    assert(!r.handled);
    // 13g. Live commit-time re-resolution in Mixed (混) mode (moving cursor back from Chinese to English or vice versa)
    eng.SetInputMode(ks::InputMode::Mixed, false);
    eng.SetContextBeforeCaret(ks::Engine::ContextKind::Chinese);
    r = eng.ProcessKey(MakeCharKey(','));
    assert(r.handled && r.commit_text == "，" && r.smart_punct_used_full);
    // Simulate live EditSession seeing 'o' (English) right before caret -> flips to half-width ','!
    assert(eng.ReResolveSmartPunctuation(r.smart_punct_name, r.smart_punct_used_full, false) == ",");
    // Simulate quote toggle undo when speculative full-width '「' flips to live half-width '\''
    eng.SetContextBeforeCaret(ks::Engine::ContextKind::Chinese);
    r = eng.ProcessKey(MakeCharKey('\''));
    assert(r.handled && r.commit_text == "「" && r.smart_punct_used_full);
    assert(eng.ReResolveSmartPunctuation(r.smart_punct_name, r.smart_punct_used_full, false) == "'");
    // Next real full-width quote must still open with '「' (not '」')!
    eng.SetContextBeforeCaret(ks::Engine::ContextKind::Chinese);
    r = eng.ProcessKey(MakeCharKey('\''));
    assert(r.handled && r.commit_text == "「");
    // 13h. Codepoint classification sanity checks
    assert(ks::Engine::ClassifyCodepoint(0x9999) == ks::Engine::ContextKind::Chinese); // 香
    assert(ks::Engine::ClassifyCodepoint(0xFF0C) == ks::Engine::ContextKind::Chinese); // ，
    assert(ks::Engine::ClassifyCodepoint(0x3002) == ks::Engine::ContextKind::Chinese); // 。
    assert(ks::Engine::ClassifyCodepoint(0x2026) == ks::Engine::ContextKind::Chinese); // …
    assert(ks::Engine::ClassifyCodepoint('A') == ks::Engine::ContextKind::English);
    assert(ks::Engine::ClassifyCodepoint('5') == ks::Engine::ContextKind::English);
    assert(ks::Engine::ClassifyCodepoint(0xFF15) == ks::Engine::ContextKind::English); // ５
    assert(ks::Engine::ClassifyCodepoint(0xFF21) == ks::Engine::ContextKind::English); // Ａ
    assert(ks::Engine::ClassifyCodepoint(' ') == ks::Engine::ContextKind::English);
    assert(ks::Engine::ClassifyCodepoint(0x3000) == ks::Engine::ContextKind::English); // fullwidth space
    assert(ks::Engine::ClassifyCodepoint(',') == ks::Engine::ContextKind::English);
    assert(ks::Engine::ClassifyCodepoint(0x1F600) == ks::Engine::ContextKind::English); // 😀
    std::cout << "[OK] Smart punctuation ('smart') resolves live at commit time in 混 mode\n";

    // Test 14: 3-mode Shift cycling (混 -> 中 -> 英 -> 混) + strict 中 & 英 mode rules
    eng.ResetState();
    eng.SetInputMode(ks::InputMode::Mixed, false);
    assert(eng.GetInputMode() == ks::InputMode::Mixed);
    assert(eng.CycleInputMode() == ks::InputMode::ChineseOnly); // 混 -> 中
    assert(eng.CycleInputMode() == ks::InputMode::English);     // 中 -> 英
    assert(eng.CycleInputMode() == ks::InputMode::Mixed);       // 英 -> 混

    // In pure 中 (ChineseOnly) mode:
    eng.SetInputMode(ks::InputMode::ChineseOnly, false);
    cfg.punct_mode = "always_half"; // even if settings says always_half or smart, 中 MUST output full-width!
    eng.SetConfig(cfg);
    eng.SetContextBeforeCaret(ks::Engine::ContextKind::English);
    r = eng.ProcessKey(MakeCharKey(','));
    assert(r.handled && r.commit_text == "，");
    r = eng.ProcessKey(MakeCharKey('!'));
    assert(r.handled && r.commit_text == "！");
    // English letters are blocked silently in pure 中 mode (never leaked!)
    r = eng.ProcessKey(MakeCharKey('a'));
    assert(r.handled && r.commit_text.empty());
    // Strokes still type Chinese; Space outputs a space while preserving uncommitted strokes (NEVER selects #1!)
    r = eng.ProcessKey(MakeCharKey('u'));
    assert(r.handled && r.show_candidates && !r.page_cands.empty());
    r = eng.ProcessKey(MakeCharKey('n')); // non-stroke letter while composing: blocked, doesn't commit "un"!
    assert(r.handled && r.commit_text.empty() && r.show_candidates);
    r = eng.ProcessKey(MakeVk(0x20)); // Space outputs " " AND keeps uncommitted preedit 'u' & candidates!
    assert(r.handled && r.commit_text == " " && r.preedit_text == "u" && r.show_candidates && eng.IsComposing());
    r = eng.ProcessKey(MakeCharKey('1')); // Selecting '1' still commits '一'!
    assert(r.handled && r.commit_text == "一");

    // In pure 英 (English) mode:
    eng.SetInputMode(ks::InputMode::English, false);
    cfg.punct_mode = "always_full"; // even if settings says always_full, 英 MUST output half-width!
    eng.SetConfig(cfg);
    eng.SetContextBeforeCaret(ks::Engine::ContextKind::Chinese);
    r = eng.ProcessKey(MakeCharKey(','));
    assert(!r.handled); // passes through native half-width ','
    r = eng.ProcessKey(MakeCharKey('u'));
    assert(!r.handled); // passes through native English 'u'
    std::cout << "[OK] 3-mode cycling (混 -> 中 -> 英 -> 混) + strict 中 (Chinese/fullwidth) & 英 (English/halfwidth)\n";

    // Test 15: iPhone-like QuickType English suggestions & Auto-Correct (英 mode & 混 mode + toggles)
    assert(store.EngWordCount() > 100000);
    assert(store.FindEngWord("function") != nullptr);
    assert(store.FindEngWord("colour") != nullptr);
    assert(store.HasEngPrefix("func"));
    assert(!store.HasEngPrefix("funtio"));

    auto typeEngPassThrough = [&](const std::string& word) -> ks::KeyResult {
        ks::KeyResult last;
        for (char c : word) {
            ks::KeyEvent ev;
            if (c >= 'A' && c <= 'Z') {
                ev.vk = (uint32_t)c;
                ev.shift = true;
                ev.ch = c;
            } else {
                ev.vk = (uint32_t)(c - 'a' + 'A');
                ev.ch = c;
            }
            ks::KeyResult pr = eng.ProcessKey(ev, true);
            assert(!pr.handled);
            last = eng.ObservePassThroughKey(ev);
        }
        return last;
    };

    // 15a. Valid complete words & prefixes in 英 mode: predictive QuickType bar, NEVER armed for Space autocorrect!
    eng.ResetState();
    cfg.eng_typo_suggest = true;
    cfg.eng_autocorrect = true;
    cfg.sel_keys = "12345";
    eng.SetConfig(cfg);
    eng.SetInputMode(ks::InputMode::English, false);

    // Complete word with no higher-frequency extensions -> no bar
    r = typeEngPassThrough("tomorrow");
    assert(!r.show_candidates && !eng.IsEngTypoMode());
    eng.ObservePassThroughKey(MakeVk(0x20)); // Space

    // Short all-caps acronym -> no bar
    r = typeEngPassThrough("API");
    assert(!r.show_candidates && !eng.IsEngTypoMode());
    eng.ObservePassThroughKey(MakeVk(0x20));

    // Predictive prefix ("defa" -> "default") + Tab completion (Space stays safe!)
    r = typeEngPassThrough("defa");
    assert(r.show_candidates && r.is_eng_bar && !r.eng_autocorrect_armed);
    assert(!r.page_cands.empty() && r.page_cands[0].text == "default");
    assert(!eng.ProcessKey(MakeVk(0x20), true).handled); // Space does NOT hijack valid prefix!
    r = eng.ProcessKey(MakeVk(0x09), false); // Tab accepts #1 completion!
    assert(r.handled && r.commit_text == "default" && r.replace_before_caret == 4 && r.replace_expected_text == "defa");

    // Every English suggestion (valid word like "for", prefix, contraction, typo) ALWAYS shows numbers 1..N & supports digit selection!
    eng.ResetEngWordBuffer();
    r = typeEngPassThrough("for");
    assert(r.show_candidates && r.is_eng_bar && r.page_cands.size() >= 2);
    assert(r.page_cands[0].label == "1." && r.page_cands[1].label == "2.");
    std::string secondWord = r.page_cands[1].text;
    assert(eng.ProcessKey(MakeCharKey('2'), true).handled);
    r = eng.ProcessKey(MakeCharKey('2'), false);
    assert(r.handled && r.commit_text == secondWord && r.replace_before_caret == 3 && r.replace_expected_text == "for");

    // 2-letter contraction ("im" -> "I'm") also shows numbers 1..N and supports '1' selection!
    eng.ResetEngWordBuffer();
    r = typeEngPassThrough("im");
    assert(r.show_candidates && !r.page_cands.empty() && r.page_cands[0].label == "1." && r.page_cands[0].text == "I'm");
    r = eng.ProcessKey(MakeCharKey('1'), false);
    assert(r.handled && r.commit_text == "I'm" && r.replace_before_caret == 2);

    // Typing digits directly after dismissing bar with Esc (e.g. "win" + Esc + "11") works cleanly!
    eng.ResetEngWordBuffer();
    r = typeEngPassThrough("win");
    if (r.show_candidates) {
        eng.ProcessKey(MakeVk(0x1B), false); // Esc dismisses suggestion bar
    }
    assert(!eng.ProcessKey(MakeCharKey('1'), true).handled);
    eng.ObservePassThroughKey(MakeCharKey('1'));
    eng.ObservePassThroughKey(MakeCharKey('1'));
    assert(!eng.IsEngTypoMode());
    eng.ObservePassThroughKey(MakeVk(0x20));

    // 15b. Real typos + contractions + brand casing in 英 mode: suggestions show cleanly,
    //      Space & punctuation NEVER auto-correct, and Tab / 1-4 / click replace cleanly!
    auto checkTypoEng = [&](const std::string& typo, const std::string& expectedTop, bool expectDigitSelect) {
        eng.ResetEngWordBuffer();
        ks::KeyResult tr = typeEngPassThrough(typo);
        if (!tr.show_candidates || !tr.is_eng_bar || tr.page_cands.empty() || tr.page_cands[0].text != expectedTop) {
            std::cerr << "FAIL typo '" << typo << "': expected top='" << expectedTop << "', got show="
                      << tr.show_candidates << " top='"
                      << (tr.page_cands.empty() ? "" : tr.page_cands[0].text) << "'\n";
            assert(false);
        }
        assert(eng.IsEngTypoMode());
        // Auto-correct is permanently OFF: neither Space nor sentence punctuation hijacks input!
        assert(!tr.eng_autocorrect_armed);
        assert(!eng.ProcessKey(MakeVk(0x20), true).handled);
        assert(!eng.ProcessKey(MakeCharKey('.'), true).handled);
        assert(!eng.ProcessKey(MakeCharKey(','), true).handled);
        assert(!eng.ProcessKey(MakeCharKey('!'), true).handled);
        if (expectDigitSelect && typo.size() >= 3) {
            // Digit '1' cleanly replaces typo with top suggestion
            ks::KeyResult sel = eng.ProcessKey(MakeCharKey('1'), false);
            assert(sel.handled && sel.commit_text == expectedTop &&
                   sel.replace_before_caret == (int)typo.size() &&
                   sel.replace_expected_text == typo);
            assert(!sel.show_candidates && !eng.IsEngTypoMode());
        } else {
            // Tab accepts top suggestion cleanly!
            ks::KeyResult tab = eng.ProcessKey(MakeVk(0x09), false);
            assert(tab.handled && tab.commit_text == expectedTop &&
                   tab.replace_before_caret == (int)typo.size() &&
                   tab.replace_expected_text == typo);
            assert(!tab.show_candidates && !eng.IsEngTypoMode());
        }
    };

    checkTypoEng("funtion",  "function",  true);
    checkTypoEng("defualt",  "default",   true);
    checkTypoEng("bewteen",  "between",   true);
    checkTypoEng("teh",      "the",       true);
    checkTypoEng("recieve",  "receive",   true);
    checkTypoEng("corsor",   "cursor",    true);
    checkTypoEng("memery",   "memory",    true);
    checkTypoEng("langrage", "language",  true);
    checkTypoEng("unintall", "uninstall", true);
    checkTypoEng("tommorow", "tomorrow",  true);
    checkTypoEng("Funtion",  "Function",  true);
    checkTypoEng("FUNTION",  "FUNCTION",  true);
    // Contractions & brand casing
    checkTypoEng("dont",     "don't",     true);
    checkTypoEng("cant",     "can't",     true);
    checkTypoEng("wont",     "won't",     true);
    checkTypoEng("didnt",    "didn't",    true);
    checkTypoEng("im",       "I'm",       false);
    checkTypoEng("ive",      "I've",      true);
    checkTypoEng("iphone",   "iPhone",    true);
    checkTypoEng("youtube",  "YouTube",   true);
    // Mid-word fuzzy prefix completions (catches typo BEFORE finishing word!)
    checkTypoEng("funtio",   "function",  false);
    checkTypoEng("recie",    "receive",   false);
    checkTypoEng("langr",    "language",  false);

    // 15c. Standalone lowercase "i": Space & punctuation ALWAYS pass through natively (auto-correct permanently OFF)
    eng.ResetEngWordBuffer();
    typeEngPassThrough("i");
    assert(!eng.ProcessKey(MakeVk(0x20), true).handled);
    assert(!eng.ProcessKey(MakeCharKey('.'), true).handled);
    assert(!eng.ProcessKey(MakeCharKey('!'), true).handled);

    // 15e. Esc dismisses popup and leaves user's word untouched; BackSpace live updates
    eng.ResetEngWordBuffer();
    r = typeEngPassThrough("funtion");
    assert(r.show_candidates && eng.IsEngTypoMode());
    r = eng.ProcessKey(MakeVk(0x1B), false); // Esc
    assert(r.handled && r.commit_text.empty() && !r.show_candidates && !eng.IsEngTypoMode());
    eng.ObservePassThroughKey(MakeVk(0x20));

    eng.ResetEngWordBuffer();
    r = typeEngPassThrough("defualt");
    assert(r.show_candidates && eng.IsEngTypoMode());
    assert(!eng.ProcessKey(MakeVk(0x08), true).handled); // BackSpace passes through natively!
    eng.ObservePassThroughKey(MakeVk(0x08)); // "defual"
    eng.ObservePassThroughKey(MakeVk(0x08)); // "defua"
    eng.ObservePassThroughKey(MakeVk(0x08)); // "defu"
    r = eng.ObservePassThroughKey(MakeVk(0x08)); // "def" -> valid prefix!
    assert(r.show_candidates && !r.eng_autocorrect_armed);

    // 15f. EngTypoSuggest OFF hides bar completely; EngAutoCorrect stays permanently OFF even if cfg tries true
    cfg.eng_typo_suggest = false;
    eng.SetConfig(cfg);
    eng.ResetEngWordBuffer();
    r = typeEngPassThrough("defualt");
    assert(!r.show_candidates && !eng.IsEngTypoMode());
    cfg.eng_typo_suggest = true;
    cfg.eng_autocorrect = true; // ignored — forced OFF!
    eng.SetConfig(cfg);
    assert(!eng.GetConfig().eng_autocorrect);

    // 15g. Pure 中 (ChineseOnly) mode NEVER triggers English suggestions
    eng.SetInputMode(ks::InputMode::ChineseOnly, false);
    r = eng.ObservePassThroughKey(MakeCharKey('f'));
    assert(!r.show_candidates && !eng.IsEngTypoMode());

    // 15h. Mixed (混) mode NEVER triggers English suggestions or auto-correct (英 mode only!)
    eng.SetInputMode(ks::InputMode::Mixed, false);
    eng.ResetState();
    auto typeMixedWord = [&](const std::string& word) -> ks::KeyResult {
        ks::KeyResult last;
        for (char c : word) {
            ks::KeyEvent ev = MakeCharKey(c);
            ks::KeyResult t = eng.ProcessKey(ev, true);
            if (t.handled) {
                last = eng.ProcessKey(ev, false);
            } else {
                last = eng.ObservePassThroughKey(ev);
            }
        }
        return last;
    };

    // "defualt", "dont", "fun" in 混 mode -> NO English QuickType bar, Space stays native!
    r = typeMixedWord("defualt");
    assert(!r.is_eng_bar && !eng.IsEngTypoMode());
    assert(!eng.ProcessKey(MakeVk(0x20), true).handled);

    eng.ResetState();
    r = typeMixedWord("dont");
    assert(!r.is_eng_bar && !eng.IsEngTypoMode());
    assert(!eng.ProcessKey(MakeVk(0x20), true).handled);

    eng.ResetState();
    r = typeMixedWord("fun");
    assert(!r.is_eng_bar && !eng.IsEngTypoMode());
    assert(!eng.ProcessKey(MakeVk(0x20), true).handled);

    // 15i. Live document sync (SyncEngWordFromContext) — 英 mode only
    eng.SetInputMode(ks::InputMode::Mixed, false);
    eng.ResetState();
    eng.SyncEngWordFromContext("recieve", false);
    assert(!eng.IsEngTypoMode()); // ignored in 混 mode!

    eng.SetInputMode(ks::InputMode::English, false);
    eng.ResetState();
    eng.SyncEngWordFromContext("recieve", false);
    assert(eng.IsEngTypoMode() && eng.GetCurrentState().page_cands[0].text == "receive");

    // 15j. Tolerant sync: a lagging document (stale prefix) must NEVER wipe the bar built from typed keys
    {
        eng.SetInputMode(ks::InputMode::English, false);
        eng.ResetState();
        auto typeEng = [&](const std::string& w) {
            ks::KeyResult tr;
            for (char c : w) {
                ks::KeyEvent ke = MakeVk((unsigned)(c - 'a' + 'A'));
                ke.ch = c;
                tr = eng.ObservePassThroughKey(ke);
            }
            return tr;
        };
        ks::KeyResult tr = typeEng("funtion");
        assert(tr.show_candidates && tr.is_eng_bar && tr.page_cands[0].text == "function");
        // Document read happened before the last 1-3 keys were applied (Chrome/Electron/Notepad timing)
        eng.SyncEngWordFromContextTolerant("funtio", false);
        assert(eng.GetEngWordBuffer() == "funtion" && eng.IsEngTypoMode());
        eng.SyncEngWordFromContextTolerant("fun", false);
        assert(eng.GetEngWordBuffer() == "funtion" && eng.IsEngTypoMode());
        eng.SyncEngWordFromContextTolerant("", false);
        assert(eng.GetEngWordBuffer() == "funtion" && eng.IsEngTypoMode());
        // Caret really moved to another word -> adopt it
        eng.SyncEngWordFromContextTolerant("tommorow", false);
        assert(eng.GetEngWordBuffer() == "tommorow" && eng.IsEngTypoMode() &&
               eng.GetCurrentState().page_cands[0].text == "tomorrow");
        // BackSpace not yet applied by the app -> keep our shorter word
        ks::KeyEvent bs = MakeVk(0x08);
        eng.ObservePassThroughKey(bs);
        assert(eng.GetEngWordBuffer() == "tommoro");
        eng.SyncEngWordFromContextTolerant("tommorow", false);
        assert(eng.GetEngWordBuffer() == "tommoro");
        // BackSpace into the previous word (buffer empty) -> adopt document word
        eng.ResetState();
        eng.ObservePassThroughKey(bs);
        eng.SyncEngWordFromContextTolerant("recieve", false);
        assert(eng.GetEngWordBuffer() == "recieve" && eng.IsEngTypoMode());
    }

    std::cout << "[OK] iPhone-like QuickType & Auto-Correct strictly in 英 mode (predictions, fuzzy prefix, contractions, Space/Punct fix, BackSpace undo, digit safety, 混/中 isolated)\n";

    // 16. Mode enable/disable settings (混 / 中 / 英) & cycle skipping + safety net
    {
        ks::Config mcfg = eng.GetConfig();
        // 16a. Disable 中 -> cycle 混 <-> 英
        mcfg.enable_mode_mixed = true;
        mcfg.enable_mode_chinese = false;
        mcfg.enable_mode_english = true;
        eng.SetConfig(mcfg);
        eng.SetInputMode(ks::InputMode::Mixed, false);
        assert(eng.GetNextEnabledMode() == ks::InputMode::English);
        assert(eng.CycleInputMode() == ks::InputMode::English);
        assert(eng.CycleInputMode() == ks::InputMode::Mixed);

        // 16b. Disable 混 while currently in 混 -> auto-switches to first enabled (中), cycles 中 <-> 英
        mcfg.enable_mode_mixed = false;
        mcfg.enable_mode_chinese = true;
        mcfg.enable_mode_english = true;
        eng.SetConfig(mcfg);
        assert(eng.GetInputMode() == ks::InputMode::ChineseOnly);
        assert(eng.CycleInputMode() == ks::InputMode::English);
        assert(eng.CycleInputMode() == ks::InputMode::ChineseOnly);

        // 16c. Only 英 enabled -> auto-switches to 英 and CycleInputMode stays in 英
        mcfg.enable_mode_mixed = false;
        mcfg.enable_mode_chinese = false;
        mcfg.enable_mode_english = true;
        eng.SetConfig(mcfg);
        assert(eng.GetInputMode() == ks::InputMode::English);
        assert(eng.GetNextEnabledMode() == ks::InputMode::English);
        assert(eng.CycleInputMode() == ks::InputMode::English);

        // 16d. Safety net: disabling all 3 forces 混 ON so at least 1 mode is always enabled
        mcfg.enable_mode_mixed = false;
        mcfg.enable_mode_chinese = false;
        mcfg.enable_mode_english = false;
        eng.SetConfig(mcfg);
        assert(eng.IsInputModeEnabled(ks::InputMode::Mixed));
        assert(eng.GetInputMode() == ks::InputMode::Mixed);

        // Restore defaults
        mcfg.enable_mode_mixed = true;
        mcfg.enable_mode_chinese = true;
        mcfg.enable_mode_english = true;
        eng.SetConfig(mcfg);
    }
    std::cout << "[OK] Input mode enable/disable toggles (混/中/英) + Shift cycle skipping + safety net\n";

    // 17. v1.0.7: HK Traditional Chinese glosses, red squiggle flag, mid-word jump-back & full-word replacement
    {
        eng.SetInputMode(ks::InputMode::English, false);
        eng.ResetState();

        // 17a. Typo "laurnch" -> top="launch" with HK Traditional Chinese translation + eng_is_typo=true!
        ks::KeyResult r17 = typeEngPassThrough("laurnch");
        assert(r17.show_candidates && r17.is_eng_bar && r17.eng_is_typo);
        assert(r17.eng_before_len == 7 && r17.eng_after_len == 0);
        assert(!r17.page_cands.empty() && r17.page_cands[0].text == "launch");
        assert(!r17.page_cands[0].comment.empty());
        for (const auto& c : r17.page_cands) {
            if (c.text == "launch") assert(c.comment == "啟動／發射");
            if (c.text == "lunch")  assert(c.comment == "午餐");
        }

        // 17b. Contractions and prefix completions also include HK Chinese glosses
        eng.ResetState();
        r17 = typeEngPassThrough("dont");
        assert(r17.show_candidates && r17.eng_is_typo);
        assert(!r17.page_cands.empty() && r17.page_cands[0].text == "don't" && r17.page_cands[0].comment == "不要");

        eng.ResetState();
        r17 = typeEngPassThrough("defa");
        assert(r17.show_candidates && !r17.eng_is_typo); // valid prefix -> NO red squiggle underline!
        assert(!r17.page_cands.empty() && r17.page_cands[0].text == "default" && r17.page_cands[0].comment == "預設");

        // 17c. Jumping back mid-word ("laur|nch"): shows suggestions, sets eng_before_len=4, eng_after_len=3,
        //      and selecting slot 1 replaces BOTH before (4) and after (3) cleanly!
        eng.ResetState();
        eng.SyncEngWordAroundCaret("laur", "nch", false, true);
        assert(eng.IsEngTypoMode());
        ks::KeyResult mid = eng.GetCurrentState();
        assert(mid.show_candidates && mid.eng_is_typo);
        assert(mid.eng_before_len == 4 && mid.eng_after_len == 3);
        assert(!mid.page_cands.empty() && mid.page_cands[0].text == "launch" && mid.page_cands[0].comment == "啟動／發射");

        ks::KeyResult selMid = eng.SelectSlot(1);
        assert(selMid.handled);
        assert(selMid.commit_text == "launch");
        assert(selMid.replace_before_caret == 4);
        assert(selMid.replace_after_caret == 3);
        assert(selMid.replace_expected_text == "laurnch");
        assert(!selMid.show_candidates && !eng.IsEngTypoMode());

        // 17d. Jumping back to an already-typed valid English word ("launch") pops extensions with Chinese glosses
        //      and sets eng_is_typo=false (no red underline on correctly spelled words!)
        eng.ResetState();
        eng.SyncEngWordAroundCaret("launch", "", false, true);
        assert(eng.IsEngTypoMode());
        ks::KeyResult validJump = eng.GetCurrentState();
        assert(validJump.show_candidates && !validJump.eng_is_typo);
        assert(!validJump.page_cands.empty());
        for (const auto& c : validJump.page_cands) {
            assert(!c.comment.empty());
        }

        // 17e. Navigation to whitespace clears candidates cleanly (even after Esc dismissal on previous word)
        eng.SyncEngWordAroundCaret("", "", false, true);
        assert(!eng.IsEngTypoMode());
    }
    std::cout << "[OK] v1.0.7 bilingual HK Traditional Chinese glosses, red squiggle flags, mid-word jump-back & full replacement\n";

    // 18. Universal EscMode setting ("clear" vs "keep")
    {
        ks::Config ecfg = eng.GetConfig();
        ecfg.stroke_layout = "uiojkl";
        ecfg.radical_mode = false;

        // 18a. Default "clear": Esc deletes uncommitted preedit
        ecfg.esc_mode = "clear";
        eng.SetConfig(ecfg);
        eng.SetInputMode(ks::InputMode::Mixed, false);
        eng.ResetState();
        eng.ProcessKey(MakeCharKey('u'));
        eng.ProcessKey(MakeCharKey('i'));
        eng.ProcessKey(MakeCharKey('o'));
        ks::KeyResult escClear = eng.ProcessKey(MakeVk(0x1B));
        assert(escClear.handled && escClear.commit_text.empty() && escClear.preedit_text.empty());
        assert(!escClear.show_candidates && !eng.IsComposing());

        // 18b. "keep" in Mixed mode: Esc commits uncommitted preedit and closes menu
        ecfg.esc_mode = "keep";
        eng.SetConfig(ecfg);
        eng.SetInputMode(ks::InputMode::Mixed, false);
        eng.ResetState();
        eng.ProcessKey(MakeCharKey('u'));
        eng.ProcessKey(MakeCharKey('i'));
        eng.ProcessKey(MakeCharKey('o'));
        ks::KeyResult escKeepTest = eng.ProcessKey(MakeVk(0x1B), true);
        assert(escKeepTest.handled && eng.IsComposing());
        ks::KeyResult escKeep = eng.ProcessKey(MakeVk(0x1B));
        assert(escKeep.handled && escKeep.commit_text == "uio" && escKeep.preedit_text.empty());
        assert(!escKeep.show_candidates && !eng.IsComposing());

        // 18c. "keep" with Caps Lock ON preserves uppercase preedit
        eng.ResetState();
        eng.ProcessKey(MakeCharKey('u', false, true));
        eng.ProcessKey(MakeCharKey('i', false, true));
        ks::KeyResult escKeepCaps = eng.ProcessKey(MakeVk(0x1B));
        assert(escKeepCaps.handled && escKeepCaps.commit_text == "UI" && !eng.IsComposing());

        // 18d. "keep" in pure ChineseOnly (中) mode also keeps uncommitted preedit
        eng.SetInputMode(ks::InputMode::ChineseOnly, false);
        eng.ResetState();
        eng.ProcessKey(MakeCharKey('u'));
        eng.ProcessKey(MakeCharKey('i'));
        ks::KeyResult escKeepZh = eng.ProcessKey(MakeVk(0x1B));
        assert(escKeepZh.handled && escKeepZh.commit_text == "ui" && !eng.IsComposing());

        // 18e. "keep" in Assoc mode (no new strokes) closes association menu cleanly without committing extra text
        eng.SetInputMode(ks::InputMode::Mixed, false);
        eng.ResetState();
        eng.ProcessKey(MakeCharKey('u'));
        ks::KeyResult pick = eng.SelectSlot(1); // commits 一 -> enters Assoc mode
        assert(pick.handled && pick.commit_text == "一" && eng.IsComposing());
        ks::KeyResult escAssoc = eng.ProcessKey(MakeVk(0x1B));
        assert(escAssoc.handled && escAssoc.commit_text.empty() && !escAssoc.show_candidates && !eng.IsComposing());

        // 18f. "keep" when Idle passes Esc through to the application
        ks::KeyResult escIdle = eng.ProcessKey(MakeVk(0x1B));
        assert(!escIdle.handled);

        // Restore default
        ecfg.esc_mode = "clear";
        eng.SetConfig(ecfg);
    }
    std::cout << "[OK] Universal EscMode setting ('clear' deletes preedit vs 'keep' commits preedit and closes menu)\n";

    std::remove("/tmp/ks_test_freq.tsv");
    std::cout << "\n=== ALL STANDALONE ENGINE UNIT TESTS PASSED 100%! ===\n";
    return 0;
}
