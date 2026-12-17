#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ks {

struct Config {
    std::string punct_mode = "auto";      // "auto", "smart", "always_full", "always_half"
    std::string sel_keys = "12345";       // "12345", "09876"
    std::string stroke_layout = "uiojkl"; // "uiojkl", "numpad"
    bool radical_mode = false;            // false = off, true = on
    bool memory_mode = true;              // selection memory on/off
    bool assoc_memory_mode = true;        // association memory on/off
    bool eng_typo_suggest = true;         // iPhone-like English suggestion bar (英 mode only)
    bool eng_autocorrect = false;         // Permanently OFF (v1.0.8): never auto-replace on Space or punctuation
    bool enable_mode_mixed = true;        // 混 (Mixed) mode enabled in Shift cycle & menu
    bool enable_mode_chinese = true;      // 中 (ChineseOnly) mode enabled in Shift cycle & menu
    bool enable_mode_english = true;      // 英 (English) mode enabled in Shift cycle & menu
    std::string esc_mode = "clear";       // "clear" (delete uncommitted preedit) or "keep" (commit & close menu)
};

struct CandidateItem {
    std::string label;   // "1." .. "9." or "0." .. "2."
    std::string text;    // character or phrase (or radical char / English suggestion)
    std::string comment; // "(草花頭)" for radicals, empty otherwise
    std::string rad_name;
    bool is_rad = false;
};

struct KeyEvent {
    uint32_t vk = 0;         // Windows VK_* code
    char ch = 0;             // ASCII char (lowercase/symbol) if applicable
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
    bool win = false;
    bool caps_lock = false;
    bool num_lock = false;
    bool is_numpad = false;
};

enum class InputMode : int {
    Mixed       = 0, // 混: Chinese + mixed English + configurable punctuation
    ChineseOnly = 1, // 中: Chinese only + always full-width punctuation
    English     = 2  // 英: English only + always half-width punctuation
};

struct KeyResult {
    bool handled = false;
    std::string commit_text;
    std::string preedit_text;
    bool show_candidates = false;
    std::string header_text;
    std::vector<CandidateItem> page_cands;
    int page_no = 0;
    int total_pages = 0;
    bool ascii_mode = false;
    InputMode input_mode = InputMode::Mixed;
    int replace_before_caret = 0;         // >0: replace this many chars before caret with commit_text
    int replace_after_caret = 0;          // >0: replace this many chars after caret (when caret is mid-word!)
    std::string replace_expected_text;    // expected full word around caret for safe verified replacement
    bool is_eng_bar = false;              // render as sleek iPhone horizontal QuickType pill bar
    bool eng_autocorrect_armed = false;   // highlight #1 pill in accent blue
    bool eng_is_typo = false;             // true when word is misspelled (draws red wavy underline!)
    int eng_before_len = 0;               // chars before caret in current English word
    int eng_after_len = 0;                // chars after caret in current English word
    std::string eng_literal_text;         // raw typed word (for diagnostics; NOT repeated as a pill)
    bool is_autocorrect_undo = false;     // true when BackSpace reverts the immediately preceding autocorrect
    std::string smart_punct_name;
    std::string smart_punct_eng_prefix;
    bool smart_punct_used_full = false;
};

// Binary KS01 (v1/v2/v3) structures (must match build_data.py)
#pragma pack(push, 1)
struct KSHeader {
    char magic[4];
    uint32_t version;
    uint32_t str_pool_off;
    uint32_t str_pool_size;
    uint32_t dict_codes_off;
    uint32_t dict_code_count;
    uint32_t dict_ents_off;
    uint32_t dict_ent_count;
    uint32_t assoc_keys_off;
    uint32_t assoc_key_count;
    uint32_t assoc_vals_off;
    uint32_t assoc_val_count;
    uint32_t rad_trig_keys_off;
    uint32_t rad_trig_key_count;
    uint32_t rad_trig_vals_off;
    uint32_t rad_trig_val_count;
    uint32_t rad_mem_keys_off;
    uint32_t rad_mem_key_count;
    uint32_t rad_mem_ents_off;
    uint32_t rad_mem_ent_count;
    uint32_t rad_mem_codes_off;
    uint32_t rad_mem_code_count;
    // KS01 v2/v3 extension: offline English wordlist (+ HK Traditional Chinese glosses in v3)
    uint32_t eng_words_off;
    uint32_t eng_word_count;
};

