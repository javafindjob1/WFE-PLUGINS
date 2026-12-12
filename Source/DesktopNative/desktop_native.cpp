// desktop_native.cpp -- small native Win32 desktop viewer for ddh SQLite.
//
// This is the standalone native edition (War3DeathSettlement.Native.exe).
// It links SQLite statically and uses only Win32 common controls, so it does
// not depend on .NET or WebView2. ASCII comments only.

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>
#include <cwctype>
#include <cwchar>
#include <initializer_list>
#include <string>
#include <vector>
#include <algorithm>
#include <map>
#include <filesystem>

#include "sqlite3.h"
#include "native_i18n.h"
#include "schema_comments.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

namespace {

COLORREF C_BG = RGB(243, 243, 243);
COLORREF C_PANEL = RGB(249, 249, 249);
COLORREF C_GRID = RGB(255, 255, 255);
COLORREF C_ALT = RGB(248, 248, 248);
COLORREF C_LINE = RGB(205, 205, 205);
COLORREF C_GOLD = RGB(0, 120, 212);
COLORREF C_TEXT = RGB(32, 32, 32);
COLORREF C_MUTED = RGB(96, 96, 96);
COLORREF C_SEL = RGB(229, 241, 251);
// Selected row background of the frozen tables. Matches the Explorer theme's
// focused-row highlight so the custom-painted frozen half and the scrolling
// half look identical.
COLORREF C_ROW_SEL = RGB(204, 232, 255);
COLORREF C_EDIT = RGB(255, 255, 255);

enum ControlId {
    ID_NAV_SETTLE = 100,
    ID_NAV_EVENT,
    ID_NAV_UNIT,
    ID_SEARCH,
    ID_REFRESH,
    ID_HISTORY,
    ID_LIVE,
    ID_PREV,
    ID_NEXT,
    ID_TOP_HISTORY,
    ID_TOP_LOG,
    ID_TOP_SETTINGS,
    ID_WIN_MIN,
    ID_WIN_MAX,
    ID_WIN_CLOSE,
    ID_HIST_CLOSE,
    ID_SET_CLOSE,
    ID_SET_SAVE,
    ID_SET_OK,
    ID_SET_CANCEL,
    ID_SET_APPLY,
    ID_SET_LANG,
    ID_SET_SKIN,
    ID_SET_SUMMARY,
    ID_SET_NAME,
    ID_SET_AVATAR,
    ID_SET_NAME_PLAYER,
    ID_SET_NAME_HERO,
    ID_SET_AVATAR_2D,
    ID_SET_AVATAR_3D,
    ID_SET_DEBUG,
    ID_SET_DEBLOG,
    ID_SET_SELFTEST,
    ID_SET_PANEL,
    ID_SET_MAP,
    ID_SET_HOOK,
    ID_SET_PROBE,
    ID_SET_HK_TILDE,
    ID_SET_HK_RECORD,
    ID_SET_HK_CANCEL,
    ID_SET_HK_QUERY,
    ID_SET_HK_SELFTEST,
    ID_SET_RESTORE,
};

const UINT_PTR TIMER_REFRESH = 1;
const UINT_PTR TIMER_SEARCH = 2;
const UINT_PTR TIMER_HOTCELL = 0x7F01;
const UINT kSearchDelayMs = 400;
const UINT WM_CLEAR_EVENT_FILTER = WM_APP + 0x51;

HWND g_main = nullptr;
HINSTANCE g_instance = nullptr;
UINT g_dpi = 96;
int g_tab = 0;
int g_settlePage = 0;
int g_eventPage = 0;
int g_settleTotal = 0;
int g_eventTotal = 0;
bool g_busy = false;
std::wstring g_query;
std::wstring g_session;
std::wstring g_activeSession;
std::wstring g_lastDataKey;

struct EventFilter {
    bool active = false;
    // Death-settlement drill-down filters a single unit instance by address;
    // Ctrl+click in the event list filters by type code + illusion instead.
    bool byAddress = false;
    unsigned address = 0;
    std::wstring code;
    bool illusion = false;
    std::wstring label;
};
EventFilter g_victimFilter;
EventFilter g_sourceFilter;
int g_hotEventItem = -1;
int g_hotEventSub = -1;
HWND g_hotEventList = nullptr;
bool g_eventPaneTracking[2] = { false, false };
bool g_syncingSelection = false;
bool g_syncingPaneScroll = false;

HWND g_title = nullptr;
HWND g_status = nullptr;
HWND g_meta = nullptr;
HWND g_search = nullptr;
HWND g_searchHost = nullptr;
bool g_searchFocused = false;
HWND g_refresh = nullptr;
HWND g_history = nullptr;
HWND g_live = nullptr;
HWND g_nav[3] = { nullptr, nullptr, nullptr };
HWND g_lists[3] = { nullptr, nullptr, nullptr };
// Frozen first-two-column panes for the settlement and event tabs.
HWND g_frozen[2] = { nullptr, nullptr };
// One shared horizontal scrollbar per frozen table, spanning the full width.
HWND g_hbar[2] = { nullptr, nullptr };
// Invisible 2px seam covers that copy the adjacent row background.
HWND g_seam[2] = { nullptr, nullptr };
HWND g_pageLabel = nullptr;
HWND g_prev = nullptr;
HWND g_next = nullptr;
HWND g_detail = nullptr;
HWND g_brandSub = nullptr;
HWND g_topHistory = nullptr;
HWND g_topLog = nullptr;
HWND g_topSettings = nullptr;
HWND g_winMin = nullptr;
HWND g_winMax = nullptr;
HWND g_winClose = nullptr;
HWND g_statusBar = nullptr;
HICON g_appIcon = nullptr;
bool g_histOpen = false;
HWND g_histDrawer = nullptr;
HWND g_histList = nullptr;
HWND g_settingsDrawer = nullptr;
struct SettingsTextBinding {
    HWND wnd;
    const wchar_t* key;
};
std::vector<SettingsTextBinding> g_settingsBindings;
HWND g_setLang = nullptr;
HWND g_setSkin = nullptr;
HWND g_setSummary = nullptr;
HWND g_setName = nullptr;
HWND g_setAvatar = nullptr;
HWND g_setNamePlayer = nullptr;
HWND g_setNameHero = nullptr;
HWND g_setAvatar2D = nullptr;
HWND g_setAvatar3D = nullptr;
HWND g_setDebug = nullptr;
HWND g_setDebugLog = nullptr;
HWND g_setSelftest = nullptr;
HWND g_setPanel = nullptr;
HWND g_setMap = nullptr;
HWND g_setHook = nullptr;
HWND g_setProbe = nullptr;
HWND g_setHk[5] = { nullptr, nullptr, nullptr, nullptr, nullptr };
std::wstring g_hotkeyBackup[5];
HWND g_bdTitle = nullptr;
HWND g_bdMeta = nullptr;
HWND g_bdList = nullptr;

HFONT g_fontTitle = nullptr;
HFONT g_fontBody = nullptr;
HFONT g_fontBold = nullptr;
HFONT g_fontLink = nullptr;
HBRUSH g_brBg = nullptr;
HBRUSH g_brPanel = nullptr;
HBRUSH g_brEdit = nullptr;

sqlite3* g_db = nullptr;

struct Settlement {
    long long seq = 0;
    long long wall = 0;
    unsigned victim = 0;
    std::wstring code;
    std::wstring name;
    int owner = -1;
    int hits = 0;
    double total = 0;
    double maxHit = 0;
    double peak = 0;
    double dps = 0;
    double lifetime = 0;
    double combat = 0;
    long long firstTick = 0;
    long long lastTick = 0;
};

struct EventRow {
    long long seq = 0;
    long long wall = 0;
    std::wstring time;
    unsigned victim = 0;
    std::wstring victimCode;
    std::wstring victimName;
    int victimOwner = -1;
    unsigned source = 0;
    std::wstring sourceCode;
    std::wstring sourceName;
    int sourceOwner = -1;
    double amount = 0;
    double engine = 0;
    bool engineValid = false;
    double effective = 0;
    bool effectiveValid = false;
    double actual = 0;
    double hpBefore = 0;
    double hpAfter = 0;
    bool hpValid = false;
    double rate = 0;
    bool isAttack = false;
    bool isRanged = false;
    int attackType = 0;
    int damageType = -1;
    unsigned damageMask = 0;
    int depth = 1;
    bool victimIllusion = false;
    bool sourceIllusion = false;
};

struct UnitRow {
    unsigned addr = 0;
    std::wstring code;
    std::wstring name;
    std::wstring title;
    int owner = -1;
    double attackRange = 0;
    double damageMin = 0;
    double damageMax = 0;
    double attackInterval = 0;
    double attackSpeed = 0;
    double armor = 0;
    double moveSpeed = 0;
    double strength = 0;
    double agility = 0;
    double intelligence = 0;
    bool hero = false;
    bool illusion = false;
    bool dead = false;
    bool locust = false;
};

struct HistoryRec {
    std::wstring id;
    std::wstring map;
    long long started = 0;
    int settlements = 0;
    int events = 0;
    int units = 0;
};

struct DetailRow {
    std::wstring source;
    std::wstring isAttack;
    std::wstring isRanged;
    std::wstring attackType;
    std::wstring damageType;
    int count = 0;
    double raw = 0;
    double engine = 0;
    bool engineValid = false;
    double map = 0;
    bool mapValid = false;
    double net = 0;
    bool netValid = false;
    double percent = 0;
    bool summary = false;
};

struct DetailData {
    std::wstring title;
    std::wstring meta;
    std::vector<DetailRow> rows;
    HWND list = nullptr;
    HWND titleWnd = nullptr;
    HWND metaWnd = nullptr;
};

std::vector<Settlement> g_settlements;
std::vector<EventRow> g_events;
std::vector<UnitRow> g_units;
std::vector<UnitRow> g_unitView;
std::vector<HistoryRec> g_historyRows;
std::vector<DetailRow> g_breakdown;
long long g_breakdownSeq = -1;

const wchar_t* kLanguageCodes[9] = {
    L"CN", L"EN", L"RU", L"SE", L"DE", L"VN", L"KR", L"ES", L"PT"
};
int g_lang = 0;

const NativeMessage* FindMessage(const wchar_t* key) {
    static std::map<std::wstring, const NativeMessage*> index;
    if (index.empty()) {
        for (const NativeMessage& msg : kNativeMessages) index[msg.key] = &msg;
    }
    auto it = index.find(key);
    return it == index.end() ? nullptr : it->second;
}

std::wstring Tr(const wchar_t* key) {
    const NativeMessage* msg = FindMessage(key);
    if (!msg) return key ? key : L"";
    int lang = (g_lang >= 0 && g_lang < 9) ? g_lang : 0;
    const wchar_t* text = msg->text[lang];
    if (!text || !*text) text = msg->text[0];
    return text ? text : L"";
}

std::wstring Trf(const wchar_t* key,
    std::initializer_list<std::pair<const wchar_t*, std::wstring>> args) {
    std::wstring text = Tr(key);
    for (const auto& arg : args) {
        std::wstring token = L"{" + std::wstring(arg.first) + L"}";
        size_t pos = 0;
        while ((pos = text.find(token, pos)) != std::wstring::npos) {
            text.replace(pos, token.size(), arg.second);
            pos += arg.second.size();
        }
    }
    return text;
}

int LanguageIndexFromCode(const std::wstring& code) {
    for (int i = 0; i < 9; ++i) {
        if (_wcsicmp(code.c_str(), kLanguageCodes[i]) == 0) return i;
    }
    return 0;
}

int S(int value) {
    return MulDiv(value, (int)g_dpi, 96);
}

std::wstring Fmt(const wchar_t* fmt, ...) {
    wchar_t buffer[2048];
    va_list args;
    va_start(args, fmt);
    _vsnwprintf_s(buffer, _countof(buffer), _TRUNCATE, fmt, args);
    va_end(args);
    return buffer;
}

std::wstring ToW(const char* text) {
    if (!text || !*text) return L"";
    int need = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (need <= 1) return L"";
    std::wstring out;
    out.resize(need - 1);
    MultiByteToWideChar(CP_UTF8, 0, text, -1, &out[0], need);
    return out;
}

std::string ToU8(const std::wstring& text) {
    if (text.empty()) return "";
    int need = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (need <= 1) return "";
    std::string out;
    out.resize(need - 1);
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, &out[0], need, nullptr, nullptr);
    return out;
}

std::wstring CleanText(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());
    for (wchar_t ch : text) {
        if (ch == 0xFFFD || ch < 0x20) continue;
        out.push_back(ch);
    }
    return out;
}

std::wstring WallText(long long wallMs) {
    if (wallMs <= 0) return L"—";
    time_t seconds = (time_t)(wallMs / 1000);
    struct tm local = {};
    _localtime64_s(&local, &seconds);
    return Fmt(L"%02d:%02d:%02d.%03d", local.tm_hour, local.tm_min, local.tm_sec,
        (int)(wallMs % 1000));
}

std::wstring DateText(long long wallMs) {
    if (wallMs <= 0) return L"";
    time_t seconds = (time_t)(wallMs / 1000);
    struct tm local = {};
    _localtime64_s(&local, &seconds);
    return Fmt(L"%02d-%02d %02d:%02d", local.tm_mon + 1, local.tm_mday,
        local.tm_hour, local.tm_min);
}

std::wstring PlayerText(int slot) {
    return slot >= 0 ? Fmt(L"Player %d", slot + 1) : L"?";
}

std::wstring Num(double value) {
    wchar_t buffer[64];
    _snwprintf_s(buffer, _countof(buffer), _TRUNCATE, L"%.2f", value);
    return buffer;
}

// Matches Vue formatCompact: Number(value.toFixed(2)).toString().
std::wstring CompactNum(double value) {
    wchar_t buffer[64];
    _snwprintf_s(buffer, _countof(buffer), _TRUNCATE, L"%.2f", value);
    std::wstring text = buffer;
    size_t dot = text.find(L'.');
    if (dot != std::wstring::npos) {
        size_t last = text.size();
        while (last > dot + 1 && text[last - 1] == L'0') --last;
        if (last == dot + 1) --last;
        text.resize(last);
    }
    if (text == L"-0") text = L"0";
    return text;
}

std::wstring TrimText(const std::wstring& text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && iswspace(text[begin])) ++begin;
    while (end > begin && iswspace(text[end - 1])) --end;
    return text.substr(begin, end - begin);
}

std::wstring LowerText(const std::wstring& text) {
    std::wstring out = text;
    for (wchar_t& ch : out) ch = (wchar_t)towlower(ch);
    return out;
}

// "星神" becomes "%星%神%" so it matches "星之真神".
std::wstring BuildLikePattern(const std::wstring& raw) {
    std::wstring term = TrimText(raw);
    std::wstring pattern = L"%";
    for (wchar_t ch : term) {
        if (ch == L'%' || ch == L'_' || ch == L'\\') pattern += L'\\';
        pattern += ch;
        pattern += L'%';
    }
    return pattern;
}

bool LooseMatch(const std::wstring& loweredText, const std::wstring& loweredTerm) {
    if (loweredTerm.empty()) return true;
    size_t pos = 0;
    for (wchar_t ch : loweredTerm) {
        size_t found = loweredText.find(ch, pos);
        if (found == std::wstring::npos) return false;
        pos = found + 1;
    }
    return true;
}

// Matches Wc3Text.Clean: strip |cAARRGGBB / |r style codes, then Trim.
std::wstring Wc3Clean(const std::wstring& text) {
    std::wstring source = CleanText(text);
    if (source.find(L'|') == std::wstring::npos) return TrimText(source);
    std::wstring out;
    out.reserve(source.size());
    size_t i = 0;
    while (i < source.size()) {
        size_t j = i;
        if (source[j] == L'(') ++j;
        if (j + 1 < source.size() && source[j] == L'|' &&
            (source[j + 1] == L'c' || source[j + 1] == L'C')) {
            size_t k = j + 2;
            int digits = 0;
            while (k < source.size() && digits < 8 && iswxdigit(source[k])) {
                ++k;
                ++digits;
            }
            if (digits > 0) {
                if (k < source.size() && source[k] == L')') ++k;
                i = k;
                continue;
            }
        }
        if (source[i] == L'|' && i + 1 < source.size() &&
            (source[i + 1] == L'r' || source[i + 1] == L'R') &&
            (i + 2 >= source.size() ||
             !((source[i + 2] >= L'a' && source[i + 2] <= L'z') ||
               (source[i + 2] >= L'A' && source[i + 2] <= L'Z')))) {
            i += 2;
            continue;
        }
        out.push_back(source[i]);
        ++i;
    }
    // Dangling color tail such as "(|c" left by a truncated name field.
    while (out.size() >= 2 && out[out.size() - 2] == L'|' &&
        (out.back() == L'c' || out.back() == L'C')) {
        out.resize(out.size() - 2);
        if (!out.empty() && out.back() == L'(') out.pop_back();
    }
    return TrimText(out);
}

std::wstring UnitText(const std::wstring& name, const std::wstring& code, unsigned addr) {
    if (!name.empty()) return name;
    if (!code.empty()) return code;
    return Fmt(L"0x%08X", addr);
}

// Vue tables render "title\nname" in HTML, which collapses the newline to a
// space. ListView cells do not wrap, so normalize it the same way.
std::wstring CellText(const std::wstring& text) {
    std::wstring out = text;
    for (wchar_t& ch : out) {
        if (ch == L'\n' || ch == L'\r' || ch == L'\t') ch = L' ';
    }
    return out;
}

// Vue DeathPanel/EventsPanel cell: victimName || victimCode (no address suffix).
std::wstring DisplayUnitName(const std::wstring& name, const std::wstring& code) {
    return CellText(!name.empty() ? name : code);
}

std::wstring UnitIdentityBase(const std::wstring& name, const std::wstring& title,
    const std::wstring& code) {
    std::wstring cleanName = Wc3Clean(name);
    std::wstring cleanTitle = Wc3Clean(title);
    if (!cleanTitle.empty() && cleanTitle == cleanName) cleanTitle.clear();
    if (!cleanTitle.empty() && !cleanName.empty()) return cleanTitle + L"\n" + cleanName;
    if (!cleanTitle.empty()) return cleanTitle;
    if (!cleanName.empty()) return cleanName;
    return code;
}

// WebHost Label: mirror suffix is added unless a mirror marker already exists.
std::wstring MirrorLabelHost(const std::wstring& text, bool illusion) {
    if (!illusion) return text;
    if (text.find(L"（镜像）") != std::wstring::npos ||
        text.find(L"(镜像)") != std::wstring::npos) return text;
    return text + L"（镜像）";
}

// UnitsPanel unitIdentity: /镜像|illusion/i suppresses the suffix.
std::wstring UnitIdentityVue(const std::wstring& name, const std::wstring& title,
    const std::wstring& code, bool illusion) {
    std::wstring text = UnitIdentityBase(name, title, code);
    if (!illusion) return text;
    std::wstring lowered = LowerText(text);
    if (lowered.find(L"镜像") != std::wstring::npos ||
        lowered.find(L"illusion") != std::wstring::npos) return text;
    return text + L"（镜像）";
}

// Breakdown heading unitLabel(name, code, addr).
std::wstring UnitLabelText(const std::wstring& name, const std::wstring& code, unsigned addr) {
    if (!name.empty()) return code.empty() ? name : name + L" (" + code + L")";
    if (!code.empty()) return code;
    return Fmt(L"0x%08X", addr);
}

std::wstring DamageTypeText(int damageType, unsigned mask) {
    if (damageType < 0) return L"?";
    bool single = mask != 0 && (mask & (mask - 1)) == 0;
    if (single) return Fmt(L"%d", damageType);
    return Trf(L"common.multiType", {
        { L"damageType", Fmt(L"%d", damageType) },
        { L"mask", Fmt(L"%X", mask) },
    });
}

std::wstring DbPath() {
    wchar_t root[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr,
        SHGFP_TYPE_CURRENT, root))) {
        return L"";
    }
    return std::wstring(root) + L"\\War3DeathSettlement\\ddh\\ddh-events.db";
}

// Same schema as Source/Native/ddh_sqlite.inc, so a DB created by the viewer
// can be written by WFE/ddh afterwards.
const char* kDbSchema =
    // No WAL here: keep the freshly created schema inside the .db file. ddh
    // switches the database to WAL when it opens the file for writing.
    "PRAGMA synchronous=NORMAL;"
    "CREATE TABLE IF NOT EXISTS game_events("
    "id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "session_id TEXT NOT NULL,"
    "seq INTEGER NOT NULL,"
    "wall_ms INTEGER NOT NULL,"
    "tick_ms INTEGER NOT NULL,"
    "victim INTEGER NOT NULL,"
    "victim_code TEXT NOT NULL,"
    "victim_name TEXT NOT NULL,"
    "victim_owner INTEGER NOT NULL,"
    "source INTEGER NOT NULL,"
    "source_code TEXT NOT NULL,"
    "source_name TEXT NOT NULL,"
    "source_owner INTEGER NOT NULL,"
    "amount REAL NOT NULL,"
    "engine REAL NOT NULL,"
    "final REAL NOT NULL,"
    "actual REAL NOT NULL,"
    "hp_before REAL NOT NULL,"
    "hp_after REAL NOT NULL,"
    "hp_valid INTEGER NOT NULL,"
    "attack_type INTEGER NOT NULL,"
    "damage_mask INTEGER NOT NULL,"
    "is_physical INTEGER NOT NULL,"
    "flag INTEGER NOT NULL,"
    "depth INTEGER NOT NULL,"
    "final_flags INTEGER NOT NULL,"
    "unit_flags INTEGER NOT NULL,"
    "UNIQUE(session_id,seq)"
    ");"
    "CREATE INDEX IF NOT EXISTS idx_game_events_victim ON game_events(victim);"
    "CREATE TABLE IF NOT EXISTS game_settlements("
    "id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "session_id TEXT NOT NULL,"
    "seq INTEGER NOT NULL,"
    "wall_ms INTEGER NOT NULL,"
    "victim INTEGER NOT NULL,"
    "victim_code TEXT NOT NULL,"
    "victim_name TEXT NOT NULL,"
    "victim_owner INTEGER NOT NULL,"
    "total_damage REAL NOT NULL,"
    "hits INTEGER NOT NULL,"
    "max_hit REAL NOT NULL,"
    "fatal_source INTEGER NOT NULL,"
    "fatal_source_code TEXT NOT NULL,"
    "fatal_source_name TEXT NOT NULL,"
    "fatal_damage REAL NOT NULL,"
    "first_tick INTEGER NOT NULL,"
    "last_tick INTEGER NOT NULL,"
    "UNIQUE(session_id,seq)"
    ");"
    "CREATE INDEX IF NOT EXISTS idx_game_settlements_session_wall "
    "ON game_settlements(session_id,wall_ms DESC,seq DESC);"
    "CREATE TABLE IF NOT EXISTS game_units("
    "session_id TEXT NOT NULL,"
    "addr INTEGER NOT NULL,"
    "type_code TEXT NOT NULL,"
    "name TEXT NOT NULL,"
    "title TEXT NOT NULL,"
    "owner_slot INTEGER NOT NULL,"
    "attack_range REAL NOT NULL,"
    "damage_min REAL NOT NULL,"
    "damage_max REAL NOT NULL,"
    "attack_interval REAL NOT NULL,"
    "armor REAL NOT NULL,"
    "move_speed REAL NOT NULL,"
    "sight_day REAL NOT NULL,"
    "sight_night REAL NOT NULL,"
    "acquire_range REAL NOT NULL,"
    "strength REAL NOT NULL,"
    "agility REAL NOT NULL,"
    "intelligence REAL NOT NULL,"
    "hero INTEGER NOT NULL,"
    "illusion INTEGER NOT NULL,"
    "dead INTEGER NOT NULL,"
    "locust INTEGER NOT NULL,"
    "attack_speed REAL NOT NULL,"
    "PRIMARY KEY(session_id,addr)"
    ");"
    "DELETE FROM game_units WHERE rowid NOT IN ("
    "SELECT MAX(rowid) FROM game_units "
    "GROUP BY session_id, type_code COLLATE NOCASE, illusion"
    ");"
    "CREATE UNIQUE INDEX IF NOT EXISTS idx_game_units_identity "
    "ON game_units(session_id, type_code COLLATE NOCASE, illusion);"
    "CREATE TABLE IF NOT EXISTS game_sessions("
    "session_id TEXT PRIMARY KEY,"
    "ctx INTEGER NOT NULL,"
    "game_state INTEGER NOT NULL,"
    "map_name TEXT NOT NULL,"
    "started_ms INTEGER NOT NULL,"
    "updated_ms INTEGER NOT NULL"
    ");"
    "CREATE TABLE IF NOT EXISTS app_settings("
    "key TEXT PRIMARY KEY,"
    "value TEXT NOT NULL"
    ");"
    "INSERT OR IGNORE INTO app_settings(key,value) VALUES('ingame_death_summary','1');"
    "INSERT OR IGNORE INTO app_settings(key,value) VALUES('ui_language','CN');"
    "INSERT OR IGNORE INTO app_settings(key,value) VALUES('ui_language_en','0');"
    "INSERT OR IGNORE INTO app_settings(key,value) VALUES('ui_language_id','0');"
    "INSERT OR IGNORE INTO app_settings(key,value) VALUES('ui_skin','ember');"
    "PRAGMA user_version=8;";

