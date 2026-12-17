#include "engine.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unordered_set>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace ks {

static constexpr int MAX_FETCH_CANDS = 270; // 30 pages x 9 candidates

// Windows Virtual-Key constants (defined portably for Linux unit tests too)
#ifndef VK_BACK
#define VK_BACK       0x08
#define VK_TAB        0x09
#define VK_RETURN     0x0D
#define VK_SHIFT      0x10
#define VK_CONTROL    0x11
#define VK_MENU       0x12
#define VK_ESCAPE     0x1B
#define VK_SPACE      0x20
#define VK_PRIOR      0x21
#define VK_NEXT       0x22
#define VK_NUMPAD0    0x60
#define VK_NUMPAD1    0x61
#define VK_NUMPAD2    0x62
#define VK_NUMPAD3    0x63
#define VK_NUMPAD4    0x64
#define VK_NUMPAD5    0x65
#define VK_NUMPAD6    0x66
#define VK_NUMPAD7    0x67
#define VK_NUMPAD8    0x68
#define VK_NUMPAD9    0x69
#define VK_OEM_1      0xBA // ; :
#define VK_OEM_PLUS   0xBB // = +
#define VK_OEM_COMMA  0xBC // , <
#define VK_OEM_MINUS  0xBD // - _
#define VK_OEM_PERIOD 0xBE // . >
#define VK_OEM_2      0xBF // / ?
#define VK_OEM_3      0xC0 // ` ~
#define VK_OEM_4      0xDB // [ {
#define VK_OEM_5      0xDC // \ |
#define VK_OEM_6      0xDD // ] }
#define VK_OEM_7      0xDE // ' "
#define VK_LSHIFT     0xA0
#define VK_RSHIFT     0xA1
#define VK_LCONTROL   0xA2
#define VK_RCONTROL   0xA3
#define VK_LMENU      0xA4
#define VK_RMENU      0xA5
#define VK_LWIN       0x5B
#define VK_RWIN       0x5C
#endif

#ifdef _WIN32
static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
#endif

static std::string StripGH(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c != 'g' && c != 'h') out.push_back(c);
    }
    return out;
}

static bool HasGH(const std::string& s) {
    for (char c : s) {
        if (c == 'g' || c == 'G' || c == 'h' || c == 'H') return true;
    }
    return false;
}

static bool IsStrokeChar(char c) {
    return c == 'u' || c == 'i' || c == 'o' || c == 'j' || c == 'k' || c == 'l';
}

static bool MatchWildcardUio(const std::string& pat, const std::string& target) {
    if (pat.empty()) return true;
    if (pat.size() > target.size()) return false;
    for (size_t i = 0; i < pat.size(); ++i) {
        if (pat[i] != 'l' && pat[i] != target[i]) return false;
    }
    return true;
}

static int64_t GetFileMTime(const std::string& path) {
    if (path.empty()) return 0;
#ifdef _WIN32
    std::wstring wp = Utf8ToWide(path);
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(wp.c_str(), GetFileExInfoStandard, &fad)) return 0;
    ULARGE_INTEGER uli;
    uli.LowPart = fad.ftLastWriteTime.dwLowDateTime;
    uli.HighPart = fad.ftLastWriteTime.dwHighDateTime;
    return (int64_t)uli.QuadPart;
#else
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return 0;
    return (int64_t)st.st_mtime;
#endif
}

// ================= DataStore =================

DataStore::~DataStore() {
    Unload();
}

void DataStore::Unload() {
#ifdef _WIN32
    if (base_) {
        UnmapViewOfFile(base_);
        base_ = nullptr;
    }
    if (map_handle_) {
        CloseHandle((HANDLE)map_handle_);
        map_handle_ = nullptr;
    }
    if (file_handle_) {
        CloseHandle((HANDLE)file_handle_);
        file_handle_ = nullptr;
    }
#else
    if (base_ && size_ > 0) {
        munmap((void*)base_, size_);
        base_ = nullptr;
    }
    if (fd_ >= 0) {
        close(fd_);
        fd_ = -1;
    }
#endif
    size_ = 0;
    hdr_ = nullptr;
    str_pool_ = nullptr;
    dict_codes_ = nullptr;
    dict_ents_ = nullptr;
    assoc_keys_ = nullptr;
    assoc_vals_ = nullptr;
    rad_trig_keys_ = nullptr;
    rad_trig_vals_ = nullptr;
    rad_mem_keys_ = nullptr;
    rad_mem_ents_ = nullptr;
    rad_mem_codes_ = nullptr;
    eng_words_ = nullptr;
    eng_word_count_ = 0;
}

bool DataStore::Load(const std::string& utf8_path) {
    Unload();
#ifdef _WIN32
    std::wstring wp = Utf8ToWide(utf8_path);
    HANDLE fh = CreateFileW(wp.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fh == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER fsz;
    if (!GetFileSizeEx(fh, &fsz) || fsz.QuadPart < (LONGLONG)sizeof(KSHeader)) {
        CloseHandle(fh);
        return false;
    }
    HANDLE mh = CreateFileMappingW(fh, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mh) {
        CloseHandle(fh);
        return false;
    }
    const uint8_t* view = (const uint8_t*)MapViewOfFile(mh, FILE_MAP_READ, 0, 0, 0);
    if (!view) {
        CloseHandle(mh);
        CloseHandle(fh);
        return false;
    }
    file_handle_ = fh;
    map_handle_ = mh;
    base_ = view;
    size_ = (size_t)fsz.QuadPart;
#else
    int fd = open(utf8_path.c_str(), O_RDONLY);
    if (fd < 0) return false;
    struct stat st;
    if (fstat(fd, &st) != 0 || (size_t)st.st_size < sizeof(KSHeader)) {
        close(fd);
        return false;
    }
    void* view = mmap(nullptr, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (view == MAP_FAILED) {
        close(fd);
        return false;
    }
    fd_ = fd;
    base_ = (const uint8_t*)view;
    size_ = (size_t)st.st_size;
#endif

    hdr_ = (const KSHeader*)base_;
    if (std::memcmp(hdr_->magic, "KS01", 4) != 0 || (hdr_->version != 1 && hdr_->version != 2 && hdr_->version != 3)) {
        Unload();
        return false;
    }
    // Validate offsets within file bounds
    if (hdr_->str_pool_off + hdr_->str_pool_size > size_) {
        Unload();
        return false;
    }

    str_pool_ = (const char*)(base_ + hdr_->str_pool_off);
    dict_codes_ = (const KSDictCode*)(base_ + hdr_->dict_codes_off);
    dict_ents_ = (const KSDictEntry*)(base_ + hdr_->dict_ents_off);
    assoc_keys_ = (const KSAssocKey*)(base_ + hdr_->assoc_keys_off);
    assoc_vals_ = (const uint32_t*)(base_ + hdr_->assoc_vals_off);
    rad_trig_keys_ = (const KSRadTrigKey*)(base_ + hdr_->rad_trig_keys_off);
    rad_trig_vals_ = (const KSRadTrigVal*)(base_ + hdr_->rad_trig_vals_off);
    rad_mem_keys_ = (const KSRadMemKey*)(base_ + hdr_->rad_mem_keys_off);
    rad_mem_ents_ = (const KSRadMemEntry*)(base_ + hdr_->rad_mem_ents_off);
    rad_mem_codes_ = (const uint32_t*)(base_ + hdr_->rad_mem_codes_off);
    if (hdr_->version >= 3 && hdr_->eng_word_count > 0) {
        size_t eng_bytes = (size_t)hdr_->eng_word_count * sizeof(KSEngWord);
        if (hdr_->eng_words_off <= size_ && eng_bytes <= size_ - hdr_->eng_words_off) {
            eng_words_ = (const KSEngWord*)(base_ + hdr_->eng_words_off);
            eng_word_count_ = hdr_->eng_word_count;
        }
    }
    return true;
}

const KSDictCode* DataStore::FindExactCode(const std::string& code) const {
    if (!base_ || hdr_->dict_code_count == 0) return nullptr;
    uint32_t lo = 0, hi = hdr_->dict_code_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        int cmp = std::strcmp(Str(dict_codes_[mid].code_off), code.c_str());
        if (cmp == 0) return &dict_codes_[mid];
        if (cmp < 0) lo = mid + 1;
        else hi = mid;
    }
    return nullptr;
}

uint32_t DataStore::LowerBoundCode(const std::string& prefix) const {
    if (!base_ || hdr_->dict_code_count == 0) return 0;
    uint32_t lo = 0, hi = hdr_->dict_code_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (std::strcmp(Str(dict_codes_[mid].code_off), prefix.c_str()) < 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo;
}

const KSAssocKey* DataStore::FindAssoc(const std::string& ch) const {
    if (!base_ || hdr_->assoc_key_count == 0) return nullptr;
    uint32_t lo = 0, hi = hdr_->assoc_key_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        int cmp = std::strcmp(Str(assoc_keys_[mid].ch_off), ch.c_str());
        if (cmp == 0) return &assoc_keys_[mid];
        if (cmp < 0) lo = mid + 1;
        else hi = mid;
    }
    return nullptr;
}

const KSRadTrigKey* DataStore::FindRadTrig(const std::string& code) const {
    if (!base_ || hdr_->rad_trig_key_count == 0) return nullptr;
    uint32_t lo = 0, hi = hdr_->rad_trig_key_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        int cmp = std::strcmp(Str(rad_trig_keys_[mid].code_off), code.c_str());
        if (cmp == 0) return &rad_trig_keys_[mid];
        if (cmp < 0) lo = mid + 1;
        else hi = mid;
    }
    return nullptr;
}

const KSRadMemKey* DataStore::FindRadMem(const std::string& rad_ch) const {
    if (!base_ || hdr_->rad_mem_key_count == 0) return nullptr;
    uint32_t lo = 0, hi = hdr_->rad_mem_key_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        int cmp = std::strcmp(Str(rad_mem_keys_[mid].rad_char_off), rad_ch.c_str());
        if (cmp == 0) return &rad_mem_keys_[mid];
        if (cmp < 0) lo = mid + 1;
        else hi = mid;
    }
    return nullptr;
}

const KSEngWord* DataStore::FindEngWord(const std::string& lower_word) const {
    if (!base_ || !eng_words_ || eng_word_count_ == 0 || lower_word.empty()) return nullptr;
    uint32_t lo = 0, hi = eng_word_count_;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        int cmp = std::strcmp(Str(eng_words_[mid].word_off), lower_word.c_str());
        if (cmp == 0) return &eng_words_[mid];
        if (cmp < 0) lo = mid + 1;
        else hi = mid;
    }
    return nullptr;
}

const char* DataStore::FindEngZh(const std::string& lower_word) const {
    const KSEngWord* w = FindEngWord(lower_word);
    return w ? EngZh(*w) : "";
}

uint32_t DataStore::LowerBoundEngWord(const std::string& lower_prefix) const {
    if (!base_ || !eng_words_ || eng_word_count_ == 0) return 0;
    uint32_t lo = 0, hi = eng_word_count_;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (std::strcmp(Str(eng_words_[mid].word_off), lower_prefix.c_str()) < 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo;
}

bool DataStore::HasEngPrefix(const std::string& lower_prefix) const {
    if (!base_ || !eng_words_ || eng_word_count_ == 0 || lower_prefix.empty()) return false;
    uint32_t idx = LowerBoundEngWord(lower_prefix);
    if (idx >= eng_word_count_) return false;
    const char* w = Str(eng_words_[idx].word_off);
    return std::strncmp(w, lower_prefix.c_str(), lower_prefix.size()) == 0;
}

// ================= Engine =================

Engine::Engine() = default;

bool Engine::Init(const DataStore* store, const std::string& freq_tsv_path) {
    store_ = store;
    if (!freq_tsv_path.empty()) {
        freq_path_ = freq_tsv_path;
    } else {
#ifdef _WIN32
        wchar_t docs[MAX_PATH] = {0};
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docs))) {
            std::wstring dir = std::wstring(docs) + L"\\KongStroke_UserData";
            CreateDirectoryW(dir.c_str(), nullptr);
            freq_path_ = WideToUtf8(dir + L"\\kongstroke_freq.tsv");
        }
#endif
    }
    ReloadConfigFromSystem();
    LoadUserFreq(true);
    return store_ && store_->IsLoaded();
}

void Engine::SetConfig(const Config& cfg) {
    cfg_ = cfg;
    cfg_.eng_autocorrect = false;
    if (!cfg_.enable_mode_mixed && !cfg_.enable_mode_chinese && !cfg_.enable_mode_english) {
        cfg_.enable_mode_mixed = true;
    }
    if (!cfg_.eng_typo_suggest) {
        ClearEngTypoOnly();
    }
    if (!IsInputModeEnabled(input_mode_)) {
        input_mode_ = GetFirstEnabledMode();
        if (input_mode_ == InputMode::English) {
            prev_typed_char_.clear();
        }
        ClearComposingOnly();
        ResetEngWordBuffer();
    }
}

bool Engine::IsInputModeEnabled(InputMode mode) const {
    if (mode == InputMode::Mixed) return cfg_.enable_mode_mixed;
    if (mode == InputMode::ChineseOnly) return cfg_.enable_mode_chinese;
    if (mode == InputMode::English) return cfg_.enable_mode_english;
    return true;
}

InputMode Engine::GetFirstEnabledMode() const {
    if (cfg_.enable_mode_mixed) return InputMode::Mixed;
    if (cfg_.enable_mode_chinese) return InputMode::ChineseOnly;
    if (cfg_.enable_mode_english) return InputMode::English;
    return InputMode::Mixed;
}

InputMode Engine::GetNextEnabledMode() const {
    static const InputMode kOrder[3] = {
        InputMode::Mixed, InputMode::ChineseOnly, InputMode::English
    };
    int start = 0;
    if (input_mode_ == InputMode::ChineseOnly) start = 1;
    else if (input_mode_ == InputMode::English) start = 2;
    for (int step = 1; step <= 3; ++step) {
        InputMode cand = kOrder[(start + step) % 3];
        if (IsInputModeEnabled(cand)) {
            return cand;
        }
    }
    return GetFirstEnabledMode();
}