struct KSDictCode {
    uint32_t code_off;
    uint32_t start_idx;
    uint32_t count;
};

struct KSDictEntry {
    uint32_t text_off;
    int32_t weight;
};

struct KSAssocKey {
    uint32_t ch_off;
    uint32_t start_idx;
    uint32_t count;
};

struct KSRadTrigKey {
    uint32_t code_off;
    uint32_t start_idx;
    uint32_t count;
};

struct KSRadTrigVal {
    uint32_t rad_char_off;
    uint32_t rad_name_off;
    uint32_t is_bound;
};

struct KSRadMemKey {
    uint32_t rad_char_off;
    uint32_t start_idx;
    uint32_t count;
};

struct KSRadMemEntry {
    uint32_t char_off;
    uint32_t rank;
    uint32_t code_start;
    uint32_t code_count;
};

struct KSEngWord {
    uint32_t word_off;
    uint32_t zh_off;   // KS01 v3: HK Traditional Chinese translation offset in str_pool_ (0 = none)
    uint16_t rank;
    uint16_t flags;
};
#pragma pack(pop)

// Read-only memory-mapped binary dictionary database (shared singleton per process)
class DataStore {
public:
    DataStore() = default;
    ~DataStore();

    DataStore(const DataStore&) = delete;
    DataStore& operator=(const DataStore&) = delete;

    bool Load(const std::string& utf8_path);
    void Unload();
    bool IsLoaded() const { return base_ != nullptr; }

    const char* Str(uint32_t off) const {
        return (base_ && off < hdr_->str_pool_size) ? (str_pool_ + off) : "";
    }

    // Binary searches
    const KSDictCode* FindExactCode(const std::string& code) const;
    // Lower bound index in dict_codes for prefix scans
    uint32_t LowerBoundCode(const std::string& prefix) const;
    const KSDictCode& DictCodeAt(uint32_t idx) const { return dict_codes_[idx]; }
    uint32_t DictCodeCount() const { return hdr_ ? hdr_->dict_code_count : 0; }
    const KSDictEntry& DictEntryAt(uint32_t idx) const { return dict_ents_[idx]; }

    const KSAssocKey* FindAssoc(const std::string& ch) const;
    uint32_t AssocValAt(uint32_t idx) const { return assoc_vals_[idx]; }

    const KSRadTrigKey* FindRadTrig(const std::string& code) const;
    const KSRadTrigVal& RadTrigValAt(uint32_t idx) const { return rad_trig_vals_[idx]; }

    const KSRadMemKey* FindRadMem(const std::string& rad_ch) const;
    const KSRadMemEntry& RadMemEntryAt(uint32_t idx) const { return rad_mem_ents_[idx]; }
    uint32_t RadMemCodeAt(uint32_t idx) const { return rad_mem_codes_[idx]; }

    // Offline English dictionary lookups (KS01 v3 with HK Traditional Chinese glosses)
    const KSEngWord* FindEngWord(const std::string& lower_word) const;
    const char* FindEngZh(const std::string& lower_word) const;
    const char* EngZh(const KSEngWord& w) const { return (w.zh_off != 0) ? Str(w.zh_off) : ""; }
    uint32_t LowerBoundEngWord(const std::string& lower_prefix) const;
    bool HasEngPrefix(const std::string& lower_prefix) const;
    uint32_t EngWordCount() const { return eng_word_count_; }
    const KSEngWord& EngWordAt(uint32_t idx) const { return eng_words_[idx]; }

private:
    const uint8_t* base_ = nullptr;
    size_t size_ = 0;
    const KSHeader* hdr_ = nullptr;
    const char* str_pool_ = nullptr;
    const KSDictCode* dict_codes_ = nullptr;
    const KSDictEntry* dict_ents_ = nullptr;
    const KSAssocKey* assoc_keys_ = nullptr;
    const uint32_t* assoc_vals_ = nullptr;
    const KSRadTrigKey* rad_trig_keys_ = nullptr;
    const KSRadTrigVal* rad_trig_vals_ = nullptr;
    const KSRadMemKey* rad_mem_keys_ = nullptr;
    const KSRadMemEntry* rad_mem_ents_ = nullptr;
    const uint32_t* rad_mem_codes_ = nullptr;
    const KSEngWord* eng_words_ = nullptr;
    uint32_t eng_word_count_ = 0;

#ifdef _WIN32
    void* file_handle_ = nullptr;
    void* map_handle_ = nullptr;
#else
    int fd_ = -1;
#endif
};