bool WriteSchemaComments(sqlite3* db);

bool CreateDbFile(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        std::error_code ec;
        std::filesystem::create_directories(path.substr(0, slash), ec);
        if (ec) return false;
    }
    sqlite3* db = nullptr;
    std::string utf8 = ToU8(path);
    if (sqlite3_open_v2(utf8.c_str(), &db,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOMUTEX,
        nullptr) != SQLITE_OK) {
        if (db) sqlite3_close(db);
        return false;
    }
    sqlite3_busy_timeout(db, 1000);
    char* error = nullptr;
    int rc = sqlite3_exec(db, kDbSchema, nullptr, nullptr, &error);
    if (error) sqlite3_free(error);
    if (rc == SQLITE_OK) WriteSchemaComments(db);
    sqlite3_close(db);
    return rc == SQLITE_OK;
}

bool HasDbSchema(sqlite3* db) {
    sqlite3_stmt* stmt = nullptr;
    bool found = false;
    if (sqlite3_prepare_v2(db,
        "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='game_sessions';",
        -1, &stmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            found = sqlite3_column_int(stmt, 0) > 0;
        }
        sqlite3_finalize(stmt);
    }
    return found;
}

bool OpenDb() {
    if (g_db) return true;
    std::wstring path = DbPath();
    if (path.empty()) return false;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES &&
        !CreateDbFile(path)) {
        return false;
    }
    std::string utf8 = ToU8(path);
    if (sqlite3_open_v2(utf8.c_str(), &g_db,
        SQLITE_OPEN_READONLY | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK) {
        if (g_db) sqlite3_close(g_db);
        g_db = nullptr;
        return false;
    }
    sqlite3_busy_timeout(g_db, 1000);
    if (!HasDbSchema(g_db)) {
        sqlite3_close(g_db);
        g_db = nullptr;
        if (!CreateDbFile(path)) return false;
        if (sqlite3_open_v2(utf8.c_str(), &g_db,
            SQLITE_OPEN_READONLY | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK) {
            if (g_db) sqlite3_close(g_db);
            g_db = nullptr;
            return false;
        }
        sqlite3_busy_timeout(g_db, 1000);
    }
    return true;
}

bool Prepare(const char* sql, sqlite3_stmt** stmt) {
    if (!g_db) return false;
    return sqlite3_prepare_v2(g_db, sql, -1, stmt, nullptr) == SQLITE_OK;
}

void BindText(sqlite3_stmt* stmt, int index, const std::wstring& value) {
    std::string utf8 = ToU8(value);
    sqlite3_bind_text(stmt, index, utf8.c_str(), (int)utf8.size(), SQLITE_TRANSIENT);
}

std::wstring ColText(sqlite3_stmt* stmt, int col) {
    const unsigned char* text = sqlite3_column_text(stmt, col);
    return CleanText(ToW((const char*)text));
}

bool WriteSchemaComments(sqlite3* db) {
    if (!db) return false;
    if (sqlite3_exec(db,
        "CREATE TABLE IF NOT EXISTS ddh_schema_comments("
        "table_name TEXT NOT NULL,column_name TEXT NOT NULL,description TEXT NOT NULL,"
        "PRIMARY KEY(table_name,column_name));",
        nullptr, nullptr, nullptr) != SQLITE_OK) {
        return false;
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db,
        "INSERT OR REPLACE INTO ddh_schema_comments(table_name,column_name,description) "
        "VALUES(?1,?2,?3);", -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }
    bool ok = true;
    for (const SchemaComment& comment : kSchemaComments) {
        sqlite3_reset(stmt);
        sqlite3_clear_bindings(stmt);
        BindText(stmt, 1, comment.table_name);
        BindText(stmt, 2, comment.column_name);
        BindText(stmt, 3, comment.description);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            ok = false;
            break;
        }
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool SchemaCommentsComplete() {
    if (!g_db) return false;
    sqlite3_stmt* stmt = nullptr;
    bool complete = false;
    if (Prepare("SELECT COUNT(*) FROM ddh_schema_comments;", &stmt)) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            int count = sqlite3_column_int(stmt, 0);
            complete = count >= (int)(sizeof(kSchemaComments) / sizeof(kSchemaComments[0]));
        }
        sqlite3_finalize(stmt);
    }
    return complete;
}

void EnsureSchemaComments() {
    if (!g_db || SchemaCommentsComplete()) return;
    std::wstring path = DbPath();
    if (path.empty()) return;
    sqlite3* db = nullptr;
    if (sqlite3_open_v2(ToU8(path).c_str(), &db,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK) {
        if (db) sqlite3_close(db);
        return;
    }
    sqlite3_busy_timeout(db, 1500);
    WriteSchemaComments(db);
    sqlite3_close(db);
}

std::wstring LatestSession() {
    sqlite3_stmt* stmt = nullptr;
    std::wstring id;
    if (Prepare("SELECT session_id FROM game_sessions ORDER BY updated_ms DESC LIMIT 1;", &stmt)) {
        if (sqlite3_step(stmt) == SQLITE_ROW) id = ColText(stmt, 0);
        sqlite3_finalize(stmt);
    }
    return id;
}

bool QuerySessionMeta(const std::wstring& session, std::wstring& map,
    int& settlements, int& events, int& units) {
    settlements = events = units = 0;
    map.clear();
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT map_name,"
        "(SELECT COUNT(*) FROM game_settlements WHERE session_id=?1),"
        "(SELECT COUNT(*) FROM game_events WHERE session_id=?1),"
        "(SELECT COUNT(*) FROM game_units WHERE session_id=?1) "
        "FROM game_sessions WHERE session_id=?1 LIMIT 1;";
    if (!Prepare(sql, &stmt)) return false;
    BindText(stmt, 1, session);
    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        map = ColText(stmt, 0);
        settlements = sqlite3_column_int(stmt, 1);
        events = sqlite3_column_int(stmt, 2);
        units = sqlite3_column_int(stmt, 3);
        ok = true;
    }
    sqlite3_finalize(stmt);
    return ok;
}

int CountQuery(const char* sql, const std::wstring& session, const std::wstring& query) {
    sqlite3_stmt* stmt = nullptr;
    if (!Prepare(sql, &stmt)) return 0;
    BindText(stmt, 1, session);
    BindText(stmt, 2, query);
    int value = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) value = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return value;
}

struct Metrics {
    double peak = 0;
    double maxHit = 0;
    long long firstWall = 0;
    int hits = 0;
};

Metrics ComputeMetrics(const std::wstring& session, unsigned victim,
    long long firstTick, long long lastTick) {
    Metrics metrics;
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT wall_ms,tick_ms,actual FROM game_events "
        "WHERE session_id=?1 AND victim=?2 AND hp_valid=1 AND actual>0.005 "
        "ORDER BY wall_ms,seq;";
    if (!Prepare(sql, &stmt)) return metrics;
    BindText(stmt, 1, session);
    sqlite3_bind_int64(stmt, 2, (sqlite3_int64)victim);

    std::vector<std::pair<long long, double>> hits;
    hits.reserve(64);
    bool useTicks = firstTick > 0 && lastTick >= firstTick;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        long long wall = sqlite3_column_int64(stmt, 0);
        long long tick = sqlite3_column_int64(stmt, 1);
        double actual = sqlite3_column_double(stmt, 2);
        if (useTicks && (tick < firstTick || tick > lastTick)) continue;
        hits.emplace_back(wall, actual);
    }
    sqlite3_finalize(stmt);

    if (hits.empty()) return metrics;
    metrics.firstWall = hits.front().first;
    metrics.hits = (int)hits.size();
    size_t left = 0;
    double window = 0;
    for (size_t right = 0; right < hits.size(); ++right) {
        metrics.maxHit = std::max(metrics.maxHit, hits[right].second);
        window += hits[right].second;
        while (hits[right].first - hits[left].first > 1000) {
            window -= hits[left].second;
            ++left;
        }
        metrics.peak = std::max(metrics.peak, window);
    }
    return metrics;
}

bool LoadSettlements(const std::wstring& session, const std::wstring& query,
    int page, std::vector<Settlement>& rows, int& total) {
    std::wstring pattern = BuildLikePattern(query);
    const char* where =
        "WHERE x.session_id=?1 AND "
        "(COALESCE(x.victim_name,'') LIKE ?2 ESCAPE '\\' "
        "OR COALESCE(x.victim_code,'') LIKE ?2 ESCAPE '\\' "
        "OR COALESCE(x.fatal_source_name,'') LIKE ?2 ESCAPE '\\' "
        "OR COALESCE(x.fatal_source_code,'') LIKE ?2 ESCAPE '\\' "
        "OR printf('0x%08X',x.victim) LIKE ?2 ESCAPE '\\' "
        "OR printf('0x%08X',x.fatal_source) LIKE ?2 ESCAPE '\\' "
        "OR EXISTS(SELECT 1 FROM game_units u "
        "          WHERE u.session_id=x.session_id "
        "            AND lower(COALESCE(u.type_code,''))=lower(COALESCE(x.victim_code,'')) "
        "            AND (COALESCE(u.name,'') LIKE ?2 ESCAPE '\\' "
        "              OR COALESCE(u.title,'') LIKE ?2 ESCAPE '\\')) "
        "OR EXISTS(SELECT 1 FROM game_units u "
        "          WHERE u.session_id=x.session_id "
        "            AND lower(COALESCE(u.type_code,''))=lower(COALESCE(x.fatal_source_code,'')) "
        "            AND (COALESCE(u.name,'') LIKE ?2 ESCAPE '\\' "
        "              OR COALESCE(u.title,'') LIKE ?2 ESCAPE '\\'))) ";
    std::string countSql = std::string("SELECT COUNT(*) FROM game_settlements x ") + where + ";";
    total = CountQuery(countSql.c_str(), session, pattern);
    int maxPage = total <= 0 ? 0 : (total - 1) / 200;
    if (page > maxPage) page = maxPage;
    if (page < 0) page = 0;
    g_settlePage = page;

    std::string sql =
        std::string("SELECT x.seq,x.wall_ms,x.victim,x.victim_code,x.victim_name,x.victim_owner,") +
        "x.total_damage,x.hits,x.max_hit,x.first_tick,x.last_tick FROM game_settlements x " +
        where + "ORDER BY x.wall_ms DESC,x.seq DESC LIMIT 200 OFFSET ?3;";
    sqlite3_stmt* stmt = nullptr;
    if (!Prepare(sql.c_str(), &stmt)) return false;
    BindText(stmt, 1, session);
    BindText(stmt, 2, pattern);
    sqlite3_bind_int(stmt, 3, page * 200);
    rows.clear();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        Settlement row;
        row.seq = sqlite3_column_int64(stmt, 0);
        row.wall = sqlite3_column_int64(stmt, 1);
        row.victim = (unsigned)sqlite3_column_int64(stmt, 2);
        row.code = ColText(stmt, 3);
        row.name = Wc3Clean(ColText(stmt, 4));
        row.owner = sqlite3_column_int(stmt, 5);
        row.total = sqlite3_column_double(stmt, 6);
        row.hits = sqlite3_column_int(stmt, 7);
        row.maxHit = sqlite3_column_double(stmt, 8);
        row.firstTick = sqlite3_column_int64(stmt, 9);
        row.lastTick = sqlite3_column_int64(stmt, 10);
        Metrics metrics = ComputeMetrics(session, row.victim, row.firstTick, row.lastTick);
        if (metrics.hits > 0) {
            row.maxHit = metrics.maxHit;
            row.peak = metrics.peak;
            row.combat = metrics.firstWall > 0
                ? std::max(1.0, (row.wall - metrics.firstWall) / 1000.0)
                : 0.0;
            row.lifetime = row.combat;
            row.dps = row.combat > 0 ? row.total / row.combat : 0.0;
        }
        rows.push_back(row);
    }
    sqlite3_finalize(stmt);
    return true;
}

// Resolve the search term against the unit snapshot once, then filter events
// by those type codes. A correlated EXISTS per event is far too slow.
std::vector<std::wstring> MatchingUnitCodes(const std::wstring& session,
    const std::wstring& query) {
    std::vector<std::wstring> codes;
    if (query.empty() || !g_db) return codes;
    std::wstring pattern = BuildLikePattern(query);
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT DISTINCT upper(trim(type_code)) FROM game_units WHERE session_id=?1 "
        "AND (COALESCE(name,'') LIKE ?2 ESCAPE '\\' "
        "OR COALESCE(title,'') LIKE ?2 ESCAPE '\\' "
        "OR (COALESCE(title,'') || ' ' || COALESCE(name,'')) LIKE ?2 ESCAPE '\\') "
        "LIMIT 200;";
    if (!Prepare(sql, &stmt)) return codes;
    BindText(stmt, 1, session);
    BindText(stmt, 2, pattern);
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        std::wstring code = ColText(stmt, 0);
        if (!code.empty()) codes.push_back(code);
    }
    sqlite3_finalize(stmt);
    return codes;
}

std::string BuildUnitCodeFilter(const std::vector<std::wstring>& codes) {
    if (codes.empty()) return "";
    std::string list;
    for (const std::wstring& code : codes) {
        std::string utf8 = ToU8(code);
        std::string escaped;
        for (char ch : utf8) {
            if (ch == '\'') escaped += "''";
            else escaped += ch;
        }
        if (!list.empty()) list += ",";
        list += "'" + escaped + "'";
    }
    return "OR upper(COALESCE(victim_code,'')) IN (" + list + ") "
           "OR upper(COALESCE(source_code,'')) IN (" + list + ") ";
}

std::string EventFilterSql();

bool LoadEvents(const std::wstring& session, const std::wstring& query,
    int page, std::vector<EventRow>& rows, int& total) {
    // The display resolves titles from the unit snapshot, so the search must
    // match game_units name/title as well as the stored event names.
    std::wstring pattern = BuildLikePattern(query);
    std::string unitFilter = BuildUnitCodeFilter(MatchingUnitCodes(session, query));
    std::string where =
        "WHERE session_id=?1 AND "
        "(COALESCE(victim_name,'') LIKE ?2 ESCAPE '\\' "
        "OR COALESCE(victim_code,'') LIKE ?2 ESCAPE '\\' "
        "OR COALESCE(source_name,'') LIKE ?2 ESCAPE '\\' "
        "OR COALESCE(source_code,'') LIKE ?2 ESCAPE '\\' "
        "OR printf('0x%08X',victim) LIKE ?2 ESCAPE '\\' "
        "OR printf('0x%08X',source) LIKE ?2 ESCAPE '\\' ";
    where += unitFilter;
    where += ") ";
    where += EventFilterSql();
    std::string countSql = std::string("SELECT COUNT(*) FROM game_events ") + where + ";";
    total = CountQuery(countSql.c_str(), session, pattern);
    int maxPage = total <= 0 ? 0 : (total - 1) / 500;
    if (page > maxPage) page = maxPage;
    if (page < 0) page = 0;
    g_eventPage = page;

    std::string sql =
        std::string("SELECT seq,wall_ms,victim,victim_code,victim_name,victim_owner,") +
        "source,source_code,source_name,source_owner,amount,engine,final,actual," +
        "hp_before,hp_after,hp_valid,attack_type,damage_mask,is_physical,flag,depth," +
        "final_flags,unit_flags FROM game_events " + where +
        "ORDER BY wall_ms DESC,seq DESC LIMIT 500 OFFSET ?3;";
    sqlite3_stmt* stmt = nullptr;
    if (!Prepare(sql.c_str(), &stmt)) return false;
    BindText(stmt, 1, session);
    BindText(stmt, 2, pattern);
    sqlite3_bind_int(stmt, 3, page * 500);
    rows.clear();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        EventRow row;
        row.seq = sqlite3_column_int64(stmt, 0);
        row.wall = sqlite3_column_int64(stmt, 1);
        row.time = WallText(row.wall);
        row.victim = (unsigned)sqlite3_column_int64(stmt, 2);
        row.victimCode = ColText(stmt, 3);
        row.victimName = Wc3Clean(ColText(stmt, 4));
        row.victimOwner = sqlite3_column_int(stmt, 5);
        row.source = (unsigned)sqlite3_column_int64(stmt, 6);
        row.sourceCode = ColText(stmt, 7);
        row.sourceName = Wc3Clean(ColText(stmt, 8));
        row.sourceOwner = sqlite3_column_int(stmt, 9);
        row.amount = sqlite3_column_double(stmt, 10);
        row.engine = sqlite3_column_double(stmt, 11);
        double finalValue = sqlite3_column_double(stmt, 12);
        row.actual = sqlite3_column_double(stmt, 13);
        row.hpBefore = sqlite3_column_double(stmt, 14);
        row.hpAfter = sqlite3_column_double(stmt, 15);
        row.hpValid = sqlite3_column_int(stmt, 16) != 0;
        row.attackType = sqlite3_column_int(stmt, 17);
        row.damageMask = (unsigned)sqlite3_column_int64(stmt, 18);
        long long flag = sqlite3_column_int64(stmt, 20);
        row.depth = sqlite3_column_int(stmt, 21);
        long long finalFlags = sqlite3_column_int64(stmt, 22);
        unsigned unitFlags = (unsigned)sqlite3_column_int64(stmt, 23);
        row.engineValid = row.engine > 0.005 && row.hpValid;
        bool finalValid = (finalFlags & 1) != 0;
        row.effective = finalValid ? finalValue : row.actual;
        row.effectiveValid = finalValid || row.hpValid;
        row.rate = row.engineValid && finalValid ? row.effective / row.engine : 0;
        row.isAttack = (flag & 0x100) != 0;
        row.isRanged = (flag & 1) != 0;
        row.victimIllusion = (unitFlags & 2) != 0;
        row.sourceIllusion = (unitFlags & 4) != 0;
        if (row.damageMask == 0) {
            row.damageType = -1;
        } else {
            int highest = 0;
            for (int bit = 31; bit >= 0; --bit) {
                if (row.damageMask & (1u << bit)) { highest = bit; break; }
            }
            row.damageType = highest;
        }
        rows.push_back(row);
    }
    sqlite3_finalize(stmt);
    return true;
}

bool LoadUnits(const std::wstring& session, std::vector<UnitRow>& rows) {
    const char* sql =
        "SELECT addr,type_code,name,title,owner_slot,attack_range,damage_min,damage_max,"
        "attack_interval,armor,move_speed,sight_day,sight_night,acquire_range,"
        "strength,agility,intelligence,hero,illusion,dead,locust,attack_speed "
        "FROM game_units WHERE session_id=?1 ORDER BY dead,owner_slot,addr LIMIT 500;";
    sqlite3_stmt* stmt = nullptr;
    if (!Prepare(sql, &stmt)) return false;
    BindText(stmt, 1, session);
    rows.clear();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        UnitRow row;
        row.addr = (unsigned)sqlite3_column_int64(stmt, 0);
        row.code = ColText(stmt, 1);
        row.name = Wc3Clean(ColText(stmt, 2));
        row.title = Wc3Clean(ColText(stmt, 3));
        row.owner = sqlite3_column_int(stmt, 4);
        row.attackRange = sqlite3_column_double(stmt, 5);
        row.damageMin = sqlite3_column_double(stmt, 6);
        row.damageMax = sqlite3_column_double(stmt, 7);
        row.attackInterval = sqlite3_column_double(stmt, 8);
        row.armor = sqlite3_column_double(stmt, 9);
        row.moveSpeed = sqlite3_column_double(stmt, 10);
        row.strength = sqlite3_column_double(stmt, 14);
        row.agility = sqlite3_column_double(stmt, 15);
        row.intelligence = sqlite3_column_double(stmt, 16);
        row.hero = sqlite3_column_int(stmt, 17) != 0;
        row.illusion = sqlite3_column_int(stmt, 18) != 0;
        row.dead = sqlite3_column_int(stmt, 19) != 0;
        row.locust = sqlite3_column_int(stmt, 20) != 0;
        row.attackSpeed = sqlite3_column_double(stmt, 21);
        rows.push_back(row);
    }
    sqlite3_finalize(stmt);
    return true;
}

std::wstring IdentityKey(const std::wstring& code, bool illusion) {
    return LowerText(TrimText(code)) + (illusion ? L"\x01M" : L"\x01N");
}

// UnitsPanel display filter: hide slot>=12, hidden locust units without a
// visible illusion twin, then apply the search term (name/title/code/addr).
void BuildUnitView(const std::wstring& query) {
    g_unitView.clear();
    std::map<std::wstring, bool> illusionCodes;
    for (const UnitRow& row : g_units) {
        if (row.illusion) illusionCodes[LowerText(TrimText(row.code))] = true;
    }
    std::wstring term = LowerText(TrimText(query));
    for (const UnitRow& row : g_units) {
        if (row.owner >= 12) continue;
        if (!row.illusion && row.locust &&
            !illusionCodes.count(LowerText(TrimText(row.code)))) continue;
        if (!term.empty()) {
            bool match = LooseMatch(LowerText(row.name), term) ||
                LooseMatch(LowerText(row.title), term) ||
                LooseMatch(LowerText(row.code), term) ||
                LooseMatch(LowerText(Fmt(L"0x%08X", row.addr)), term);
            if (!match) continue;
        }
        g_unitView.push_back(row);
    }
}

// Mirrors WebHost ResolveIdentities: prefer the unit at the recorded address,
// then the illusion identity, then the type code.
void ResolveIdentities() {
    std::map<unsigned, const UnitRow*> byAddr;
    std::map<std::wstring, const UnitRow*> byIdentity;
    std::map<std::wstring, const UnitRow*> byType;
    for (const UnitRow& unit : g_units) {
        if (!byAddr.count(unit.addr)) byAddr[unit.addr] = &unit;
        std::wstring key = IdentityKey(unit.code, unit.illusion);
        if (!byIdentity.count(key)) byIdentity[key] = &unit;
        std::wstring type = LowerText(TrimText(unit.code));
        if (!byType.count(type)) byType[type] = &unit;
    }
    auto tryIdentity = [&](const std::wstring& code, bool illusion,
        const UnitRow** unit) -> bool {
        auto it = byIdentity.find(IdentityKey(code, illusion));
        if (it == byIdentity.end()) return false;
        *unit = it->second;
        return true;
    };
    auto tryType = [&](const std::wstring& code, const UnitRow** unit) -> bool {
        auto it = byType.find(LowerText(TrimText(code)));
        if (it == byType.end()) return false;
        *unit = it->second;
        return true;
    };
    auto label = [](const UnitRow* unit, const std::wstring& code, bool illusion) {
        return MirrorLabelHost(UnitIdentityBase(unit->name, unit->title, code), illusion);
    };
    for (Settlement& row : g_settlements) {
        const UnitRow* unit = nullptr;
        bool illusion = false;
        auto at = byAddr.find(row.victim);
        if (at != byAddr.end() && LowerText(at->second->code) == LowerText(row.code)) {
            unit = at->second;
            illusion = unit->illusion;
        } else if (tryIdentity(row.code, true, &unit)) {
            illusion = true;
        } else {
            tryType(row.code, &unit);
        }
        if (unit) {
            row.name = label(unit, row.code, illusion);
            if (unit->owner >= 0) row.owner = unit->owner;
        }
    }
    for (EventRow& row : g_events) {
        const UnitRow* victimUnit = nullptr;
        if (!tryIdentity(row.victimCode, row.victimIllusion, &victimUnit) &&
            !tryIdentity(row.victimCode, false, &victimUnit) &&
            !tryIdentity(row.victimCode, true, &victimUnit)) {
            tryType(row.victimCode, &victimUnit);
        }
        if (victimUnit) {
            row.victimName = label(victimUnit, row.victimCode, row.victimIllusion);
            if (victimUnit->owner >= 0) row.victimOwner = victimUnit->owner;
        }
        const UnitRow* sourceUnit = nullptr;
        if (!tryIdentity(row.sourceCode, row.sourceIllusion, &sourceUnit) &&
            !tryIdentity(row.sourceCode, false, &sourceUnit) &&
            !tryIdentity(row.sourceCode, true, &sourceUnit)) {
            tryType(row.sourceCode, &sourceUnit);
        }
        if (sourceUnit) {
            row.sourceName = label(sourceUnit, row.sourceCode, row.sourceIllusion);
            if (sourceUnit->owner >= 0) row.sourceOwner = sourceUnit->owner;
        }
    }
}

