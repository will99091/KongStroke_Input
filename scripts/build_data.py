#!/usr/bin/env python3
"""
Builds kongstroke.dat (KS01 memory-mappable binary dictionary & data file)
from workspace/g6code.dict.yaml and workspace/rime.lua.
"""
import json
import os
import struct
import subprocess
import sys
from collections import defaultdict

DICT_PATH = "data/g6code.dict.yaml"
LUA_PATH = "data/rime.lua"
OUT_PATH = "assets/kongstroke.dat"


def extract_lua_tables():
    """Use lua5.4 to accurately extract assoc_blobs, rad_blobs, rad_triggers, bound_radicals."""
    # Read rime.lua up to line ~365 (before runtime state), expose local tables cleanly
    lua_src = open(LUA_PATH, "r", encoding="utf-8").read()
    # Find end of bound_radicals
    marker = "local cached_stroke_cands"
    idx = lua_src.find(marker)
    assert idx > 0, "Could not locate marker in rime.lua"
    header_lua = lua_src[:idx]

    dumper = header_lua + r"""
local function write_kv_file(path, fn)
  local f = assert(io.open(path, "wb"))
  fn(f)
  f:close()
end

-- 1. Dump assoc_blobs
write_kv_file("/tmp/ks_assoc.txt", function(f)
  for _, blob in ipairs(assoc_blobs) do
    f:write(blob)
    if string.sub(blob, -1) ~= "\n" then f:write("\n") end
  end
end)

-- 2. Dump rad_blobs
write_kv_file("/tmp/ks_rad_blobs.txt", function(f)
  for _, blob in ipairs(rad_blobs) do
    f:write(blob)
    if string.sub(blob, -1) ~= "\n" then f:write("\n") end
  end
end)

-- 3. Dump rad_triggers
write_kv_file("/tmp/ks_rad_triggers.txt", function(f)
  for code, rlist in pairs(rad_triggers) do
    for _, r in ipairs(rlist) do
      local is_b = (bound_radicals and bound_radicals[r.char]) and "1" or "0"
      f:write(code .. "\t" .. r.char .. "\t" .. r.name .. "\t" .. is_b .. "\n")
    end
  end
end)
"""
    tmp_lua = "/tmp/ks_dump_tables.lua"
    with open(tmp_lua, "w", encoding="utf-8") as f:
        f.write(dumper)
    subprocess.run(["lua5.4", tmp_lua], check=True)
    os.remove(tmp_lua)


class StringPool:
    def __init__(self):
        self.buf = bytearray(b"\x00")  # offset 0 = empty string ""
        self.map = {"": 0}

    def add(self, s: str) -> int:
        if s in self.map:
            return self.map[s]
        off = len(self.buf)
        b = s.encode("utf-8")
        self.buf.extend(b)
        self.buf.append(0)
        self.map[s] = off
        return off