class Engine {
public:
    Engine();

    bool Init(const DataStore* store, const std::string& freq_tsv_path = "");
    void SetConfig(const Config& cfg);
    const Config& GetConfig() const { return cfg_; }
    void ReloadConfigFromSystem();

    InputMode GetInputMode() const { return input_mode_; }
    bool IsInputModeEnabled(InputMode mode) const;
    InputMode GetFirstEnabledMode() const;
    InputMode GetNextEnabledMode() const;
    void SetInputMode(InputMode mode, bool publishToSystem = true);
    InputMode CycleInputMode();
    bool SyncInputModeFromSystem();

    bool IsAsciiMode() const { return input_mode_ == InputMode::English; }
    void SetAsciiMode(bool ascii, bool publishToSystem = true);
    bool ToggleAsciiMode();
    bool SyncAsciiModeFromSystem() { return SyncInputModeFromSystem(); }
    void PublishAsciiModeToSystem();

    bool IsComposing() const;
    bool IsEngTypoMode() const { return mode_ == Mode::EngTypo; }
    bool HasMenu() const { return !active_cands_.empty(); }

    // Main key handler: test_only=true only reports whether key would be handled (for TSF OnTestKeyDown)
    KeyResult ProcessKey(const KeyEvent& ev, bool test_only = false);

    // Track pass-through English keys (in 英 and 混 modes) for offline spelling suggestions
    KeyResult ObservePassThroughKey(const KeyEvent& ev);

    // Sync tracked English word from live document text before caret (prevents any drift)
    void SyncEngWordFromContext(const std::string& word, bool dirty);
    // Like SyncEngWordFromContext, but keeps the tracked word when the app's text store is merely
    // lagging behind (live word is a short stale prefix of what we already tracked, e.g. Chrome/Electron).
    void SyncEngWordFromContextTolerant(const std::string& word, bool dirty);
    // Full-word live sync around caret (before + after) when user clicks or arrow-keys back to an earlier word
    void SyncEngWordAroundCaret(const std::string& before, const std::string& after, bool dirty, bool is_navigation);
    const std::string& GetEngWordBuffer() const { return eng_word_buf_; }
    int GetEngBeforeLen() const { return ((int)eng_word_buf_.size() > eng_after_len_) ? ((int)eng_word_buf_.size() - eng_after_len_) : 0; }
    int GetEngAfterLen() const { return eng_after_len_; }

    // Dismiss suggestion bar while keeping user's exact typed word (and remember not to nag)
    void DismissEngTypoKeepLiteral();

    // Select candidate by 1-based slot (1..9) — used by both keyboard & mouse click
    KeyResult SelectSlot(int slot_1_to_9);

    // Clear all state (Esc / focus loss / composition terminated)
    void ResetState();
    void ResetEngWordBuffer();

    // Current snapshot for UI rendering
    KeyResult GetCurrentState() const;

    // Helpers
    enum class ContextKind {
        Unknown,
        Chinese,
        English
    };
    void SetContextBeforeCaret(ContextKind kind) { last_context_kind_ = kind; }
    ContextKind GetContextBeforeCaret() const { return last_context_kind_; }
    static ContextKind ClassifyCodepoint(uint32_t cp);
    bool IsPunctKey(const KeyEvent& ev) const { return !GetPunctKeyName(ev).empty(); }
    std::string FormatPunctuation(const std::string& punct_name, bool use_full, bool toggle_quotes);
    std::string ReResolveSmartPunctuation(const std::string& punct_name, bool prev_used_full, bool live_use_full);