const UnitRow* FindEventUnit(const std::wstring& code, bool illusion) {
    std::wstring type = LowerText(TrimText(code));
    for (int pass = 0; pass < 3; ++pass) {
        bool want = pass == 0 ? illusion : (pass == 1 ? false : true);
        for (const UnitRow& unit : g_units) {
            if (unit.illusion == want && LowerText(TrimText(unit.code)) == type)
                return &unit;
        }
    }
    for (const UnitRow& unit : g_units) {
        if (LowerText(TrimText(unit.code)) == type) return &unit;
    }
    return nullptr;
}

std::vector<HistoryRec> LoadHistory() {
    std::vector<HistoryRec> rows;
    const char* sql =
        "SELECT s.session_id,s.map_name,s.started_ms,s.updated_ms,"
        "(SELECT COUNT(*) FROM game_settlements x WHERE x.session_id=s.session_id),"
        "(SELECT COUNT(*) FROM game_events e WHERE e.session_id=s.session_id),"
        "(SELECT COUNT(*) FROM game_units u WHERE u.session_id=s.session_id) "
        "FROM game_sessions s "
        "WHERE EXISTS(SELECT 1 FROM game_events e WHERE e.session_id=s.session_id) "
        "OR EXISTS(SELECT 1 FROM game_units u WHERE u.session_id=s.session_id) "
        "OR EXISTS(SELECT 1 FROM game_settlements x WHERE x.session_id=s.session_id) "
        "ORDER BY s.updated_ms DESC;";
    sqlite3_stmt* stmt = nullptr;
    if (!Prepare(sql, &stmt)) return rows;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        HistoryRec rec;
        rec.id = ColText(stmt, 0);
        rec.map = ColText(stmt, 1);
        rec.started = sqlite3_column_int64(stmt, 2);
        rec.settlements = sqlite3_column_int(stmt, 4);
        rec.events = sqlite3_column_int(stmt, 5);
        rec.units = sqlite3_column_int(stmt, 6);
        rows.push_back(rec);
    }
    sqlite3_finalize(stmt);
    return rows;
}

void RecreateFonts() {
    auto makeFont = [](int points, bool bold) {
        return CreateFontW(-MulDiv(points, (int)g_dpi, 72), 0, 0, 0,
            bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    };
    if (g_fontTitle) DeleteObject(g_fontTitle);
    if (g_fontBody) DeleteObject(g_fontBody);
    if (g_fontBold) DeleteObject(g_fontBold);
    if (g_fontLink) DeleteObject(g_fontLink);
    g_fontTitle = makeFont(15, true);
    g_fontBody = makeFont(9, false);
    g_fontBold = makeFont(9, true);
    g_fontLink = CreateFontW(-MulDiv(9, (int)g_dpi, 72), 0, 0, 0,
        FW_NORMAL, FALSE, TRUE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
}

void ApplyFonts() {
    HWND labels[] = { g_title, g_brandSub, g_status, g_meta, g_search, g_refresh, g_history,
        g_live, g_nav[0], g_nav[1], g_nav[2], g_pageLabel, g_prev, g_next,
        g_topHistory, g_topLog, g_topSettings, g_winMin, g_winMax, g_winClose, g_statusBar };
    for (HWND wnd : labels) {
        if (wnd) SendMessageW(wnd, WM_SETFONT, (WPARAM)g_fontBody, TRUE);
    }
    if (g_title) SendMessageW(g_title, WM_SETFONT, (WPARAM)g_fontTitle, TRUE);
    if (g_brandSub) SendMessageW(g_brandSub, WM_SETFONT, (WPARAM)g_fontBody, TRUE);
    if (g_statusBar) SendMessageW(g_statusBar, WM_SETFONT, (WPARAM)g_fontBody, TRUE);
    if (g_nav[0]) SendMessageW(g_nav[0], WM_SETFONT, (WPARAM)g_fontBold, TRUE);
    if (g_nav[1]) SendMessageW(g_nav[1], WM_SETFONT, (WPARAM)g_fontBold, TRUE);
    if (g_nav[2]) SendMessageW(g_nav[2], WM_SETFONT, (WPARAM)g_fontBold, TRUE);
    if (g_bdTitle) SendMessageW(g_bdTitle, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
    if (g_bdMeta) SendMessageW(g_bdMeta, WM_SETFONT, (WPARAM)g_fontBody, TRUE);
    HWND allLists[4] = { g_lists[0], g_lists[1], g_lists[2], g_bdList };
    for (HWND list : allLists) {
        if (list) {
            SendMessageW(list, WM_SETFONT, (WPARAM)g_fontBody, TRUE);
            HWND header = ListView_GetHeader(list);
            if (header) SendMessageW(header, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
        }
    }
}

HWND CreateLabel(HWND parent, const wchar_t* text, DWORD style = SS_LEFT) {
    return CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | style,
        0, 0, 0, 0, parent, nullptr, g_instance, nullptr);
}

HWND CreateOwnerButton(HWND parent, int id, const wchar_t* text) {
    return CreateWindowExW(0, L"BUTTON", text,
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0, parent, (HMENU)(INT_PTR)id, g_instance, nullptr);
}

HWND CreateOwnerTab(HWND parent, int id, const wchar_t* text) {
    return CreateWindowExW(0, L"BUTTON", text,
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        0, 0, 0, 0, parent, (HMENU)(INT_PTR)id, g_instance, nullptr);
}

void AddColumn(HWND list, int index, const wchar_t* text, int width) {
    LVCOLUMNW column = {};
    column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
    column.fmt = LVCFMT_LEFT;
    column.pszText = (LPWSTR)text;
    column.cx = S(width);
    ListView_InsertColumn(list, index, &column);
}

// Win11 table frame: replace the system WS_BORDER (black 1px) with a subtle
// light border while keeping the 1px non-client inset, so content is not
// covered by the frame.
LRESULT CALLBACK ListFrameProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
    UINT_PTR, DWORD_PTR) {
    if (msg == WM_NCPAINT) {
        // Let the control paint its non-client area first (scrollbars), then
        // replace the default dark WS_BORDER with the Win11 light frame.
        LRESULT result = DefSubclassProc(hwnd, msg, wp, lp);
        HDC dc = GetWindowDC(hwnd);
        if (dc) {
            RECT rc;
            GetWindowRect(hwnd, &rc);
            OffsetRect(&rc, -rc.left, -rc.top);
            HBRUSH border = CreateSolidBrush(RGB(214, 214, 214));
            FrameRect(dc, &rc, border);
            DeleteObject(border);

            // The frozen and scrollable panes form one table: leave the header
            // column separator, but remove the vertical frame between them in
            // the body so the first two columns are not boxed separately.
            bool frozen = hwnd == g_frozen[0] || hwnd == g_frozen[1];
            bool scroller = hwnd == g_lists[0] || hwnd == g_lists[1];
            if (frozen || scroller) {
                int headerBottom = rc.top + 1;
                HWND header = ListView_GetHeader(hwnd);
                if (header) {
                    RECT hr;
                    GetWindowRect(header, &hr);
                    headerBottom = rc.top + 1 + (hr.bottom - hr.top);
                }
                headerBottom = std::min(headerBottom, (int)rc.bottom - 1);
                RECT seam = frozen
                    ? RECT{ rc.right - 1, rc.top + 1, rc.right, rc.bottom - 1 }
                    : RECT{ rc.left, rc.top + 1, rc.left + 1, rc.bottom - 1 };
                RECT head = seam;
                head.bottom = std::max((int)head.top, headerBottom);
                RECT body = seam;
                body.top = std::max((int)body.top, headerBottom);
                HBRUSH headBrush = CreateSolidBrush(C_PANEL);
                HBRUSH bodyBrush = CreateSolidBrush(ListView_GetBkColor(hwnd));
                FillRect(dc, &head, headBrush);
                FillRect(dc, &body, bodyBrush);
                DeleteObject(headBrush);
                DeleteObject(bodyBrush);
                if (frozen) {
                    // Match selected row backgrounds across the seam so the
                    // boundary stays invisible even on the selected row.
                    HBRUSH selBrush = CreateSolidBrush(C_ROW_SEL);
                    for (int item = -1; ;) {
                        item = ListView_GetNextItem(hwnd, item, LVNI_SELECTED);
                        if (item < 0) break;
                        RECT ir = {};
                        if (!ListView_GetItemRect(hwnd, item, &ir, LVIR_BOUNDS)) {
                            continue;
                        }
                        RECT sel = seam;
                        sel.top = rc.top + 1 + ir.top;
                        sel.bottom = rc.top + 1 + ir.bottom;
                        if (sel.top < headerBottom) sel.top = headerBottom;
                        if (sel.bottom > rc.bottom - 1) sel.bottom = rc.bottom - 1;
                        if (sel.bottom > sel.top) FillRect(dc, &sel, selBrush);
                    }
                    DeleteObject(selBrush);
                }
            }
            ReleaseDC(hwnd, dc);
        }
        return result;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void StyleListFrame(HWND list) {
    if (!list) return;
    SetWindowSubclass(list, ListFrameProc, 7, 0);
    RedrawWindow(list, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE | RDW_NOCHILDREN);
}

LRESULT CALLBACK SeamProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps = {};
        HDC dc = BeginPaint(hwnd, &ps);
        int tab = hwnd == g_seam[1] ? 1 : 0;
        HWND frozen = g_frozen[tab];
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        if (frozen && IsWindowVisible(frozen)) {
            HDC src = GetDC(frozen);
            if (src) {
                RECT fr = {};
                GetClientRect(frozen, &fr);
                int sx = std::max(0, (int)fr.right - 10);
                BitBlt(dc, 0, 0, 5, rc.bottom, src, sx, 0, SRCCOPY);
                ReleaseDC(frozen, src);
            }
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    (void)wp;
    (void)lp;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void StyleList(HWND list) {
    ListView_SetExtendedListViewStyle(list,
        LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    SetWindowTheme(list, L"Explorer", nullptr);
    HWND header = ListView_GetHeader(list);
    if (header) SetWindowTheme(header, L"DarkMode_Explorer", nullptr);
    HIMAGELIST imageList = ImageList_Create(1, S(22), ILC_COLOR32, 1, 1);
    ListView_SetImageList(list, imageList, LVSIL_SMALL);
}

struct NativeColumn {
    const wchar_t* key;
    int width;
    // Wide labels such as the attack composition header may be ellipsized so
    // the column can stay compact and leave room for data columns.
    bool truncateHeader = false;
};

const NativeColumn kSettlementColumns[] = {
    { L"columns.time", 84 },
    { L"columns.victim", 180 },
    { L"columns.typeCode", 80 },
    { L"columns.instanceId", 100 },
    { L"columns.player", 78 },
    { L"columns.result", 62 },
    { L"columns.instance", 52 },
    { L"columns.hits", 58 },
    { L"columns.totalDamage", 92 },
    { L"columns.maxHit", 92 },
    { L"columns.worstSecond", 92 },
    { L"columns.dps", 82 },
    { L"columns.aliveSeconds", 70 },
    { L"columns.combatSeconds", 70 },
};

const NativeColumn kEventColumns[] = {
    { L"columns.time", 84 },
    { L"columns.victim", 180 },
    { L"columns.source", 180 },
    { L"columns.attackComposition", 90, true },
    { L"columns.depth", 24, true },
    { L"columns.rawDamage", 84 },
    { L"columns.engineDamage", 84 },
    { L"columns.mapDamage", 84 },
    { L"columns.netDamage", 84 },
    { L"columns.multiplier", 64 },
    { L"columns.healthTransition", 160 },
    { L"columns.instanceId", 104 },
    { L"columns.victimPlayer", 82 },
    { L"columns.instanceId", 104 },
    { L"columns.sourcePlayer", 82 },
};

const NativeColumn kUnitColumns[] = {
    { L"columns.typeCode", 92 },
    { L"columns.unitIdentity", 210 },
    { L"columns.damageMin", 90 },
    { L"columns.damageMax", 90 },
    { L"columns.attackRange", 80 },
    { L"columns.armor", 60 },
    { L"columns.attackSpeed", 80 },
    { L"columns.attackInterval", 80 },
    { L"columns.attackFrequency", 80 },
    { L"columns.locust", 54 },
    { L"columns.illusion", 54 },
    { L"columns.player", 72 },
    { L"columns.address", 100 },
};

const NativeColumn kBreakdownColumns[] = {
    { L"columns.source", 220 },
    { L"columns.isAttack", 80 },
    { L"columns.isRanged", 80 },
    { L"columns.attackType", 90 },
    { L"columns.damageType", 90 },
    { L"columns.count", 60 },
    { L"columns.rawDamage", 90 },
    { L"columns.engineDamage", 90 },
    { L"columns.mapDamage", 90 },
    { L"columns.netDamage", 90 },
    { L"columns.percent", 70 },
};

const NativeColumn kDetailColumns[] = {
    { L"columns.source", 220 },
    { L"columns.count", 60 },
    { L"columns.rawDamage", 90 },
    { L"columns.engineDamage", 90 },
    { L"columns.netDamage", 90 },
    { L"columns.percent", 70 },
};

const NativeColumn kHistoryColumns[] = {
    { L"columns.time", 110 },
    { L"native.map", 260 },
    { L"native.deathsCount", 64 },
    { L"native.eventsCount", 64 },
};

template <size_t N>
void AddColumns(HWND list, const NativeColumn (&columns)[N]) {
    for (size_t i = 0; i < N; ++i) {
        AddColumn(list, (int)i, Tr(columns[i].key).c_str(), columns[i].width);
    }
}

template <size_t N>
void UpdateColumns(HWND list, const NativeColumn (&columns)[N]) {
    if (!list) return;
    HDC dc = GetDC(list);
    HFONT font = g_fontBold ? g_fontBold : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HGDIOBJ oldFont = dc ? SelectObject(dc, font) : nullptr;
    for (size_t i = 0; i < N; ++i) {
        std::wstring text = Tr(columns[i].key);
        int width = S(columns[i].width);
        if (dc && !text.empty() && !columns[i].truncateHeader) {
            SIZE size = {};
            if (GetTextExtentPoint32W(dc, text.c_str(), (int)text.size(), &size)) {
                width = std::max(width, (int)size.cx + S(18));
            }
        }
        LVCOLUMNW column = {};
        column.mask = LVCF_TEXT | LVCF_WIDTH;
        column.pszText = (LPWSTR)text.c_str();
        column.cx = width;
        ListView_SetColumn(list, (int)i, &column);
    }
    if (dc) {
        SelectObject(dc, oldFont);
        ReleaseDC(list, dc);
    }
}

void HideColumnRange(HWND list, int first, int last) {
    if (!list) return;
    for (int i = first; i <= last; ++i) {
        ListView_SetColumnWidth(list, i, 0);
    }
}

int FrozenPaneWidth(HWND list) {
    if (!list) return 0;
    return ListView_GetColumnWidth(list, 0) +
        ListView_GetColumnWidth(list, 1) + 2;
}

HWND PanePartner(HWND list) {
    if (list == g_frozen[0]) return g_lists[0];
    if (list == g_lists[0]) return g_frozen[0];
    if (list == g_frozen[1]) return g_lists[1];
    if (list == g_lists[1]) return g_frozen[1];
    return nullptr;
}

bool IsFrozenPane(HWND list) {
    return list == g_frozen[0] || list == g_frozen[1];
}

void UpdateColumnTexts() {
    UpdateColumns(g_frozen[0], kSettlementColumns);
    HideColumnRange(g_frozen[0], 2, (int)_countof(kSettlementColumns) - 1);
    UpdateColumns(g_lists[0], kSettlementColumns);
    HideColumnRange(g_lists[0], 0, 1);
    UpdateColumns(g_frozen[1], kEventColumns);
    HideColumnRange(g_frozen[1], 2, (int)_countof(kEventColumns) - 1);
    UpdateColumns(g_lists[1], kEventColumns);
    HideColumnRange(g_lists[1], 0, 1);
    UpdateColumns(g_lists[2], kUnitColumns);
    UpdateColumns(g_bdList, kBreakdownColumns);
    UpdateColumns(g_histList, kHistoryColumns);
}


void RecolorLists();
void RefreshListHeader(HWND list);

void ApplySkin(const std::wstring& name) {
    int r = 17, g = 18, b = 15;
    int pr = 31, pg = 28, pb = 21;
    int gr = 20, gg = 21, gb = 18;
    int ar = 24, ag = 25, ab = 21;
    int lr = 48, lg = 50, lb = 40;
    int kr = 239, kg = 196, kb = 95;
    int tr = 238, tg = 226, tb = 195;
    int mr = 164, mg = 158, mb = 142;
    int sr = 60, sg = 50, sb = 30;
    int er = 28, eg = 29, eb = 25;
    if (name == L"frost") {
        r = 7; g = 27; b = 42; pr = 13; pg = 38; pb = 55;
        gr = 10; gg = 33; gb = 50; ar = 14; ag = 42; ab = 60;
        lr = 38; lg = 70; lb = 90; kr = 120; kg = 208; kb = 241;
        tr = 220; tg = 240; tb = 250; mr = 150; mg = 180; mb = 195;
        sr = 30; sg = 60; sb = 80; er = 12; eg = 35; eb = 52;
    } else if (name == L"crimson") {
        r = 26; g = 8; b = 12; pr = 47; pg = 18; pb = 24;
        gr = 35; gg = 14; gb = 20; ar = 40; ag = 16; ab = 22;
        lr = 90; lg = 45; lb = 50; kr = 244; kg = 154; kb = 147;
        tr = 250; tg = 225; tb = 225; mr = 190; mg = 150; mb = 150;
        sr = 80; sg = 35; sb = 40; er = 40; eg = 16; eb = 22;
    } else if (name == L"jade") {
        r = 7; g = 29; b = 22; pr = 15; pg = 43; pb = 34;
        gr = 10; gg = 36; gb = 28; ar = 14; ag = 48; ab = 38;
        lr = 40; lg = 80; lb = 65; kr = 121; kg = 217; kb = 173;
        tr = 220; tg = 250; tb = 235; mr = 150; mg = 190; mb = 175;
        sr = 35; sg = 75; sb = 60; er = 12; eg = 38; eb = 30;
    }
    C_BG = RGB(r, g, b);
    C_PANEL = RGB(pr, pg, pb);
    C_GRID = RGB(gr, gg, gb);
    C_ALT = RGB(ar, ag, ab);
    C_LINE = RGB(lr, lg, lb);
    C_GOLD = RGB(kr, kg, kb);
    C_TEXT = RGB(tr, tg, tb);
    C_MUTED = RGB(mr, mg, mb);
    C_SEL = RGB(sr, sg, sb);
    C_EDIT = RGB(er, eg, eb);

    if (g_brBg) { DeleteObject(g_brBg); g_brBg = CreateSolidBrush(C_BG); }
    if (g_brPanel) { DeleteObject(g_brPanel); g_brPanel = CreateSolidBrush(C_PANEL); }
    if (g_brEdit) { DeleteObject(g_brEdit); g_brEdit = CreateSolidBrush(C_EDIT); }
    RecolorLists();
    if (g_main) {
        InvalidateRect(g_main, nullptr, TRUE);
        RedrawWindow(g_main, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
    if (g_histDrawer) InvalidateRect(g_histDrawer, nullptr, TRUE);
    if (g_settingsDrawer) InvalidateRect(g_settingsDrawer, nullptr, TRUE);
}

void RecolorLists() {
    HWND lists[6] = { g_lists[0], g_lists[1], g_lists[2], g_bdList, g_histList, nullptr };
    for (HWND list : lists) {
        if (!list) continue;
        ListView_SetBkColor(list, C_GRID);
        ListView_SetTextBkColor(list, C_GRID);
        ListView_SetTextColor(list, C_TEXT);
        RefreshListHeader(list);
        InvalidateRect(list, nullptr, TRUE);
    }
}

LRESULT CALLBACK HistoryDrawerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
LRESULT CALLBACK SettingsDrawerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void ToggleSettingsDrawer();

void RefreshListHeader(HWND list) {
    HWND header = ListView_GetHeader(list);
    if (header) {
        SetWindowTheme(header, L"Explorer", nullptr);
        SendMessageW(header, WM_SETFONT, (WPARAM)g_fontBody, TRUE);
    }
}

void CreateListColumns() {
    AddColumns(g_lists[0], kSettlementColumns);
    HideColumnRange(g_lists[0], 0, 1);
    AddColumns(g_frozen[0], kSettlementColumns);
    HideColumnRange(g_frozen[0], 2, (int)_countof(kSettlementColumns) - 1);

    AddColumns(g_lists[1], kEventColumns);
    HideColumnRange(g_lists[1], 0, 1);
    AddColumns(g_frozen[1], kEventColumns);
    HideColumnRange(g_frozen[1], 2, (int)_countof(kEventColumns) - 1);

    AddColumns(g_lists[2], kUnitColumns);
}

LRESULT CALLBACK SearchProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
    UINT_PTR, DWORD_PTR);
LRESULT CALLBACK EventListProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
    UINT_PTR, DWORD_PTR);
LRESULT CALLBACK EventHeaderProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
    UINT_PTR, DWORD_PTR);
LRESULT CALLBACK PaneSyncProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
    UINT_PTR, DWORD_PTR);
void RefreshAll(HWND hwnd);
void SetEventHotCell(HWND list, int item, int sub);

void CommitSearchFromEdit() {
    if (!g_search) return;
    wchar_t buffer[512] = {};
    GetWindowTextW(g_search, buffer, _countof(buffer));
    std::wstring query = buffer;
    if (query == g_query) return;
    g_query = query;
    g_settlePage = 0;
    g_eventPage = 0;
    g_lastDataKey.clear();
    RefreshAll(g_main);
}

// Win11-style search field: rounded light surface, magnifier glyph and an
// accent underline while focused. The real EDIT is a borderless child.
LRESULT CALLBACK SearchHostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE: {
        if (g_search) {
            int width = LOWORD(lp);
            int height = HIWORD(lp);
            MoveWindow(g_search, S(30), S(5), std::max(10, width - S(58)),
                std::max(10, height - S(10)), TRUE);
        }
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps = {};
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect(dc, &rc, g_brBg);

        int radius = S(8);
        HBRUSH fill = CreateSolidBrush(C_EDIT);
        HPEN border = CreatePen(PS_SOLID, 1, RGB(214, 214, 214));
        HGDIOBJ oldBrush = SelectObject(dc, fill);
        HGDIOBJ oldPen = SelectObject(dc, border);
        RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(fill);
        DeleteObject(border);

        if (g_searchFocused) {
            HPEN accent = CreatePen(PS_SOLID, std::max(1, S(2)), RGB(0, 103, 192));
            HGDIOBJ oldAccent = SelectObject(dc, accent);
            MoveToEx(dc, rc.left + radius / 2, rc.bottom - S(2), nullptr);
            LineTo(dc, rc.right - radius / 2, rc.bottom - S(2));
            SelectObject(dc, oldAccent);
            DeleteObject(accent);
        }

        int cx = rc.left + S(15);
        int cy = (rc.top + rc.bottom) / 2;
        int r = S(5);
        HPEN icon = CreatePen(PS_SOLID, std::max(1, S(1)), RGB(96, 96, 96));
        HGDIOBJ oldIconPen = SelectObject(dc, icon);
        HGDIOBJ oldIconBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, cx - r, cy - r + S(1), cx + r, cy + r + S(1));
        MoveToEx(dc, cx + r - S(1), cy + r, nullptr);
        LineTo(dc, cx + r + S(3), cy + r + S(4));
        SelectObject(dc, oldIconBrush);
        SelectObject(dc, oldIconPen);
        DeleteObject(icon);

        if (g_search && GetWindowTextLengthW(g_search) > 0) {
            int bx = rc.right - S(14);
            int by = (rc.top + rc.bottom) / 2;
            int d = S(4);
            HPEN clearPen = CreatePen(PS_SOLID, std::max(1, S(1)), RGB(120, 120, 120));
            HGDIOBJ oldClear = SelectObject(dc, clearPen);
            MoveToEx(dc, bx - d, by - d, nullptr);
            LineTo(dc, bx + d + 1, by + d + 1);
            MoveToEx(dc, bx + d, by - d, nullptr);
            LineTo(dc, bx - d - 1, by + d + 1);
            SelectObject(dc, oldClear);
            DeleteObject(clearPen);
        }

        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT);
        return (LRESULT)g_brEdit;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_SETFOCUS) {
            g_searchFocused = true;
            InvalidateRect(hwnd, nullptr, TRUE);
        } else if (HIWORD(wp) == EN_KILLFOCUS) {
            g_searchFocused = false;
            InvalidateRect(hwnd, nullptr, TRUE);
        } else if (HIWORD(wp) == EN_CHANGE) {
            InvalidateRect(hwnd, nullptr, TRUE);
            KillTimer(hwnd, TIMER_SEARCH);
            SetTimer(hwnd, TIMER_SEARCH, kSearchDelayMs, nullptr);
        }
        return 0;
    case WM_TIMER:
        if (wp == TIMER_SEARCH) {
            KillTimer(hwnd, TIMER_SEARCH);
            CommitSearchFromEdit();
            return 0;
        }
        break;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && g_search) {
            POINT point = {};
            GetCursorPos(&point);
            ScreenToClient(hwnd, &point);
            RECT rc;
            GetClientRect(hwnd, &rc);
            if (GetWindowTextLengthW(g_search) > 0 &&
                point.x >= rc.right - S(28) && point.x < rc.right) {
                SetCursor(LoadCursorW(nullptr, IDC_ARROW));
                return TRUE;
            }
        }
        break;
    case WM_LBUTTONDOWN: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        int x = GET_X_LPARAM(lp);
        if (g_search && x >= rc.right - S(28) &&
            GetWindowTextLengthW(g_search) > 0) {
            SetWindowTextW(g_search, L"");
            KillTimer(hwnd, TIMER_SEARCH);
            CommitSearchFromEdit();
        }
        if (g_search) SetFocus(g_search);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void CreateControls(HWND parent) {
    g_title = CreateLabel(parent, Tr(L"app.title").c_str());
    g_brandSub = CreateLabel(parent, L"WAR3 DEATH SETTLEMENT · v2.3.0");
    g_status = CreateLabel(parent, Tr(L"server.readingDatabase").c_str());
    g_meta = CreateLabel(parent, L"");
    ShowWindow(g_status, SW_HIDE);
    ShowWindow(g_meta, SW_HIDE);
    g_appIcon = LoadIconW(g_instance, MAKEINTRESOURCEW(1));

    WNDCLASSEXW searchClass = {};
    searchClass.cbSize = sizeof(searchClass);
    searchClass.lpfnWndProc = SearchHostProc;
    searchClass.hInstance = g_instance;
    searchClass.hCursor = LoadCursorW(nullptr, IDC_IBEAM);
    searchClass.lpszClassName = L"DDHSearchHost";
    RegisterClassExW(&searchClass);

    g_searchHost = CreateWindowExW(0, L"DDHSearchHost", L"",
        WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, parent, nullptr, g_instance, nullptr);
    g_search = CreateWindowExW(0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
        0, 0, 0, 0, g_searchHost, (HMENU)(INT_PTR)ID_SEARCH, g_instance, nullptr);
    std::wstring searchCue = Tr(L"native.searchCue");
    SendMessageW(g_search, EM_SETCUEBANNER, TRUE, (LPARAM)searchCue.c_str());
    SetWindowSubclass(g_search, SearchProc, 0, 0);

    g_refresh = CreateOwnerButton(parent, ID_REFRESH, L"刷新");
    g_history = CreateWindowExW(0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED |
        CBS_HASSTRINGS | WS_VSCROLL,
        0, 0, 0, 0, parent, (HMENU)(INT_PTR)ID_HISTORY, g_instance, nullptr);
    g_live = CreateOwnerButton(parent, ID_LIVE, L"当前对局");
    ShowWindow(g_refresh, SW_HIDE);
    ShowWindow(g_history, SW_HIDE);
    ShowWindow(g_live, SW_HIDE);

    g_topHistory = CreateOwnerButton(parent, ID_TOP_HISTORY, Tr(L"actions.history").c_str());
    g_topLog = CreateOwnerButton(parent, ID_TOP_LOG, Tr(L"actions.logs").c_str());
    g_topSettings = CreateOwnerButton(parent, ID_TOP_SETTINGS, Tr(L"actions.settings").c_str());
    g_winMin = CreateOwnerButton(parent, ID_WIN_MIN, L"—");
    g_winMax = CreateOwnerButton(parent, ID_WIN_MAX, L"□");
    g_winClose = CreateOwnerButton(parent, ID_WIN_CLOSE, L"×");
    g_statusBar = CreateLabel(parent, L"", SS_LEFT | SS_NOPREFIX);

    g_nav[0] = CreateOwnerTab(parent, ID_NAV_SETTLE, Tr(L"tabs.deaths").c_str());
    g_nav[1] = CreateOwnerTab(parent, ID_NAV_EVENT, Tr(L"tabs.events").c_str());
    g_nav[2] = CreateOwnerTab(parent, ID_NAV_UNIT, Tr(L"tabs.units").c_str());

    for (int i = 0; i < 3; ++i) {
        g_lists[i] = CreateWindowExW(0, WC_LISTVIEW, L"",
            WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL |
            LVS_SHOWSELALWAYS | WS_BORDER,
            0, 0, 0, 0, parent, nullptr, g_instance, nullptr);
        StyleList(g_lists[i]);
        StyleListFrame(g_lists[i]);
    }
    for (int i = 0; i < 2; ++i) {
        g_frozen[i] = CreateWindowExW(0, WC_LISTVIEW, L"",
            WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL |
            LVS_SHOWSELALWAYS | WS_BORDER,
            0, 0, 0, 0, parent, nullptr, g_instance, nullptr);
        StyleList(g_frozen[i]);
        StyleListFrame(g_frozen[i]);
        g_hbar[i] = CreateWindowExW(0, L"SCROLLBAR", nullptr,
            WS_CHILD | SBS_HORZ, 0, 0, 0, 0,
            parent, nullptr, g_instance, nullptr);
        if (g_hbar[i]) SetWindowTheme(g_hbar[i], L"Explorer", nullptr);
    }
    WNDCLASSEXW seamClass = {};
    seamClass.cbSize = sizeof(seamClass);
    seamClass.lpfnWndProc = SeamProc;
    seamClass.hInstance = g_instance;
    seamClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    seamClass.lpszClassName = L"DDHSeam";
    RegisterClassExW(&seamClass);
    for (int i = 0; i < 2; ++i) {
        g_seam[i] = CreateWindowExW(0, L"DDHSeam", L"", WS_CHILD,
            0, 0, 0, 0, parent, nullptr, g_instance, nullptr);
    }
    CreateListColumns();
    SetWindowSubclass(g_lists[1], EventListProc, 0, 0);
    SetWindowSubclass(g_frozen[1], EventListProc, 0, 0);
    for (HWND pane : { g_lists[0], g_frozen[0], g_lists[1], g_frozen[1] }) {
        SetWindowSubclass(pane, PaneSyncProc, 6, 0);
    }
    for (HWND pane : { g_lists[1], g_frozen[1] }) {
        if (HWND eventHeader = ListView_GetHeader(pane)) {
            SetWindowSubclass(eventHeader, EventHeaderProc, 1, 0);
        }
    }
    for (HWND list : g_lists) RefreshListHeader(list);
    for (HWND list : g_frozen) RefreshListHeader(list);
    ShowWindow(g_lists[1], SW_HIDE);
    ShowWindow(g_frozen[1], SW_HIDE);

    g_bdTitle = CreateLabel(parent, Tr(L"breakdown.title").c_str());
    g_bdMeta = CreateLabel(parent, L"");
    g_bdList = CreateWindowExW(0, WC_LISTVIEW, L"",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL |
        LVS_SHOWSELALWAYS | WS_BORDER,
        0, 0, 0, 0, parent, nullptr, g_instance, nullptr);
    StyleList(g_bdList);
    StyleListFrame(g_bdList);
    AddColumns(g_bdList, kBreakdownColumns);
    RefreshListHeader(g_bdList);
    ShowWindow(g_lists[2], SW_HIDE);

    g_pageLabel = CreateLabel(parent, L"", SS_LEFT | SS_NOPREFIX);
    g_prev = CreateOwnerButton(parent, ID_PREV, Tr(L"paging.previous").c_str());
    g_next = CreateOwnerButton(parent, ID_NEXT, Tr(L"paging.next").c_str());

    RecreateFonts();
    ApplyFonts();
    UpdateColumnTexts();

    WNDCLASSEXW drawerClass = {};
    drawerClass.cbSize = sizeof(drawerClass);
    drawerClass.lpfnWndProc = HistoryDrawerProc;
    drawerClass.hInstance = g_instance;
    drawerClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    drawerClass.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    drawerClass.lpszClassName = L"DDHHistoryDrawer";
    RegisterClassExW(&drawerClass);
    g_histDrawer = CreateWindowExW(WS_EX_DLGMODALFRAME, L"DDHHistoryDrawer",
        Tr(L"actions.history").c_str(),
        WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, 0, S(560), S(700),
        parent, nullptr, g_instance, nullptr);
    ShowWindow(g_histDrawer, SW_HIDE);

    WNDCLASSEXW settingsClass = {};
    settingsClass.cbSize = sizeof(settingsClass);
    settingsClass.lpfnWndProc = SettingsDrawerProc;
    settingsClass.hInstance = g_instance;
    settingsClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    settingsClass.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    settingsClass.lpszClassName = L"DDHSettingsDrawer";
    RegisterClassExW(&settingsClass);
    g_settingsDrawer = CreateWindowExW(WS_EX_DLGMODALFRAME, L"DDHSettingsDrawer",
        Tr(L"settings.title").c_str(),
        WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, 0, S(560), S(700),
        parent, nullptr, g_instance, nullptr);
    ShowWindow(g_settingsDrawer, SW_HIDE);
}

int ListContentWidth(HWND list) {
    HWND header = list ? ListView_GetHeader(list) : nullptr;
    if (!header) return 0;
    int count = Header_GetItemCount(header);
    int total = 0;
    for (int i = 0; i < count; ++i) {
        total += ListView_GetColumnWidth(list, i);
    }
    return total;
}

bool ListNeedsHScroll(HWND list) {
    if (!list) return false;
    RECT rc = {};
    GetClientRect(list, &rc);
    return ListContentWidth(list) > rc.right;
}

int g_paneScrollY[2] = { 0, 0 };
int g_paneScrollX[2] = { 0, 0 };

bool IsPaneScrollKey(WPARAM key) {
    return key == VK_UP || key == VK_DOWN || key == VK_PRIOR ||
        key == VK_NEXT || key == VK_HOME || key == VK_END;
}

// The right pane owns the visible scrollbar. Mirror its pixel offset to the
// frozen pane with LVM_SCROLL; the frozen pane has no scrollbar of its own.
void UpdateSharedHScroll(int tab) {
    HWND right = g_lists[tab];
    HWND bar = g_hbar[tab];
    if (!right || !bar) return;
    RECT rc = {};
    GetClientRect(right, &rc);
    int page = std::max(1, (int)rc.right);
    int content = ListContentWidth(right);
    int maxPos = std::max(0, content - page);
    g_paneScrollX[tab] = std::clamp(g_paneScrollX[tab], 0, maxPos);
    SCROLLINFO si = {};
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = std::max(0, content - 1);
    si.nPage = page;
    si.nPos = g_paneScrollX[tab];
    SetScrollInfo(bar, SB_CTL, &si, TRUE);
}

void SetPaneHScroll(int tab, int target) {
    HWND right = g_lists[tab];
    if (!right) return;
    RECT rc = {};
    GetClientRect(right, &rc);
    int page = std::max(1, (int)rc.right);
    int maxPos = std::max(0, ListContentWidth(right) - page);
    int pos = std::clamp(target, 0, maxPos);
    int delta = pos - g_paneScrollX[tab];
    if (delta != 0) {
        SendMessageW(right, LVM_SCROLL, (WPARAM)(int)delta, 0);
        ShowScrollBar(right, SB_HORZ, FALSE);
        g_paneScrollX[tab] = pos;
    }
    UpdateSharedHScroll(tab);
}

void SyncPaneScroll(HWND source) {
    if (source != g_lists[0] && source != g_lists[1]) return;
    int tab = source == g_lists[1] ? 1 : 0;
    HWND frozen = g_frozen[tab];
    if (!frozen || g_syncingPaneScroll) return;
    if (ListView_GetItemCount(source) <= 0 ||
        ListView_GetItemCount(frozen) <= 0) {
        return;
    }
    POINT pt = {};
    if (!SendMessageW(source, LVM_GETORIGIN, 0, (LPARAM)&pt)) return;
    int delta = pt.y - g_paneScrollY[tab];
    if (delta == 0) return;
    g_syncingPaneScroll = true;
    SendMessageW(frozen, LVM_SCROLL, 0, (LPARAM)delta);
    // Scrolling can make the list re-show its scrollbars; hide them again.
    ShowScrollBar(frozen, SB_VERT, FALSE);
    ShowScrollBar(frozen, SB_HORZ, FALSE);
    POINT actual = {};
    if (SendMessageW(frozen, LVM_GETORIGIN, 0, (LPARAM)&actual)) {
        g_paneScrollY[tab] = actual.y;
    } else {
        g_paneScrollY[tab] += delta;
    }
    g_syncingPaneScroll = false;
}

LRESULT CALLBACK PaneSyncProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
    UINT_PTR, DWORD_PTR) {
    HWND partner = PanePartner(hwnd);
    bool frozen = IsFrozenPane(hwnd);
    if (!g_syncingPaneScroll && msg == WM_MOUSEWHEEL &&
        (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT) &&
        (hwnd == g_lists[0] || hwnd == g_lists[1])) {
        int tab = hwnd == g_lists[1] ? 1 : 0;
        int step = (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1) * S(80);
        SetPaneHScroll(tab, g_paneScrollX[tab] + step);
        return 0;
    }
    if (frozen && partner && !g_syncingPaneScroll) {
        // The frozen pane has no scrollbar; send wheel and navigation input
        // to the right pane, which then drives the frozen pane.
        if (msg == WM_MOUSEWHEEL) {
            SendMessageW(partner, WM_MOUSEWHEEL, wp, lp);
            return 0;
        }
        if (msg == WM_VSCROLL) {
            SendMessageW(partner, WM_VSCROLL, wp, lp);
            return 0;
        }
        if (msg == WM_KEYDOWN && IsPaneScrollKey(wp)) {
            SendMessageW(partner, WM_KEYDOWN, wp, lp);
            return 0;
        }
    }
    LRESULT result = DefSubclassProc(hwnd, msg, wp, lp);
    if (msg == WM_PAINT) {
        if (hwnd == g_frozen[0] || hwnd == g_lists[0]) {
            InvalidateRect(g_seam[0], nullptr, FALSE);
        } else if (hwnd == g_frozen[1] || hwnd == g_lists[1]) {
            InvalidateRect(g_seam[1], nullptr, FALSE);
        }
    }
    if (!g_syncingPaneScroll) {
        if (msg == WM_VSCROLL || msg == WM_MOUSEWHEEL) {
            SyncPaneScroll(hwnd);
        } else if (msg == WM_KEYDOWN && IsPaneScrollKey(wp)) {
            SyncPaneScroll(hwnd);
        } else if (msg == WM_SIZE && frozen) {
            ShowScrollBar(hwnd, SB_VERT, FALSE);
            ShowScrollBar(hwnd, SB_HORZ, FALSE);
        }
    }
    return result;
}