void Engine::ReloadConfigFromSystem() {
#ifdef _WIN32
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\KongStroke_Standalone", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD ver = 0;
        DWORD sz = sizeof(ver);
        DWORD type = 0;
        bool hasVer = (RegQueryValueExW(hKey, L"SettingsVersion", nullptr, &type, (LPBYTE)&ver, &sz) == ERROR_SUCCESS && type == REG_DWORD);
        if (!hasVer || ver != last_reg_version_) {
            last_reg_version_ = hasVer ? ver : 0;

            auto readStr = [&](const wchar_t* name, const std::string& defVal) -> std::string {
                wchar_t buf[128] = {0};
                DWORD bsz = sizeof(buf);
                DWORD t = 0;
                if (RegQueryValueExW(hKey, name, nullptr, &t, (LPBYTE)buf, &bsz) == ERROR_SUCCESS && t == REG_SZ) {
                    return WideToUtf8(buf);
                }
                return defVal;
            };

            cfg_.punct_mode = readStr(L"PunctMode", "auto");
            cfg_.sel_keys = readStr(L"SelKeys", "12345");
            cfg_.stroke_layout = readStr(L"StrokeLayout", "uiojkl");
            cfg_.radical_mode = (readStr(L"RadicalMode", "off") == "on");
            cfg_.memory_mode = (readStr(L"MemoryMode", "on") != "off");
            cfg_.assoc_memory_mode = (readStr(L"AssocMemoryMode", "on") != "off");
            cfg_.eng_typo_suggest = (readStr(L"EngTypoSuggest", "on") != "off");
            cfg_.eng_autocorrect = false;
            cfg_.enable_mode_mixed = (readStr(L"EnableModeMixed", "on") != "off");
            cfg_.enable_mode_chinese = (readStr(L"EnableModeChinese", "on") != "off");
            cfg_.enable_mode_english = (readStr(L"EnableModeEnglish", "on") != "off");
            cfg_.esc_mode = (readStr(L"EscMode", "clear") == "keep") ? "keep" : "clear";
            if (!cfg_.enable_mode_mixed && !cfg_.enable_mode_chinese && !cfg_.enable_mode_english) {
                cfg_.enable_mode_mixed = true;
            }
            if (!cfg_.eng_typo_suggest) {
                ClearEngTypoOnly();
            }
        }

        // Also keep 3-state InputMode (0=混, 1=中, 2=英) in sync across apps & taskbar icon
        DWORD mver = 0;
        sz = sizeof(mver);
        if (RegQueryValueExW(hKey, L"ModeVersion", nullptr, &type, (LPBYTE)&mver, &sz) == ERROR_SUCCESS && type == REG_DWORD) {
            if (mver != last_mode_version_) {
                last_mode_version_ = mver;
                InputMode targetMode = input_mode_;
                DWORD im = 0;
                sz = sizeof(im);
                if (RegQueryValueExW(hKey, L"InputMode", nullptr, &type, (LPBYTE)&im, &sz) == ERROR_SUCCESS && type == REG_DWORD) {
                    if (im <= 2) targetMode = static_cast<InputMode>(im);
                } else {
                    DWORD am = 0;
                    sz = sizeof(am);
                    if (RegQueryValueExW(hKey, L"AsciiMode", nullptr, &type, (LPBYTE)&am, &sz) == ERROR_SUCCESS && type == REG_DWORD) {
                        targetMode = (am != 0) ? InputMode::English : InputMode::Mixed;
                    }
                }
                if (!IsInputModeEnabled(targetMode)) {
                    targetMode = GetFirstEnabledMode();
                }
                if (input_mode_ != targetMode) {
                    input_mode_ = targetMode;
                    if (input_mode_ == InputMode::English) {
                        prev_typed_char_.clear();
                    }
                    ClearComposingOnly();
                    ResetEngWordBuffer();
                }
            }
        }
        RegCloseKey(hKey);

        // If user just disabled the currently active mode in Settings, switch automatically to an enabled mode
        if (!IsInputModeEnabled(input_mode_)) {
            input_mode_ = GetFirstEnabledMode();
            if (input_mode_ == InputMode::English) {
                prev_typed_char_.clear();
            }
            ClearComposingOnly();
            ResetEngWordBuffer();
        }
    }
#endif
}

bool Engine::SyncInputModeFromSystem() {
    InputMode before = input_mode_;
    ReloadConfigFromSystem();
    return input_mode_ != before;
}

void Engine::PublishAsciiModeToSystem() {
#ifdef _WIN32
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\KongStroke_Standalone", 0, nullptr, 0,
                        KEY_READ | KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        DWORD mver = 0;
        DWORD sz = sizeof(mver);
        DWORD type = 0;
        if (RegQueryValueExW(hKey, L"ModeVersion", nullptr, &type, (LPBYTE)&mver, &sz) == ERROR_SUCCESS && type == REG_DWORD) {
            mver++;
        } else {
            mver = 1;
        }
        DWORD im = static_cast<DWORD>(input_mode_);
        DWORD am = (input_mode_ == InputMode::English) ? 1 : 0;
        RegSetValueExW(hKey, L"InputMode", 0, REG_DWORD, (const BYTE*)&im, sizeof(im));
        RegSetValueExW(hKey, L"AsciiMode", 0, REG_DWORD, (const BYTE*)&am, sizeof(am));
        RegSetValueExW(hKey, L"ModeVersion", 0, REG_DWORD, (const BYTE*)&mver, sizeof(mver));
        last_mode_version_ = mver;
        RegCloseKey(hKey);
    }
    HANDLE hEvt = OpenEventW(EVENT_MODIFY_STATE, FALSE, L"Local\\KongStrokeStandalone_ModeChanged");
    if (hEvt) {
        SetEvent(hEvt);
        CloseHandle(hEvt);
    }
#endif
}

void Engine::SetInputMode(InputMode mode, bool publishToSystem) {
    if (!IsInputModeEnabled(mode)) {
        mode = GetFirstEnabledMode();
    }
    if (input_mode_ == mode) {
        if (publishToSystem) PublishAsciiModeToSystem();
        return;
    }
    input_mode_ = mode;
    if (input_mode_ == InputMode::English) {
        prev_typed_char_.clear();
    }
    ClearComposingOnly();
    ResetEngWordBuffer();
    if (publishToSystem) {
        PublishAsciiModeToSystem();
    }
}

InputMode Engine::CycleInputMode() {
    InputMode next = GetNextEnabledMode();
    if (next != input_mode_) {
        SetInputMode(next, true);
    }
    return input_mode_;
}

void Engine::SetAsciiMode(bool ascii, bool publishToSystem) {
    SetInputMode(ascii ? InputMode::English : InputMode::Mixed, publishToSystem);
}

bool Engine::ToggleAsciiMode() {
    SetAsciiMode(!IsAsciiMode(), true);
    return IsAsciiMode();
}

bool Engine::IsComposing() const {
    return mode_ != Mode::Idle || !raw_input_.empty() || !active_rad_char_.empty() || !last_committed_char_.empty();
}

void Engine::ClearEngTypoOnly() {
    if (mode_ == Mode::EngTypo) {
        mode_ = Mode::Idle;
        active_cands_.clear();
        header_text_.clear();
        current_page_ = 0;
        page_stack_.clear();
    }
    eng_autocorrect_armed_ = false;
    eng_is_typo_ = false;
    eng_can_digit_select_ = false;
}

void Engine::ResetEngWordBuffer() {
    eng_word_buf_.clear();
    eng_after_len_ = 0;
    eng_word_dirty_ = false;
    eng_typo_dismissed_ = false;
    last_autocorrect_.active = false;
    ClearEngTypoOnly();
}

void Engine::DismissEngTypoKeepLiteral() {
    if (!eng_word_buf_.empty()) {
        std::string low;
        low.reserve(eng_word_buf_.size());
        for (char c : eng_word_buf_) {
            low.push_back((c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c);
        }
        eng_rejected_words_.insert(low);
    }
    ClearEngTypoOnly();
    eng_typo_dismissed_ = true;
}

void Engine::SyncEngWordFromContext(const std::string& word, bool dirty) {
    if (input_mode_ != InputMode::English) return;
    if (mode_ != Mode::Idle && mode_ != Mode::EngTypo) return;
    if (eng_word_buf_ == word && eng_after_len_ == 0 && eng_word_dirty_ == dirty) return;

    eng_word_buf_ = word;
    eng_after_len_ = 0;
    eng_word_dirty_ = dirty;
    if (word.empty()) {
        eng_typo_dismissed_ = false;
    }
    RefreshEngTypoCandidates();
}

void Engine::SyncEngWordFromContextTolerant(const std::string& word, bool dirty) {
    if (input_mode_ != InputMode::English) return;
    if (mode_ != Mode::Idle && mode_ != Mode::EngTypo) return;
    if (!dirty && !eng_word_dirty_ && !eng_word_buf_.empty()) {
        // Never let a lagging or unreadable text store wipe our tracked word with empty ""
        // or with an older prefix of what the user just typed!
        if (word.empty()) {
            return;
        }
        if (word.size() < eng_word_buf_.size() &&
            eng_word_buf_.compare(0, word.size(), word) == 0) {
            return;
        }
        if (last_obs_was_backspace_ &&
            word.size() > eng_word_buf_.size() && word.size() - eng_word_buf_.size() <= 2 &&
            word.compare(0, eng_word_buf_.size(), eng_word_buf_) == 0) {
            return;
        }
    }
    SyncEngWordFromContext(word, dirty);
}

void Engine::SyncEngWordAroundCaret(const std::string& before, const std::string& after, bool dirty, bool is_navigation) {
    if (input_mode_ != InputMode::English) return;
    if (mode_ != Mode::Idle && mode_ != Mode::EngTypo) return;

    if (!is_navigation && after.empty() && eng_after_len_ == 0) {
        SyncEngWordFromContextTolerant(before, dirty);
        return;
    }

    std::string full = before + after;
    int after_len = (int)after.size();

    if (!is_navigation && !dirty && !eng_word_dirty_ && !eng_word_buf_.empty() && full.empty()) {
        return;
    }

    if (is_navigation) {
        eng_typo_dismissed_ = false;
        last_autocorrect_.active = false;
    }

    if (eng_word_buf_ == full && eng_after_len_ == after_len && eng_word_dirty_ == dirty && !is_navigation) {
        return;
    }

    eng_word_buf_ = full;
    eng_after_len_ = after_len;
    eng_word_dirty_ = dirty;
    if (full.empty()) {
        eng_typo_dismissed_ = false;
    }
    RefreshEngTypoCandidates();
}

void Engine::ResetState() {
    ClearComposingOnly();
    prev_typed_char_.clear();
    ResetEngWordBuffer();
}

void Engine::ClearComposingOnly() {
    mode_ = Mode::Idle;
    raw_input_.clear();
    active_rad_char_.clear();
    active_rad_name_.clear();
    last_committed_char_.clear();
    active_cands_.clear();
    header_text_.clear();
    current_page_ = 0;
    page_stack_.clear();
    eng_autocorrect_armed_ = false;
    eng_is_typo_ = false;
    eng_can_digit_select_ = false;
}

static bool IsQwertyAdjacent(char a, char b) {
    static const char* kRows[3] = {
        "qwertyuiop",
        "asdfghjkl",
        "zxcvbnm"
    };
    int r1 = -1, c1 = -1, r2 = -1, c2 = -1;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; kRows[r][c]; ++c) {
            if (kRows[r][c] == a) { r1 = r; c1 = c; }
            if (kRows[r][c] == b) { r2 = r; c2 = c; }
        }
    }
    if (r1 < 0 || r2 < 0) return false;
    int dr = r1 - r2; if (dr < 0) dr = -dr;
    int dc = c1 - c2; if (dc < 0) dc = -dc;
    return dr <= 1 && dc <= 1;
}

static std::string ToLowerAscii(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        out.push_back((c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c);
    }
    return out;
}

static std::string ApplyOriginalCase(const std::string& orig, const std::string& cand) {
    if (orig.empty() || cand.empty()) return cand;
    bool all_upper = true;
    bool first_upper = (orig[0] >= 'A' && orig[0] <= 'Z');
    bool rest_lower = true;
    for (size_t i = 0; i < orig.size(); ++i) {
        if (orig[i] >= 'a' && orig[i] <= 'z') all_upper = false;
        if (i > 0 && orig[i] >= 'A' && orig[i] <= 'Z') rest_lower = false;
    }
    std::string out = cand;
    if (all_upper && orig.size() >= 2) {
        for (char& c : out) {
            if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        }
    } else if (first_upper && rest_lower) {
        if (out[0] >= 'a' && out[0] <= 'z') out[0] = (char)(out[0] - 'a' + 'A');
    }
    return out;
}

static bool FindAutoContractionOrBrand(const std::string& orig, const std::string& low, std::string& out_fixed) {
    // 1. Unambiguous iPhone-style contractions
    static const std::unordered_map<std::string, std::string> kContractions = {
        {"dont", "don't"}, {"cant", "can't"}, {"wont", "won't"},
        {"didnt", "didn't"}, {"doesnt", "doesn't"}, {"isnt", "isn't"},
        {"arent", "aren't"}, {"wasnt", "wasn't"}, {"werent", "weren't"},
        {"havent", "haven't"}, {"hasnt", "hasn't"}, {"hadnt", "hadn't"},
        {"wouldnt", "wouldn't"}, {"couldnt", "couldn't"}, {"shouldnt", "shouldn't"},
        {"mustnt", "mustn't"}, {"neednt", "needn't"},
        {"thats", "that's"}, {"whats", "what's"}, {"whos", "who's"},
        {"wheres", "where's"}, {"whens", "when's"}, {"hows", "how's"},
        {"heres", "here's"}, {"theres", "there's"},
        {"youre", "you're"}, {"youve", "you've"}, {"youd", "you'd"}, {"youll", "you'll"},
        {"theyre", "they're"}, {"theyve", "they've"}, {"theyd", "they'd"}, {"theyll", "they'll"},
        {"weve", "we've"}, {"hes", "he's"}, {"shes", "she's"},
        {"itll", "it'll"}, {"itd", "it'd"}, {"aint", "ain't"}, {"yall", "y'all"},
        {"oclock", "o'clock"}
    };
    auto cit = kContractions.find(low);
    if (cit != kContractions.end()) {
        out_fixed = ApplyOriginalCase(orig, cit->second);
        return true;
    }

    // 2. Always-capitalized pronoun contractions ("im" -> "I'm", "ive" -> "I've")
    if (low == "im" || low == "ive") {
        bool all_upper = (orig.size() >= 2);
        for (char c : orig) if (c >= 'a' && c <= 'z') all_upper = false;
        if (all_upper) out_fixed = (low == "im") ? "I'M" : "I'VE";
        else out_fixed = (low == "im") ? "I'm" : "I've";
        return true;
    }

    // 3. Signature brand casing (only when user hasn't already matched exact casing)
    static const std::unordered_map<std::string, std::string> kBrands = {
        {"iphone", "iPhone"}, {"ipad", "iPad"}, {"imac", "iMac"},
        {"macos", "macOS"}, {"ios", "iOS"},
        {"youtube", "YouTube"}, {"whatsapp", "WhatsApp"}, {"github", "GitHub"}
    };
    auto bit = kBrands.find(low);
    if (bit != kBrands.end() && orig != bit->second) {
        // Don't override if user intentionally typed ALL CAPS (e.g. "IPHONE")
        bool all_upper = true;
        for (char c : orig) if (c >= 'a' && c <= 'z') all_upper = false;
        if (!all_upper) {
            out_fixed = bit->second;
            return true;
        }
    }
    return false;
}