def main():
    os.makedirs(os.path.dirname(OUT_PATH), exist_ok=True)
    print("[1/4] Extracting Lua tables (assoc_blobs, rad_blobs, rad_triggers)...")
    extract_lua_tables()

    pool = StringPool()

    # --- 1. Parse g6code.dict.yaml ---
    print("[2/4] Parsing g6code.dict.yaml...")
    code_entries = defaultdict(dict)  # code -> { char: best_weight }
    in_body = False
    raw_lines = 0
    with open(DICT_PATH, "r", encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\r\n")
            if not in_body:
                if line == "...":
                    in_body = True
                continue
            if not line or line.startswith("#"):
                continue
            parts = line.split("\t")
            if len(parts) < 2:
                continue
            ch = parts[0]
            code = parts[1]
            weight = int(parts[2]) if len(parts) >= 3 and parts[2].lstrip("-").isdigit() else 1
            if not ch or not code:
                continue
            raw_lines += 1
            cur = code_entries[code].get(ch)
            if cur is None or weight > cur:
                code_entries[code][ch] = weight

    sorted_codes = sorted(code_entries.keys())
    dict_codes_packed = bytearray()
    dict_ents_packed = bytearray()
    ent_cursor = 0
    unique_chars = set()
    for code in sorted_codes:
        items = sorted(code_entries[code].items(), key=lambda kv: (-kv[1], kv[0]))
        c_off = pool.add(code)
        dict_codes_packed.extend(struct.pack("<III", c_off, ent_cursor, len(items)))
        for ch, w in items:
            unique_chars.add(ch)
            t_off = pool.add(ch)
            # Clamp weight to int32
            w32 = max(-2147483647, min(2147483647, w))
            dict_ents_packed.extend(struct.pack("<Ii", t_off, w32))
            ent_cursor += 1
    print(f"  -> {raw_lines:,} dict lines, {len(sorted_codes):,} unique codes, {ent_cursor:,} entries, {len(unique_chars):,} unique chars")

    # --- 2. Parse associations ---
    print("[3/4] Packing HK associations & radical tables...")
    assoc_map = {}
    with open("/tmp/ks_assoc.txt", "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or ":" not in line:
                continue
            ch, vals = line.split(":", 1)
            if ch and vals and ch not in assoc_map:
                items = [v for v in vals.split("|") if v]
                if items:
                    assoc_map[ch] = items

    assoc_keys_packed = bytearray()
    assoc_vals_packed = bytearray()
    av_cursor = 0
    for ch in sorted(assoc_map.keys(), key=lambda s: s.encode("utf-8")):
        items = assoc_map[ch]
        ch_off = pool.add(ch)
        assoc_keys_packed.extend(struct.pack("<III", ch_off, av_cursor, len(items)))
        for w in items:
            assoc_vals_packed.extend(struct.pack("<I", pool.add(w)))
            av_cursor += 1
    print(f"  -> {len(assoc_map):,} association triggers, {av_cursor:,} association items")

    # --- 3. Parse rad_triggers ---
    rad_trig_map = defaultdict(list)
    with open("/tmp/ks_rad_triggers.txt", "r", encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\r\n")
            if not line:
                continue
            code, rch, rname, is_b = line.split("\t")
            rad_trig_map[code].append((rch, rname, int(is_b)))

    rad_trig_keys_packed = bytearray()
    rad_trig_vals_packed = bytearray()
    rt_cursor = 0
    for code in sorted(rad_trig_map.keys()):
        items = rad_trig_map[code]
        rad_trig_keys_packed.extend(struct.pack("<III", pool.add(code), rt_cursor, len(items)))
        for rch, rname, is_b in items:
            rad_trig_vals_packed.extend(struct.pack("<III", pool.add(rch), pool.add(rname), is_b))
            rt_cursor += 1
    print(f"  -> {len(rad_trig_map):,} radical trigger codes, {rt_cursor:,} trigger items")

    # --- 4. Parse rad_blobs ---
    rad_mem_map = {}
    with open("/tmp/ks_rad_blobs.txt", "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or ":" not in line:
                continue
            rad_ch, raw = line.split(":", 1)
            if not rad_ch or not raw or rad_ch in rad_mem_map:
                continue
            parsed = []
            rank = 0
            for item in raw.split("|"):
                if not item:
                    continue
                ch = item[0]
                rest = item[1:]
                codes = [c for c in rest.split(",") if c]
                rank += 1
                parsed.append((ch, rank, codes))
            if parsed:
                rad_mem_map[rad_ch] = parsed

    rad_mem_keys_packed = bytearray()
    rad_mem_ents_packed = bytearray()
    rad_mem_codes_packed = bytearray()
    rm_ent_cursor = 0
    rm_code_cursor = 0
    for rad_ch in sorted(rad_mem_map.keys(), key=lambda s: s.encode("utf-8")):
        entries = rad_mem_map[rad_ch]
        rad_mem_keys_packed.extend(struct.pack("<III", pool.add(rad_ch), rm_ent_cursor, len(entries)))
        for ch, rank, codes in entries:
            rad_mem_ents_packed.extend(struct.pack("<IIII", pool.add(ch), rank, rm_code_cursor, len(codes)))
            for c in codes:
                rad_mem_codes_packed.extend(struct.pack("<I", pool.add(c)))
                rm_code_cursor += 1
            rm_ent_cursor += 1
    print(f"  -> {len(rad_mem_map):,} radical tables, {rm_ent_cursor:,} radical-char entries, {rm_code_cursor:,} remainder codes")

    # --- 5. Build offline English dictionary + frequency ranks (for 英 & 混 typo suggestions) ---
    print("[4/5] Building offline English dictionary from Hunspell + HK/UK & everyday frequency list...")
    import re

    # High-frequency everyday + HK/tech English words (ordered roughly by frequency)
    TOP_COMMON_WORDS = (
        "the be to of and a in that have i it for not on with he as you do at this but his by from "
        "they we say her she or an will my one all would there their what so up out if about who get "
        "which go me when make can like time no just him know take people into year your good some "
        "could them see other than then now look only come its over think also back after use two how "
        "our work first well way even new want because any these give day most us is are was were been "
        "being has had did does doing done am very much more many such here where why while still "
        "should must might may need feel seem keep let begin help talk turn start show hear play run "
        "move live believe hold bring happen write provide sit stand lose pay meet include continue "
        "set learn change lead understand watch follow stop create speak read allow add spend grow "
        "open walk win offer remember love consider appear buy wait serve die send expect build stay "
        "fall cut reach kill remain suggest raise pass sell require report decide pull return explain "
        "hope develop carry break receive agree support hit produce eat cover catch draw choose cause "
        "point listen realize place close involve increase seek deal fight throw fill represent focus "
        "drop plan push reduce note enter share rise save protect occur accept determine prepare argue "
        "recognize indicate wonder maintain suffer avoid imagine finish pick check test fix install "
        "uninstall reinstall download upload update upgrade delete remove rename copy paste undo redo "
        "search find replace select click press type typing typo typos switch toggle cycle press shift "
        "enter space escape tab backspace cursor mouse keyboard screen display window windows taskbar "
        "desktop folder file files setting settings option options mode modes theme dark light color "
        "colour accent font size scale zoom dpi resolution monitor laptop computer phone tablet app "
        "apps software program programme system version standalone native default custom auto automatic "
        "manual enable disable active passive memory history suggestion suggestions suggest correct "
        "correction spelling spell dictionary word words letter letters character characters number "
        "numbers symbol symbols punctuation full half width chinese english cantonese hong kong hk "
        "today tomorrow yesterday morning afternoon evening night week weekend month always never "
        "often sometimes usually already yet soon later early late fast slow quick easy hard simple "
        "clear clean nice great awesome thanks thank please sorry hello hi hey bye goodbye welcome "
        "okay ok sure yes yeah right wrong true false same different another every each both either "
        "neither between among through during before around under above below inside outside near "
        "far left right top bottom center centre middle front side corner edge line page list menu "
        "button card panel box bar icon logo image photo picture video audio music sound volume "
        "network wifi internet online offline browser chrome edge firefox safari google gmail drive "
        "youtube whatsapp wechat telegram discord github email message chat reply send forward link "
        "url web website page login logout account user username password profile security warning "
        "error issue problem bug fix patch release beta alpha final function feature support work "
        "working works worked trying tried using used making made going went gone coming came "
        "getting got giving gave taking took seeing saw looking looked finding found thinking "
        "thought telling told asking asked calling called feeling felt leaving left putting put "
        "meaning meant keeping kept letting began begun running ran moving moved living lived "
        "writing wrote written reading read speaking spoke spoken buying bought waiting waited "
        "sending sent building built staying stayed falling fell cutting cut reaching reached "
        "breaking broke broken choosing chose chosen drawing drew drawn eating ate eaten catching "
        "caught knowing knew known growing grew grown holding held bringing brought paying paid "
        "meeting met sitting sat standing stood losing lost winning won hearing heard playing "
        "played starting started showing showed shown stopping stopped opening opened closing "
        "closed changing changed turning turned helping helped talking talked walking walked "
        "watching watched following followed creating created adding added spending spent learning "
        "learned understanding understood remembering remembered loving loved waiting waited "
        "definitely separate occurred weird until friend believe receive achieve piece field "
        "language languages translation translate office word excel powerpoint notepad explorer "
        "document documents folder folders drive disk backup sync cloud server local remote "
        "process thread memory cpu gpu temp temperature battery power sleep restart reboot shutdown "
        "signout signin lock unlock admin administrator permission access control panel manager "
        "favorite favourite behavior behaviour organize organise cancel cancelled traveling travelling "
        "license licence meter metre theater theatre neighbor neighbour honor honour humor humour "
        "labor labour rumor rumour flavor flavour harbor harbour dialog dialogue catalog catalogue "
        "check cheque gray grey tire tyre pajamas pyjamas aluminum aluminium airplane aeroplane "
        "defense defence offense offence practice practise realize realise recognize recognise "
        "apologize apologise customize customise analyze analyse modeling modelling labeling labelling "
        "counseling counselling jewelry jewellery marvelous marvellous skillful skilful fulfill fulfil "
        "enroll enrol installment instalment judgment judgement acknowledgment acknowledgement "
        "actually probably especially necessary available different important interesting information "
        "everything something anything nothing everyone someone anyone everybody somebody anybody nobody "
        "somewhere anywhere nowhere everywhere whatever whenever wherever however although though "
        "enough already almost around behind beside beyond without within across against along towards "
        "experience experiences experienced schedule scheduled restaurant restaurants beautiful business "
        "government environment computer computers hardware software keyboard keyboards mouse monitor "
        "document documents download downloads upload uploads calendar birthday hospital medicine doctor "
        "exercise breakfast lunch dinner coffee tea water milk bread rice noodle noodles chicken beef pork "
        "fish fruit apple orange banana grape strawberry vegetable salad soup cake chocolate ice cream "
        "airport station train subway bus taxi flight ticket hotel room booking reserve reservation "
        "building apartment house home office school university college library museum park beach mountain "
        "weather sunny rainy cloudy windy typhoon storm temperature forecast holiday vacation weekend "
        "shopping store shop market mall supermarket price cost cheap expensive discount sale delivery "
        "shipping package order orders payment credit debit cash bank transfer balance receipt invoice "
        "meeting meetings presentation report reports project projects task tasks deadline schedule "
        "manager director leader colleague colleagues team teammate customer customers client clients "
        "service services quality quantity result results solution solutions problem problems question "
        "questions answer answers explain explanation example examples compare comparison confirm "
        "confirmation cancel cancellation change changes update updates upgrade upgrades install "
        "installed installing uninstall restart reboot connect connected connection disconnect battery "
        "charger cable wireless bluetooth speaker headphone headphones microphone camera photo photos "
        "brightness contrast volume mute unmute notification notifications alarm timer clock stopwatch "
        "history bookmark bookmarks tab tabs window windows sidebar toolbar statusbar scrollbar "
        "dropdown menu popup dialog modal alert banner badge icon avatar button toggle switch slider "
        "input output field form submit reset cancel confirm approve reject allow deny block unblock "
        "public private secret hidden visible active inactive enabled disabled locked unlocked "
        "success successful failed failure error errors warning warnings notice info detail details "
        "summary overview dashboard analytics statistics chart graph table column row cell filter sort "
        "group merge split import export print preview share invite join leave follow unfollow like "
        "unlike comment reply mention react pin unpin archive delete trash restore backup sync "
        "monday tuesday wednesday thursday friday saturday sunday january february march april june "
        "july august september october november december spring summer autumn fall winter "
        "first second third fourth fifth sixth seventh eighth ninth tenth hundred thousand million billion "
        "zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen "
        "sixteen seventeen eighteen nineteen twenty thirty forty fifty sixty seventy eighty ninety "
        "family parents mother father mom mum dad brother sister husband wife son daughter child children "
        "baby friend friends girlfriend boyfriend partner neighbor neighbour people person human "
        "happy sad angry excited tired bored nervous worried scared surprised proud grateful sorry "
        "wonderful amazing fantastic excellent perfect awesome terrible horrible awful weird strange "
        "funny hilarious cute lovely pretty handsome smart clever intelligent wise strong weak healthy "
        "sick hungry thirsty sleepy busy free ready late early fast quick slow loud quiet bright dark "
        "warm cool hot cold wet dry clean dirty fresh sweet sour salty spicy bitter soft hard heavy light "
        "big large huge small tiny little short tall long wide narrow thick thin deep shallow high low "
        "open shut full empty rich poor young old modern ancient classic popular famous common rare "
        "normal usual regular special unique original standard basic advanced professional personal "
        "official formal casual natural artificial real fake honest loyal polite rude kind generous "
        "patient careful careless brave confident shy calm serious playful creative practical useful "
        "helpful convenient comfortable safe dangerous possible impossible likely unlikely certain sure "
        "clear obvious confusing complicated simple direct exact accurate precise correct incorrect "
        "haha hehe lol btw imo tbh fyi asap pdf jpg png gif svg zip exe dll bat api sdk cli gui ui ux "
        "html css js ts cpp py json xml yaml sql http https localhost "
        "popup dropdown hotkey shortcut checkbox scrollbar tooltip autocorrect preedit numpad capslock "
        "screenshot iphone ipad macbook android bluetooth emoji instagram facebook zoom teams slack "
        "notion vscode code coding debug build compile test deploy review fix fixed fixing"
    ).split()

    # Rare/archaic words & apostrophe-free contractions in en_US.dic that collide with common typos/contractions
    TYPO_COLLIDER_EXCLUDE = {
        "langrage",   # archaic naval cannon shot -> collides with typo of "language"
        "calender",   # archaic papermaking machine -> collides with typo of "calendar"
        "cant",       # archaic jargon/tilt -> user means "can't"
        "wont",       # archaic habit -> user means "won't"
        "dont", "didnt", "doesnt", "isnt", "arent", "wasnt", "werent",
        "havent", "hasnt", "hadnt", "wouldnt", "couldnt", "shouldnt", "mustnt", "neednt",
        "thats", "whats", "whos", "wheres", "whens", "hows", "heres", "theres",
        "youre", "youve", "youd", "youll", "theyre", "theyve", "theyd", "theyll",
        "weve", "im", "ive", "hes", "shes", "itll", "itd", "aint", "yall",
        "teh", "adn", "taht", "waht", "recieve", "seperate", "definately", "occured",
        "untill", "wierd", "funtion", "defualt", "bewteen", "corsor", "memery", "unintall",
        "becuase", "tomorow", "tommorrow", "tommorow", "thsi", "tihs", "wrok", "peopel",
        "shoudl", "woudl", "coudl", "jsut", "knwo", "liek", "yuor", "yuo", "keybaord",
        "windwos", "hte", "whcih", "probelm", "anwer", "questoin", "thier", "beleive",
        "freind", "accomodate", "enviroment", "goverment", "resturant", "experiance",
        "beautifull", "comming", "writting", "runing", "stoped",
    }

    pfx_rules = {}
    sfx_rules = {}
    aff_path = "/usr/share/hunspell/en_US.aff"
    dic_path = "/usr/share/hunspell/en_US.dic"
    if os.path.exists(aff_path):
        with open(aff_path, "r", encoding="utf-8", errors="ignore") as f:
            for line in f:
                parts = line.strip().split()
                if len(parts) >= 5 and parts[0] in ("PFX", "SFX") and parts[2] not in ("Y", "N"):
                    kind, flag, strip, add, cond = parts[0], parts[1], parts[2], parts[3], parts[4]
                    if "/" in add:
                        add = add.split("/", 1)[0]
                    if "'" in add:
                        continue
                    if kind == "PFX":
                        pfx_rules.setdefault(flag, []).append((strip, add, re.compile("^" + cond)))
                    else:
                        sfx_rules.setdefault(flag, []).append((strip, add, re.compile(cond + "$")))

    # word -> (rank, flags)
    eng_map = {}

    if os.path.exists(dic_path):
        with open(dic_path, "r", encoding="utf-8", errors="ignore") as f:
            first = True
            for line in f:
                if first:
                    first = False
                    continue
                line = line.strip()
                if not line:
                    continue
                if "/" in line:
                    word, flags = line.split("/", 1)
                else:
                    word, flags = line, ""
                if not word or not word.isascii() or not word.isalpha() or not word.islower():
                    continue
                if len(word) < 2 or len(word) > 22:
                    continue
                if word in TYPO_COLLIDER_EXCLUDE:
                    continue
                # Common core English stems take more Hunspell inflection flags (verbs/nouns/adjs)
                flag_bonus = min(1400, len(flags) * 220)
                len_pen = max(0, len(word) - 5) * 18
                stem_rank = max(220, min(2200, 480 + flag_bonus - len_pen))
                cur = eng_map.get(word)
                if cur is None or stem_rank > cur[0]:
                    eng_map[word] = (stem_rank, 1)
                for fl in flags:
                    if fl in sfx_rules:
                        for strip, add, rx in sfx_rules[fl]:
                            if rx.search(word):
                                w2 = (word[:-len(strip)] if strip != "0" else word) + ("" if add == "0" else add)
                                if w2.isascii() and w2.isalpha() and w2.islower() and 2 <= len(w2) <= 22 and w2 not in TYPO_COLLIDER_EXCLUDE:
                                    inf_rank = max(140, int(stem_rank * 0.78) - max(0, len(w2) - 7) * 10)
                                    c2 = eng_map.get(w2)
                                    if c2 is None or inf_rank > c2[0]:
                                        eng_map[w2] = (inf_rank, 1)
                    if fl in pfx_rules:
                        for strip, add, rx in pfx_rules[fl]:
                            if rx.search(word):
                                w2 = ("" if add == "0" else add) + (word[len(strip):] if strip != "0" else word)
                                if w2.isascii() and w2.isalpha() and w2.islower() and 2 <= len(w2) <= 22 and w2 not in TYPO_COLLIDER_EXCLUDE:
                                    inf_rank = max(130, int(stem_rank * 0.68) - max(0, len(w2) - 7) * 10)
                                    c2 = eng_map.get(w2)
                                    if c2 is None or inf_rank > c2[0]:
                                        eng_map[w2] = (inf_rank, 1)

    # Apply top everyday + HK/UK + tech words with high frequency ranks (12000 down to 3200)
    seen_top = set()
    ordered_top = []
    for w in TOP_COMMON_WORDS:
        wl = w.lower()
        if wl.isascii() and wl.isalpha() and len(wl) >= 2 and wl not in TYPO_COLLIDER_EXCLUDE and wl not in seen_top:
            seen_top.add(wl)
            ordered_top.append(wl)

    total_top = len(ordered_top)
    for idx, w in enumerate(ordered_top):
        r = 12000 - int((idx / max(1, total_top)) * 8800)
        cur = eng_map.get(w)
        if cur is None or r > cur[0]:
            eng_map[w] = (r, 1)

    sorted_eng = sorted(eng_map.keys())

    # --- Build crisp HK Traditional Chinese glosses for all English words (ECDICT + OpenCC s2hk + HK overrides) ---
    print("  -> Loading HK Traditional Chinese glosses from ECDICT + OpenCC s2hk...")
    HK_ZH_OVERRIDES = {
        "the": "這／那", "and": "和／與", "for": "為了／給", "with": "與／用", "from": "從",
        "about": "關於", "between": "之間", "through": "透過", "because": "因為", "before": "之前",
        "after": "之後", "without": "沒有", "during": "期間", "should": "應該", "would": "將會",
        "could": "可以", "might": "可能", "must": "必須", "need": "需要", "want": "想要",
        "like": "喜歡／像", "love": "愛", "know": "知道", "think": "認為／想", "make": "製作",
        "take": "拿／取", "give": "給予", "find": "尋找", "use": "使用", "work": "工作",
        "call": "致電／呼叫", "try": "嘗試", "ask": "詢問", "help": "幫助", "show": "顯示",
        "move": "移動", "live": "生活／直播", "believe": "相信", "hold": "保持", "bring": "帶來",
        "happen": "發生", "write": "寫", "provide": "提供", "sit": "坐", "stand": "站",
        "lose": "失去", "pay": "付款", "meet": "見面", "include": "包括", "continue": "繼續",
        "set": "設定", "learn": "學習", "change": "更改", "lead": "帶領", "understand": "明白",
        "watch": "觀看", "follow": "跟隨", "stop": "停止", "create": "建立", "speak": "說話",
        "read": "閱讀", "allow": "允許", "add": "新增", "spend": "花費", "grow": "成長",
        "open": "開啟", "walk": "步行", "win": "贏", "offer": "提供", "remember": "記住",
        "consider": "考慮", "appear": "出現", "buy": "購買", "wait": "等待", "serve": "服務",
        "send": "傳送", "expect": "預期", "build": "建置", "stay": "停留", "fall": "跌落",
        "cut": "剪下", "reach": "到達", "remain": "保持", "suggest": "建議", "raise": "提高",
        "pass": "通過", "sell": "出售", "require": "要求", "report": "報告", "decide": "決定",
        "pull": "拉", "return": "返回", "explain": "解釋", "hope": "希望", "develop": "開發",
        "carry": "攜帶", "break": "打破", "receive": "收到／接收", "agree": "同意", "support": "支援",
        "hit": "點擊／擊中", "produce": "產生", "eat": "吃", "cover": "覆蓋", "catch": "捕捉",
        "draw": "繪畫", "choose": "選擇", "check": "檢查", "fix": "修復", "test": "測試",
        "launch": "啟動／發射", "launched": "已啟動", "launching": "啟動中", "launcher": "啟動器",
        "lunch": "午餐", "lurch": "傾斜／搖晃", "larch": "落葉松",
        "default": "預設", "defaults": "預設值", "function": "功能／函數", "functions": "功能／函數",
        "download": "下載", "downloaded": "已下載", "downloading": "下載中",
        "upload": "上傳", "uploaded": "已上傳", "uploading": "上傳中",
        "install": "安裝", "installed": "已安裝", "installing": "安裝中", "installer": "安裝程式",
        "uninstall": "解除安裝", "update": "更新", "updated": "已更新", "updating": "更新中",
        "upgrade": "升級", "delete": "刪除", "remove": "移除", "cancel": "取消", "clear": "清除",
        "reset": "重設", "refresh": "重新整理", "reload": "重新載入", "restart": "重新啟動",
        "reboot": "重開機", "shutdown": "關機", "login": "登入", "logout": "登出",
        "window": "視窗／窗戶", "windows": "視窗系統", "screen": "螢幕", "display": "顯示器",
        "desktop": "桌面", "taskbar": "工作列", "cursor": "游標", "mouse": "滑鼠",
        "keyboard": "鍵盤", "touchpad": "觸控板", "monitor": "顯示器", "laptop": "手提電腦",
        "computer": "電腦", "phone": "電話", "mobile": "手機", "tablet": "平板電腦",
        "memory": "記憶／記憶體", "storage": "儲存空間", "file": "檔案", "files": "檔案",
        "folder": "資料夾", "folders": "資料夾", "document": "文件", "documents": "文件",
        "image": "圖片", "photo": "相片", "video": "影片", "audio": "音訊", "music": "音樂",
        "setting": "設定", "settings": "設定", "option": "選項", "options": "選項",
        "menu": "選單", "button": "按鈕", "icon": "圖示", "theme": "主題", "dark": "深色",
        "light": "淺色", "font": "字體", "text": "文字", "word": "單字／詞", "words": "單字",
        "letter": "字母／信件", "letters": "字母", "number": "數字／號碼", "symbol": "符號",
        "space": "空白／空間", "enter": "確認／進入", "shift": "切換", "tab": "標籤／縮排",
        "escape": "退出", "backspace": "退格", "mode": "模式", "auto": "自動", "manual": "手動",
        "search": "搜尋", "browser": "瀏覽器", "website": "網站", "page": "頁面", "link": "連結",
        "email": "電郵", "message": "訊息", "chat": "聊天", "reply": "回覆", "share": "分享",
        "copy": "複製", "paste": "貼上", "undo": "復原", "redo": "重做", "save": "儲存",
        "close": "關閉", "start": "開始", "exit": "離開", "back": "返回", "next": "下一個",
        "previous": "上一個", "click": "點擊", "select": "選擇", "type": "輸入／類型",
        "input": "輸入", "output": "輸出", "language": "語言", "english": "英文", "chinese": "中文",
        "cantonese": "廣東話", "translation": "翻譯", "translate": "翻譯", "dictionary": "詞典",
        "spell": "拼字", "spelling": "拼字", "typo": "打錯字", "correct": "正確／修正",
        "suggestion": "建議", "suggestions": "建議", "predict": "預測", "complete": "完成",
        "software": "軟件", "hardware": "硬件", "program": "程式", "app": "應用程式",
        "application": "應用程式", "system": "系統", "version": "版本", "server": "伺服器",
        "network": "網絡", "internet": "互聯網", "wifi": "無線網絡", "cloud": "雲端",
        "data": "資料／數據", "database": "資料庫", "code": "程式碼", "error": "錯誤",
        "bug": "錯誤／漏洞", "issue": "問題", "problem": "問題", "solution": "解決方案",
        "account": "帳戶", "password": "密碼", "user": "用戶", "profile": "個人檔案",
        "security": "安全", "privacy": "私隱", "permission": "權限", "admin": "管理員",
        "hello": "你好", "hi": "嗨", "hey": "喂／嗨", "bye": "再見", "goodbye": "再見",
        "thanks": "多謝", "thank": "感謝", "sorry": "對不起", "please": "請", "welcome": "歡迎",
        "yes": "是", "no": "否／不", "ok": "好／沒問題", "okay": "好／沒問題", "sure": "當然",
        "good": "好", "great": "很好", "nice": "不錯", "best": "最好", "better": "更好",
        "bad": "壞／差", "fine": "可以／好", "happy": "開心", "sad": "傷心", "busy": "忙碌",
        "free": "免費／空閒", "ready": "準備好", "done": "完成", "fast": "快", "slow": "慢",
        "new": "新", "old": "舊", "big": "大", "small": "小", "high": "高", "low": "低",
        "true": "真／正確", "false": "假／錯誤", "right": "右／正確", "left": "左",
        "today": "今日", "tomorrow": "明天", "yesterday": "昨日", "tonight": "今晚",
        "morning": "早上", "afternoon": "下午", "evening": "傍晚", "night": "夜晚",
        "time": "時間", "date": "日期", "day": "日／天", "week": "星期", "month": "月份",
        "year": "年份", "hour": "小時", "minute": "分鐘", "second": "秒／第二",
        "home": "家／主頁", "office": "辦公室", "company": "公司", "school": "學校",
        "friend": "朋友", "family": "家庭", "people": "人們", "person": "人", "name": "名字",
        "money": "金錢", "price": "價錢", "cost": "費用", "order": "訂單", "delivery": "送貨",
        "food": "食物", "water": "水", "coffee": "咖啡", "tea": "茶", "dinner": "晚餐",
        "breakfast": "早餐", "apple": "蘋果", "color": "顏色", "colour": "顏色",
        "hotel": "酒店", "flight": "航班", "train": "火車", "bus": "巴士", "taxi": "的士",
        "car": "汽車", "book": "書／預訂", "shop": "商店", "store": "商店", "market": "市場",
        "world": "世界", "country": "國家", "city": "城市", "hong": "香港", "kong": "香港",
        "youtube": "影片網站", "iphone": "蘋果手機", "ipad": "蘋果平板", "imac": "蘋果電腦",
        "whatsapp": "通訊軟件", "github": "代碼平台", "google": "谷歌", "microsoft": "微軟",
        "chrome": "瀏覽器", "android": "安卓", "macos": "蘋果系統", "ios": "蘋果系統",
    }

    ecdict_zh = {}
    ecdict_db = "/tmp/ecdict/stardict.db"
    if os.path.exists(ecdict_db):
        import sqlite3, subprocess
        pos_re = re.compile(r"^(?:[a-z]{1,5}\.|\[[^\]]+\]|<[^>]+>|\([^)]*\)|（[^）]*）|\s)+")
        paren_re = re.compile(r"（[^）]*）|\([^)]*\)|\[[^\]]*\]|<[^>]*>|〈[^〉]*〉")

        def clean_gloss(raw):
            if not raw:
                return ""
            lines = [ln.strip() for ln in raw.replace("\\n", "\n").splitlines() if ln.strip()]
            pieces = []
            for ln in lines:
                s = pos_re.sub("", ln).strip()
                s = paren_re.sub("", s).strip()
                s = re.sub(r"^[=＝]\s*[A-Za-z\s\x27\-]+", "", s).strip()
                for part in re.split(r"[,，;；、]+", s):
                    part = part.strip(" .。:：~～-—")
                    if not part or not re.search(r"[\u4e00-\u9fff]", part):
                        continue
                    if len(part) > 9:
                        continue
                    if part not in pieces:
                        pieces.append(part)
                    if len(pieces) >= 2:
                        break
                if len(pieces) >= 2:
                    break
            if not pieces:
                for ln in lines:
                    s = paren_re.sub("", pos_re.sub("", ln)).strip()
                    for part in re.split(r"[,，;；、]+", s):
                        part = part.strip(" .。:：~～-—")
                        if re.search(r"[\u4e00-\u9fff]", part):
                            pieces.append(part[:8])
                            break
                    if pieces:
                        break
            out = "／".join(pieces[:2])
            if len(out) > 10 and len(pieces) >= 2:
                out = pieces[0]
            return out

        conn = sqlite3.connect(ecdict_db)
        cur = conn.cursor()
        eng_set = set(sorted_eng)
        raw_exact = {}
        raw_ci = {}
        for w_db, tr_db in cur.execute("SELECT word, translation FROM stardict WHERE translation IS NOT NULL AND translation != ''"):
            if not w_db or not tr_db:
                continue
            if w_db in eng_set:
                if w_db not in raw_exact:
                    g = clean_gloss(tr_db)
                    if g:
                        raw_exact[w_db] = g
            else:
                wl = w_db.lower()
                if wl in eng_set and wl not in raw_exact and wl not in raw_ci:
                    g = clean_gloss(tr_db)
                    if g:
                        raw_ci[wl] = g
        conn.close()

        # Merge exact > ci, then stem fallback for inflections without direct entries
        simp_map = {}
        for w in sorted_eng:
            if w in HK_ZH_OVERRIDES:
                continue
            g = raw_exact.get(w) or raw_ci.get(w)
            if g:
                simp_map[w] = g

        # Stem fallback for inflected forms (e.g. -s, -es, -ies, -ed, -ied, -ing, -er, -est, -ly)
        def lookup_stem(w):
            cands = []
            if len(w) > 4 and w.endswith("ies"): cands.append(w[:-3] + "y")
            if len(w) > 4 and w.endswith("ied"): cands.append(w[:-3] + "y")
            if len(w) > 5 and w.endswith("ing"):
                cands.extend([w[:-3], w[:-3] + "e"])
                if len(w) > 6 and w[-4] == w[-5]: cands.append(w[:-4])
            if len(w) > 4 and w.endswith("ed"):
                cands.extend([w[:-2], w[:-1]])
                if len(w) > 5 and w[-3] == w[-4]: cands.append(w[:-3])
            if len(w) > 4 and w.endswith("es"): cands.extend([w[:-2], w[:-1]])
            if len(w) > 3 and w.endswith("s"): cands.append(w[:-1])
            if len(w) > 4 and w.endswith("ly"): cands.extend([w[:-2], w[:-2] + "e"])
            if len(w) > 4 and w.endswith("er"): cands.extend([w[:-2], w[:-1]])
            if len(w) > 5 and w.endswith("est"): cands.extend([w[:-3], w[:-2]])
            for st in cands:
                if st in HK_ZH_OVERRIDES:
                    return HK_ZH_OVERRIDES[st]
                if st in simp_map:
                    return simp_map[st]
            return ""

        to_convert_keys = list(simp_map.keys())
        to_convert_vals = [simp_map[k] for k in to_convert_keys]
        if to_convert_vals:
            joined = "\n".join(to_convert_vals)
            hk_lines = subprocess.check_output(
                ["opencc", "-c", "s2hk.json"], input=joined.encode("utf-8")
            ).decode("utf-8").splitlines()
            assert len(hk_lines) == len(to_convert_keys)
            for k, hk_g in zip(to_convert_keys, hk_lines):
                ecdict_zh[k] = hk_g.strip()

        for w in sorted_eng:
            if w in HK_ZH_OVERRIDES:
                ecdict_zh[w] = HK_ZH_OVERRIDES[w]
            elif w not in ecdict_zh:
                st_g = lookup_stem(w)
                if st_g:
                    # st_g might already be in HK_ZH_OVERRIDES or still in simp_map
                    ecdict_zh[w] = ecdict_zh.get(st_g, st_g)
        # Convert any remaining simplified stem fallbacks to HK Traditional
        rem_keys = [w for w in sorted_eng if w not in HK_ZH_OVERRIDES and w in ecdict_zh and w not in simp_map]
        if rem_keys:
            rem_joined = "\n".join(ecdict_zh[k] for k in rem_keys)
            rem_hk = subprocess.check_output(
                ["opencc", "-c", "s2hk.json"], input=rem_joined.encode("utf-8")
            ).decode("utf-8").splitlines()
            for k, hk_g in zip(rem_keys, rem_hk):
                ecdict_zh[k] = hk_g.strip()
    else:
        ecdict_zh.update(HK_ZH_OVERRIDES)

    eng_words_packed = bytearray()
    with_zh_count = 0
    for w in sorted_eng:
        r, fl = eng_map[w]
        w_off = pool.add(w)
        zh = ecdict_zh.get(w, "")
        zh_off = pool.add(zh) if zh else 0
        if zh:
            with_zh_count += 1
        eng_words_packed.extend(struct.pack("<IIHH", w_off, zh_off, min(65535, r), fl))
    print(f"  -> {len(sorted_eng):,} English words packed ({with_zh_count:,} with HK Traditional Chinese glosses, {with_zh_count*100.0/max(1,len(sorted_eng)):.1f}%)")

    # --- Write binary KS01 v3 file (4-byte aligned sections) ---
    print("[5/5] Writing kongstroke.dat...")
    # Pad string pool to 4-byte boundary
    while len(pool.buf) % 4 != 0:
        pool.buf.append(0)

    header_size = 4 + 23 * 4  # 96 bytes (KS01 v3 with eng_words_off + eng_word_count, KSEngWord=12 bytes incl. zh_off)
    off = header_size

    str_pool_off = off; off += len(pool.buf)
    dict_codes_off = off; off += len(dict_codes_packed)
    dict_ents_off = off; off += len(dict_ents_packed)
    assoc_keys_off = off; off += len(assoc_keys_packed)
    assoc_vals_off = off; off += len(assoc_vals_packed)
    rad_trig_keys_off = off; off += len(rad_trig_keys_packed)
    rad_trig_vals_off = off; off += len(rad_trig_vals_packed)
    rad_mem_keys_off = off; off += len(rad_mem_keys_packed)
    rad_mem_ents_off = off; off += len(rad_mem_ents_packed)
    rad_mem_codes_off = off; off += len(rad_mem_codes_packed)
    eng_words_off = off; off += len(eng_words_packed)

    header = struct.pack(
        "<4s23I",
        b"KS01",
        3,
        str_pool_off, len(pool.buf),
        dict_codes_off, len(sorted_codes),
        dict_ents_off, ent_cursor,
        assoc_keys_off, len(assoc_map),
        assoc_vals_off, av_cursor,
        rad_trig_keys_off, len(rad_trig_map),
        rad_trig_vals_off, rt_cursor,
        rad_mem_keys_off, len(rad_mem_map),
        rad_mem_ents_off, rm_ent_cursor,
        rad_mem_codes_off, rm_code_cursor,
        eng_words_off, len(sorted_eng),
    )
    assert len(header) == header_size

    with open(OUT_PATH, "wb") as out:
        out.write(header)
        out.write(pool.buf)
        out.write(dict_codes_packed)
        out.write(dict_ents_packed)
        out.write(assoc_keys_packed)
        out.write(assoc_vals_packed)
        out.write(rad_trig_keys_packed)
        out.write(rad_trig_vals_packed)
        out.write(rad_mem_keys_packed)
        out.write(rad_mem_ents_packed)
        out.write(rad_mem_codes_packed)
        out.write(eng_words_packed)

    sz = os.path.getsize(OUT_PATH)
    print(f"[OK] Wrote {OUT_PATH} ({sz / (1024*1024):.2f} MB, {sz:,} bytes)")

    for p in ("/tmp/ks_assoc.txt", "/tmp/ks_rad_blobs.txt", "/tmp/ks_rad_triggers.txt"):
        if os.path.exists(p):
            os.remove(p)


if __name__ == "__main__":
    main()