void Layout() {
    if (!g_main) return;
    RECT rc;
    GetClientRect(g_main, &rc);
    int width = rc.right - rc.left;
    int height = rc.bottom - rc.top;
    int tabY = S(8);
    int tabH = S(28);
    int statusH = S(24);
    int listX = S(12);
    int listY = tabY + tabH + S(8);
    int listW = std::max(10, width - S(24));
    int bottom = height - statusH - S(4);

    for (HWND hide : { g_title, g_brandSub, g_winMin, g_winMax, g_winClose }) {
        if (hide) ShowWindow(hide, SW_HIDE);
    }
    for (int i = 0; i < 3; ++i) {
        MoveWindow(g_nav[i], S(12) + i * S(140), tabY, S(130), tabH, TRUE);
    }
    MoveWindow(g_topSettings, width - S(244), tabY, S(100), tabH, TRUE);
    MoveWindow(g_topLog, width - S(352), tabY, S(100), tabH, TRUE);
    MoveWindow(g_topHistory, width - S(460), tabY, S(100), tabH, TRUE);
    MoveWindow(g_searchHost, width - S(780), tabY, S(310), tabH, TRUE);

    int breakdownH = g_tab == 0 ? S(210) : 0;
    int breakdownY = bottom - breakdownH;
    int pagerY = (g_tab == 0 ? breakdownY : bottom) - S(36);
    int listH = std::max(10, pagerY - listY - S(4));

    // Frozen first-two-column panes. Horizontal scrolling has no visible
    // scrollbar; it stays available through Shift+wheel.
    for (int tab = 0; tab < 2; ++tab) {
        HWND right = g_lists[tab];
        HWND frozen = g_frozen[tab];
        if (!right || !frozen) continue;
        int frozenW = FrozenPaneWidth(frozen);
        int rightX = listX + frozenW - 1;
        int rightW = std::max(10, listW - frozenW + 1);
        MoveWindow(right, rightX, listY, rightW, listH, TRUE);
        ShowScrollBar(right, SB_HORZ, FALSE);
        int rows = ListView_GetItemCount(right);
        int perPage = ListView_GetCountPerPage(right);
        if (rows > 0 && perPage > 0) {
            ShowScrollBar(right, SB_VERT, rows > perPage);
        }
        MoveWindow(frozen, listX, listY, frozenW, listH, TRUE);
        ShowScrollBar(frozen, SB_VERT, FALSE);
        ShowScrollBar(frozen, SB_HORZ, FALSE);
        if (g_hbar[tab]) {
            ShowWindow(g_hbar[tab], SW_HIDE);
            SetPaneHScroll(tab, g_paneScrollX[tab]);
        }
        if (g_seam[tab]) {
            POINT pt = { 0, 0 };
            ClientToScreen(right, &pt);
            ScreenToClient(g_main, &pt);
            RECT rcl = {};
            GetClientRect(right, &rcl);
            // Cover the frozen pane's last pixel, its border, and the right
            // pane's first few pixels of cell padding.
            MoveWindow(g_seam[tab], pt.x - 2, pt.y, 5, rcl.bottom, TRUE);
            SetWindowPos(g_seam[tab], HWND_TOP, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            ShowWindow(g_seam[tab], g_tab == tab ? SW_SHOW : SW_HIDE);
            InvalidateRect(g_seam[tab], nullptr, FALSE);
        }
    }
    MoveWindow(g_lists[2], listX, listY, listW, listH, TRUE);
    SyncPaneScroll(g_lists[0]);
    SyncPaneScroll(g_lists[1]);

    MoveWindow(g_pageLabel, listX + S(8), pagerY + S(6), S(380), S(24), TRUE);
    MoveWindow(g_prev, listX + listW - S(190), pagerY, S(86), S(26), TRUE);
    MoveWindow(g_next, listX + listW - S(98), pagerY, S(86), S(26), TRUE);
    if (g_tab == 0) {
        MoveWindow(g_bdTitle, listX + S(10), breakdownY + S(6), S(260), S(24), TRUE);
        MoveWindow(g_bdMeta, listX + S(280), breakdownY + S(6), listW - S(296), S(24), TRUE);
        MoveWindow(g_bdList, listX + S(8), breakdownY + S(36), listW - S(16),
            std::max(10, breakdownH - S(40)), TRUE);
    }
    MoveWindow(g_statusBar, S(12), height - statusH + S(4), width - S(24), S(20), TRUE);
}

void UpdatePager();
void LoadBreakdown(long long seq);
void FillBreakdownList();

void ShowTab(int tab) {
    if (tab < 0 || tab > 2) return;
    g_tab = tab;
    SetEventHotCell(nullptr, -1, -1);
    for (int i = 0; i < 3; ++i) {
        ShowWindow(g_lists[i], i == tab ? SW_SHOW : SW_HIDE);
        InvalidateRect(g_nav[i], nullptr, TRUE);
    }
    for (int i = 0; i < 2; ++i) {
        ShowWindow(g_frozen[i], i == tab ? SW_SHOW : SW_HIDE);
    }
    for (HWND wnd : { g_bdTitle, g_bdMeta, g_bdList }) {
        if (wnd) ShowWindow(wnd, tab == 0 ? SW_SHOW : SW_HIDE);
    }
    Layout();
    UpdatePager();
    if (tab == 0 && !g_settlements.empty()) {
        int selected = ListView_GetNextItem(g_lists[0], -1, LVNI_SELECTED);
        if (selected < 0) selected = 0;
        LVITEMW item = {};
        item.mask = LVIF_PARAM;
        item.iItem = selected;
        if (ListView_GetItem(g_lists[0], &item)) {
            LoadBreakdown((long long)item.lParam);
        }
    }
}

void UpdatePager() {
    int page = 0;
    int total = 0;
    if (g_tab == 0) {
        page = g_settlePage;
        total = g_settleTotal;
    } else if (g_tab == 1) {
        page = g_eventPage;
        total = g_eventTotal;
    } else {
        ShowWindow(g_pageLabel, SW_HIDE);
        ShowWindow(g_prev, SW_HIDE);
        ShowWindow(g_next, SW_HIDE);
        return;
    }
    ShowWindow(g_pageLabel, SW_SHOW);
    ShowWindow(g_prev, SW_SHOW);
    ShowWindow(g_next, SW_SHOW);
    int size = g_tab == 0 ? 200 : 500;
    int pages = total <= 0 ? 1 : (total + size - 1) / size;
    std::wstring pagerText = Trf(L"native.pager", {
        { L"total", std::to_wstring(total) },
        { L"page", std::to_wstring(page + 1) },
        { L"pages", std::to_wstring(pages) },
    });
    SetWindowTextW(g_pageLabel, pagerText.c_str());
    EnableWindow(g_prev, page > 0);
    EnableWindow(g_next, (page + 1) * size < total);
    InvalidateRect(g_prev, nullptr, TRUE);
    InvalidateRect(g_next, nullptr, TRUE);
}

void FillSettlementList(HWND list) {
    if (!list) return;
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(list);
    for (const Settlement& row : g_settlements) {
        std::wstring name = DisplayUnitName(row.name, row.code);
        LVITEMW item = {};
        item.mask = LVIF_TEXT | LVIF_PARAM;
        item.iItem = ListView_GetItemCount(list);
        std::wstring timeText = WallText(row.wall);
        item.pszText = (LPWSTR)timeText.c_str();
        item.lParam = (LPARAM)row.seq;
        int index = ListView_InsertItem(list, &item);
        ListView_SetItemText(list, index, 1, (LPWSTR)name.c_str());
        ListView_SetItemText(list, index, 2, (LPWSTR)row.code.c_str());
        std::wstring addr = Fmt(L"0x%08X", row.victim);
        ListView_SetItemText(list, index, 3, (LPWSTR)addr.c_str());
        std::wstring player = PlayerText(row.owner);
        ListView_SetItemText(list, index, 4, (LPWSTR)player.c_str());
        std::wstring kind = Tr(L"kind.death");
        ListView_SetItemText(list, index, 5, (LPWSTR)kind.c_str());
        ListView_SetItemText(list, index, 6, (LPWSTR)L"1");
        std::wstring hits = Fmt(L"%d", row.hits);
        ListView_SetItemText(list, index, 7, (LPWSTR)hits.c_str());
        std::wstring total = Num(row.total);
        ListView_SetItemText(list, index, 8, (LPWSTR)total.c_str());
        std::wstring maxHit = Num(row.maxHit);
        ListView_SetItemText(list, index, 9, (LPWSTR)maxHit.c_str());
        std::wstring peak = Num(row.peak);
        ListView_SetItemText(list, index, 10, (LPWSTR)peak.c_str());
        std::wstring dps = Num(row.dps);
        ListView_SetItemText(list, index, 11, (LPWSTR)dps.c_str());
        std::wstring life = Fmt(L"%.1f", row.lifetime);
        ListView_SetItemText(list, index, 12, (LPWSTR)life.c_str());
        std::wstring combat = Fmt(L"%.1f", row.combat);
        ListView_SetItemText(list, index, 13, (LPWSTR)combat.c_str());
    }
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
}

void UpdatePaneScrollBars(HWND right, HWND frozen) {
    if (right) {
        int rows = ListView_GetItemCount(right);
        int perPage = ListView_GetCountPerPage(right);
        if (rows > 0 && perPage > 0) {
            ShowScrollBar(right, SB_VERT, rows > perPage);
        }
        ShowScrollBar(right, SB_HORZ, FALSE);
    }
    if (frozen) {
        ShowScrollBar(frozen, SB_VERT, FALSE);
        ShowScrollBar(frozen, SB_HORZ, FALSE);
    }
    if (right == g_lists[0]) UpdateSharedHScroll(0);
    else if (right == g_lists[1]) UpdateSharedHScroll(1);
}

void FillSettlements() {
    int keepX = g_paneScrollX[0];
    FillSettlementList(g_lists[0]);
    FillSettlementList(g_frozen[0]);
    g_paneScrollY[0] = 0;
    g_paneScrollX[0] = 0;
    SendMessageW(g_lists[0], LVM_SCROLL, (WPARAM)-100000, 0);
    SetPaneHScroll(0, keepX);
    UpdatePaneScrollBars(g_lists[0], g_frozen[0]);
}

void FillEventList(HWND list) {
    if (!list) return;
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(list);
    for (const EventRow& row : g_events) {
        LVITEMW item = {};
        item.mask = LVIF_TEXT | LVIF_PARAM;
        item.iItem = ListView_GetItemCount(list);
        item.pszText = (LPWSTR)row.time.c_str();
        item.lParam = (LPARAM)row.seq;
        int index = ListView_InsertItem(list, &item);
        std::wstring victim = DisplayUnitName(row.victimName, row.victimCode);
        ListView_SetItemText(list, index, 1, (LPWSTR)victim.c_str());
        std::wstring source = DisplayUnitName(row.sourceName, row.sourceCode);
        ListView_SetItemText(list, index, 2, (LPWSTR)source.c_str());
        std::wstring composition = Fmt(L"%d / %d / %d / %s",
            row.isAttack ? 1 : 0, row.isRanged ? 1 : 0, row.attackType,
            DamageTypeText(row.damageType, row.damageMask).c_str());
        ListView_SetItemText(list, index, 3, (LPWSTR)composition.c_str());
        std::wstring depth = Fmt(L"%d", row.depth > 1 ? row.depth : 1);
        ListView_SetItemText(list, index, 4, (LPWSTR)depth.c_str());
        std::wstring amount = Num(row.amount);
        ListView_SetItemText(list, index, 5, (LPWSTR)amount.c_str());
        std::wstring engine = row.engineValid ? Num(row.engine) : L"?";
        ListView_SetItemText(list, index, 6, (LPWSTR)engine.c_str());
        std::wstring effective = row.effectiveValid ? Num(row.effective) : L"?";
        ListView_SetItemText(list, index, 7, (LPWSTR)effective.c_str());
        std::wstring net = row.hpValid ? Num(row.actual) : L"?";
        ListView_SetItemText(list, index, 8, (LPWSTR)net.c_str());
        std::wstring rate = row.rate > 0 ? CompactNum(row.rate) + L"×" : L"";
        ListView_SetItemText(list, index, 9, (LPWSTR)rate.c_str());
        std::wstring transition = row.hpValid
            ? Num(row.hpBefore) + L"→" + Num(row.hpAfter)
            : L"";
        ListView_SetItemText(list, index, 10, (LPWSTR)transition.c_str());
        std::wstring victimAddr = Fmt(L"0x%08X", row.victim);
        ListView_SetItemText(list, index, 11, (LPWSTR)victimAddr.c_str());
        std::wstring victimPlayer = PlayerText(row.victimOwner);
        ListView_SetItemText(list, index, 12, (LPWSTR)victimPlayer.c_str());
        std::wstring sourceAddr = Fmt(L"0x%08X", row.source);
        ListView_SetItemText(list, index, 13, (LPWSTR)sourceAddr.c_str());
        std::wstring sourcePlayer = PlayerText(row.sourceOwner);
        ListView_SetItemText(list, index, 14, (LPWSTR)sourcePlayer.c_str());
    }
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
}

void FillEvents() {
    if (g_hotEventList) {
        KillTimer(g_hotEventList, TIMER_HOTCELL);
        InvalidateRect(g_hotEventList, nullptr, FALSE);
    }
    g_hotEventList = nullptr;
    g_hotEventItem = -1;
    g_hotEventSub = -1;
    int keepX = g_paneScrollX[1];
    FillEventList(g_lists[1]);
    FillEventList(g_frozen[1]);
    g_paneScrollY[1] = 0;
    g_paneScrollX[1] = 0;
    SendMessageW(g_lists[1], LVM_SCROLL, (WPARAM)-100000, 0);
    SetPaneHScroll(1, keepX);
    UpdatePaneScrollBars(g_lists[1], g_frozen[1]);
}

void FillUnits() {
    SendMessageW(g_lists[2], WM_SETREDRAW, FALSE, 0);
    HWND list = g_lists[2];
    ListView_DeleteAllItems(list);
    for (const UnitRow& row : g_unitView) {
        LVITEMW item = {};
        item.mask = LVIF_TEXT | LVIF_PARAM;
        item.iItem = ListView_GetItemCount(list);
        item.pszText = (LPWSTR)row.code.c_str();
        item.lParam = (LPARAM)row.addr;
        int index = ListView_InsertItem(list, &item);
        std::wstring identity = CellText(
            UnitIdentityVue(row.name, row.title, row.code, row.illusion));
        ListView_SetItemText(list, index, 1, (LPWSTR)identity.c_str());
        bool hasDamage = row.damageMin > 0 || row.damageMax > 0;
        std::wstring damageMin = hasDamage ? CompactNum(row.damageMin) : L"?";
        ListView_SetItemText(list, index, 2, (LPWSTR)damageMin.c_str());
        std::wstring damageMax = hasDamage ? CompactNum(row.damageMax) : L"?";
        ListView_SetItemText(list, index, 3, (LPWSTR)damageMax.c_str());
        std::wstring range = row.attackRange > 0 ? CompactNum(row.attackRange) : L"?";
        ListView_SetItemText(list, index, 4, (LPWSTR)range.c_str());
        std::wstring armor = CompactNum(row.armor);
        ListView_SetItemText(list, index, 5, (LPWSTR)armor.c_str());
        std::wstring speed = row.attackSpeed > 0 ? CompactNum(row.attackSpeed) : L"?";
        ListView_SetItemText(list, index, 6, (LPWSTR)speed.c_str());
        std::wstring interval = row.attackInterval > 0
            ? CompactNum(row.attackInterval) : L"?";
        ListView_SetItemText(list, index, 7, (LPWSTR)interval.c_str());
        std::wstring frequency = L"?";
        if (row.attackSpeed > 0 && row.attackInterval > 0) {
            double capped = std::min(row.attackSpeed, 5.0);
            frequency = CompactNum(capped / row.attackInterval);
        }
        ListView_SetItemText(list, index, 8, (LPWSTR)frequency.c_str());
        std::wstring yes = Tr(L"common.yes");
        std::wstring no = Tr(L"common.no");
        ListView_SetItemText(list, index, 9, (LPWSTR)(row.locust ? yes.c_str() : no.c_str()));
        ListView_SetItemText(list, index, 10, (LPWSTR)(row.illusion ? yes.c_str() : no.c_str()));
        std::wstring player = PlayerText(row.owner);
        ListView_SetItemText(list, index, 11, (LPWSTR)player.c_str());
        std::wstring addr = Fmt(L"0x%08X", row.addr);
        ListView_SetItemText(list, index, 12, (LPWSTR)addr.c_str());
    }
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
}


void FillBreakdownList() {
    HWND list = g_bdList;
    if (!list) return;
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(list);
    for (const DetailRow& row : g_breakdown) {
        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = ListView_GetItemCount(list);
        std::wstring source = CellText(row.source);
        item.pszText = (LPWSTR)source.c_str();
        int index = ListView_InsertItem(list, &item);
        ListView_SetItemText(list, index, 1, (LPWSTR)row.isAttack.c_str());
        ListView_SetItemText(list, index, 2, (LPWSTR)row.isRanged.c_str());
        ListView_SetItemText(list, index, 3, (LPWSTR)row.attackType.c_str());
        ListView_SetItemText(list, index, 4, (LPWSTR)row.damageType.c_str());
        std::wstring count = Fmt(L"%d", row.count);
        ListView_SetItemText(list, index, 5, (LPWSTR)count.c_str());
        std::wstring raw = row.count > 0 ? Num(row.raw) : L"?";
        ListView_SetItemText(list, index, 6, (LPWSTR)raw.c_str());
        std::wstring engine = row.engineValid ? Num(row.engine) : L"?";
        ListView_SetItemText(list, index, 7, (LPWSTR)engine.c_str());
        std::wstring map = row.mapValid ? Num(row.map) : L"?";
        ListView_SetItemText(list, index, 8, (LPWSTR)map.c_str());
        std::wstring net = row.netValid ? Num(row.net) : L"?";
        ListView_SetItemText(list, index, 9, (LPWSTR)net.c_str());
        std::wstring percent = Fmt(L"%.1f%%", row.percent);
        ListView_SetItemText(list, index, 10, (LPWSTR)percent.c_str());
    }
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
}

void LoadBreakdown(long long seq) {
    g_breakdownSeq = seq;
    g_breakdown.clear();
    if (!g_bdList) return;
    const Settlement* settle = nullptr;
    for (const Settlement& row : g_settlements) {
        if (row.seq == seq) { settle = &row; break; }
    }
    if (!settle) {
        SetWindowTextW(g_bdMeta, L"");
        FillBreakdownList();
        return;
    }
    SetWindowTextW(g_bdMeta,
        CellText(UnitLabelText(settle->name, settle->code, settle->victim)).c_str());

    std::string sql =
        "SELECT source,source_code,source_name,amount,engine,final,actual,hp_before,"
        "hp_after,hp_valid,attack_type,damage_mask,flag,final_flags,unit_flags "
        "FROM game_events WHERE session_id=?1 AND victim=?2 "
        "AND hp_valid=1 AND actual>0.005";
    bool useTicks = settle->firstTick > 0 && settle->lastTick >= settle->firstTick;
    if (useTicks) sql += " AND tick_ms>=?3 AND tick_ms<=?4";
    else sql += " AND wall_ms<=?3";
    sql += " ORDER BY wall_ms,seq;";
    sqlite3_stmt* stmt = nullptr;
    if (!Prepare(sql.c_str(), &stmt)) {
        FillBreakdownList();
        return;
    }
    BindText(stmt, 1, g_activeSession);
    sqlite3_bind_int64(stmt, 2, (sqlite3_int64)settle->victim);
    if (useTicks) {
        sqlite3_bind_int64(stmt, 3, settle->firstTick);
        sqlite3_bind_int64(stmt, 4, settle->lastTick);
    } else {
        sqlite3_bind_int64(stmt, 3, settle->wall);
    }

    std::vector<DetailRow> groups;
    std::vector<std::wstring> groupIdentities;
    std::map<std::wstring, size_t> groupIndex;
    double rawTotal = 0;
    double netTotal = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        unsigned sourceAddr = (unsigned)sqlite3_column_int64(stmt, 0);
        std::wstring sourceCode = ColText(stmt, 1);
        std::wstring sourceName = Wc3Clean(ColText(stmt, 2));
        double amount = sqlite3_column_double(stmt, 3);
        double engine = sqlite3_column_double(stmt, 4);
        double finalValue = sqlite3_column_double(stmt, 5);
        double actual = sqlite3_column_double(stmt, 6);
        int attackType = sqlite3_column_int(stmt, 10);
        unsigned mask = (unsigned)sqlite3_column_int64(stmt, 11);
        long long flag = sqlite3_column_int64(stmt, 12);
        long long finalFlags = sqlite3_column_int64(stmt, 13);
        unsigned unitFlags = (unsigned)sqlite3_column_int64(stmt, 14);
        bool illusion = (unitFlags & 4) != 0;
        const UnitRow* unit = FindEventUnit(sourceCode, illusion);
        if (unit) {
            sourceName = MirrorLabelHost(
                UnitIdentityBase(unit->name, unit->title, sourceCode), illusion);
        }
        std::wstring label = !sourceName.empty()
            ? sourceName
            : !sourceCode.empty() ? sourceCode : Fmt(L"%d", sourceAddr);
        if (illusion && label.find(L"镜像") == std::wstring::npos) {
            label += L"（镜像）";
        }

        int damageType = -1;
        if (mask != 0) {
            for (int bit = 31; bit >= 0; --bit) {
                if (mask & (1u << bit)) { damageType = bit; break; }
            }
        }
        std::wstring damageTypeText = damageType >= 0
            ? Fmt(L"%d", damageType)
            : L"0x" + Fmt(L"%X", mask);
        int isAttack = (flag & 0x100) != 0 ? 1 : 0;
        int isRanged = (flag & 1) != 0 ? 1 : 0;
        std::wstring identity = LowerText(TrimText(sourceCode)) +
            (illusion ? L"\x01M" : L"\x01N");
        std::wstring key = identity + L"\x01" + std::to_wstring(isAttack) + L"\x01" +
            std::to_wstring(isRanged) + L"\x01" + std::to_wstring(attackType) +
            L"\x01" + damageTypeText;
        auto found = groupIndex.find(key);
        if (found == groupIndex.end()) {
            DetailRow group;
            group.source = label;
            group.isAttack = isAttack ? L"1" : L"0";
            group.isRanged = isRanged ? L"1" : L"0";
            group.attackType = Fmt(L"%d", attackType);
            group.damageType = damageTypeText;
            groupIndex[key] = groups.size();
            groupIdentities.push_back(identity);
            groups.push_back(group);
            found = groupIndex.find(key);
        }
        DetailRow& group = groups[found->second];
        bool engineValid = engine > 0.005;
        bool finalValid = (finalFlags & 1) != 0;
        double effective = finalValid ? finalValue : actual;
        group.count++;
        group.raw += amount;
        if (engineValid) {
            group.engine += engine;
            group.engineValid = true;
        }
        group.map += effective;
        group.mapValid = true;
        group.net += actual;
        group.netValid = true;
        rawTotal += amount;
        netTotal += actual;
    }
    sqlite3_finalize(stmt);

    std::vector<DetailRow> summaries;
    std::map<std::wstring, size_t> summaryIndex;
    for (size_t i = 0; i < groups.size(); ++i) {
        const DetailRow& group = groups[i];
        auto found = summaryIndex.find(groupIdentities[i]);
        if (found == summaryIndex.end()) {
            DetailRow summary;
            summary.source = L"Σ " + group.source;
            summary.isAttack = Tr(L"native.summary");
            summary.summary = true;
            summaryIndex[groupIdentities[i]] = summaries.size();
            summaries.push_back(summary);
            found = summaryIndex.find(groupIdentities[i]);
        }
        DetailRow& summary = summaries[found->second];
        summary.count += group.count;
        summary.raw += group.raw;
        summary.engine += group.engine;
        summary.engineValid |= group.engineValid;
        summary.map += group.map;
        summary.mapValid |= group.mapValid;
        summary.net += group.net;
        summary.netValid |= group.netValid;
    }

    auto percentOf = [&](double net, double raw) {
        return netTotal > 0 ? net / netTotal * 100.0
            : rawTotal > 0 ? raw / rawTotal * 100.0 : 0.0;
    };
    for (DetailRow& row : summaries) row.percent = percentOf(row.net, row.raw);
    for (DetailRow& row : groups) row.percent = percentOf(row.net, row.raw);
    std::stable_sort(groups.begin(), groups.end(),
        [](const DetailRow& a, const DetailRow& b) { return a.raw > b.raw; });
    std::stable_sort(summaries.begin(), summaries.end(),
        [](const DetailRow& a, const DetailRow& b) { return a.raw > b.raw; });
    g_breakdown = summaries;
    g_breakdown.insert(g_breakdown.end(), groups.begin(), groups.end());
    FillBreakdownList();
}