static std::string FindSoftContraction(const std::string& orig, const std::string& low) {
    static const std::unordered_map<std::string, std::string> kSoft = {
        {"its", "it's"}, {"ill", "I'll"}, {"well", "we'll"}, {"were", "we're"},
        {"lets", "let's"}, {"id", "I'd"}, {"wed", "we'd"}, {"hell", "he'll"}, {"shed", "she'd"}
    };
    auto it = kSoft.find(low);
    if (it == kSoft.end()) return "";
    if (it->second[0] == 'I') return it->second;
    return ApplyOriginalCase(orig, it->second);
}

void Engine::RecordEngUserWord(const std::string& word) {
    if (!cfg_.memory_mode || word.empty()) return;
    std::string low = ToLowerAscii(word);
    LoadUserFreq(false);
    user_freq_code_["e:"][low] += 1;
    SaveUserFreq();
}

int Engine::GetEngUserBoost(const std::string& lower_word) const {
    if (!cfg_.memory_mode || lower_word.empty()) return 0;
    auto it = user_freq_code_.find("e:");
    if (it == user_freq_code_.end()) return 0;
    auto wit = it->second.find(lower_word);
    if (wit == it->second.end() || wit->second <= 0) return 0;
    return std::min(2200, wit->second * 300);
}

void Engine::AppendEngWordText(const std::string& text) {
    if (text.empty()) return;
    last_autocorrect_.active = false;
    for (unsigned char uc : text) {
        char c = (char)uc;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            if (eng_word_buf_.size() < 32) {
                eng_word_buf_.push_back(c);
            } else {
                eng_word_dirty_ = true;
            }
        } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            eng_word_buf_.clear();
            eng_word_dirty_ = false;
            eng_typo_dismissed_ = false;
        } else {
            eng_word_dirty_ = true;
        }
    }
}

std::string Engine::LookupEngZhGloss(const std::string& display_word) const {
    if (display_word.empty()) return "";
    std::string low = ToLowerAscii(display_word);
    // Contractions & apostrophe words not stored as plain alpha keys in KSEngWord
    static const std::unordered_map<std::string, const char*> kExtraZh = {
        {"don't", "不要"}, {"can't", "不能"}, {"won't", "不會"}, {"didn't", "沒有"},
        {"doesn't", "不"}, {"isn't", "不是"}, {"aren't", "不是"}, {"wasn't", "不是"},
        {"weren't", "不是"}, {"haven't", "還沒有"}, {"hasn't", "還沒有"}, {"hadn't", "還沒有"},
        {"wouldn't", "不會"}, {"couldn't", "不能"}, {"shouldn't", "不應該"},
        {"mustn't", "不可"}, {"needn't", "不必"},
        {"that's", "那是"}, {"what's", "什麼是"}, {"who's", "誰是"},
        {"where's", "在哪裡"}, {"when's", "何時"}, {"how's", "如何"},
        {"here's", "這是"}, {"there's", "那裡有"},
        {"you're", "你是"}, {"you've", "你已經"}, {"you'd", "你會"}, {"you'll", "你將"},
        {"they're", "他們是"}, {"they've", "他們已"}, {"they'd", "他們會"}, {"they'll", "他們將"},
        {"we've", "我們已"}, {"we're", "我們是"}, {"we'll", "我們將"}, {"we'd", "我們會"},
        {"he's", "他是"}, {"he'll", "他將"}, {"she's", "她是"}, {"she'd", "她會"},
        {"it's", "它是"}, {"it'll", "它將"}, {"it'd", "它會"},
        {"i'm", "我是"}, {"i've", "我已經"}, {"i'll", "我將"}, {"i'd", "我會"},
        {"let's", "讓我們"}, {"ain't", "不是"}, {"y'all", "你們"}, {"o'clock", "點鐘"}
    };
    auto it = kExtraZh.find(low);
    if (it != kExtraZh.end()) return it->second;
    if (store_ && store_->IsLoaded()) {
        const char* zh = store_->FindEngZh(low);
        if (zh && zh[0] != '\0') return zh;
    }
    return "";
}

void Engine::RefreshEngTypoCandidates() {
    if (!cfg_.eng_typo_suggest ||
        input_mode_ != InputMode::English ||
        !store_ || !store_->IsLoaded() || store_->EngWordCount() == 0 ||
        eng_word_dirty_ || eng_typo_dismissed_ ||
        eng_word_buf_.size() < 2 || eng_word_buf_.size() > 28) {
        ClearEngTypoOnly();
        return;
    }

    // Do not flag short all-caps acronyms (e.g. API, URL, TSF, HKG, JSON, HTML)
    if (eng_word_buf_.size() <= 4) {
        bool all_upper = true;
        for (char c : eng_word_buf_) {
            if (!(c >= 'A' && c <= 'Z')) { all_upper = false; break; }
        }
        if (all_upper) {
            ClearEngTypoOnly();
            return;
        }
    }

    std::string low = ToLowerAscii(eng_word_buf_);
    const size_t n = low.size();
    const bool is_mixed = (input_mode_ == InputMode::Mixed);
    const bool session_rejected = (eng_rejected_words_.count(low) > 0);

    // 1. Exact unambiguous contraction or brand casing (e.g. dont -> don't, cant -> can't, im -> I'm, iphone -> iPhone)
    std::string exact_fix;
    if (FindAutoContractionOrBrand(eng_word_buf_, low, exact_fix)) {
        active_cands_.clear();
        InternalCand ic;
        ic.text = exact_fix;
        ic.comment = LookupEngZhGloss(ic.text);
        active_cands_.push_back(std::move(ic));

        // Add up to 2 prefix completions if any exist (e.g. "im" -> "I'm", "important", "image")
        if (store_->HasEngPrefix(low)) {
            uint32_t idx = store_->LowerBoundEngWord(low);
            uint32_t total = store_->EngWordCount();
            std::vector<std::pair<std::string, int>> ext;
            for (uint32_t i = idx, scanned = 0; i < total && scanned < 400; ++i, ++scanned) {
                const KSEngWord& ew = store_->EngWordAt(i);
                const char* w = store_->Str(ew.word_off);
                if (std::strncmp(w, low.c_str(), n) != 0) break;
                if (std::strlen(w) <= n) continue;
                int sc = (int)ew.rank + GetEngUserBoost(w) - (int)(std::strlen(w) - n) * 40;
                if (ew.rank >= 2500) ext.push_back({w, sc});
            }
            std::sort(ext.begin(), ext.end(), [](const auto& a, const auto& b) {
                if (a.second != b.second) return a.second > b.second;
                return a.first < b.first;
            });
            for (size_t i = 0; i < ext.size() && active_cands_.size() < 3; ++i) {
                InternalCand c2;
                c2.text = ApplyOriginalCase(eng_word_buf_, ext[i].first);
                if (c2.text != exact_fix) {
                    c2.comment = LookupEngZhGloss(c2.text);
                    active_cands_.push_back(std::move(c2));
                }
            }
        }

        mode_ = Mode::EngTypo;
        header_text_ = eng_word_buf_;
        eng_is_typo_ = true;
        eng_autocorrect_armed_ = cfg_.eng_autocorrect && !session_rejected;
        eng_can_digit_select_ = true;
        current_page_ = 0;
        page_stack_.clear();
        return;
    }

    // In Mixed (混) mode, require len >= 3 for normal predictions/typos so 2-letter bilingual chunks stay quiet
    if (is_mixed && n < 3) {
        ClearEngTypoOnly();
        return;
    }

    const KSEngWord* exact_word = store_->FindEngWord(low);
    const bool has_prefix = store_->HasEngPrefix(low);

    // 2. Valid English word -> NEVER autocorrect, ALWAYS show numbers 1..N for instant digit selection!
    //    Offer up to 3 high-value predictive completions (or soft contraction like its -> it's).
    if (exact_word != nullptr) {
        std::vector<std::pair<std::string, int>> preds;
        std::string soft = FindSoftContraction(eng_word_buf_, low);
        if (!soft.empty()) {
            preds.push_back({soft, 20000});
        }
        if (has_prefix) {
            uint32_t idx = store_->LowerBoundEngWord(low);
            uint32_t total = store_->EngWordCount();
            for (uint32_t i = idx, scanned = 0; i < total && scanned < 600; ++i, ++scanned) {
                const KSEngWord& ew = store_->EngWordAt(i);
                const char* w = store_->Str(ew.word_off);
                if (std::strncmp(w, low.c_str(), n) != 0) break;
                size_t wl = std::strlen(w);
                if (wl <= n) continue;
                int boost = GetEngUserBoost(w);
                int min_ext_rank = (n <= 3) ? 2200 : 750;
                if ((int)ew.rank + boost < min_ext_rank) continue;
                int sc = (int)ew.rank + boost - (int)(wl - n) * 55;
                preds.push_back({ApplyOriginalCase(eng_word_buf_, w), sc});
            }
        }
        if (preds.empty()) {
            ClearEngTypoOnly();
            return;
        }
        std::sort(preds.begin(), preds.end(), [](const auto& a, const auto& b) {
            if (a.second != b.second) return a.second > b.second;
            return a.first < b.first;
        });
        int take = std::min<int>((int)preds.size(), 3);
        active_cands_.clear();
        active_cands_.reserve(take);
        for (int i = 0; i < take; ++i) {
            InternalCand ic;
            ic.text = std::move(preds[i].first);
            ic.comment = LookupEngZhGloss(ic.text);
            active_cands_.push_back(std::move(ic));
        }
        mode_ = Mode::EngTypo;
        header_text_ = eng_word_buf_;
        eng_is_typo_ = false;
        eng_autocorrect_armed_ = false;
        eng_can_digit_select_ = true;
        current_page_ = 0;
        page_stack_.clear();
        return;
    }

    // 3. Valid prefix (not yet a complete word, e.g. "defa", "func", "tomo", "canton", "th", "wh")
    //    Show top QuickType predictive completions with numbers 1..N (Tab / Digit / Click)!
    if (has_prefix) {
        uint32_t idx = store_->LowerBoundEngWord(low);
        uint32_t total = store_->EngWordCount();
        std::vector<std::pair<std::string, int>> preds;
        int min_rank = (n <= 2) ? 3500 : 500;
        for (uint32_t i = idx, scanned = 0; i < total && scanned < 900; ++i, ++scanned) {
            const KSEngWord& ew = store_->EngWordAt(i);
            const char* w = store_->Str(ew.word_off);
            if (std::strncmp(w, low.c_str(), n) != 0) break;
            size_t wl = std::strlen(w);
            if (wl <= n) continue;
            int boost = GetEngUserBoost(w);
            if ((int)ew.rank + boost < min_rank) continue;
            int sc = (int)ew.rank + boost - (int)(wl - n) * 45;
            preds.push_back({ApplyOriginalCase(eng_word_buf_, w), sc});
        }
        if (preds.empty()) {
            ClearEngTypoOnly();
            return;
        }
        std::sort(preds.begin(), preds.end(), [](const auto& a, const auto& b) {
            if (a.second != b.second) return a.second > b.second;
            return a.first < b.first;
        });
        int take = std::min<int>((int)preds.size(), 4);
        active_cands_.clear();
        active_cands_.reserve(take);
        for (int i = 0; i < take; ++i) {
            InternalCand ic;
            ic.text = std::move(preds[i].first);
            ic.comment = LookupEngZhGloss(ic.text);
            active_cands_.push_back(std::move(ic));
        }
        mode_ = Mode::EngTypo;
        header_text_ = eng_word_buf_;
        eng_is_typo_ = false;
        eng_autocorrect_armed_ = false;
        eng_can_digit_select_ = true;
        current_page_ = 0;
        page_stack_.clear();
        return;
    }

    // 4. Misspelled word (neither a valid word nor a valid prefix!)
    if (n < 3) {
        ClearEngTypoOnly();
        return;
    }

    struct ScoredCand {
        int score = 0;
        bool is_exact_edit = false;
    };
    std::unordered_map<std::string, ScoredCand> best_scores;
    int top_exact_score = 0;

    auto consider = [&](const std::string& cand, int edit_bonus, bool is_exact, int rank_num = 1, int rank_den = 1) {
        const KSEngWord* ew = store_->FindEngWord(cand);
        if (!ew) return;
        int eff_rank = ((int)ew->rank + GetEngUserBoost(cand)) * rank_num / rank_den;
        int score = edit_bonus + eff_rank;
        if (!cand.empty() && cand[0] == low[0]) score += 350;
        if (is_exact && score > top_exact_score) top_exact_score = score;
        auto it = best_scores.find(cand);
        if (it == best_scores.end() || score > it->second.score) {
            best_scores[cand] = {score, is_exact};
        }
    };

    std::string tmp;

    // 4a. Adjacent transpositions (teh -> the, defualt -> default, recieve -> receive, bewteen -> between)
    for (size_t i = 0; i + 1 < n; ++i) {
        if (low[i] == low[i + 1]) continue;
        tmp = low;
        std::swap(tmp[i], tmp[i + 1]);
        consider(tmp, 5200, true);
    }

    // 4b. Single-character insertions (funtion -> function, unintall -> uninstall, enviroment -> environment)
    tmp.resize(n + 1);
    for (size_t i = 0; i <= n; ++i) {
        if (i > 0) std::memcpy(&tmp[0], low.data(), i);
        if (i < n) std::memcpy(&tmp[i + 1], low.data() + i, n - i);
        for (char c = 'a'; c <= 'z'; ++c) {
            tmp[i] = c;
            consider(tmp, 4600, true);
        }
    }

    // 4c. Single-character deletions (helllo -> hello, typpo -> typo, tommorrow -> tomorrow, beautifull -> beautiful)
    tmp.resize(n - 1);
    for (size_t i = 0; i < n; ++i) {
        if (i > 0) std::memcpy(&tmp[0], low.data(), i);
        if (i + 1 < n) std::memcpy(&tmp[i], low.data() + i + 1, n - i - 1);
        consider(tmp, 4400, true);
    }

    // 4d. Single-character substitutions (corsor -> cursor, memery -> memory, langrage -> language, experiance -> experience)
    tmp = low;
    for (size_t i = 0; i < n; ++i) {
        char orig = low[i];
        for (char c = 'a'; c <= 'z'; ++c) {
            if (c == orig) continue;
            tmp[i] = c;
            int bonus = IsQwertyAdjacent(orig, c) ? 4800 : 3900;
            consider(tmp, bonus, true);
        }
        tmp[i] = orig;
    }

    // 4e. Narrow Edit-2 fallback (runs whenever edit-1 had no high-frequency match, e.g. tommorow -> tomorrow)
    if (top_exact_score < 8500 && n >= 4 && n <= 16) {
        std::vector<std::string> mid_forms;
        mid_forms.reserve(n * 2);
        for (size_t i = 0; i < n; ++i) {
            mid_forms.push_back(low.substr(0, i) + low.substr(i + 1));
        }
        for (size_t i = 0; i + 1 < n; ++i) {
            if (low[i] == low[i + 1]) continue;
            std::string t = low;
            std::swap(t[i], t[i + 1]);
            mid_forms.push_back(std::move(t));
        }
        for (const auto& m : mid_forms) {
            const size_t mn = m.size();
            if (mn >= 3) {
                for (size_t i = 0; i < mn; ++i) {
                    consider(m.substr(0, i) + m.substr(i + 1), 1500, true, 3, 5);
                }
            }
            for (size_t i = 0; i + 1 < mn; ++i) {
                if (m[i] == m[i + 1]) continue;
                std::string t = m;
                std::swap(t[i], t[i + 1]);
                consider(t, 1700, true, 3, 5);
            }
            std::string ins(mn + 1, 'a');
            for (size_t i = 0; i <= mn; ++i) {
                if (i > 0) std::memcpy(&ins[0], m.data(), i);
                if (i < mn) std::memcpy(&ins[i + 1], m.data() + i, mn - i);
                for (char c = 'a'; c <= 'z'; ++c) {
                    ins[i] = c;
                    consider(ins, 1650, true, 3, 5);
                }
            }
        }
    }

    // 4f. iPhone Fuzzy Prefix Completions (catches mid-word typos BEFORE you finish typing!
    //     e.g. "funtio" -> "function", "recie" -> "receive", "langr" -> "language", "defua" -> "default", "tomm" -> "tomorrow")
    if (n >= 4 && n <= 14) {
        auto scanFuzzyPrefix = [&](const std::string& pref, int base_bonus) {
            if (pref.size() < 3 || !store_->HasEngPrefix(pref)) return;
            uint32_t idx = store_->LowerBoundEngWord(pref);
            uint32_t total = store_->EngWordCount();
            for (uint32_t i = idx, scanned = 0; i < total && scanned < 28; ++i, ++scanned) {
                const KSEngWord& ew = store_->EngWordAt(i);
                const char* w = store_->Str(ew.word_off);
                if (std::strncmp(w, pref.c_str(), pref.size()) != 0) break;
                size_t wl = std::strlen(w);
                if (wl <= pref.size() || wl > n + 6) continue;
                int boost = GetEngUserBoost(w);
                if ((int)ew.rank + boost < 2200) continue;
                int sc = base_bonus + (((int)ew.rank + boost) * 3) / 4 - (int)(wl - pref.size()) * 140;
                auto it = best_scores.find(w);
                if (it == best_scores.end() || sc > it->second.score) {
                    best_scores[w] = {sc, false};
                }
            }
        };

        // Transpositions of low
        for (size_t i = 0; i + 1 < n; ++i) {
            if (low[i] == low[i + 1]) continue;
            std::string t = low;
            std::swap(t[i], t[i + 1]);
            if (t[0] == low[0]) scanFuzzyPrefix(t, 3300);
        }
        // Deletions of low (e.g. "tomm" -> "tom" -> "tomorrow")
        for (size_t i = 1; i < n; ++i) {
            scanFuzzyPrefix(low.substr(0, i) + low.substr(i + 1), 2900);
        }
        // Insertions inside low (e.g. "funtio" -> "functio" -> "function", "unint" -> "uninst" -> "uninstall")
        std::string ins(n + 1, 'a');
        for (size_t i = 1; i <= n; ++i) {
            std::memcpy(&ins[0], low.data(), i);
            if (i < n) std::memcpy(&ins[i + 1], low.data() + i, n - i);
            for (char c = 'a'; c <= 'z'; ++c) {
                ins[i] = c;
                scanFuzzyPrefix(ins, 3100);
            }
        }
        // Substitutions inside low (e.g. "langr" -> "langu" -> "language", "seper" -> "separ" -> "separate")
        std::string sub = low;
        for (size_t i = 1; i < n; ++i) {
            char orig = low[i];
            for (char c = 'a'; c <= 'z'; ++c) {
                if (c == orig) continue;
                sub[i] = c;
                scanFuzzyPrefix(sub, IsQwertyAdjacent(orig, c) ? 3000 : 2700);
            }
            sub[i] = orig;
        }
    }

    if (best_scores.empty()) {
        ClearEngTypoOnly();
        return;
    }

    struct RankedItem {
        std::string word;
        int score;
        bool is_exact_edit;
    };
    std::vector<RankedItem> ranked;
    ranked.reserve(best_scores.size());
    for (const auto& kv : best_scores) {
        ranked.push_back({kv.first, kv.second.score, kv.second.is_exact_edit});
    }
    std::sort(ranked.begin(), ranked.end(), [](const RankedItem& a, const RankedItem& b) {
        if (a.score != b.score) return a.score > b.score;
        return a.word < b.word;
    });

    int take = std::min<int>((int)ranked.size(), 4);
    active_cands_.clear();
    active_cands_.reserve(take);
    for (int i = 0; i < take; ++i) {
        InternalCand ic;
        ic.text = ApplyOriginalCase(eng_word_buf_, ranked[i].word);
        ic.comment = LookupEngZhGloss(ic.text);
        active_cands_.push_back(std::move(ic));
    }

    const RankedItem& top = ranked[0];
    int len_diff = std::abs((int)top.word.size() - (int)n);
    bool confident = top.is_exact_edit && len_diff <= 2 && top.score >= 4600;

    mode_ = Mode::EngTypo;
    header_text_ = eng_word_buf_;
    eng_is_typo_ = true;
    eng_autocorrect_armed_ = cfg_.eng_autocorrect && !session_rejected && confident;
    eng_can_digit_select_ = true;
    current_page_ = 0;
    page_stack_.clear();
}