    static std::string ExtractLastUtf8Char(const std::string& s);
    static std::string ToStrokeDisplay(const std::string& code);

private:
    enum class Mode {
        Idle,
        Stroke,
        Radical,
        Assoc,
        EngTypo
    };

    struct InternalCand {
        std::string text;
        std::string comment;
        std::string rad_name;
        bool is_rad = false;
        bool is_rad_direct = false;
    };

    const DataStore* store_ = nullptr;
    Config cfg_;
    uint32_t last_reg_version_ = 0xFFFFFFFFu;
    uint32_t last_mode_version_ = 0xFFFFFFFFu;

    // Persistent memory
    std::string freq_path_;
    bool freq_loaded_ = false;
    int64_t freq_mtime_ = 0;
    std::unordered_map<std::string, std::unordered_map<std::string, int>> user_freq_code_;
    std::unordered_map<std::string, int> user_freq_global_;

    // Active composition state
    InputMode input_mode_ = InputMode::Mixed;
    ContextKind last_context_kind_ = ContextKind::Unknown;
    Mode mode_ = Mode::Idle;
    std::string raw_input_;        // e.g. "uiou", "joh", remainder strokes in radical mode, or "g"/"h" in assoc
    std::string active_rad_char_;
    std::string active_rad_name_;
    std::string last_committed_char_;
    std::string prev_typed_char_;

    // iPhone-like offline English suggestion & autocorrect state (英 / 混 modes)
    struct LastAutoCorrect {
        bool active = false;
        std::string original;
        std::string corrected_with_trail;
    };
    std::string eng_word_buf_;
    int eng_after_len_ = 0;
    bool eng_word_dirty_ = false;
    bool last_obs_was_backspace_ = false;
    bool eng_typo_dismissed_ = false;
    bool eng_autocorrect_armed_ = false;
    bool eng_is_typo_ = false;
    bool eng_can_digit_select_ = false;
    std::unordered_set<std::string> eng_rejected_words_;
    LastAutoCorrect last_autocorrect_;

    std::vector<InternalCand> active_cands_;
    std::string header_text_;
    int current_page_ = 0;
    std::vector<int> page_stack_;

    bool single_quote_open_ = true;
    bool double_quote_open_ = true;

    void LoadUserFreq(bool force = false);
    void SaveUserFreq();
    void RecordUserFreq(const std::string& key_code, const std::string& ch);
    void RecordAssocFreq(const std::string& prev_ch, const std::string& next_word);
    bool HasUserAssoc(const std::string& prev_ch);
    void RecordEngUserWord(const std::string& word);
    int GetEngUserBoost(const std::string& lower_word) const;
    std::string LookupEngZhGloss(const std::string& display_word) const;

    void RebuildCandidates();
    void BuildStrokeCandidates(const std::string& pure_strokes);
    void BuildWildcardCandidates(const std::string& pattern);
    void BuildRadicalCandidates(const std::string& rem_strokes);
    void BuildAssocCandidates();
    void RefreshEngTypoCandidates();
    void AppendEngWordText(const std::string& text);
    void ClearEngTypoOnly();
    KeyResult CommitEngAutoCorrectWithTrail(const std::string& trail);

    void SortCandsByUserFreq(std::vector<InternalCand>& cands, const std::string& key_code);
    void SortAssocByUserFreq(std::vector<InternalCand>& cands, const std::string& prev_ch);

    int GetSelectionSlot(const KeyEvent& ev) const;
    char GetNumpadStroke(const KeyEvent& ev) const;
    std::string GetPunctKeyName(const KeyEvent& ev) const;
    std::string GetEnglishPrefix() const;
    void ClearComposingOnly();
    KeyResult MakeResult(bool handled, const std::string& commit = "") const;
};

} // namespace ks