void ReloadHistoryCombo() {
    g_historyRows.clear();
    g_historyRows = LoadHistory();
    SendMessageW(g_history, CB_RESETCONTENT, 0, 0);
    std::wstring current = Tr(L"native.currentSession");
    int liveIndex = (int)SendMessageW(g_history, CB_ADDSTRING, 0, (LPARAM)current.c_str());
    SendMessageW(g_history, CB_SETITEMDATA, liveIndex, (LPARAM)0);
    std::wstring unknownMap = Tr(L"native.unknownMap");
    std::wstring deathsLabel = Tr(L"native.deathsCount");
    std::wstring eventsLabel = Tr(L"native.eventsCount");
    for (size_t i = 0; i < g_historyRows.size(); ++i) {
        const HistoryRec& rec = g_historyRows[i];
        std::wstring map = rec.map.empty() ? unknownMap : rec.map;
        std::wstring text = Fmt(L"%s · %s · %s %d · %s %d",
            DateText(rec.started).c_str(), map.c_str(), deathsLabel.c_str(),
            rec.settlements, eventsLabel.c_str(), rec.events);
        int index = (int)SendMessageW(g_history, CB_ADDSTRING, 0, (LPARAM)text.c_str());
        SendMessageW(g_history, CB_SETITEMDATA, index, (LPARAM)(i + 1));
    }
    int selection = 0;
    if (!g_session.empty()) {
        for (size_t i = 0; i < g_historyRows.size(); ++i) {
            if (g_historyRows[i].id == g_session) {
                selection = (int)(i + 1);
                break;
            }
        }
    }
    SendMessageW(g_history, CB_SETCURSEL, selection, 0);
}

void UpdateStatusBar() {
    wchar_t status[512] = {};
    wchar_t meta[512] = {};
    if (g_status) GetWindowTextW(g_status, status, _countof(status));
    if (g_meta) GetWindowTextW(g_meta, meta, _countof(meta));
    std::wstring text = L"● ";
    text += status;
    if (meta[0]) {
        text += L" · ";
        text += meta;
    }
    if (g_statusBar) SetWindowTextW(g_statusBar, text.c_str());
}

void RefreshAll(HWND hwnd) {
    if (g_busy) return;
    g_busy = true;
    std::wstring reading = Tr(L"server.readingDatabase");
    SetWindowTextW(g_status, reading.c_str());

    if (!OpenDb()) {
        std::wstring failed = Tr(L"native.dbOpenFailed");
        SetWindowTextW(g_status, failed.c_str());
        UpdateStatusBar();
        g_busy = false;
        return;
    }

    std::wstring session = g_session;
    if (session.empty()) session = LatestSession();
    g_activeSession = session;

    if (session.empty()) {
        std::wstring noSessions = Tr(L"native.noSessions");
        SetWindowTextW(g_status, noSessions.c_str());
        SetWindowTextW(g_meta, L"");
        g_settlements.clear();
        g_events.clear();
        g_units.clear();
        g_unitView.clear();
        FillSettlements();
        FillEvents();
        FillUnits();
        g_settleTotal = g_eventTotal = 0;
        UpdatePager();
        UpdateStatusBar();
        g_busy = false;
        return;
    }

    std::wstring map;
    int settles = 0, events = 0, units = 0;
    if (!QuerySessionMeta(session, map, settles, events, units)) {
        std::wstring readFailed = Tr(L"native.readSessionFailed");
        SetWindowTextW(g_status, readFailed.c_str());
        g_busy = false;
        return;
    }
    std::wstring mapText = map.empty() ? Tr(L"native.unknownMap") : map;
    std::wstring sid = session.size() > 12 ? session.substr(0, 12) : session;
    std::wstring mode = g_session.empty() ? Tr(L"native.live") : Tr(L"native.historyMode");
    std::wstring statusText = g_session.empty()
        ? Tr(L"server.realtime") : Tr(L"native.historyStatus");
    SetWindowTextW(g_status, statusText.c_str());
    std::wstring metaText = Trf(L"native.meta", {
        { L"mode", mode },
        { L"map", mapText },
        { L"session", sid },
        { L"deaths", std::to_wstring(settles) },
        { L"events", std::to_wstring(events) },
        { L"units", std::to_wstring(units) },
    });
    SetWindowTextW(g_meta, metaText.c_str());

    std::wstring dataKey = session + L"|" + g_query + L"|" +
        std::to_wstring(g_settlePage) + L"|" + std::to_wstring(g_eventPage) + L"|" +
        std::to_wstring(settles) + L"|" + std::to_wstring(events) + L"|" +
        std::to_wstring(units);
    if (dataKey == g_lastDataKey) {
        UpdateStatusBar();
        g_busy = false;
        return;
    }

    LoadSettlements(g_activeSession, g_query, g_settlePage, g_settlements, g_settleTotal);
    LoadEvents(g_activeSession, g_query, g_eventPage, g_events, g_eventTotal);
    LoadUnits(g_activeSession, g_units);
    BuildUnitView(g_query);
    ResolveIdentities();

    FillSettlements();
    FillEvents();
    FillUnits();
    if (!g_settlements.empty()) {
        int selected = ListView_GetNextItem(g_lists[0], -1, LVNI_SELECTED);
        if (selected < 0) selected = 0;
        g_syncingSelection = true;
        ListView_SetItemState(g_lists[0], selected,
            LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_SetItemState(g_frozen[0], selected,
            LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        g_syncingSelection = false;
        LVITEMW item = {};
        item.mask = LVIF_PARAM;
        item.iItem = selected;
        if (ListView_GetItem(g_lists[0], &item)) {
            LoadBreakdown((long long)item.lParam);
        }
    } else {
        g_breakdown.clear();
        FillBreakdownList();
        SetWindowTextW(g_bdMeta, L"");
    }
    UpdatePager();
    UpdateStatusBar();
    g_lastDataKey = dataKey;
    g_busy = false;
    (void)hwnd;
}

// Auto refresh only while the active list is still at its first row and the
// paged tabs are on page 1; otherwise the user's scroll/page position wins.
bool CanAutoRefresh() {
    if (g_tab == 0 && g_settlePage > 0) return false;
    if (g_tab == 1 && g_eventPage > 0) return false;
    HWND list = (g_tab >= 0 && g_tab < 3) ? g_lists[g_tab] : nullptr;
    if (list && ListView_GetItemCount(list) > 0) {
        if (ListView_GetTopIndex(list) > 0) return false;
    }
    return true;
}

void ShowDetail(HWND owner, long long seq);

LRESULT CALLBACK SearchProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
    UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        KillTimer(g_searchHost, TIMER_SEARCH);
        CommitSearchFromEdit();
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
        SetWindowTextW(hwnd, L"");
        KillTimer(g_searchHost, TIMER_SEARCH);
        CommitSearchFromEdit();
        return 0;
    }
    if (msg == WM_CHAR && (wp == VK_RETURN || wp == VK_ESCAPE)) return 0;
    return DefSubclassProc(hwnd, msg, wp, lp);
}

std::string SqlQuotedUtf8(const std::wstring& value) {
    std::string utf8 = ToU8(value);
    std::string escaped;
    escaped.reserve(utf8.size());
    for (char ch : utf8) {
        if (ch == '\'') escaped += "''";
        else escaped += ch;
    }
    return escaped;
}

std::string EventFilterSql() {
    std::string sql;
    if (g_victimFilter.active && g_victimFilter.byAddress) {
        sql += "AND victim=" + std::to_string(g_victimFilter.address) + " ";
    } else if (g_victimFilter.active && !g_victimFilter.code.empty()) {
        sql += "AND lower(victim_code)=lower('" +
            SqlQuotedUtf8(g_victimFilter.code) + "') ";
        sql += "AND (CASE WHEN (unit_flags & 2)<>0 THEN 1 ELSE 0 END)=";
        sql += g_victimFilter.illusion ? "1 " : "0 ";
    }
    if (g_sourceFilter.active && !g_sourceFilter.code.empty()) {
        sql += "AND lower(source_code)=lower('" +
            SqlQuotedUtf8(g_sourceFilter.code) + "') ";
        sql += "AND (CASE WHEN (unit_flags & 4)<>0 THEN 1 ELSE 0 END)=";
        sql += g_sourceFilter.illusion ? "1 " : "0 ";
    }
    return sql;
}