KeyResult Engine::CommitEngAutoCorrectWithTrail(const std::string& trail) {
    std::string original = eng_word_buf_;
    std::string chosen = active_cands_.empty() ? original : active_cands_[0].text;
    std::string full_commit = chosen + trail;
    int before_len = GetEngBeforeLen();
    int after_len = eng_after_len_;

    RecordEngUserWord(chosen);
    ResetEngWordBuffer();
    prev_typed_char_.clear();
    last_context_kind_ = ContextKind::English;

    // Arm instant iPhone BackSpace-to-undo!
    last_autocorrect_.active = true;
    last_autocorrect_.original = original;
    last_autocorrect_.corrected_with_trail = full_commit;

    KeyResult res = MakeResult(true, full_commit);
    res.replace_before_caret = before_len;
    res.replace_after_caret = after_len;
    res.replace_expected_text = original;
    return res;
}

KeyResult Engine::ObservePassThroughKey(const KeyEvent& ev) {
    ReloadConfigFromSystem();

    // Ignore pure modifier / lock keys
    if (ev.vk == VK_SHIFT || ev.vk == VK_LSHIFT || ev.vk == VK_RSHIFT ||
        ev.vk == VK_CONTROL || ev.vk == VK_LCONTROL || ev.vk == VK_RCONTROL ||
        ev.vk == VK_MENU || ev.vk == VK_LMENU || ev.vk == VK_RMENU ||
        ev.vk == VK_LWIN || ev.vk == VK_RWIN ||
        ev.vk == 0x14 /* VK_CAPITAL */ || ev.vk == 0x90 /* VK_NUMLOCK */) {
        return MakeResult(false);
    }

    // Any non-BackSpace key clears the one-step autocorrect undo window
    last_obs_was_backspace_ = (ev.vk == VK_BACK);
    if (ev.vk != VK_BACK) {
        last_autocorrect_.active = false;
    }

    if (ev.ctrl || ev.alt || ev.win || input_mode_ != InputMode::English) {
        ResetEngWordBuffer();
        return MakeResult(false);
    }

    if (ev.vk == VK_BACK) {
        int before_len = GetEngBeforeLen();
        if (before_len > 0) {
            eng_word_buf_.erase((size_t)(before_len - 1), 1);
            if (eng_word_buf_.empty()) {
                eng_after_len_ = 0;
                eng_word_dirty_ = false;
                eng_typo_dismissed_ = false;
            }
            RefreshEngTypoCandidates();
        } else {
            ResetEngWordBuffer();
        }
        return MakeResult(false);
    }

    if (ev.vk == 0x2E /* VK_DELETE */) {
        if (eng_after_len_ > 0 && !eng_word_buf_.empty()) {
            int before_len = GetEngBeforeLen();
            eng_word_buf_.erase((size_t)before_len, 1);
            eng_after_len_--;
            if (eng_word_buf_.empty()) {
                eng_after_len_ = 0;
                eng_word_dirty_ = false;
                eng_typo_dismissed_ = false;
            }
            RefreshEngTypoCandidates();
        } else {
            ResetEngWordBuffer();
        }
        return MakeResult(false);
    }

    char raw_letter = 0;
    if (!ev.is_numpad && ev.vk >= 'A' && ev.vk <= 'Z') {
        bool upper = (ev.shift != ev.caps_lock);
        raw_letter = upper ? (char)ev.vk : (char)(ev.vk - 'A' + 'a');
    } else if (ev.ch >= 'a' && ev.ch <= 'z') {
        raw_letter = ev.shift ? (char)(ev.ch - 'a' + 'A') : ev.ch;
    } else if (ev.ch >= 'A' && ev.ch <= 'Z') {
        raw_letter = ev.ch;
    }

    if (raw_letter != 0) {
        if (eng_word_buf_.size() < 32) {
            int before_len = GetEngBeforeLen();
            eng_word_buf_.insert((size_t)before_len, 1, raw_letter);
        } else {
            eng_word_dirty_ = true;
        }
        RefreshEngTypoCandidates();
        return MakeResult(false);
    }

    // Digits and path/identifier joiners ('_', '@', '/', '\') inside a token mark it dirty
    // until whitespace/Enter/navigation so things like "v1.0.2", "win11", "foo_bar" never trigger typos.
    bool is_digit = (!ev.is_numpad && !ev.shift && ev.vk >= '0' && ev.vk <= '9') ||
                    (ev.is_numpad && ev.vk >= VK_NUMPAD0 && ev.vk <= VK_NUMPAD9);
    bool is_joiner = (ev.ch == '_' || ev.ch == '@' || ev.ch == '/' || ev.ch == '\\');
    if (is_digit || is_joiner) {
        eng_word_dirty_ = true;
        ClearEngTypoOnly();
        return MakeResult(false);
    }

    ResetEngWordBuffer();
    return MakeResult(false);
}

std::string Engine::ExtractLastUtf8Char(const std::string& s) {
    if (s.empty()) return "";
    size_t i = s.size();
    while (i > 0) {
        --i;
        unsigned char c = (unsigned char)s[i];
        if ((c & 0xC0) != 0x80) {
            return s.substr(i);
        }
    }
    return s;
}

std::string Engine::ToStrokeDisplay(const std::string& code) {
    std::string clean = StripGH(code);
    std::string out;
    out.reserve(clean.size() * 3);
    for (char c : clean) {
        switch (c) {
            case 'u': out += "\xE4\xB8\x80"; break; // 一
            case 'i': out += "\xE4\xB8\xA8"; break; // 丨
            case 'o': out += "\xE4\xB8\xBF"; break; // 丿
            case 'j': out += "\xE4\xB8\xB6"; break; // 丶
            case 'k': out += "\xE3\x83\x95"; break; // フ
            case 'l': out += "\xEF\xBC\x8A"; break; // ＊
            default: out.push_back(c); break;
        }
    }
    return out;
}

void Engine::LoadUserFreq(bool force) {
    if (freq_path_.empty()) return;
    int64_t mt = GetFileMTime(freq_path_);
    if (!force && freq_loaded_ && mt == freq_mtime_) return;

    freq_loaded_ = true;
    freq_mtime_ = mt;
    user_freq_code_.clear();
    user_freq_global_.clear();

    if (mt == 0) return;

#ifdef _WIN32
    std::wstring wp = Utf8ToWide(freq_path_);
    FILE* f = _wfopen(wp.c_str(), L"rb");
#else
    FILE* f = std::fopen(freq_path_.c_str(), "rb");
#endif
    if (!f) return;

    char buf[1024];
    while (std::fgets(buf, sizeof(buf), f)) {
        size_t len = std::strlen(buf);
        while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) buf[--len] = '\0';
        char* t1 = std::strchr(buf, '\t');
        if (!t1) continue;
        char* t2 = std::strchr(t1 + 1, '\t');
        if (!t2) continue;
        std::string code(buf, t1 - buf);
        std::string ch(t1 + 1, t2 - (t1 + 1));
        int cnt = std::atoi(t2 + 1);
        if (cnt > 0 && !code.empty() && !ch.empty()) {
            user_freq_code_[code][ch] += cnt;
            if (code.size() < 2 || code[0] != 'a' || code[1] != ':') {
                user_freq_global_[ch] += cnt;
            }
        }
    }
    std::fclose(f);
}