void InvalidateEventHeader() {
    for (HWND pane : { g_lists[1], g_frozen[1] }) {
        HWND header = pane ? ListView_GetHeader(pane) : nullptr;
        if (header) InvalidateRect(header, nullptr, TRUE);
    }
}

void ClearEventFilter(bool victim) {
    EventFilter& filter = victim ? g_victimFilter : g_sourceFilter;
    if (!filter.active) return;
    filter = EventFilter();
    g_eventPage = 0;
    g_lastDataKey.clear();
    RefreshAll(g_main);
    InvalidateEventHeader();
}

void SetEventHotCell(HWND list, int item, int sub);

bool ApplyEventFilterFromRow(HWND list, int itemIndex, int subItem) {
    if (!list) return false;
    LVITEMW item = {};
    item.mask = LVIF_PARAM;
    item.iItem = itemIndex;
    if (!ListView_GetItem(list, &item)) return false;
    long long seq = (long long)item.lParam;
    const EventRow* row = nullptr;
    for (const EventRow& candidate : g_events) {
        if (candidate.seq == seq) {
            row = &candidate;
            break;
        }
    }
    if (!row) return false;
    bool victim = subItem == 1;
    const std::wstring& code = victim ? row->victimCode : row->sourceCode;
    if (code.empty()) return false;
    EventFilter& filter = victim ? g_victimFilter : g_sourceFilter;
    filter.active = true;
    filter.code = code;
    filter.illusion = victim ? row->victimIllusion : row->sourceIllusion;
    std::wstring label = victim
        ? DisplayUnitName(row->victimName, row->victimCode)
        : DisplayUnitName(row->sourceName, row->sourceCode);
    if (label.empty()) {
        label = Fmt(L"0x%08X", victim ? row->victim : row->source);
    }
    filter.label = label;
    g_eventPage = 0;
    SetEventHotCell(nullptr, -1, -1);
    g_lastDataKey.clear();
    RefreshAll(g_main);
    InvalidateEventHeader();
    return true;
}

// Death settlement drill-down: show this unit instance's events. Filtering by
// address is exact; fall back to type code when the settlement has no address.
bool ApplyVictimFilterFromSettlement(long long seq) {
    const Settlement* row = nullptr;
    for (const Settlement& candidate : g_settlements) {
        if (candidate.seq == seq) {
            row = &candidate;
            break;
        }
    }
    if (!row) return false;

    EventFilter filter;
    filter.active = true;
    if (row->victim != 0) {
        filter.byAddress = true;
        filter.address = row->victim;
    } else if (!row->code.empty()) {
        filter.code = row->code;
    } else {
        return false;
    }
    filter.label = DisplayUnitName(row->name, row->code);
    if (filter.label.empty()) filter.label = Fmt(L"0x%08X", row->victim);

    g_victimFilter = filter;
    g_eventPage = 0;
    SetEventHotCell(nullptr, -1, -1);
    g_lastDataKey.clear();
    ShowTab(1);
    RefreshAll(g_main);
    InvalidateEventHeader();
    return true;
}

int EventLinkSub(HWND list) {
    return list == g_frozen[1] ? 1 : 2;
}

bool& EventPaneTracking(HWND list) {
    return g_eventPaneTracking[list == g_frozen[1] ? 1 : 0];
}

void SetEventHotCell(HWND list, int item, int sub) {
    if (list && item < 0) list = nullptr;
    HWND old = g_hotEventList;
    if (old == list && item == g_hotEventItem && sub == g_hotEventSub) {
        if (list) SetTimer(list, TIMER_HOTCELL, 100, nullptr);
        return;
    }
    // Poll while a link is hot so releasing Ctrl (without moving the mouse)
    // removes the blue underline and the hand cursor promptly.
    if (old && old != list) {
        KillTimer(old, TIMER_HOTCELL);
        InvalidateRect(old, nullptr, FALSE);
    }
    if (list) SetTimer(list, TIMER_HOTCELL, 100, nullptr);
    g_hotEventList = list;
    g_hotEventItem = list ? item : -1;
    g_hotEventSub = list ? sub : -1;
    // Do not call ListView_RedrawItems from a mouse handler; invalidating the
    // list is enough and avoids re-entering COMCTL32 paint code.
    if (list) InvalidateRect(list, nullptr, FALSE);
}

void UpdateEventHotCell(HWND list, int x, int y) {
    if (!list || !(GetAsyncKeyState(VK_CONTROL) & 0x8000)) {
        SetEventHotCell(nullptr, -1, -1);
        return;
    }
    LVHITTESTINFO hit = {};
    hit.pt.x = x;
    hit.pt.y = y;
    ListView_SubItemHitTest(list, &hit);
    if (hit.iItem >= 0 && hit.iSubItem == EventLinkSub(list)) {
        SetEventHotCell(list, hit.iItem, hit.iSubItem);
    } else {
        SetEventHotCell(nullptr, -1, -1);
    }
}

RECT EventChipRect(HWND header, int column, const std::wstring& label) {
    RECT chip = {};
    RECT item = {};
    if (!header || !Header_GetItemRect(header, column, &item)) return chip;
    int width = item.right - item.left;
    // The panes hide columns by setting their width to zero; never draw or
    // hit-test a filter chip in a hidden column.
    if (width < S(24)) return chip;
    int maxWidth = std::min(S(150), std::max(S(40), width - S(70)));
    int textWidth = 0;
    HDC dc = GetDC(header);
    if (dc) {
        HGDIOBJ oldFont = SelectObject(dc, g_fontBody);
        std::wstring text = CellText(label);
        SIZE size = {};
        if (GetTextExtentPoint32W(dc, text.c_str(), (int)text.size(), &size)) {
            textWidth = size.cx;
        }
        SelectObject(dc, oldFont);
        ReleaseDC(header, dc);
    }
    int chipWidth = std::max(S(36), std::min(maxWidth, textWidth + S(28)));
    int chipHeight = S(16);
    chip.right = item.right - S(4);
    chip.left = chip.right - chipWidth;
    chip.bottom = item.bottom - S(2);
    chip.top = chip.bottom - chipHeight;
    return chip;
}

bool EventChipHit(HWND header, POINT point, bool* victim) {
    if (g_victimFilter.active) {
        RECT chip = EventChipRect(header, 1, g_victimFilter.label);
        if (PtInRect(&chip, point)) {
            if (victim) *victim = true;
            return true;
        }
    }
    if (g_sourceFilter.active) {
        RECT chip = EventChipRect(header, 2, g_sourceFilter.label);
        if (PtInRect(&chip, point)) {
            if (victim) *victim = false;
            return true;
        }
    }
    return false;
}

// The header's click notification is HDN_ITEMCLICK, but handling the button
// message here gives us exact client coordinates and lets a chip click win
// over the default column click.
LRESULT CALLBACK EventHeaderProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
    UINT_PTR, DWORD_PTR) {
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP ||
        msg == WM_LBUTTONDBLCLK) {
        POINT point = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        bool victim = false;
        if (EventChipHit(hwnd, point, &victim)) {
            // Swallow the press so the header does not enter its pressed /
            // column-click path, then clear the filter after returning.
            if (msg == WM_LBUTTONUP) {
                PostMessageW(g_main, WM_CLEAR_EVENT_FILTER, victim ? 1 : 0, 0);
            }
            return 0;
        }
    } else if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) {
        POINT point = {};
        GetCursorPos(&point);
        ScreenToClient(hwnd, &point);
        bool victim = false;
        if (EventChipHit(hwnd, point, &victim)) {
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return TRUE;
        }
    }
    (void)wp;
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void DrawEventFilterChip(HDC dc, HWND header, int column, const std::wstring& label) {
    RECT chip = EventChipRect(header, column, label);
    if (chip.right <= chip.left || chip.bottom <= chip.top) return;

    int radius = S(6);
    HBRUSH fill = CreateSolidBrush(RGB(229, 241, 251));
    HPEN border = CreatePen(PS_SOLID, 1, C_GOLD);
    HGDIOBJ oldBrush = SelectObject(dc, fill);
    HGDIOBJ oldPen = SelectObject(dc, border);
    RoundRect(dc, chip.left, chip.top, chip.right, chip.bottom, radius, radius);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(fill);
    DeleteObject(border);

    HGDIOBJ oldFont = SelectObject(dc, g_fontBody);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(0, 90, 158));
    RECT textRc = chip;
    textRc.left += S(6);
    textRc.right -= S(18);
    std::wstring text = CellText(label);
    DrawTextW(dc, text.c_str(), -1, &textRc,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    int cx = chip.right - S(10);
    int cy = (chip.top + chip.bottom) / 2;
    int d = S(3);
    HPEN closePen = CreatePen(PS_SOLID, std::max(1, S(1)), RGB(0, 90, 158));
    HGDIOBJ oldClose = SelectObject(dc, closePen);
    MoveToEx(dc, cx - d, cy - d, nullptr);
    LineTo(dc, cx + d + 1, cy + d + 1);
    MoveToEx(dc, cx + d, cy - d, nullptr);
    LineTo(dc, cx - d - 1, cy + d + 1);
    SelectObject(dc, oldClose);
    DeleteObject(closePen);
    SelectObject(dc, oldFont);
}

LRESULT DrawEventHeader(NMCUSTOMDRAW* cd) {
    if (!cd) return CDRF_DODEFAULT;
    if (cd->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
    if (cd->dwDrawStage == CDDS_ITEMPREPAINT) return CDRF_NOTIFYPOSTPAINT;
    if (cd->dwDrawStage == CDDS_ITEMPOSTPAINT) {
        int column = (int)cd->dwItemSpec;
        HWND header = cd->hdr.hwndFrom;
        if (column == 1 && g_victimFilter.active) {
            DrawEventFilterChip(cd->hdc, header, column, g_victimFilter.label);
        } else if (column == 2 && g_sourceFilter.active) {
            DrawEventFilterChip(cd->hdc, header, column, g_sourceFilter.label);
        }
    }
    return CDRF_DODEFAULT;
}

bool HandleEventHeaderClick(HWND header) {
    if (!header) return false;
    POINT point = {};
    GetCursorPos(&point);
    ScreenToClient(header, &point);
    bool victim = false;
    if (EventChipHit(header, point, &victim)) {
        ClearEventFilter(victim);
        return true;
    }
    return false;
}

LRESULT CALLBACK EventListProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
    UINT_PTR, DWORD_PTR) {
    switch (msg) {
    case WM_MOUSEMOVE:
        UpdateEventHotCell(hwnd, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (!EventPaneTracking(hwnd)) {
            TRACKMOUSEEVENT track = {};
            track.cbSize = sizeof(track);
            track.dwFlags = TME_LEAVE;
            track.hwndTrack = hwnd;
            TrackMouseEvent(&track);
            EventPaneTracking(hwnd) = true;
        }
        break;
    case WM_MOUSELEAVE:
        EventPaneTracking(hwnd) = false;
        if (g_hotEventList == hwnd) SetEventHotCell(nullptr, -1, -1);
        break;
    case WM_TIMER:
        if (wp == TIMER_HOTCELL) {
            if ((g_hotEventList != hwnd) ||
                !(GetAsyncKeyState(VK_CONTROL) & 0x8000)) {
                if (g_hotEventList == hwnd) SetEventHotCell(nullptr, -1, -1);
                break;
            }
            POINT point = {};
            GetCursorPos(&point);
            ScreenToClient(hwnd, &point);
            LVHITTESTINFO hit = {};
            hit.pt = point;
            ListView_SubItemHitTest(hwnd, &hit);
            if (hit.iItem >= 0 && hit.iSubItem == EventLinkSub(hwnd)) {
                SetEventHotCell(hwnd, hit.iItem, hit.iSubItem);
            } else {
                SetEventHotCell(nullptr, -1, -1);
            }
            break;
        }
        break;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT point = {};
            GetCursorPos(&point);
            ScreenToClient(hwnd, &point);
            LVHITTESTINFO hit = {};
            hit.pt = point;
            ListView_SubItemHitTest(hwnd, &hit);
            bool linkable = hit.iItem >= 0 &&
                hit.iSubItem == EventLinkSub(hwnd);
            if (linkable && (GetAsyncKeyState(VK_CONTROL) & 0x8000)) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_NOTIFY: {
        NMHDR* header = (NMHDR*)lp;
        if (header->hwndFrom == ListView_GetHeader(hwnd)) {
            if (header->code == NM_CUSTOMDRAW) {
                return DrawEventHeader((NMCUSTOMDRAW*)lp);
            }
            // Header clicks are HDN_ITEMCLICK (0U-322 in Unicode builds), not
            // the list view's NM_CLICK (0U-2); accept both as a fallback.
            if ((header->code == HDN_ITEMCLICK || header->code == NM_CLICK) &&
                HandleEventHeaderClick(header->hwndFrom)) {
                return 0;
            }
        }
        break;
    }
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void DrawOwnerButton(const DRAWITEMSTRUCT* item) {
    if (!item) return;
    int id = GetDlgCtrlID(item->hwndItem);
    bool selected = id == ID_NAV_SETTLE && g_tab == 0 ||
        id == ID_NAV_EVENT && g_tab == 1 ||
        id == ID_NAV_UNIT && g_tab == 2;
    bool pressed = (item->itemState & ODS_SELECTED) != 0;
    bool disabled = (item->itemState & ODS_DISABLED) != 0;

    HDC dc = item->hDC;
    RECT rc = item->rcItem;
    COLORREF background = C_PANEL;
    if (selected) {
        background = pressed ? RGB(0, 103, 192) : C_GOLD;
    } else if (pressed) {
        background = RGB(235, 235, 235);
    }
    HBRUSH parent = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, parent);
    DeleteObject(parent);

    HBRUSH brush = CreateSolidBrush(background);
    HPEN pen = CreatePen(PS_SOLID, 1, selected ? C_GOLD : RGB(214, 214, 214));
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, S(8), S(8));
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(brush);
    DeleteObject(pen);

    wchar_t text[128] = {};
    GetWindowTextW(item->hwndItem, text, _countof(text));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, disabled ? C_MUTED : (selected ? RGB(255, 255, 255) : C_TEXT));
    HGDIOBJ oldFont = SelectObject(dc, g_fontBold);
    RECT textRc = rc;
    DrawTextW(dc, text, -1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont);
}