void Engine::SaveUserFreq() {
    if (freq_path_.empty()) return;
#ifdef _WIN32
    std::wstring wp = Utf8ToWide(freq_path_);
    FILE* f = _wfopen(wp.c_str(), L"wb");
#else
    FILE* f = std::fopen(freq_path_.c_str(), "wb");
#endif
    if (!f) return; // gracefully no-op inside read-only sandbox
    for (const auto& kv : user_freq_code_) {
        for (const auto& ck : kv.second) {
            if (ck.second > 0) {
                std::fprintf(f, "%s\t%s\t%d\n", kv.first.c_str(), ck.first.c_str(), ck.second);
            }
        }
    }
    std::fclose(f);
    freq_mtime_ = GetFileMTime(freq_path_);
}

void Engine::RecordUserFreq(const std::string& key_code, const std::string& ch) {
    if (!cfg_.memory_mode || key_code.empty() || ch.empty()) return;
    LoadUserFreq(false);
    user_freq_code_[key_code][ch] += 1;
    user_freq_global_[ch] += 1;
    SaveUserFreq();
}

void Engine::RecordAssocFreq(const std::string& prev_ch, const std::string& next_word) {
    if (!cfg_.assoc_memory_mode || prev_ch.empty() || next_word.empty()) return;
    LoadUserFreq(false);
    user_freq_code_["a:" + prev_ch][next_word] += 1;
    SaveUserFreq();
}

bool Engine::HasUserAssoc(const std::string& prev_ch) {
    if (!cfg_.assoc_memory_mode || prev_ch.empty()) return false;
    LoadUserFreq(false);
    auto it = user_freq_code_.find("a:" + prev_ch);
    if (it == user_freq_code_.end()) return false;
    for (const auto& kv : it->second) {
        if (kv.second > 0) return true;
    }
    return false;
}

void Engine::SortCandsByUserFreq(std::vector<InternalCand>& cands, const std::string& key_code) {
    if (!cfg_.memory_mode || cands.size() <= 1) return;
    LoadUserFreq(false);
    const std::unordered_map<std::string, int>* exact_map = nullptr;
    auto it = user_freq_code_.find(key_code);
    if (it != user_freq_code_.end()) exact_map = &it->second;

    std::vector<InternalCand> rads;
    struct Ranked {
        InternalCand cand;
        int orig_idx;
        int exact_cnt;
        int glob_cnt;
    };
    std::vector<Ranked> chars;
    chars.reserve(cands.size());

    for (size_t i = 0; i < cands.size(); ++i) {
        if (cands[i].is_rad || cands[i].is_rad_direct) {
            rads.push_back(std::move(cands[i]));
        } else {
            int ec = 0;
            if (exact_map) {
                auto eit = exact_map->find(cands[i].text);
                if (eit != exact_map->end()) ec = eit->second;
            }
            int gc = 0;
            auto git = user_freq_global_.find(cands[i].text);
            if (git != user_freq_global_.end()) gc = git->second;
            chars.push_back({std::move(cands[i]), (int)i, ec, gc});
        }
    }

    std::sort(chars.begin(), chars.end(), [](const Ranked& a, const Ranked& b) {
        if (a.exact_cnt != b.exact_cnt) return a.exact_cnt > b.exact_cnt;
        if (a.glob_cnt != b.glob_cnt) return a.glob_cnt > b.glob_cnt;
        return a.orig_idx < b.orig_idx;
    });

    cands.clear();
    cands.reserve(rads.size() + chars.size());
    for (auto& r : rads) cands.push_back(std::move(r));
    for (auto& c : chars) cands.push_back(std::move(c.cand));
}

void Engine::SortAssocByUserFreq(std::vector<InternalCand>& cands, const std::string& prev_ch) {
    if (!cfg_.assoc_memory_mode || prev_ch.empty()) return;
    LoadUserFreq(false);
    auto it = user_freq_code_.find("a:" + prev_ch);
    if (it == user_freq_code_.end()) return;
    const auto& exact_map = it->second;

    struct Ranked {
        InternalCand cand;
        int orig_idx;
        int exact_cnt;
    };
    std::vector<Ranked> list;
    list.reserve(cands.size() + exact_map.size());
    std::unordered_set<std::string> seen;

    for (size_t i = 0; i < cands.size(); ++i) {
        seen.insert(cands[i].text);
        int ec = 0;
        auto eit = exact_map.find(cands[i].text);
        if (eit != exact_map.end()) ec = eit->second;
        list.push_back({std::move(cands[i]), (int)i, ec});
    }

    // Inject user-learned custom pairs not in default assoc table
    int extra_idx = (int)list.size();
    for (const auto& kv : exact_map) {
        if (kv.second > 0 && seen.find(kv.first) == seen.end()) {
            InternalCand ic;
            ic.text = kv.first;
            list.push_back({std::move(ic), extra_idx++, kv.second});
            seen.insert(kv.first);
        }
    }

    std::sort(list.begin(), list.end(), [](const Ranked& a, const Ranked& b) {
        if (a.exact_cnt != b.exact_cnt) return a.exact_cnt > b.exact_cnt;
        return a.orig_idx < b.orig_idx;
    });

    cands.clear();
    int limit = std::min((int)list.size(), MAX_FETCH_CANDS);
    cands.reserve(limit);
    for (int i = 0; i < limit; ++i) {
        cands.push_back(std::move(list[i].cand));
    }
}

void Engine::BuildWildcardCandidates(const std::string& pattern) {
    if (!store_ || !store_->IsLoaded()) return;

    static const char kStrokes[5] = {'u', 'i', 'o', 'j', 'k'};
    std::vector<std::string> expanded = {""};
    int l_seen = 0;
    bool had_more = false;
    for (char c : pattern) {
        if (c == 'l') {
            l_seen++;
            if (l_seen > 3) {
                had_more = true;
                break;
            }
            std::vector<std::string> next;
            next.reserve(expanded.size() * 5);
            for (const auto& pref : expanded) {
                for (int k = 0; k < 5; ++k) {
                    next.push_back(pref + kStrokes[k]);
                }
            }
            expanded.swap(next);
        } else {
            for (auto& s : expanded) s.push_back(c);
        }
    }

    std::unordered_map<std::string, int64_t> best_w;
    int per_limit = (expanded.size() <= 5) ? 90 : ((expanded.size() <= 25) ? 30 : 12);

    auto collectPrefix = [&](const std::string& code_try, bool use_comp, int64_t weight_penalty, int lim) {
        if (!use_comp) {
            const KSDictCode* dc = store_->FindExactCode(code_try);
            if (!dc) return;
            uint32_t take = std::min<uint32_t>(dc->count, (uint32_t)lim);
            for (uint32_t i = 0; i < take; ++i) {
                const KSDictEntry& e = store_->DictEntryAt(dc->start_idx + i);
                std::string txt = store_->Str(e.text_off);
                int64_t w = (int64_t)e.weight + weight_penalty;
                auto it = best_w.find(txt);
                if (it == best_w.end() || w > it->second) best_w[txt] = w;
            }
        } else {
            uint32_t idx = store_->LowerBoundCode(code_try);
            uint32_t total_codes = store_->DictCodeCount();
            int collected = 0;
            for (; idx < total_codes && collected < lim; ++idx) {
                const KSDictCode& dc = store_->DictCodeAt(idx);
                const char* cstr = store_->Str(dc.code_off);
                if (std::strncmp(cstr, code_try.c_str(), code_try.size()) != 0) break;
                if (had_more && !MatchWildcardUio(pattern, cstr)) continue;
                for (uint32_t i = 0; i < dc.count && collected < lim; ++i) {
                    const KSDictEntry& e = store_->DictEntryAt(dc.start_idx + i);
                    std::string txt = store_->Str(e.text_off);
                    int64_t w = (int64_t)e.weight + weight_penalty;
                    auto it = best_w.find(txt);
                    if (it == best_w.end() || w > it->second) best_w[txt] = w;
                    collected++;
                }
            }
        }
    };

    for (const auto& code_try : expanded) {
        collectPrefix(code_try, had_more, 0, per_limit);
    }
    if (best_w.size() < 18 && !had_more && expanded.size() <= 25) {
        for (const auto& code_try : expanded) {
            collectPrefix(code_try, true, -1000000000LL, 15);
        }
    }

    std::vector<std::pair<std::string, int64_t>> sorted(best_w.begin(), best_w.end());
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
        if (a.second != b.second) return a.second > b.second;
        return a.first < b.first;
    });

    int limit = std::min((int)sorted.size(), MAX_FETCH_CANDS);
    active_cands_.reserve(limit);
    for (int i = 0; i < limit; ++i) {
        InternalCand ic;
        ic.text = std::move(sorted[i].first);
        active_cands_.push_back(std::move(ic));
    }
}

void Engine::BuildStrokeCandidates(const std::string& pure_strokes) {
    active_cands_.clear();
    header_text_ = ToStrokeDisplay(pure_strokes);
    if (!store_ || !store_->IsLoaded() || pure_strokes.empty()) return;

    if (pure_strokes.find('l') != std::string::npos) {
        BuildWildcardCandidates(pure_strokes);
        SortCandsByUserFreq(active_cands_, pure_strokes);
        return;
    }

    std::unordered_set<std::string> bound_yielded;
    if (cfg_.radical_mode) {
        const KSRadTrigKey* rtk = store_->FindRadTrig(pure_strokes);
        if (rtk) {
            for (uint32_t i = 0; i < rtk->count; ++i) {
                const KSRadTrigVal& rv = store_->RadTrigValAt(rtk->start_idx + i);
                InternalCand ic;
                ic.text = store_->Str(rv.rad_char_off);
                ic.rad_name = store_->Str(rv.rad_name_off);
                ic.comment = "(" + ic.rad_name + ")";
                ic.is_rad = true;
                if (rv.is_bound) bound_yielded.insert(ic.text);
                active_cands_.push_back(std::move(ic));
            }
        }
    }

    std::unordered_set<std::string> seen;
    const KSDictCode* exact = store_->FindExactCode(pure_strokes);
    if (exact) {
        for (uint32_t i = 0; i < exact->count && (int)active_cands_.size() < MAX_FETCH_CANDS; ++i) {
            const KSDictEntry& e = store_->DictEntryAt(exact->start_idx + i);
            std::string txt = store_->Str(e.text_off);
            if (txt.empty() || seen.count(txt) || bound_yielded.count(txt)) continue;
            seen.insert(txt);
            InternalCand ic;
            ic.text = std::move(txt);
            active_cands_.push_back(std::move(ic));
        }
    }

    // Completion scan for longer codes if exact/prefix table has fewer than MAX_FETCH_CANDS
    if ((int)active_cands_.size() < MAX_FETCH_CANDS) {
        uint32_t idx = store_->LowerBoundCode(pure_strokes);
        uint32_t total_codes = store_->DictCodeCount();
        std::unordered_map<std::string, int32_t> comp_best;
        int scanned_codes = 0;
        for (; idx < total_codes && scanned_codes < 4000; ++idx) {
            const KSDictCode& dc = store_->DictCodeAt(idx);
            const char* cstr = store_->Str(dc.code_off);
            if (std::strncmp(cstr, pure_strokes.c_str(), pure_strokes.size()) != 0) break;
            if (std::strlen(cstr) == pure_strokes.size()) continue; // exact already added
            scanned_codes++;
            for (uint32_t i = 0; i < dc.count; ++i) {
                const KSDictEntry& e = store_->DictEntryAt(dc.start_idx + i);
                std::string txt = store_->Str(e.text_off);
                if (txt.empty() || seen.count(txt) || bound_yielded.count(txt)) continue;
                auto it = comp_best.find(txt);
                if (it == comp_best.end() || e.weight > it->second) {
                    comp_best[txt] = e.weight;
                }
            }
        }
        if (!comp_best.empty()) {
            std::vector<std::pair<std::string, int32_t>> sorted(comp_best.begin(), comp_best.end());
            std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
                if (a.second != b.second) return a.second > b.second;
                return a.first < b.first;
            });
            for (auto& kv : sorted) {
                if ((int)active_cands_.size() >= MAX_FETCH_CANDS) break;
                InternalCand ic;
                ic.text = std::move(kv.first);
                active_cands_.push_back(std::move(ic));
            }
        }
    }

    SortCandsByUserFreq(active_cands_, pure_strokes);
}