void DrawComboItem(const DRAWITEMSTRUCT* item, bool closed) {
    if (!item) return;
    if (item->itemID == (UINT)-1) {
        // Draw the closed selection.
        wchar_t text[512] = {};
        int sel = (int)SendMessageW(item->hwndItem, CB_GETCURSEL, 0, 0);
        if (sel >= 0) {
            SendMessageW(item->hwndItem, CB_GETLBTEXT, sel, (LPARAM)text);
        }
        RECT rc = item->rcItem;
        HBRUSH brush = CreateSolidBrush(C_EDIT);
        FillRect(item->hDC, &rc, brush);
        DeleteObject(brush);
        SetBkMode(item->hDC, TRANSPARENT);
        SetTextColor(item->hDC, C_TEXT);
        RECT textRc = rc;
        textRc.left += S(6);
        DrawTextW(item->hDC, text, -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        return;
    }
    bool selected = (item->itemState & ODS_SELECTED) != 0;
    RECT rc = item->rcItem;
    HBRUSH brush = CreateSolidBrush(selected ? C_SEL : C_PANEL);
    FillRect(item->hDC, &rc, brush);
    DeleteObject(brush);
    wchar_t text[512] = {};
    SendMessageW(item->hwndItem, CB_GETLBTEXT, item->itemID, (LPARAM)text);
    SetBkMode(item->hDC, TRANSPARENT);
    SetTextColor(item->hDC, selected ? C_GOLD : C_TEXT);
    RECT textRc = rc;
    textRc.left += S(6);
    DrawTextW(item->hDC, text, -1, &textRc,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    (void)closed;
}

LRESULT CALLBACK DetailProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    DetailData* data = (DetailData*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        data = (DetailData*)cs->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)data);
        int dark = 1;
        DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
        data->titleWnd = CreateLabel(hwnd, data->title.c_str());
        data->metaWnd = CreateLabel(hwnd, data->meta.c_str());
        data->list = CreateWindowExW(0, WC_LISTVIEW, L"",
            WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_BORDER,
            0, 0, 0, 0, hwnd, nullptr, g_instance, nullptr);
        StyleList(data->list);
        StyleListFrame(data->list);
        SendMessageW(data->list, WM_SETFONT, (WPARAM)g_fontBody, TRUE);
        AddColumns(data->list, kDetailColumns);
        UpdateColumns(data->list, kDetailColumns);
        RefreshListHeader(data->list);
        for (const DetailRow& row : data->rows) {
            LVITEMW item = {};
            item.mask = LVIF_TEXT;
            item.iItem = ListView_GetItemCount(data->list);
            item.pszText = (LPWSTR)row.source.c_str();
            int index = ListView_InsertItem(data->list, &item);
            std::wstring count = Fmt(L"%d", row.count);
            ListView_SetItemText(data->list, index, 1, (LPWSTR)count.c_str());
            std::wstring raw = Num(row.raw);
            ListView_SetItemText(data->list, index, 2, (LPWSTR)raw.c_str());
            std::wstring engine = Num(row.engine);
            ListView_SetItemText(data->list, index, 3, (LPWSTR)engine.c_str());
            std::wstring net = Num(row.net);
            ListView_SetItemText(data->list, index, 4, (LPWSTR)net.c_str());
            std::wstring percent = Fmt(L"%.2f%%", row.percent);
            ListView_SetItemText(data->list, index, 5, (LPWSTR)percent.c_str());
        }
        SendMessageW(data->titleWnd, WM_SETFONT, (WPARAM)g_fontTitle, TRUE);
        SendMessageW(data->metaWnd, WM_SETFONT, (WPARAM)g_fontBody, TRUE);
        return 0;
    }
    case WM_SIZE: {
        if (!data) return 0;
        int width = LOWORD(lp);
        int height = HIWORD(lp);
        MoveWindow(data->titleWnd, S(14), S(8), width - S(28), S(30), TRUE);
        MoveWindow(data->metaWnd, S(14), S(40), width - S(28), S(22), TRUE);
        MoveWindow(data->list, S(12), S(70), width - S(24), height - S(82), TRUE);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, (HWND)lp == data->titleWnd ? C_GOLD : C_MUTED);
        return (LRESULT)g_brBg;
    }
    case WM_DRAWITEM: {
        return 0;
    }
    case WM_NOTIFY: {
        NMHDR* header = (NMHDR*)lp;
        if (header->code == NM_CUSTOMDRAW && data && data->list) {
            return 0;
        }
        if (false) {
            HWND listHeader = ListView_GetHeader(data->list);
            if (header->hwndFrom == listHeader) {
                NMCUSTOMDRAW* hcd = (NMCUSTOMDRAW*)lp;
                if (hcd->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
                if (hcd->dwDrawStage == CDDS_ITEMPREPAINT) {
                    RECT rc = hcd->rc;
                    HBRUSH back = CreateSolidBrush(C_PANEL);
                    FillRect(hcd->hdc, &rc, back);
                    DeleteObject(back);
                    HPEN pen = CreatePen(PS_SOLID, 1, C_LINE);
                    HGDIOBJ oldPen = SelectObject(hcd->hdc, pen);
                    MoveToEx(hcd->hdc, rc.left, rc.bottom - 1, nullptr);
                    LineTo(hcd->hdc, rc.right, rc.bottom - 1);
                    SelectObject(hcd->hdc, oldPen);
                    DeleteObject(pen);
                    wchar_t text[256] = {};
                    HDITEMW hi = {};
                    hi.mask = HDI_TEXT;
                    hi.pszText = text;
                    hi.cchTextMax = _countof(text);
                    Header_GetItem(listHeader, (int)hcd->dwItemSpec, &hi);
                    SetBkMode(hcd->hdc, TRANSPARENT);
                    SetTextColor(hcd->hdc, C_GOLD);
                    HGDIOBJ oldFont = SelectObject(hcd->hdc, g_fontBold);
                    RECT tr = rc;
                    tr.left += S(8);
                    DrawTextW(hcd->hdc, text, -1, &tr,
                        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    SelectObject(hcd->hdc, oldFont);
                    return CDRF_SKIPDEFAULT;
                }
                return 0;
            }
            NMLVCUSTOMDRAW* cd = (NMLVCUSTOMDRAW*)lp;
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                if (cd->nmcd.uItemState & CDIS_SELECTED) {
                    cd->clrTextBk = C_SEL;
                    cd->clrText = C_TEXT;
                } else if (cd->nmcd.dwItemSpec == 0) {
                    cd->clrTextBk = C_ALT;
                    cd->clrText = C_GOLD;
                } else {
                    cd->clrTextBk = C_GRID;
                    cd->clrText = C_TEXT;
                }
                return CDRF_DODEFAULT;
            }
        }
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* info = (MINMAXINFO*)lp;
        info->ptMinTrackSize.x = S(720);
        info->ptMinTrackSize.y = S(420);
        return 0;
    }
    case WM_DESTROY:
        if (g_detail == hwnd) g_detail = nullptr;
        if (data) {
            delete data;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ShowDetail(HWND owner, long long seq) {
    const Settlement* found = nullptr;
    for (const Settlement& row : g_settlements) {
        if (row.seq == seq) { found = &row; break; }
    }
    if (!found) return;
    if (g_detail && IsWindow(g_detail)) {
        SetForegroundWindow(g_detail);
        return;
    }

    DetailData* data = new DetailData();
    data->title = Tr(L"breakdown.title") + L" · " +
        UnitText(found->name, found->code, found->victim);
    data->meta = Trf(L"native.detailMeta", {
        { L"time", WallText(found->wall) },
        { L"total", Num(found->total) },
        { L"hits", std::to_wstring(found->hits) },
        { L"maxHit", Num(found->maxHit) },
        { L"worst", Num(found->peak) },
    });

    std::string sql =
        "SELECT source_code,source_name,COUNT(*),SUM(amount),SUM(engine),"
        "SUM(CASE WHEN hp_valid=1 THEN hp_before-hp_after ELSE final END) "
        "FROM game_events WHERE session_id=?1 AND victim=?2";
    sqlite3_stmt* stmt = nullptr;
    if (!Prepare(sql.c_str(), &stmt)) {
        delete data;
        return;
    }
    // Re-prepare with the optional tick window.
    sqlite3_finalize(stmt);
    bool useTicks = found->firstTick > 0 && found->lastTick >= found->firstTick;
    if (useTicks) {
        sql += " AND tick_ms>=?3 AND tick_ms<=?4";
    }
    sql += " GROUP BY source_code,source_name ORDER BY SUM(amount) DESC;";
    if (!Prepare(sql.c_str(), &stmt)) {
        delete data;
        return;
    }
    BindText(stmt, 1, g_activeSession);
    sqlite3_bind_int64(stmt, 2, (sqlite3_int64)found->victim);
    if (useTicks) {
        sqlite3_bind_int64(stmt, 3, found->firstTick);
        sqlite3_bind_int64(stmt, 4, found->lastTick);
    }
    double totalRaw = 0;
    std::vector<DetailRow> rows;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        DetailRow row;
        std::wstring code = ColText(stmt, 0);
        std::wstring name = ColText(stmt, 1);
        row.source = UnitText(name, code, 0);
        row.count = sqlite3_column_int(stmt, 2);
        row.raw = sqlite3_column_double(stmt, 3);
        row.engine = sqlite3_column_double(stmt, 4);
        row.net = sqlite3_column_double(stmt, 5);
        totalRaw += row.raw;
        rows.push_back(row);
    }
    sqlite3_finalize(stmt);

    double totalEngine = 0, totalNet = 0;
    int totalCount = 0;
    for (DetailRow& row : rows) {
        row.percent = totalRaw > 0 ? row.raw / totalRaw * 100.0 : 0;
        totalEngine += row.engine;
        totalNet += row.net;
        totalCount += row.count;
    }
    DetailRow summary;
    summary.source = Tr(L"native.summary");
    summary.count = totalCount;
    summary.raw = totalRaw;
    summary.engine = totalEngine;
    summary.net = totalNet;
    summary.percent = totalRaw > 0 ? 100.0 : 0;
    summary.summary = true;
    data->rows.push_back(summary);
    for (const DetailRow& row : rows) data->rows.push_back(row);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DetailProc;
    wc.hInstance = g_instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(g_instance, MAKEINTRESOURCEW(1));
    wc.hbrBackground = g_brBg;
    wc.lpszClassName = L"DDHNativeDetail";
    RegisterClassExW(&wc);

    RECT ownerRect;
    GetWindowRect(owner, &ownerRect);
    int width = S(980), height = S(620);
    int x = ownerRect.left + ((ownerRect.right - ownerRect.left) - width) / 2;
    int y = ownerRect.top + ((ownerRect.bottom - ownerRect.top) - height) / 2;
    g_detail = CreateWindowExW(WS_EX_DLGMODALFRAME, L"DDHNativeDetail",
        Tr(L"breakdown.title").c_str(),
        WS_OVERLAPPEDWINDOW, x, y, width, height, owner, nullptr, g_instance, data);
    if (!g_detail) {
        delete data;
        return;
    }
    ShowWindow(g_detail, SW_SHOW);
    UpdateWindow(g_detail);
}


void FillHistoryDrawer() {
    if (!g_histList) return;
    ListView_DeleteAllItems(g_histList);
    std::wstring current = Tr(L"native.currentSession");
    std::wstring live = Tr(L"native.live");
    std::wstring unknownMap = Tr(L"native.unknownMap");
    LVITEMW item = {};
    item.mask = LVIF_TEXT | LVIF_PARAM;
    item.iItem = 0;
    item.pszText = (LPWSTR)current.c_str();
    item.lParam = -1;
    ListView_InsertItem(g_histList, &item);
    ListView_SetItemText(g_histList, 0, 1, (LPWSTR)live.c_str());
    for (size_t i = 0; i < g_historyRows.size(); ++i) {
        const HistoryRec& rec = g_historyRows[i];
        std::wstring map = rec.map.empty() ? unknownMap : rec.map;
        int index = ListView_GetItemCount(g_histList);
        LVITEMW row = {};
        row.mask = LVIF_TEXT | LVIF_PARAM;
        row.iItem = index;
        std::wstring when = DateText(rec.started);
        row.pszText = (LPWSTR)when.c_str();
        row.lParam = (LPARAM)i;
        int at = ListView_InsertItem(g_histList, &row);
        ListView_SetItemText(g_histList, at, 1, (LPWSTR)map.c_str());
        std::wstring deaths = Fmt(L"%d", rec.settlements);
        ListView_SetItemText(g_histList, at, 2, (LPWSTR)deaths.c_str());
        std::wstring events = Fmt(L"%d", rec.events);
        ListView_SetItemText(g_histList, at, 3, (LPWSTR)events.c_str());
    }
}

void LoadHistoryIndex(int index) {
    if (index < 0) {
        g_session.clear();
        SetTimer(g_main, TIMER_REFRESH, 1500, nullptr);
    } else if ((size_t)index < g_historyRows.size()) {
        g_session = g_historyRows[index].id;
        KillTimer(g_main, TIMER_REFRESH);
    }
    g_settlePage = 0;
    g_eventPage = 0;
    g_victimFilter = EventFilter();
    g_sourceFilter = EventFilter();
    RefreshAll(g_main);
    if (g_histDrawer) ShowWindow(g_histDrawer, SW_HIDE);
    g_histOpen = false;
}

void PositionHistoryDrawer() {
    if (!g_histDrawer) return;
    RECT mainRect;
    GetWindowRect(g_main, &mainRect);
    int width = S(560);
    int height = S(700);
    int left = mainRect.left + ((mainRect.right - mainRect.left) - width) / 2;
    int top = mainRect.top + ((mainRect.bottom - mainRect.top) - height) / 2;
    MoveWindow(g_histDrawer, left, top, width, height, TRUE);
}

void ToggleHistoryDrawer() {
    if (!g_histDrawer) return;
    if (IsWindowVisible(g_histDrawer)) {
        ShowWindow(g_histDrawer, SW_HIDE);
        g_histOpen = false;
        return;
    }
    g_historyRows = LoadHistory();
    FillHistoryDrawer();
    PositionHistoryDrawer();
    ShowWindow(g_histDrawer, SW_SHOW);
    BringWindowToTop(g_histDrawer);
    SetWindowPos(g_histDrawer, HWND_TOP, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    UpdateWindow(g_histDrawer);
    g_histOpen = true;
}

LRESULT CALLBACK HistoryDrawerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_histList = CreateWindowExW(0, WC_LISTVIEW, L"",
            WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_BORDER,
            0, 0, 0, 0, hwnd, nullptr, g_instance, nullptr);
        StyleList(g_histList);
        StyleListFrame(g_histList);
        SendMessageW(g_histList, WM_SETFONT, (WPARAM)g_fontBody, TRUE);
        AddColumns(g_histList, kHistoryColumns);
        UpdateColumns(g_histList, kHistoryColumns);
        RefreshListHeader(g_histList);
        return 0;
    case WM_SIZE:
        MoveWindow(g_histList, S(16), S(16), LOWORD(lp) - S(32),
            HIWORD(lp) - S(32), TRUE);
        return 0;
    case WM_CLOSE:
        ShowWindow(hwnd, SW_HIDE);
        g_histOpen = false;
        return 0;
    case WM_NOTIFY: {
        NMHDR* header = (NMHDR*)lp;
        if (header->hwndFrom == g_histList && header->code == NM_DBLCLK) {
            NMITEMACTIVATE* activate = (NMITEMACTIVATE*)lp;
            if (activate->iItem >= 0) {
                LVITEMW item = {};
                item.mask = LVIF_PARAM;
                item.iItem = activate->iItem;
                if (ListView_GetItem(g_histList, &item)) {
                    LoadHistoryIndex((int)item.lParam);
                }
            }
        }
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}


std::wstring ReadSetting(const wchar_t* key, const wchar_t* fallback) {
    if (!g_db && !OpenDb()) return fallback;
    sqlite3_stmt* stmt = nullptr;
    if (!Prepare("SELECT value FROM app_settings WHERE key=?1 LIMIT 1;", &stmt)) return fallback;
    BindText(stmt, 1, key);
    std::wstring value = fallback;
    if (sqlite3_step(stmt) == SQLITE_ROW) value = ColText(stmt, 0);
    sqlite3_finalize(stmt);
    return value;
}

void SetCheck(HWND box, bool on) {
    if (box) SendMessageW(box, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
}

bool IsChecked(HWND box) {
    return box && SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void FillSettingsControls() {
    if (!g_setLang) return;
    const wchar_t* languages[] = { L"CN", L"EN", L"RU", L"SE", L"DE", L"VN", L"KR", L"ES", L"PT" };
    const wchar_t* languageLabels[] = { L"中文", L"English", L"Русский", L"Svenska", L"Deutsch",
        L"Tiếng Việt", L"한국어", L"Español", L"Português" };
    const wchar_t* skins[] = { L"ember", L"frost", L"crimson", L"jade" };
    const wchar_t* skinKeys[] = { L"skin.ember", L"skin.frost", L"skin.crimson", L"skin.jade" };

    SendMessageW(g_setLang, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < 9; ++i) {
        int at = (int)SendMessageW(g_setLang, CB_ADDSTRING, 0, (LPARAM)languageLabels[i]);
        SendMessageW(g_setLang, CB_SETITEMDATA, at, (LPARAM)languages[i]);
    }
    SendMessageW(g_setSkin, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < 4; ++i) {
        std::wstring label = Tr(skinKeys[i]);
        int at = (int)SendMessageW(g_setSkin, CB_ADDSTRING, 0, (LPARAM)label.c_str());
        SendMessageW(g_setSkin, CB_SETITEMDATA, at, (LPARAM)skins[i]);
    }

    std::wstring language = ReadSetting(L"ui_language", L"CN");
    int languageIndex = 0;
    for (int i = 0; i < 9; ++i) if (language == languages[i]) languageIndex = i;
    SendMessageW(g_setLang, CB_SETCURSEL, languageIndex, 0);
    std::wstring skin = ReadSetting(L"ui_skin", L"ember");
    int skinIndex = 0;
    for (int i = 0; i < 4; ++i) if (skin == skins[i]) skinIndex = i;
    SendMessageW(g_setSkin, CB_SETCURSEL, skinIndex, 0);
    SetCheck(g_setSummary, ReadSetting(L"ingame_death_summary", L"1") != L"0");
    bool hero = ReadSetting(L"summary_name_mode", L"player") == L"hero";
    SetCheck(g_setNamePlayer, !hero);
    SetCheck(g_setNameHero, hero);
    bool model = ReadSetting(L"model_enabled", L"1") != L"0";
    SetCheck(g_setAvatar2D, !model);
    SetCheck(g_setAvatar3D, model);
    SetCheck(g_setDebug, ReadSetting(L"debug_enabled", L"0") == L"1");
    SetCheck(g_setDebugLog, ReadSetting(L"debug_log", L"0") == L"1");
    SetCheck(g_setSelftest, ReadSetting(L"model_selftest", L"0") == L"1");
    SetCheck(g_setPanel, ReadSetting(L"model2_panel_test", L"0") == L"1");
    SetCheck(g_setMap, ReadSetting(L"map_scan", L"0") == L"1");
    SetCheck(g_setHook, ReadSetting(L"hook_model", L"0") == L"1");
    SetCheck(g_setProbe, ReadSetting(L"engine_probe", L"0") == L"1");
    const wchar_t* hotkeyDefaults[] = { L"~", L"ctrl+alt+r", L"ctrl+alt+s", L"ctrl+alt+q", L"ctrl+alt+m" };
    const wchar_t* hotkeyKeys[] = { L"hotkey_tilde", L"hotkey_record", L"hotkey_cancel",
        L"hotkey_query", L"hotkey_selftest" };
    for (int i = 0; i < 5; ++i) {
        std::wstring value = ReadSetting(hotkeyKeys[i], hotkeyDefaults[i]);
        SetWindowTextW(g_setHk[i], value.c_str());
    }
}

std::wstring ComboData(HWND combo) {
    int sel = (int)SendMessageW(combo, CB_GETCURSEL, 0, 0);
    if (sel < 0) return L"";
    const wchar_t* data = (const wchar_t*)SendMessageW(combo, CB_GETITEMDATA, sel, 0);
    return data ? data : L"";
}

void ApplySettingsTexts() {
    for (const SettingsTextBinding& binding : g_settingsBindings) {
        if (binding.wnd) {
            SetWindowTextW(binding.wnd, Tr(binding.key).c_str());
        }
    }
}

void RefreshSkinLabels() {
    if (!g_setSkin) return;
    std::wstring current = ComboData(g_setSkin);
    const wchar_t* skins[] = { L"ember", L"frost", L"crimson", L"jade" };
    const wchar_t* keys[] = { L"skin.ember", L"skin.frost", L"skin.crimson", L"skin.jade" };
    SendMessageW(g_setSkin, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < 4; ++i) {
        std::wstring label = Tr(keys[i]);
        int at = (int)SendMessageW(g_setSkin, CB_ADDSTRING, 0, (LPARAM)label.c_str());
        SendMessageW(g_setSkin, CB_SETITEMDATA, at, (LPARAM)skins[i]);
    }
    int index = 0;
    for (int i = 0; i < 4; ++i) {
        if (current == skins[i]) index = i;
    }
    SendMessageW(g_setSkin, CB_SETCURSEL, index, 0);
}

void ApplyLanguage() {
    if (g_main) SetWindowTextW(g_main, Tr(L"app.title").c_str());
    SetWindowTextW(g_nav[0], Tr(L"tabs.deaths").c_str());
    SetWindowTextW(g_nav[1], Tr(L"tabs.events").c_str());
    SetWindowTextW(g_nav[2], Tr(L"tabs.units").c_str());
    SetWindowTextW(g_topHistory, Tr(L"actions.history").c_str());
    SetWindowTextW(g_topLog, Tr(L"actions.logs").c_str());
    SetWindowTextW(g_topSettings, Tr(L"actions.settings").c_str());
    SetWindowTextW(g_prev, Tr(L"paging.previous").c_str());
    SetWindowTextW(g_next, Tr(L"paging.next").c_str());
    if (g_bdTitle) SetWindowTextW(g_bdTitle, Tr(L"breakdown.title").c_str());
    if (g_search) {
        std::wstring cue = Tr(L"native.searchCue");
        SendMessageW(g_search, EM_SETCUEBANNER, TRUE, (LPARAM)cue.c_str());
    }
    UpdateColumnTexts();
    if (g_histDrawer) {
        SetWindowTextW(g_histDrawer, Tr(L"actions.history").c_str());
        FillHistoryDrawer();
    }
    if (g_settingsDrawer) {
        SetWindowTextW(g_settingsDrawer, Tr(L"settings.title").c_str());
        ApplySettingsTexts();
        RefreshSkinLabels();
    }
    g_lastDataKey.clear();
    RefreshAll(g_main);
    UpdatePager();
}

bool WriteSetting(sqlite3_stmt* stmt, const wchar_t* key, const std::wstring& value) {
    sqlite3_reset(stmt);
    sqlite3_clear_bindings(stmt);
    BindText(stmt, 1, key);
    BindText(stmt, 2, value);
    return sqlite3_step(stmt) == SQLITE_DONE;
}

void SaveSettingsFromDrawer() {
    std::wstring path = DbPath();
    if (path.empty()) return;
    std::wstring language = g_setLang ? ComboData(g_setLang) : L"CN";
    sqlite3* db = nullptr;
    if (sqlite3_open_v2(ToU8(path).c_str(), &db,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK) {
        if (db) sqlite3_close(db);
        return;
    }
    sqlite3_exec(db, "CREATE TABLE IF NOT EXISTS app_settings(key TEXT PRIMARY KEY,value TEXT NOT NULL);",
        nullptr, nullptr, nullptr);
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db,
        "INSERT INTO app_settings(key,value) VALUES(?1,?2) "
        "ON CONFLICT(key) DO UPDATE SET value=excluded.value;", -1, &stmt, nullptr) == SQLITE_OK) {
        WriteSetting(stmt, L"ingame_death_summary", IsChecked(g_setSummary) ? L"1" : L"0");
        WriteSetting(stmt, L"ui_language", language);
        WriteSetting(stmt, L"ui_language_en", language == L"EN" ? L"1" : L"0");
        WriteSetting(stmt, L"ui_language_id", L"0");
        WriteSetting(stmt, L"ui_skin", ComboData(g_setSkin));
        WriteSetting(stmt, L"summary_name_mode",
            IsChecked(g_setNameHero) ? L"hero" : L"player");
        WriteSetting(stmt, L"model_enabled",
            IsChecked(g_setAvatar3D) ? L"1" : L"0");
        WriteSetting(stmt, L"debug_enabled", IsChecked(g_setDebug) ? L"1" : L"0");
        WriteSetting(stmt, L"debug_log", IsChecked(g_setDebugLog) ? L"1" : L"0");
        WriteSetting(stmt, L"model_selftest", IsChecked(g_setSelftest) ? L"1" : L"0");
        WriteSetting(stmt, L"model2_panel_test", IsChecked(g_setPanel) ? L"1" : L"0");
        WriteSetting(stmt, L"map_scan", IsChecked(g_setMap) ? L"1" : L"0");
        WriteSetting(stmt, L"hook_model", IsChecked(g_setHook) ? L"1" : L"0");
        WriteSetting(stmt, L"engine_probe", IsChecked(g_setProbe) ? L"1" : L"0");
        const wchar_t* hotkeyKeys[] = { L"hotkey_tilde", L"hotkey_record", L"hotkey_cancel",
            L"hotkey_query", L"hotkey_selftest" };
        for (int i = 0; i < 5; ++i) {
            wchar_t buffer[128] = {};
            GetWindowTextW(g_setHk[i], buffer, _countof(buffer));
            std::wstring value = buffer;
            for (auto& ch : value) ch = (wchar_t)towlower(ch);
            WriteSetting(stmt, hotkeyKeys[i], value);
        }
        sqlite3_finalize(stmt);
    }
    sqlite3_close(db);
    int newLang = LanguageIndexFromCode(language);
    if (newLang != g_lang) {
        g_lang = newLang;
        ApplyLanguage();
    }
}

void CloseSettingsDrawer(bool save) {
    if (save) SaveSettingsFromDrawer();
    if (g_settingsDrawer) ShowWindow(g_settingsDrawer, SW_HIDE);
    if (g_main) {
        EnableWindow(g_main, TRUE);
        SetForegroundWindow(g_main);
    }
}

void PositionSettingsDrawer() {
    if (!g_settingsDrawer) return;
    RECT mainRect;
    GetWindowRect(g_main, &mainRect);
    int width = S(560);
    int height = S(700);
    int left = mainRect.left + ((mainRect.right - mainRect.left) - width) / 2;
    int top = mainRect.top + ((mainRect.bottom - mainRect.top) - height) / 2;
    MoveWindow(g_settingsDrawer, left, top, width, height, TRUE);
}

void ToggleSettingsDrawer() {
    if (!g_settingsDrawer) return;
    if (IsWindowVisible(g_settingsDrawer)) {
        CloseSettingsDrawer(false);
        return;
    }
    if (g_histDrawer && IsWindowVisible(g_histDrawer)) {
        ShowWindow(g_histDrawer, SW_HIDE);
        g_histOpen = false;
    }
    FillSettingsControls();
    PositionSettingsDrawer();
    EnableWindow(g_main, FALSE);
    ShowWindow(g_settingsDrawer, SW_SHOW);
    SetForegroundWindow(g_settingsDrawer);
    SetFocus(g_settingsDrawer);
}

bool IsHotkeyModifier(UINT vk) {
    switch (vk) {
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_MENU: case VK_LMENU: case VK_RMENU:
    case VK_LWIN: case VK_RWIN:
        return true;
    }
    return false;
}

// Names accepted by DdhParseHotkey in Source/Native/ddh.cpp.
std::wstring HotkeyNameFromVk(UINT vk) {
    if (vk >= 'A' && vk <= 'Z') return std::wstring(1, (wchar_t)towlower(vk));
    if (vk >= '0' && vk <= '9') return std::wstring(1, (wchar_t)vk);
    if (vk >= VK_F1 && vk <= VK_F24)
        return L"f" + std::to_wstring(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
        return L"numpad" + std::to_wstring(vk - VK_NUMPAD0);
    switch (vk) {
    case VK_OEM_3: return L"~";
    case VK_OEM_MINUS: return L"-";
    case VK_OEM_PLUS: return L"=";
    case VK_OEM_4: return L"[";
    case VK_OEM_6: return L"]";
    case VK_OEM_1: return L";";
    case VK_OEM_7: return L"'";
    case VK_OEM_COMMA: return L",";
    case VK_OEM_PERIOD: return L".";
    case VK_OEM_2: return L"/";
    case VK_OEM_5: return L"\\";
    case VK_SPACE: return L"space";
    case VK_TAB: return L"tab";
    case VK_BACK: return L"backspace";
    case VK_INSERT: return L"insert";
    case VK_DELETE: return L"delete";
    case VK_HOME: return L"home";
    case VK_END: return L"end";
    case VK_PRIOR: return L"pageup";
    case VK_NEXT: return L"pagedown";
    case VK_LEFT: return L"left";
    case VK_RIGHT: return L"right";
    case VK_UP: return L"up";
    case VK_DOWN: return L"down";
    case VK_ADD: return L"numpadadd";
    case VK_SUBTRACT: return L"numpadsubtract";
    case VK_MULTIPLY: return L"numpadmultiply";
    case VK_DIVIDE: return L"numpaddivide";
    }
    return L"";
}

// Click a hotkey field and press the combination; Esc restores the old value.
LRESULT CALLBACK HotkeyEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
    UINT_PTR, DWORD_PTR refData) {
    int index = (int)refData;
    switch (msg) {
    case WM_SETFOCUS: {
        wchar_t text[128] = {};
        GetWindowTextW(hwnd, text, _countof(text));
        if (index >= 0 && index < 5) g_hotkeyBackup[index] = text;
        SendMessageW(hwnd, EM_SETSEL, 0, -1);
        break;
    }
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        UINT vk = (UINT)wp;
        if (IsHotkeyModifier(vk)) return 0;
        if (vk == VK_ESCAPE) {
            if (index >= 0 && index < 5) {
                SetWindowTextW(hwnd, g_hotkeyBackup[index].c_str());
            }
            SendMessageW(hwnd, EM_SETSEL, 0, -1);
            return 0;
        }
        std::wstring key = HotkeyNameFromVk(vk);
        if (key.empty()) {
            MessageBeep(MB_ICONWARNING);
            return 0;
        }
        std::wstring text;
        if (GetKeyState(VK_CONTROL) & 0x8000) text += L"ctrl+";
        if (GetKeyState(VK_MENU) & 0x8000) text += L"alt+";
        if (GetKeyState(VK_SHIFT) & 0x8000) text += L"shift+";
        if ((GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000)) {
            text += L"win+";
        }
        text += key;
        SetWindowTextW(hwnd, text.c_str());
        SendMessageW(hwnd, EM_SETSEL, 0, -1);
        return 0;
    }
    case WM_CHAR:
    case WM_SYSCHAR:
        return 0;
    case WM_SYSKEYUP:
        if (wp == VK_MENU) return 0;
        break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void SelectComboData(HWND combo, const wchar_t* code) {
    if (!combo) return;
    int count = (int)SendMessageW(combo, CB_GETCOUNT, 0, 0);
    for (int i = 0; i < count; ++i) {
        const wchar_t* data = (const wchar_t*)SendMessageW(combo, CB_GETITEMDATA, i, 0);
        if (data && _wcsicmp(data, code) == 0) {
            SendMessageW(combo, CB_SETCURSEL, i, 0);
            return;
        }
    }
}

// Restore the options shown in this dialog to their built-in defaults.
// Nothing is persisted until the user presses OK or Apply.
void RestoreDefaultSettings() {
    SelectComboData(g_setLang, L"CN");
    SelectComboData(g_setSkin, L"ember");
    SetCheck(g_setSummary, true);
    SetCheck(g_setNamePlayer, true);
    SetCheck(g_setNameHero, false);
    SetCheck(g_setAvatar2D, false);
    SetCheck(g_setAvatar3D, true);
    HWND debugBoxes[] = { g_setDebug, g_setDebugLog, g_setSelftest, g_setPanel,
        g_setMap, g_setHook, g_setProbe };
    for (HWND box : debugBoxes) SetCheck(box, false);
    const wchar_t* defaults[] = { L"~", L"ctrl+alt+r", L"ctrl+alt+s",
        L"ctrl+alt+q", L"ctrl+alt+m" };
    for (int i = 0; i < 5; ++i) {
        if (g_setHk[i]) SetWindowTextW(g_setHk[i], defaults[i]);
    }
}

LRESULT CALLBACK SettingsDrawerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        g_settingsBindings.clear();
        auto add = [&](const wchar_t* cls, const wchar_t* text, DWORD style,
                       int x, int y, int w, int h, int id) {
            HWND item = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
                x, y, w, h, hwnd, (HMENU)(INT_PTR)id, g_instance, nullptr);
            SendMessageW(item, WM_SETFONT, (WPARAM)font, TRUE);
            return item;
        };
        auto bind = [&](HWND wnd, const wchar_t* key) {
            g_settingsBindings.push_back({ wnd, key });
            return wnd;
        };
        int x = S(16);
        int y = S(12);
        int w = S(518);

        bind(add(L"BUTTON", Tr(L"native.interfaceSection").c_str(), BS_GROUPBOX,
            x, y, w, S(82), 0), L"native.interfaceSection");
        bind(add(L"STATIC", Tr(L"settings.language").c_str(), SS_LEFT,
            x + S(16), y + S(22), S(130), S(20), 0), L"settings.language");
        g_setLang = add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL,
            x + S(146), y + S(20), S(190), S(200), ID_SET_LANG);
        bind(add(L"STATIC", Tr(L"settings.skin").c_str(), SS_LEFT,
            x + S(16), y + S(52), S(130), S(20), 0), L"settings.skin");
        g_setSkin = add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL,
            x + S(146), y + S(50), S(190), S(200), ID_SET_SKIN);
        y += S(92);

        bind(add(L"BUTTON", Tr(L"settings.summarySection").c_str(), BS_GROUPBOX,
            x, y, w, S(140), 0), L"settings.summarySection");
        g_setSummary = bind(add(L"BUTTON", Tr(L"settings.showSummary").c_str(),
            BS_AUTOCHECKBOX, x + S(16), y + S(22), S(300), S(22), ID_SET_SUMMARY),
            L"settings.showSummary");
        bind(add(L"STATIC", Tr(L"native.summaryName").c_str(), SS_LEFT,
            x + S(16), y + S(52), S(150), S(20), 0), L"native.summaryName");
        g_setNamePlayer = bind(add(L"BUTTON", Tr(L"settings.summaryNamePlayer").c_str(),
            BS_AUTORADIOBUTTON | WS_GROUP, x + S(170), y + S(50), S(120), S(22),
            ID_SET_NAME_PLAYER), L"settings.summaryNamePlayer");
        g_setNameHero = bind(add(L"BUTTON", Tr(L"settings.summaryNameHero").c_str(),
            BS_AUTORADIOBUTTON, x + S(300), y + S(50), S(130), S(22),
            ID_SET_NAME_HERO), L"settings.summaryNameHero");
        bind(add(L"STATIC", Tr(L"native.avatarLabel").c_str(), SS_LEFT,
            x + S(16), y + S(84), S(120), S(20), 0), L"native.avatarLabel");
        g_setAvatar2D = bind(add(L"BUTTON", Tr(L"settings.avatar2d").c_str(),
            BS_AUTORADIOBUTTON | WS_GROUP, x + S(140), y + S(82), S(100), S(22),
            ID_SET_AVATAR_2D), L"settings.avatar2d");
        g_setAvatar3D = bind(add(L"BUTTON", Tr(L"settings.avatar3d").c_str(),
            BS_AUTORADIOBUTTON, x + S(250), y + S(82), S(100), S(22),
            ID_SET_AVATAR_3D), L"settings.avatar3d");
        y += S(150);

        bind(add(L"BUTTON", Tr(L"settings.debugSection").c_str(), BS_GROUPBOX,
            x, y, w, S(140), 0), L"settings.debugSection");
        struct { const wchar_t* key; int id; HWND* box; } debug[] = {
            { L"settings.debugEnabled", ID_SET_DEBUG, &g_setDebug },
            { L"settings.debugLog", ID_SET_DEBLOG, &g_setDebugLog },
            { L"settings.modelSelftest", ID_SET_SELFTEST, &g_setSelftest },
            { L"settings.modelPanelTest", ID_SET_PANEL, &g_setPanel },
            { L"settings.mapScan", ID_SET_MAP, &g_setMap },
            { L"settings.hookModel", ID_SET_HOOK, &g_setHook },
            { L"settings.engineProbe", ID_SET_PROBE, &g_setProbe },
        };
        for (int i = 0; i < 7; ++i) {
            int col = i % 2;
            int row = i / 2;
            *debug[i].box = bind(add(L"BUTTON", Tr(debug[i].key).c_str(), BS_AUTOCHECKBOX,
                x + S(16) + col * S(250), y + S(22) + row * S(26), S(230), S(22),
                debug[i].id), debug[i].key);
        }
        y += S(150);

        bind(add(L"BUTTON", Tr(L"settings.hotkeysSection").c_str(), BS_GROUPBOX,
            x, y, w, S(176), 0), L"settings.hotkeysSection");
        const wchar_t* hotkeyKeys[] = { L"native.hotkeyTilde", L"native.hotkeyRecord",
            L"native.hotkeyCancel", L"native.hotkeyQuery", L"native.hotkeySelftest" };
        for (int i = 0; i < 5; ++i) {
            bind(add(L"STATIC", Tr(hotkeyKeys[i]).c_str(), SS_LEFT,
                x + S(16), y + S(24) + i * S(28), S(150), S(20), 0), hotkeyKeys[i]);
            g_setHk[i] = add(L"EDIT", L"", ES_AUTOHSCROLL | WS_BORDER,
                x + S(170), y + S(22) + i * S(28), S(190), S(22), ID_SET_HK_TILDE + i);
            SetWindowSubclass(g_setHk[i], HotkeyEditProc, (UINT_PTR)i, 0);
        }
        y += S(186);

        bind(add(L"BUTTON", Tr(L"native.restoreDefaults").c_str(), BS_PUSHBUTTON,
            S(16), y, S(170), S(28), ID_SET_RESTORE), L"native.restoreDefaults");
        bind(add(L"BUTTON", Tr(L"native.ok").c_str(), BS_DEFPUSHBUTTON,
            S(270), y, S(80), S(28), ID_SET_OK), L"native.ok");
        bind(add(L"BUTTON", Tr(L"settings.cancel").c_str(), BS_PUSHBUTTON,
            S(360), y, S(80), S(28), ID_SET_CANCEL), L"settings.cancel");
        bind(add(L"BUTTON", Tr(L"native.apply").c_str(), BS_PUSHBUTTON,
            S(450), y, S(80), S(28), ID_SET_APPLY), L"native.apply");
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == ID_SET_OK) {
            CloseSettingsDrawer(true);
            return 0;
        }
        if (id == ID_SET_CANCEL) {
            CloseSettingsDrawer(false);
            return 0;
        }
        if (id == ID_SET_APPLY) {
            SaveSettingsFromDrawer();
            return 0;
        }
        if (id == ID_SET_RESTORE) {
            RestoreDefaultSettings();
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        CloseSettingsDrawer(false);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void OpenLogsFolder() {
    wchar_t root[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr,
        SHGFP_TYPE_CURRENT, root))) {
        return;
    }
    std::wstring path = std::wstring(root) + L"\\War3DeathSettlement\\logs";
    CreateDirectoryW(path.c_str(), nullptr);
    ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