void Engine::BuildRadicalCandidates(const std::string& rem_strokes) {
    active_cands_.clear();
    header_text_ = active_rad_char_ + "+" + ToStrokeDisplay(rem_strokes);
    if (!store_ || !store_->IsLoaded() || active_rad_char_.empty()) return;

    const KSRadMemKey* rmk = store_->FindRadMem(active_rad_char_);
    if (rem_strokes.empty()) {
        InternalCand direct;
        direct.text = active_rad_char_;
        direct.is_rad_direct = true;
        active_cands_.push_back(std::move(direct));
        if (rmk) {
            for (uint32_t i = 0; i < rmk->count && (int)active_cands_.size() < MAX_FETCH_CANDS; ++i) {
                const KSRadMemEntry& e = store_->RadMemEntryAt(rmk->start_idx + i);
                std::string ch = store_->Str(e.char_off);
                if (ch != active_rad_char_) {
                    InternalCand ic;
                    ic.text = std::move(ch);
                    active_cands_.push_back(std::move(ic));
                }
            }
        }
    } else if (rmk) {
        std::unordered_set<std::string> yielded;
        auto addPass = [&](int pass) {
            for (uint32_t i = 0; i < rmk->count && (int)active_cands_.size() < MAX_FETCH_CANDS; ++i) {
                const KSRadMemEntry& e = store_->RadMemEntryAt(rmk->start_idx + i);
                if (pass < 2 && e.rank > 180) continue;
                std::string ch = store_->Str(e.char_off);
                if (yielded.count(ch)) continue;
                for (uint32_t ci = 0; ci < e.code_count; ++ci) {
                    std::string code = store_->Str(store_->RadMemCodeAt(e.code_start + ci));
                    bool ok = false;
                    if (pass == 0) ok = (code.size() == rem_strokes.size() && MatchWildcardUio(rem_strokes, code));
                    else if (pass == 1) ok = (code.size() > rem_strokes.size() && MatchWildcardUio(rem_strokes, code));
                    else ok = (code.size() >= rem_strokes.size() && MatchWildcardUio(rem_strokes, code));
                    if (ok) {
                        InternalCand ic;
                        ic.text = ch;
                        active_cands_.push_back(std::move(ic));
                        yielded.insert(ch);
                        break;
                    }
                }
            }
        };
        addPass(0);
        if ((int)active_cands_.size() < MAX_FETCH_CANDS) addPass(1);
        if ((int)active_cands_.size() < MAX_FETCH_CANDS) addPass(2);
    }

    SortCandsByUserFreq(active_cands_, "r:" + active_rad_char_ + ":" + rem_strokes);
}

void Engine::BuildAssocCandidates() {
    active_cands_.clear();
    header_text_ = "\xE5\x80\x99\xE9\x81\xB8"; // 候選
    if (!store_ || !store_->IsLoaded() || last_committed_char_.empty()) return;

    const KSAssocKey* ak = store_->FindAssoc(last_committed_char_);
    if (ak) {
        uint32_t lim = std::min<uint32_t>(ak->count, (uint32_t)MAX_FETCH_CANDS);
        active_cands_.reserve(lim);
        for (uint32_t i = 0; i < lim; ++i) {
            InternalCand ic;
            ic.text = store_->Str(store_->AssocValAt(ak->start_idx + i));
            active_cands_.push_back(std::move(ic));
        }
    }
    SortAssocByUserFreq(active_cands_, last_committed_char_);
}

void Engine::RebuildCandidates() {
    if (mode_ == Mode::Assoc) {
        BuildAssocCandidates();
    } else if (mode_ == Mode::Radical) {
        BuildRadicalCandidates(StripGH(raw_input_));
    } else if (mode_ == Mode::Stroke) {
        BuildStrokeCandidates(StripGH(raw_input_));
    } else {
        active_cands_.clear();
        header_text_.clear();
    }

    int total = (int)active_cands_.size();
    int max_page = (total > 0) ? (total - 1) / 9 : 0;
    if (current_page_ > max_page) current_page_ = max_page;
    if (current_page_ < 0) current_page_ = 0;
}

int Engine::GetSelectionSlot(const KeyEvent& ev) const {
    if (ev.shift || ev.ctrl || ev.alt || ev.win) return 0;

    // Main keyboard number row ('0'..'9')
    if (!ev.is_numpad && ev.vk >= '0' && ev.vk <= '9') {
        int d = (int)(ev.vk - '0');
        if (cfg_.sel_keys == "09876") {
            if (d == 0) return 1;
            if (d >= 2 && d <= 9) return 11 - d; // 9->2, 8->3, ..., 2->9
            return 0;
        } else {
            return (d >= 1 && d <= 9) ? d : 0;
        }
    }

    // Numpad digits
    if (ev.is_numpad && ev.vk >= VK_NUMPAD0 && ev.vk <= VK_NUMPAD9) {
        int d = (int)(ev.vk - VK_NUMPAD0);
        if (cfg_.stroke_layout == "numpad") {
            return (d == 0) ? 1 : 0;
        } else {
            if (cfg_.sel_keys == "09876") {
                if (d == 0) return 1;
                if (d >= 2 && d <= 9) return 11 - d;
                return 0;
            } else {
                return (d >= 1 && d <= 9) ? d : 0;
            }
        }
    }
    return 0;
}

char Engine::GetNumpadStroke(const KeyEvent& ev) const {
    if (cfg_.stroke_layout != "numpad" || !ev.is_numpad) return 0;
    switch (ev.vk) {
        case VK_NUMPAD1:
        case VK_NUMPAD7: return 'u';
        case VK_NUMPAD2:
        case VK_NUMPAD8: return 'i';
        case VK_NUMPAD3:
        case VK_NUMPAD9: return 'o';
        case VK_NUMPAD4: return 'j';
        case VK_NUMPAD5: return 'k';
        case VK_NUMPAD6: return 'l';
        default: return 0;
    }
}

std::string Engine::GetPunctKeyName(const KeyEvent& ev) const {
    if (ev.ctrl || ev.alt || ev.win || ev.is_numpad) return "";
    // Prefer exact character if provided
    char c = ev.ch;
    if (c == 0) {
        switch (ev.vk) {
            case VK_OEM_COMMA:  c = ev.shift ? '<' : ','; break;
            case VK_OEM_PERIOD: c = ev.shift ? '>' : '.'; break;
            case VK_OEM_2:      c = ev.shift ? '?' : '/'; break;
            case VK_OEM_1:      c = ev.shift ? ':' : ';'; break;
            case VK_OEM_7:      c = ev.shift ? '"' : '\''; break;
            case VK_OEM_4:      c = ev.shift ? '{' : '['; break;
            case VK_OEM_6:      c = ev.shift ? '}' : ']'; break;
            case VK_OEM_5:      c = ev.shift ? '|' : '\\'; break;
            case VK_OEM_MINUS:  c = ev.shift ? '_' : '-'; break;
            case VK_OEM_PLUS:   c = ev.shift ? '+' : '='; break;
            case VK_OEM_3:      c = ev.shift ? '~' : '`'; break;
            case '1': if (ev.shift) c = '!'; break;
            case '2': if (ev.shift) c = '@'; break;
            case '3': if (ev.shift) c = '#'; break;
            case '4': if (ev.shift) c = '$'; break;
            case '5': if (ev.shift) c = '%'; break;
            case '6': if (ev.shift) c = '^'; break;
            case '7': if (ev.shift) c = '&'; break;
            case '8': if (ev.shift) c = '*'; break;
            case '9': if (ev.shift) c = '('; break;
            case '0': if (ev.shift) c = ')'; break;
            default: break;
        }
    }
    if (c == 0) return "";
    static const std::unordered_map<char, std::string> kMap = {
        {',', "comma"}, {'.', "period"}, {'?', "question"}, {'!', "exclam"},
        {':', "colon"}, {';', "semicolon"}, {'\'', "apostrophe"}, {'"', "quotedbl"},
        {'(', "parenleft"}, {')', "parenright"}, {'[', "bracketleft"}, {']', "bracketright"},
        {'{', "braceleft"}, {'}', "braceright"}, {'<', "less"}, {'>', "greater"},
        {'/', "slash"}, {'\\', "backslash"}, {'-', "minus"}, {'_', "underscore"},
        {'=', "equal"}, {'+', "plus"}, {'`', "grave"}, {'~', "asciitilde"},
        {'@', "at"}, {'#', "numbersign"}, {'$', "dollar"}, {'%', "percent"},
        {'^', "asciicircum"}, {'&', "ampersand"}, {'*', "asterisk"}, {'|', "bar"}
    };
    auto it = kMap.find(c);
    return (it != kMap.end()) ? it->second : "";
}

std::string Engine::GetEnglishPrefix() const {
    if (cfg_.stroke_layout == "numpad") return "";
    return raw_input_;
}

KeyResult Engine::MakeResult(bool handled, const std::string& commit) const {
    KeyResult r;
    r.handled = handled;
    r.commit_text = commit;
    r.ascii_mode = (input_mode_ == InputMode::English);
    r.input_mode = input_mode_;
    r.preedit_text = GetEnglishPrefix();
    r.header_text = header_text_;

    int total = (int)active_cands_.size();
    if (total > 0 && mode_ != Mode::Idle) {
        r.show_candidates = true;
        r.is_eng_bar = (mode_ == Mode::EngTypo);
        if (r.is_eng_bar) {
            r.eng_autocorrect_armed = eng_autocorrect_armed_;
            r.eng_is_typo = eng_is_typo_;
            r.eng_before_len = GetEngBeforeLen();
            r.eng_after_len = eng_after_len_;
            if (eng_is_typo_ && !eng_word_buf_.empty()) {
                r.eng_literal_text = eng_word_buf_;
            }
        }
        r.total_pages = (total + 8) / 9;
        r.page_no = current_page_;
        int start = current_page_ * 9;
        int end = std::min(total, start + 9);
        static const char* kLabels12345[9] = {"1.", "2.", "3.", "4.", "5.", "6.", "7.", "8.", "9."};
        static const char* kLabels09876[9] = {"0.", "9.", "8.", "7.", "6.", "5.", "4.", "3.", "2."};
        const char** labels = (cfg_.sel_keys == "09876") ? kLabels09876 : kLabels12345;
        for (int i = start; i < end; ++i) {
            CandidateItem ci;
            if (r.is_eng_bar && !eng_can_digit_select_) {
                ci.label = ""; // no misleading digit badge when digits pass through (e.g. win11/test1)
            } else {
                ci.label = labels[i - start];
            }
            ci.text = active_cands_[i].text;
            ci.comment = active_cands_[i].comment;
            ci.rad_name = active_cands_[i].rad_name;
            ci.is_rad = active_cands_[i].is_rad;
            r.page_cands.push_back(std::move(ci));
        }
    }
    return r;
}

KeyResult Engine::GetCurrentState() const {
    return MakeResult(true);
}

KeyResult Engine::SelectSlot(int slot_1_to_9) {
    if (slot_1_to_9 < 1 || slot_1_to_9 > 9 || active_cands_.empty()) {
        return MakeResult(false);
    }
    int idx = current_page_ * 9 + (slot_1_to_9 - 1);
    if (idx < 0 || idx >= (int)active_cands_.size()) {
        return MakeResult(false);
    }

    InternalCand item = active_cands_[idx];
    if (mode_ == Mode::EngTypo) {
        std::string original = eng_word_buf_;
        std::string chosen = item.text;
        int before_len = GetEngBeforeLen();
        int after_len = eng_after_len_;
        RecordEngUserWord(chosen);
        ResetEngWordBuffer();
        prev_typed_char_.clear();
        last_context_kind_ = ContextKind::English;
        KeyResult res = MakeResult(true, chosen);
        res.replace_before_caret = before_len;
        res.replace_after_caret = after_len;
        res.replace_expected_text = original;
        return res;
    }

    if (item.is_rad) {
        ResetEngWordBuffer();
        active_rad_char_ = item.text;
        active_rad_name_ = item.rad_name;
        last_committed_char_.clear();
        raw_input_.clear();
        current_page_ = 0;
        page_stack_.clear();
        mode_ = Mode::Radical;
        RebuildCandidates();
        return MakeResult(true);
    }

    std::string committed = item.text;
    if (mode_ == Mode::Assoc && !last_committed_char_.empty()) {
        RecordAssocFreq(last_committed_char_, committed);
    } else if (mode_ == Mode::Radical && !active_rad_char_.empty()) {
        std::string rem = StripGH(raw_input_);
        RecordUserFreq("r:" + active_rad_char_ + ":" + rem, committed);
        if (!prev_typed_char_.empty()) {
            RecordAssocFreq(prev_typed_char_, committed);
        }
    } else if (mode_ == Mode::Stroke && !raw_input_.empty()) {
        std::string pure = StripGH(raw_input_);
        if (!pure.empty()) {
            RecordUserFreq(pure, committed);
        }
        if (!prev_typed_char_.empty()) {
            RecordAssocFreq(prev_typed_char_, committed);
        }
    }

    ResetEngWordBuffer();
    active_rad_char_.clear();
    active_rad_name_.clear();
    raw_input_.clear();
    current_page_ = 0;
    page_stack_.clear();

    std::string last_ch = ExtractLastUtf8Char(committed);
    prev_typed_char_ = last_ch;
    last_context_kind_ = ContextKind::Chinese;
    if (!last_ch.empty() && ((store_ && store_->FindAssoc(last_ch)) || HasUserAssoc(last_ch))) {
        last_committed_char_ = last_ch;
        mode_ = Mode::Assoc;
        RebuildCandidates();
    } else {
        last_committed_char_.clear();
        mode_ = Mode::Idle;
        active_cands_.clear();
        header_text_.clear();
    }
    return MakeResult(true, committed);
}

Engine::ContextKind Engine::ClassifyCodepoint(uint32_t cp) {
    // ONLY Chinese ideographs/radicals OR full-width Chinese punctuation/symbols return Chinese.
    // Numbers (ASCII 0-9 and fullwidth ０-９), English letters (ASCII and fullwidth Ａ-Ｚ/ａ-ｚ),
    // spaces, emojis, and all other non-Chinese / non-fullwidth-symbol chars default to half-width.
    if ((cp >= 0x2E80 && cp <= 0x2FDF) ||   // CJK Radicals
        (cp >= 0x3001 && cp <= 0x303F) ||   // CJK Symbols & Punctuation (excludes U+3000 space)
        (cp >= 0x3400 && cp <= 0x4DBF) ||   // CJK Unified Ideographs Extension A
        (cp >= 0x4E00 && cp <= 0x9FFF) ||   // CJK Unified Ideographs
        (cp >= 0xF900 && cp <= 0xFAFF) ||   // CJK Compatibility Ideographs
        (cp >= 0xFE10 && cp <= 0xFE1F) ||   // Vertical Forms
        (cp >= 0xFE30 && cp <= 0xFE4F) ||   // CJK Compatibility Forms
        (cp >= 0xFE50 && cp <= 0xFE6B) ||   // Small Form Variants
        (cp >= 0xFF01 && cp <= 0xFF0F) ||   // Fullwidth punct: ！＂＃＄％＆＇（）＊＋，－．／
        (cp >= 0xFF1A && cp <= 0xFF20) ||   // Fullwidth punct: ：；＜＝＞？＠
        (cp >= 0xFF3B && cp <= 0xFF40) ||   // Fullwidth punct: ［＼］＾＿｀
        (cp >= 0xFF5B && cp <= 0xFF60) ||   // Fullwidth punct: ｛｜｝～｟｠
        (cp >= 0xFFE0 && cp <= 0xFFE6) ||   // Fullwidth currency/symbols: ￠￡￢￣￤￥￦
        cp == 0x2014 || cp == 0x2018 || cp == 0x2019 ||
        cp == 0x201C || cp == 0x201D || cp == 0x2026 || // — ‘’ “” …
        (cp >= 0x20000 && cp <= 0x3FFFF)) { // CJK Unified Ideographs Extensions B-I
        return ContextKind::Chinese;
    }
    return ContextKind::English;
}

std::string Engine::FormatPunctuation(const std::string& punct_name, bool use_full, bool toggle_quotes) {
    static const std::unordered_map<std::string, std::string> kHalf = {
        {"comma", ","}, {"period", "."}, {"question", "?"}, {"exclam", "!"},
        {"colon", ":"}, {"semicolon", ";"}, {"apostrophe", "'"}, {"quotedbl", "\""},
        {"parenleft", "("}, {"parenright", ")"}, {"bracketleft", "["}, {"bracketright", "]"},
        {"braceleft", "{"}, {"braceright", "}"}, {"less", "<"}, {"greater", ">"},
        {"slash", "/"}, {"backslash", "\\"}, {"minus", "-"}, {"underscore", "_"},
        {"equal", "="}, {"plus", "+"}, {"grave", "`"}, {"asciitilde", "~"},
        {"at", "@"}, {"numbersign", "#"}, {"dollar", "$"}, {"percent", "%"},
        {"asciicircum", "^"}, {"ampersand", "&"}, {"asterisk", "*"}, {"bar", "|"}
    };
    static const std::unordered_map<std::string, std::string> kFull = {
        {"comma", "\xEF\xBC\x8C"}, {"period", "\xE3\x80\x82"}, {"question", "\xEF\xBC\x9F"}, {"exclam", "\xEF\xBC\x81"},
        {"colon", "\xEF\xBC\x9A"}, {"semicolon", "\xEF\xBC\x9B"}, {"parenleft", "\xEF\xBC\x88"}, {"parenright", "\xEF\xBC\x89"},
        {"bracketleft", "\xE3\x80\x94"}, {"bracketright", "\xE3\x80\x95"}, {"braceleft", "\xEF\xBD\x9B"}, {"braceright", "\xEF\xBD\x9D"},
        {"less", "\xE3\x80\x8A"}, {"greater", "\xE3\x80\x8B"}, {"slash", "\xE3\x80\x81"}, {"backslash", "\xEF\xBC\xBC"},
        {"minus", "\xEF\xBC\x8D"}, {"underscore", "\xEF\xBC\xBF"}, {"equal", "\xEF\xBC\x9D"}, {"plus", "\xEF\xBC\x8B"},
        {"grave", "\xEF\xBD\x80"}, {"asciitilde", "\xEF\xBD\x9E"}, {"at", "\xEF\xBC\xA0"}, {"numbersign", "\xEF\xBC\x83"},
        {"dollar", "\xEF\xBC\x84"}, {"percent", "\xEF\xBC\x85"}, {"asciicircum", "\xE2\x80\xA6\xE2\x80\xA6"}, {"ampersand", "\xEF\xBC\x86"},
        {"asterisk", "\xEF\xBC\x8A"}, {"bar", "\xEF\xBD\x9C"}
    };

    auto hit = kHalf.find(punct_name);
    if (hit == kHalf.end()) return "";
    std::string out_sym = hit->second;
    if (use_full) {
        if (punct_name == "apostrophe") {
            out_sym = single_quote_open_ ? "\xE3\x80\x8C" : "\xE3\x80\x8D"; // 「 / 」
            if (toggle_quotes) single_quote_open_ = !single_quote_open_;
        } else if (punct_name == "quotedbl") {
            out_sym = double_quote_open_ ? "\xE3\x80\x8E" : "\xE3\x80\x8F"; // 『 / 』
            if (toggle_quotes) double_quote_open_ = !double_quote_open_;
        } else {
            auto fit = kFull.find(punct_name);
            if (fit != kFull.end()) out_sym = fit->second;
        }
    }
    return out_sym;
}

std::string Engine::ReResolveSmartPunctuation(const std::string& punct_name, bool prev_used_full, bool live_use_full) {
    last_context_kind_ = live_use_full ? ContextKind::Chinese : ContextKind::English;
    if (live_use_full == prev_used_full) {
        return "";
    }
    if (prev_used_full && !live_use_full) {
        // Undo speculative full-width quote toggle since live context is half-width
        if (punct_name == "apostrophe") single_quote_open_ = !single_quote_open_;
        else if (punct_name == "quotedbl") double_quote_open_ = !double_quote_open_;
        return FormatPunctuation(punct_name, false, false);
    }
    // Switched from half-width to full-width based on live character before caret
    return FormatPunctuation(punct_name, true, true);
}

static bool IsSentenceAutoCorrectPunct(const std::string& punct_name) {
    return punct_name == "comma" || punct_name == "period" ||
           punct_name == "question" || punct_name == "exclam" ||
           punct_name == "colon" || punct_name == "semicolon";
}