bool IsTablePane(HWND pane) {
    return pane == g_lists[0] || pane == g_frozen[0] ||
        pane == g_lists[1] || pane == g_frozen[1];
}

bool IsEventPane(HWND pane) {
    return pane == g_lists[1] || pane == g_frozen[1];
}

// Paint the selected row of a frozen-table pane.
//
// The Explorer theme paints its own selection highlight after custom draw
// (blue in the focused pane, grey in the other), so overriding clrTextBk does
// not work for the frozen tables: one half would always show the inactive
// colour. Skipping the default paint and drawing the row here gives both
// halves the same C_ROW_SEL background no matter where the focus is.
void DrawSelectedTableRow(NMLVCUSTOMDRAW* draw) {
    HWND pane = (HWND)draw->nmcd.hdr.hwndFrom;
    HDC dc = draw->nmcd.hdc;
    int item = (int)draw->nmcd.dwItemSpec;
    RECT client = {};
    GetClientRect(pane, &client);
    RECT row = {};
    if (item < 0 || !ListView_GetItemRect(pane, item, &row, LVIR_BOUNDS)) return;
    RECT fill = row;
    fill.left = std::max(fill.left, client.left);
    // LVS_EX_FULLROWSELECT highlights the full row width, including any empty
    // space right of the last column.
    fill.right = client.right;
    fill.top = std::max(fill.top, client.top);
    fill.bottom = std::min(fill.bottom, client.bottom);
    if (fill.right > fill.left && fill.bottom > fill.top) {
        HBRUSH brush = CreateSolidBrush(C_ROW_SEL);
        FillRect(dc, &fill, brush);
        DeleteObject(brush);
    }

    HFONT baseFont = (HFONT)SendMessageW(pane, WM_GETFONT, 0, 0);
    if (!baseFont) baseFont = g_fontBody;
    HFONT hotFont = g_fontLink ? g_fontLink : baseFont;
    HGDIOBJ oldFont = baseFont ? SelectObject(dc, baseFont) : nullptr;
    int oldBkMode = SetBkMode(dc, TRANSPARENT);
    COLORREF oldTextColor = SetTextColor(dc, C_TEXT);
    int columns = Header_GetItemCount(ListView_GetHeader(pane));
    for (int col = 0; col < columns; ++col) {
        RECT cell = {};
        if (col == 0) {
            if (ListView_GetColumnWidth(pane, 0) <= 0) continue;
            if (!ListView_GetItemRect(pane, item, &cell, LVIR_LABEL)) continue;
        } else {
            cell.left = LVIR_BOUNDS;
            if (!ListView_GetSubItemRect(pane, item, col, LVIR_BOUNDS, &cell)) {
                continue;
            }
            // Same 6px text inset the control uses for subitem cells.
            cell.left += S(6);
            cell.right -= S(2);
        }
        if (cell.right <= cell.left) continue;
        if (cell.right <= client.left || cell.left >= client.right) continue;
        bool hot = IsEventPane(pane) && pane == g_hotEventList &&
            item == g_hotEventItem && col == g_hotEventSub;
        if (baseFont) SelectObject(dc, hot ? hotFont : baseFont);
        SetTextColor(dc, hot ? C_GOLD : C_TEXT);
        wchar_t text[512] = {};
        ListView_GetItemText(pane, item, col, text, _countof(text));
        DrawTextW(dc, text, -1, &cell,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    SetTextColor(dc, oldTextColor);
    SetBkMode(dc, oldBkMode);
    if (oldFont) SelectObject(dc, oldFont);
}

LRESULT HandleTableCustomDraw(NMLVCUSTOMDRAW* draw) {
    HWND pane = (HWND)draw->nmcd.hdr.hwndFrom;
    DWORD stage = draw->nmcd.dwDrawStage;
    if (stage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
    if (stage == CDDS_ITEMPREPAINT) {
        int item = (int)draw->nmcd.dwItemSpec;
        bool selected = item >= 0 &&
            (ListView_GetItemState(pane, item, LVIS_SELECTED) & LVIS_SELECTED) != 0;
        if (selected) {
            DrawSelectedTableRow(draw);
            return CDRF_SKIPDEFAULT;
        }
        // The event table also paints every unselected cell so Ctrl+hot links
        // keep their underline; the other tables use the theme's default text.
        return IsEventPane(pane) ? CDRF_NOTIFYSUBITEMDRAW : CDRF_DODEFAULT;
    }
    if (stage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM)) {
        bool hot = IsEventPane(pane) && pane == g_hotEventList &&
            (int)draw->nmcd.dwItemSpec == g_hotEventItem &&
            draw->iSubItem == g_hotEventSub;
        // A subitem-level CDRF_NEWFONT also affects every following subitem in
        // the row, so explicitly restore the normal font and color for non-hot
        // cells instead of returning DODEFAULT.
        HFONT font = hot && g_fontLink ? g_fontLink : g_fontBody;
        if (font) SelectObject(draw->nmcd.hdc, font);
        draw->clrText = hot ? C_GOLD : C_TEXT;
        return CDRF_NEWFONT;
    }
    return CDRF_DODEFAULT;
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_main = hwnd;
        g_brBg = CreateSolidBrush(C_BG);
        g_brPanel = CreateSolidBrush(C_PANEL);
        g_brEdit = CreateSolidBrush(C_EDIT);
        CreateControls(hwnd);
        SetTimer(hwnd, TIMER_REFRESH, 1500, nullptr);
        ReloadHistoryCombo();
        RefreshAll(hwnd);
        Layout();
        return 0;
    case WM_NCCALCSIZE:
        break;
    case WM_NCHITTEST:
        break;
    case WM_PAINT:
        break;
    case WM_SIZE:
        Layout();
        PositionHistoryDrawer();
        if (g_settingsDrawer && IsWindowVisible(g_settingsDrawer)) PositionSettingsDrawer();
        return 0;
    case WM_MOVE:
        PositionHistoryDrawer();
        if (g_settingsDrawer && IsWindowVisible(g_settingsDrawer)) PositionSettingsDrawer();
        return 0;
    case WM_CLEAR_EVENT_FILTER:
        ClearEventFilter(wp != 0);
        return 0;
    case WM_HSCROLL: {
        HWND bar = (HWND)lp;
        int tab = bar == g_hbar[1] ? 1 : (bar == g_hbar[0] ? 0 : -1);
        if (tab < 0) break;
        HWND right = g_lists[tab];
        if (!right) return 0;
        int pos = g_paneScrollX[tab];
        RECT rc = {};
        GetClientRect(right, &rc);
        int page = std::max(1, (int)rc.right);
        int maxPos = std::max(0, ListContentWidth(right) - (int)rc.right);
        int target = pos;
        switch (LOWORD(wp)) {
        case SB_LINELEFT:
            target = pos - S(24);
            break;
        case SB_LINERIGHT:
            target = pos + S(24);
            break;
        case SB_PAGELEFT:
            target = pos - page;
            break;
        case SB_PAGERIGHT:
            target = pos + page;
            break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: {
            SCROLLINFO si = {};
            si.cbSize = sizeof(si);
            si.fMask = SIF_TRACKPOS;
            if (GetScrollInfo(bar, SB_CTL, &si)) target = si.nTrackPos;
            break;
        }
        case SB_LEFT:
            target = 0;
            break;
        case SB_RIGHT:
            target = maxPos;
            break;
        default:
            return 0;
        }
        target = std::clamp(target, 0, maxPos);
        SetPaneHScroll(tab, target);
        return 0;
    }
    case WM_TIMER:
        if (wp == TIMER_REFRESH && g_session.empty() && CanAutoRefresh()) {
            RefreshAll(hwnd);
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        int notification = HIWORD(wp);
        if (id == ID_WIN_MIN) {
            ShowWindow(hwnd, SW_MINIMIZE);
            return 0;
        }
        if (id == ID_WIN_MAX) {
            ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
            return 0;
        }
        if (id == ID_WIN_CLOSE) {
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
            return 0;
        }
        if (id == ID_TOP_LOG) {
            OpenLogsFolder();
            return 0;
        }
        if (id == ID_TOP_SETTINGS) {
            ToggleSettingsDrawer();
            return 0;
        }
        if (id == ID_TOP_HISTORY) {
            ToggleHistoryDrawer();
            return 0;
        }
        if (id >= ID_NAV_SETTLE && id <= ID_NAV_UNIT) {
            ShowTab(id - ID_NAV_SETTLE);
            return 0;
        }
        if (id == ID_REFRESH) {
            RefreshAll(hwnd);
            return 0;
        }
        if (id == ID_LIVE) {
            g_session.clear();
            g_settlePage = 0;
            g_eventPage = 0;
            g_victimFilter = EventFilter();
            g_sourceFilter = EventFilter();
            SendMessageW(g_history, CB_SETCURSEL, 0, 0);
            SetTimer(hwnd, TIMER_REFRESH, 1500, nullptr);
            RefreshAll(hwnd);
            return 0;
        }
        if (id == ID_HISTORY && notification == CBN_SELCHANGE) {
            int sel = (int)SendMessageW(g_history, CB_GETCURSEL, 0, 0);
            LRESULT data = SendMessageW(g_history, CB_GETITEMDATA, sel, 0);
            if (data > 0 && (size_t)(data - 1) < g_historyRows.size()) {
                g_session = g_historyRows[data - 1].id;
                KillTimer(hwnd, TIMER_REFRESH);
            } else {
                g_session.clear();
                SetTimer(hwnd, TIMER_REFRESH, 1500, nullptr);
            }
            g_settlePage = 0;
            g_eventPage = 0;
            g_victimFilter = EventFilter();
            g_sourceFilter = EventFilter();
            RefreshAll(hwnd);
            return 0;
        }
        if (id == ID_PREV) {
            if (g_tab == 0 && g_settlePage > 0) g_settlePage--;
            if (g_tab == 1 && g_eventPage > 0) g_eventPage--;
            RefreshAll(hwnd);
            return 0;
        }
        if (id == ID_NEXT) {
            if (g_tab == 0) g_settlePage++;
            if (g_tab == 1) g_eventPage++;
            RefreshAll(hwnd);
            return 0;
        }
        return 0;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* item = (DRAWITEMSTRUCT*)lp;
        if (item->CtlID == ID_HISTORY) {
            DrawComboItem(item, false);
        } else {
            DrawOwnerButton(item);
        }
        return TRUE;
    }
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT* measure = (MEASUREITEMSTRUCT*)lp;
        if (measure->CtlID == ID_HISTORY) {
            measure->itemHeight = S(22);
            return TRUE;
        }
        return FALSE;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        HWND control = (HWND)lp;
        SetBkMode(dc, TRANSPARENT);
        if (control == g_title) SetTextColor(dc, C_TEXT);
        else if (control == g_brandSub) SetTextColor(dc, C_GOLD);
        else if (control == g_status || control == g_meta || control == g_statusBar)
            SetTextColor(dc, C_MUTED);
        else if (control == g_bdTitle) SetTextColor(dc, C_GOLD);
        else if (control == g_bdMeta) SetTextColor(dc, C_MUTED);
        else SetTextColor(dc, C_TEXT);
        if (control == g_bdTitle || control == g_bdMeta) {
            return (LRESULT)g_brBg;
        }
        return (LRESULT)g_brPanel;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT);
        return (LRESULT)g_brEdit;
    }
    case WM_NOTIFY: {
        NMHDR* header = (NMHDR*)lp;
        if (header->code == NM_CLICK &&
            (header->hwndFrom == g_lists[1] || header->hwndFrom == g_frozen[1]) &&
            (GetAsyncKeyState(VK_CONTROL) & 0x8000)) {
            HWND pane = (HWND)header->hwndFrom;
            POINT point = {};
            GetCursorPos(&point);
            ScreenToClient(pane, &point);
            LVHITTESTINFO hit = {};
            hit.pt = point;
            ListView_SubItemHitTest(pane, &hit);
            if (hit.iItem >= 0 && hit.iSubItem == EventLinkSub(pane)) {
                if (ApplyEventFilterFromRow(pane, hit.iItem, hit.iSubItem)) return 0;
            }
        }
        if (IsTablePane((HWND)header->hwndFrom) &&
            header->code == NM_CUSTOMDRAW) {
            return HandleTableCustomDraw((NMLVCUSTOMDRAW*)lp);
        }
        if (header->idFrom == 0 && header->code == NM_DBLCLK) {
            NMITEMACTIVATE* activate = (NMITEMACTIVATE*)lp;
            if ((header->hwndFrom == g_lists[0] ||
                 header->hwndFrom == g_frozen[0]) && activate->iItem >= 0) {
                HWND source = (HWND)header->hwndFrom;
                LVITEMW item = {};
                item.mask = LVIF_PARAM;
                item.iItem = activate->iItem;
                if (ListView_GetItem(source, &item)) {
                    ApplyVictimFilterFromSettlement((long long)item.lParam);
                }
            }
            return 0;
        }
        if ((header->hwndFrom == g_lists[0] || header->hwndFrom == g_frozen[0]) &&
            header->code == LVN_ITEMCHANGED) {
            NMLISTVIEW* change = (NMLISTVIEW*)lp;
            if ((change->uChanged & LVIF_STATE) &&
                (change->uNewState & LVIS_SELECTED) && change->iItem >= 0 &&
                !g_syncingSelection) {
                HWND source = (HWND)header->hwndFrom;
                HWND other = (source == g_lists[0]) ? g_frozen[0] : g_lists[0];
                g_syncingSelection = true;
                int old = ListView_GetNextItem(other, -1, LVNI_SELECTED);
                if (old >= 0 && old != change->iItem) {
                    ListView_SetItemState(other, old, 0,
                        LVIS_SELECTED | LVIS_FOCUSED);
                }
                ListView_SetItemState(other, change->iItem,
                    LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                g_syncingSelection = false;
                LVITEMW item = {};
                item.mask = LVIF_PARAM;
                item.iItem = change->iItem;
                if (ListView_GetItem(source, &item)) {
                    LoadBreakdown((long long)item.lParam);
                }
            }
            return 0;
        }
        if ((header->hwndFrom == g_lists[1] || header->hwndFrom == g_frozen[1]) &&
            header->code == LVN_ITEMCHANGED) {
            NMLISTVIEW* change = (NMLISTVIEW*)lp;
            if ((change->uChanged & LVIF_STATE) &&
                (change->uNewState & LVIS_SELECTED) && change->iItem >= 0 &&
                !g_syncingSelection) {
                HWND source = (HWND)header->hwndFrom;
                HWND other = (source == g_lists[1]) ? g_frozen[1] : g_lists[1];
                g_syncingSelection = true;
                int old = ListView_GetNextItem(other, -1, LVNI_SELECTED);
                if (old >= 0 && old != change->iItem) {
                    ListView_SetItemState(other, old, 0,
                        LVIS_SELECTED | LVIS_FOCUSED);
                }
                ListView_SetItemState(other, change->iItem,
                    LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                g_syncingSelection = false;
            }
            return 0;
        }
        if (header->code == NM_CUSTOMDRAW) {
            return 0;
        }
        if (false) {
            HWND headerWnd = nullptr;
            for (HWND list : g_lists) {
                if (header->hwndFrom == ListView_GetHeader(list)) {
                    headerWnd = header->hwndFrom;
                    break;
                }
            }
            if (headerWnd) {
                NMCUSTOMDRAW* hcd = (NMCUSTOMDRAW*)lp;
                if (hcd->dwDrawStage == CDDS_PREPAINT) {
                    return CDRF_NOTIFYITEMDRAW;
                }
                if (hcd->dwDrawStage == CDDS_ITEMPREPAINT) {
                    RECT rc = hcd->rc;
                    HBRUSH back = CreateSolidBrush(C_PANEL);
                    FillRect(hcd->hdc, &rc, back);
                    DeleteObject(back);
                    HPEN pen = CreatePen(PS_SOLID, 1, C_LINE);
                    HGDIOBJ oldPen = SelectObject(hcd->hdc, pen);
                    MoveToEx(hcd->hdc, rc.left, rc.bottom - 1, nullptr);
                    LineTo(hcd->hdc, rc.right, rc.bottom - 1);
                    SelectObject(hcd->hdc, oldPen);
                    DeleteObject(pen);
                    wchar_t text[256] = {};
                    HDITEMW hi = {};
                    hi.mask = HDI_TEXT;
                    hi.pszText = text;
                    hi.cchTextMax = _countof(text);
                    Header_GetItem(headerWnd, (int)hcd->dwItemSpec, &hi);
                    SetBkMode(hcd->hdc, TRANSPARENT);
                    SetTextColor(hcd->hdc, C_GOLD);
                    HGDIOBJ oldFont = SelectObject(hcd->hdc, g_fontBold);
                    RECT tr = rc;
                    tr.left += S(8);
                    DrawTextW(hcd->hdc, text, -1, &tr,
                        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    SelectObject(hcd->hdc, oldFont);
                    return CDRF_SKIPDEFAULT;
                }
            }
            NMLVCUSTOMDRAW* cd = (NMLVCUSTOMDRAW*)lp;
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
                return CDRF_NOTIFYITEMDRAW;
            }
            if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                if (cd->nmcd.uItemState & CDIS_SELECTED) {
                    cd->clrTextBk = C_SEL;
                    cd->clrText = C_TEXT;
                } else {
                    cd->clrTextBk = (cd->nmcd.dwItemSpec & 1) ? C_ALT : C_GRID;
                    cd->clrText = C_TEXT;
                }
                return CDRF_DODEFAULT;
            }
        }
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* info = (MINMAXINFO*)lp;
        info->ptMinTrackSize.x = S(980);
        info->ptMinTrackSize.y = S(620);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_REFRESH);
        if (g_db) {
            sqlite3_close(g_db);
            g_db = nullptr;
        }
        if (g_brBg) DeleteObject(g_brBg);
        if (g_brPanel) DeleteObject(g_brPanel);
        if (g_brEdit) DeleteObject(g_brEdit);
        if (g_fontTitle) DeleteObject(g_fontTitle);
        if (g_fontBody) DeleteObject(g_fontBody);
        if (g_fontBold) DeleteObject(g_fontBold);
        if (g_fontLink) DeleteObject(g_fontLink);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    g_instance = instance;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX controls = {};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_TAB_CLASSES | ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&controls);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    wc.hbrBackground = CreateSolidBrush(C_BG);
    wc.lpszClassName = L"DDHNativeMain";
    RegisterClassExW(&wc);

    HDC screen = GetDC(nullptr);
    g_dpi = (UINT)GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);

    OpenDb();
    EnsureSchemaComments();
    g_lang = LanguageIndexFromCode(ReadSetting(L"ui_language", L"CN"));
    std::wstring windowTitle = Tr(L"app.title");

    HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW, L"DDHNativeMain", windowTitle.c_str(),
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, S(1280), S(820),
        nullptr, nullptr, instance, nullptr);
    if (!hwnd) return 0;
    int dark = 0;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));

    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