KeyResult Engine::ProcessKey(const KeyEvent& ev, bool test_only) {
    ReloadConfigFromSystem();

    // 0A. Bulletproof Escape:
    //   - Mode::EngTypo: dismiss English suggestion bar (keeps already-typed word)
    //   - Composing: either keep/commit uncommitted preedit (esc_mode == "keep") or clear it (default "clear")
    if (ev.vk == VK_ESCAPE && !ev.ctrl && !ev.alt && !ev.win) {
        if (mode_ == Mode::EngTypo) {
            if (!test_only) {
                DismissEngTypoKeepLiteral();
            }
            return MakeResult(true);
        }
        if (IsComposing()) {
            if (test_only) return MakeResult(true);
            if (cfg_.esc_mode == "keep") {
                std::string keep_text = GetEnglishPrefix();
                ResetState();
                if (!keep_text.empty()) {
                    last_context_kind_ = ContextKind::English;
                    return MakeResult(true, keep_text);
                }
                return MakeResult(true);
            }
            ResetState();
            return MakeResult(true);
        }
        return MakeResult(false);
    }

    // Ignore Ctrl / Alt / Win shortcuts — pass through cleanly
    if (ev.ctrl || ev.alt || ev.win) {
        return MakeResult(false);
    }

    // Ignore standalone modifier key presses here (Shift tap toggle handled by TSF layer)
    if (ev.vk == VK_SHIFT || ev.vk == VK_LSHIFT || ev.vk == VK_RSHIFT ||
        ev.vk == VK_CONTROL || ev.vk == VK_LCONTROL || ev.vk == VK_RCONTROL ||
        ev.vk == VK_MENU || ev.vk == VK_LMENU || ev.vk == VK_RMENU ||
        ev.vk == VK_LWIN || ev.vk == VK_RWIN) {
        return MakeResult(false);
    }

    // 0A1. iPhone-style instant BackSpace undo of the immediately preceding Space/Punct auto-correct (英 mode only)!
    if (ev.vk == VK_BACK && last_autocorrect_.active && input_mode_ == InputMode::English) {
        if (test_only) return MakeResult(true);
        std::string orig = last_autocorrect_.original;
        std::string replaced = last_autocorrect_.corrected_with_trail;
        last_autocorrect_.active = false;
        eng_rejected_words_.insert(ToLowerAscii(orig));
        eng_word_buf_ = orig;
        eng_word_dirty_ = false;
        eng_typo_dismissed_ = true;
        ClearEngTypoOnly();
        KeyResult res = MakeResult(true, orig);
        res.replace_before_caret = (int)replaced.size();
        res.replace_expected_text = replaced;
        res.is_autocorrect_undo = true;
        return res;
    }
    if (!test_only && ev.vk != VK_BACK) {
        last_autocorrect_.active = false;
    }

    // 0A2. iPhone QuickType Bar key handling (英 mode only):
    //      - Tab accepts #1 suggestion (works for predictions AND typo fixes!)
    //      - Space NEVER selects or auto-corrects (always passes through as plain space!)
    //      - Selection digit accepts slot 1..N ONLY when eng_can_digit_select_ is true
    //        (never hijacks digits after valid words like win11 / test1 / iphone16!)
    if (mode_ == Mode::EngTypo && HasMenu()) {
        if (ev.vk == VK_TAB && !ev.shift) {
            if (test_only) return MakeResult(true);
            return SelectSlot(1);
        }
        if (eng_can_digit_select_) {
            int slot = GetSelectionSlot(ev);
            if (slot > 0 && slot <= (int)active_cands_.size()) {
                if (test_only) return MakeResult(true);
                return SelectSlot(slot);
            }
        }
    }

    // 0A3. iPhone-style standalone lowercase "i" -> "I" on sentence punctuation in 英 mode
    //      (Space always outputs plain space without auto-replacing!)
    if (input_mode_ == InputMode::English && cfg_.eng_typo_suggest && cfg_.eng_autocorrect &&
        eng_word_buf_ == "i" && !eng_word_dirty_ && !eng_typo_dismissed_ && !eng_rejected_words_.count("i")) {
        std::string pname = GetPunctKeyName(ev);
        if (!pname.empty() && IsSentenceAutoCorrectPunct(pname)) {
            if (test_only) return MakeResult(true);
            std::string trail = FormatPunctuation(pname, false, false);
            ResetEngWordBuffer();
            prev_typed_char_.clear();
            last_context_kind_ = ContextKind::English;
            std::string full_commit = "I" + trail;
            last_autocorrect_.active = true;
            last_autocorrect_.original = "i";
            last_autocorrect_.corrected_with_trail = full_commit;
            KeyResult res = MakeResult(true, full_commit);
            res.replace_before_caret = 1;
            res.replace_expected_text = "i";
            return res;
        }
    }

    // 0B. Punctuation handling per 3-state InputMode:
    //   - English (英): ONLY English & half-width punctuation (autocorrects armed typos on . , ? ! ; :, else native pass-through)
    //   - ChineseOnly (中): ONLY Chinese & full-width punctuation (always full-width, never leaks English)
    //   - Mixed (混): follows user's PunctMode setting (auto / smart / always_full / always_half) + autocorrects armed typos!
    std::string punct_name = GetPunctKeyName(ev);
    if (!punct_name.empty()) {
        if (input_mode_ == InputMode::English) {
            if (mode_ == Mode::EngTypo && eng_autocorrect_armed_ && HasMenu() && IsSentenceAutoCorrectPunct(punct_name)) {
                if (test_only) return MakeResult(true);
                return CommitEngAutoCorrectWithTrail(FormatPunctuation(punct_name, false, false));
            }
            if (!test_only) {
                prev_typed_char_.clear();
                last_context_kind_ = ContextKind::English;
            }
            return MakeResult(false);
        }

        const bool pure_zh = (input_mode_ == InputMode::ChineseOnly);
        std::string eng_pref_check = pure_zh ? std::string() : GetEnglishPrefix();
        bool is_smart = (!pure_zh && cfg_.punct_mode == "smart");
        bool use_full = false;
        if (pure_zh) {
            use_full = true;
        } else if (cfg_.punct_mode == "always_full") {
            use_full = true;
        } else if (cfg_.punct_mode == "always_half") {
            use_full = false;
        } else if (is_smart) {
            // Output full-width ONLY when the immediately preceding character is Chinese
            // or a full-width Chinese punctuation mark. Numbers, English, spaces, start-of-line,
            // or any other non-Chinese / non-fullwidth char default to half-width!
            if (!eng_pref_check.empty() || mode_ == Mode::EngTypo) {
                use_full = false;
            } else {
                use_full = (last_context_kind_ == ContextKind::Chinese);
            }
        } else {
            // "auto" (根據中英文固定): Mixed mode defaults to full-width
            use_full = true;
        }

        if (test_only) return MakeResult(true);

        std::string out_sym = FormatPunctuation(punct_name, use_full, true);

        std::string eng_pref = pure_zh ? std::string() : GetEnglishPrefix();
        ClearComposingOnly();
        ResetEngWordBuffer();
        prev_typed_char_.clear();
        last_context_kind_ = use_full ? ContextKind::Chinese : ContextKind::English;
        KeyResult res = MakeResult(true, eng_pref + out_sym);
        if (is_smart) {
            res.smart_punct_name = punct_name;
            res.smart_punct_eng_prefix = eng_pref;
            res.smart_punct_used_full = use_full;
        }
        return res;
    }

    // English mode (英) passes through all other keys natively (English + half-width only);
    // pass-through letters are observed by ObservePassThroughKey() for offline QuickType suggestions.
    if (input_mode_ == InputMode::English) {
        if (!test_only) {
            prev_typed_char_.clear();
            if ((ev.vk >= 'A' && ev.vk <= 'Z') || (ev.vk >= '0' && ev.vk <= '9') ||
                (ev.vk >= VK_NUMPAD0 && ev.vk <= VK_NUMPAD9) ||
                ev.vk == VK_SPACE || ev.vk == VK_TAB || (ev.ch >= 0x20 && ev.ch <= 0x7E)) {
                last_context_kind_ = ContextKind::English;
            } else if (ev.vk == VK_RETURN) {
                last_context_kind_ = ContextKind::Unknown;
            }
        }
        return MakeResult(false);
    }

    const bool pure_zh = (input_mode_ == InputMode::ChineseOnly);

    // Identify ASCII letter A-Z / a-z
    char raw_letter = 0;
    if (!ev.is_numpad && ev.vk >= 'A' && ev.vk <= 'Z') {
        bool upper = (ev.shift != ev.caps_lock);
        raw_letter = upper ? (char)ev.vk : (char)(ev.vk - 'A' + 'a');
    } else if (ev.ch >= 'a' && ev.ch <= 'z') {
        raw_letter = ev.shift ? (char)(ev.ch - 'a' + 'A') : ev.ch;
    } else if (ev.ch >= 'A' && ev.ch <= 'Z') {
        raw_letter = ev.ch;
    }
    char lower_letter = (raw_letter >= 'A' && raw_letter <= 'Z')
        ? (char)(raw_letter - 'A' + 'a')
        : raw_letter;

    char np_stroke = GetNumpadStroke(ev);

    // 1. Candidate selection via configured Selection Keys when Chinese menu is open
    //    (Mode::EngTypo already handled digit-safe selection in 0A2 above!)
    if (HasMenu() && mode_ != Mode::EngTypo) {
        int slot = GetSelectionSlot(ev);
        if (slot > 0) {
            int idx = current_page_ * 9 + (slot - 1);
            if (idx >= 0 && idx < (int)active_cands_.size()) {
                if (test_only) return MakeResult(true);
                return SelectSlot(slot);
            }
        }
    }

    // 1B. Numpad stroke input when stroke_layout == "numpad"
    if (np_stroke != 0) {
        if (test_only) return MakeResult(true);
        ResetEngWordBuffer();
        current_page_ = 0;
        page_stack_.clear();
        if (mode_ == Mode::Assoc) {
            last_committed_char_.clear();
            raw_input_.assign(1, np_stroke);
            mode_ = Mode::Stroke;
        } else if (mode_ == Mode::Radical) {
            raw_input_.push_back(np_stroke);
        } else {
            raw_input_.push_back(np_stroke);
            mode_ = Mode::Stroke;
        }
        RebuildCandidates();
        return MakeResult(true);
    }

    // 2. Paging via 'g' (prev), 'h' (next), PageUp, PageDown when Chinese menu is open
    //    (NEVER intercept g/h in Mode::EngTypo since user may be typing English letters g/h!)
    if (HasMenu() && mode_ != Mode::EngTypo && !ev.shift && (lower_letter == 'g' || lower_letter == 'h')) {
        if (test_only) return MakeResult(true);
        int max_page = std::max(0, ((int)active_cands_.size() - 1) / 9);
        page_stack_.push_back(current_page_);
        if (lower_letter == 'g' && current_page_ > 0) current_page_--;
        else if (lower_letter == 'h' && current_page_ < max_page) current_page_++;
        raw_input_.push_back(raw_letter);
        return MakeResult(true);
    }

    if (HasMenu() && mode_ != Mode::EngTypo && (ev.vk == VK_PRIOR || ev.vk == VK_NEXT)) {
        if (test_only) return MakeResult(true);
        int max_page = std::max(0, ((int)active_cands_.size() - 1) / 9);
        if (ev.vk == VK_PRIOR && current_page_ > 0) {
            page_stack_.push_back(current_page_);
            current_page_--;
            raw_input_.push_back(ev.caps_lock ? 'G' : 'g');
        } else if (ev.vk == VK_NEXT && current_page_ < max_page) {
            page_stack_.push_back(current_page_);
            current_page_++;
            raw_input_.push_back(ev.caps_lock ? 'H' : 'h');
        }
        return MakeResult(true);
    }

    // 3. BackSpace handling when composing Chinese (in Mode::EngTypo, pass BackSpace to app!)
    if (ev.vk == VK_BACK && mode_ != Mode::Idle && mode_ != Mode::EngTypo) {
        if (mode_ == Mode::Assoc && raw_input_.empty()) {
            // In Assoc mode with no typed letters, BackSpace deletes the previously committed char in the app!
            if (!test_only) ResetState();
            return MakeResult(false);
        }
        if (test_only) return MakeResult(true);
        if (mode_ == Mode::Radical && raw_input_.empty()) {
            ClearComposingOnly();
            return MakeResult(true);
        }
        if (!raw_input_.empty()) {
            char last_c = raw_input_.back();
            raw_input_.pop_back();
            if (last_c == 'g' || last_c == 'G' || last_c == 'h' || last_c == 'H') {
                if (!page_stack_.empty()) {
                    current_page_ = page_stack_.back();
                    page_stack_.pop_back();
                } else {
                    current_page_ = 0;
                }
                return MakeResult(true);
            } else {
                current_page_ = 0;
                page_stack_.clear();
                if (mode_ == Mode::Stroke && raw_input_.empty()) {
                    ClearComposingOnly();
                    return MakeResult(true);
                }
                RebuildCandidates();
                return MakeResult(true);
            }
        }
        ClearComposingOnly();
        return MakeResult(true);
    }

    // 4. If user already pressed g/h (e.g. "joh" or "JOH") and now presses another letter (e.g. 'n'/'N'):
    //    In Mixed (混) mode: commit the English prefix + new letter directly and check English typos!
    //    In ChineseOnly (中) mode: never commit English — continue strokes if stroke key, else ignore.
    if (HasGH(raw_input_) && raw_letter != 0) {
        if (test_only) return MakeResult(true);
        if (pure_zh) {
            bool is_stroke_uio = (cfg_.stroke_layout == "uiojkl") && !ev.shift && IsStrokeChar(lower_letter);
            if (is_stroke_uio) {
                std::string cleaned;
                for (char c : raw_input_) {
                    if (c != 'g' && c != 'G' && c != 'h' && c != 'H') cleaned.push_back(c);
                }
                raw_input_ = cleaned;
                raw_input_.push_back(raw_letter);
                current_page_ = 0;
                page_stack_.clear();
                RebuildCandidates();
            }
            return MakeResult(true);
        }
        std::string out = GetEnglishPrefix();
        out.push_back(raw_letter);
        ClearComposingOnly();
        ResetEngWordBuffer();
        prev_typed_char_.clear();
        last_context_kind_ = ContextKind::English;
        return MakeResult(true, out);
    }

    // 5. Radical lock mode
    if (mode_ == Mode::Radical) {
        bool is_stroke_uio = (cfg_.stroke_layout == "uiojkl") && !ev.shift && IsStrokeChar(lower_letter);
        if (is_stroke_uio) {
            if (test_only) return MakeResult(true);
            current_page_ = 0;
            page_stack_.clear();
            raw_input_.push_back(raw_letter);
            RebuildCandidates();
            return MakeResult(true);
        }
        if (ev.vk == VK_SPACE) {
            if (test_only) return MakeResult(true);
            // Space NEVER selects a candidate or commits the radical: keep uncommitted strokes & output a space!
            last_context_kind_ = ContextKind::English;
            return MakeResult(true, " ");
        }
        if (ev.vk == VK_RETURN || ev.vk == VK_TAB) {
            if (test_only) return MakeResult(true);
            if (pure_zh) {
                if (!active_cands_.empty()) return SelectSlot(1);
                std::string rad_out = active_rad_char_;
                ClearComposingOnly();
                ResetEngWordBuffer();
                if (!rad_out.empty()) {
                    prev_typed_char_ = rad_out;
                    last_context_kind_ = ContextKind::Chinese;
                    if ((store_ && store_->FindAssoc(rad_out)) || HasUserAssoc(rad_out)) {
                        last_committed_char_ = rad_out;
                        mode_ = Mode::Assoc;
                        RebuildCandidates();
                    }
                    return MakeResult(true, rad_out);
                }
                return MakeResult(true);
            }
            std::string eng = GetEnglishPrefix();
            std::string rad_out = active_rad_char_;
            ClearComposingOnly();
            ResetEngWordBuffer();
            if (!eng.empty()) {
                prev_typed_char_.clear();
                last_context_kind_ = ContextKind::English;
                return MakeResult(true, eng);
            } else if (!rad_out.empty()) {
                prev_typed_char_ = rad_out;
                last_context_kind_ = ContextKind::Chinese;
                if ((store_ && store_->FindAssoc(rad_out)) || HasUserAssoc(rad_out)) {
                    last_committed_char_ = rad_out;
                    mode_ = Mode::Assoc;
                    RebuildCandidates();
                }
                return MakeResult(true, rad_out);
            }
            return MakeResult(true);
        }
        if (raw_letter != 0) {
            if (test_only) return MakeResult(true);
            if (pure_zh) return MakeResult(true);
            std::string out = GetEnglishPrefix();
            out.push_back(raw_letter);
            ClearComposingOnly();
            ResetEngWordBuffer();
            prev_typed_char_.clear();
            last_context_kind_ = ContextKind::English;
            return MakeResult(true, out);
        }
        // Any other key clears radical mode and passes through
        if (pure_zh) {
            if (!test_only) {
                ClearComposingOnly();
                ResetEngWordBuffer();
            }
            return MakeResult(false);
        }
        if (test_only) return MakeResult(!raw_input_.empty());
        std::string eng = GetEnglishPrefix();
        ClearComposingOnly();
        ResetEngWordBuffer();
        if (!eng.empty()) last_context_kind_ = ContextKind::English;
        return MakeResult(!eng.empty(), eng);
    }

    // 6. Association mode
    if (mode_ == Mode::Assoc) {
        std::string eng = pure_zh ? std::string() : GetEnglishPrefix();
        if (raw_letter != 0) {
            bool is_stroke_uio = (cfg_.stroke_layout == "uiojkl") && !ev.shift && IsStrokeChar(lower_letter);
            if (is_stroke_uio && eng.empty()) {
                if (test_only) return MakeResult(true);
                last_committed_char_.clear();
                raw_input_.assign(1, raw_letter);
                current_page_ = 0;
                page_stack_.clear();
                mode_ = Mode::Stroke;
                RebuildCandidates();
                return MakeResult(true);
            } else {
                if (test_only) return MakeResult(true);
                if (pure_zh) return MakeResult(true); // block English letters in pure 中 mode
                std::string out = eng + std::string(1, raw_letter);
                ClearComposingOnly();
                ResetEngWordBuffer();
                prev_typed_char_.clear();
                last_context_kind_ = ContextKind::English;
                return MakeResult(true, out);
            }
        }
        if (ev.vk == VK_SPACE || ev.vk == VK_RETURN || ev.vk == VK_TAB) {
            bool will_eat = (ev.vk == VK_SPACE) || !eng.empty();
            if (test_only) return MakeResult(will_eat);
            ClearComposingOnly();
            ResetEngWordBuffer();
            prev_typed_char_.clear();
            if (ev.vk == VK_SPACE) {
                last_context_kind_ = ContextKind::English;
                return MakeResult(true, eng + " ");
            }
            if (!eng.empty()) {
                last_context_kind_ = ContextKind::English;
                return MakeResult(true, eng);
            }
            last_context_kind_ = ContextKind::Unknown;
            return MakeResult(false);
        }
        // Non-handled key closes assoc menu and passes through
        if (!test_only) {
            ClearComposingOnly();
            ResetEngWordBuffer();
        }
        return MakeResult(false);
    }

    // 7. Normal Stroke Mode & Mixed Chinese-English Input
    if (ev.vk == VK_SPACE) {
        if (!raw_input_.empty()) {
            if (test_only) return MakeResult(true);
            if (pure_zh) {
                // Pure 中 mode: NEVER select a candidate on Space — preserve uncommitted strokes & output a space!
                last_context_kind_ = ContextKind::English;
                return MakeResult(true, " ");
            }
            // Mixed 混 mode: Space outputs English prefix + space (never selects a Chinese candidate)
            std::string out = GetEnglishPrefix();
            out.push_back(' ');
            ClearComposingOnly();
            ResetEngWordBuffer();
            prev_typed_char_.clear();
            last_context_kind_ = ContextKind::English;
            return MakeResult(true, out);
        }
        if (!test_only) {
            ResetEngWordBuffer();
            last_context_kind_ = ContextKind::English;
        }
        return MakeResult(false);
    }

    if (ev.vk == VK_RETURN || ev.vk == VK_TAB) {
        if (!raw_input_.empty()) {
            if (test_only) return MakeResult(true);
            if (pure_zh) {
                if (!active_cands_.empty()) {
                    return SelectSlot(1);
                }
                ClearComposingOnly();
                ResetEngWordBuffer();
                return MakeResult(true);
            }
            std::string out = GetEnglishPrefix();
            ClearComposingOnly();
            ResetEngWordBuffer();
            prev_typed_char_.clear();
            last_context_kind_ = ContextKind::English;
            return MakeResult(true, out);
        }
        if (!test_only) {
            ResetEngWordBuffer();
            last_context_kind_ = (ev.vk == VK_RETURN) ? ContextKind::Unknown : ContextKind::English;
        }
        return MakeResult(false);
    }

    if (raw_letter != 0) {
        bool is_stroke_uio = (cfg_.stroke_layout == "uiojkl") && !ev.shift && IsStrokeChar(lower_letter);
        if (is_stroke_uio) {
            if (test_only) return MakeResult(true);
            if (mode_ == Mode::EngTypo) {
                // Keep eng_word_buf_ intact in Mixed mode in case these strokes continue an English word
                ClearEngTypoOnly();
            }
            current_page_ = 0;
            page_stack_.clear();
            raw_input_.push_back(raw_letter);
            mode_ = Mode::Stroke;
            RebuildCandidates();
            return MakeResult(true);
        } else {
            if (pure_zh) {
                // Pure Chinese (中) mode: block all non-stroke English letters silently!
                return MakeResult(true);
            }
            // Mixed (混) mode: non-stroke English letter (or Shift+letter) commits pending prefix + letter!
            if (!raw_input_.empty()) {
                if (test_only) return MakeResult(true);
                std::string out = GetEnglishPrefix();
                out.push_back(raw_letter);
                ClearComposingOnly();
                ResetEngWordBuffer();
                prev_typed_char_.clear();
                last_context_kind_ = ContextKind::English;
                return MakeResult(true, out);
            } else {
                // Idle + non-stroke letter in 混 mode: pass through natively (English QuickType is 英 mode only).
                if (!test_only) {
                    prev_typed_char_.clear();
                    last_context_kind_ = ContextKind::English;
                }
                return MakeResult(false);
            }
        }
    }

    // Any other key (e.g. number when no menu open, arrows) while composing strokes
    if (!raw_input_.empty() && ev.ch >= 32 && ev.ch < 127) {
        if (test_only) return MakeResult(true);
        if (pure_zh) {
            // Never leak raw stroke letters as English in pure 中 mode
            return MakeResult(true);
        }
        std::string out = GetEnglishPrefix();
        out.push_back(ev.ch);
        ClearComposingOnly();
        ResetEngWordBuffer();
        prev_typed_char_.clear();
        last_context_kind_ = ContextKind::English;
        return MakeResult(true, out);
    }

    return MakeResult(false);
}

} // namespace ks
