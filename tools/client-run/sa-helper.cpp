// ===========================================================================
//  tools/client-run/sa-helper.cpp
//
//  Starts the deployed SAREVO client with the 0x30-byte login block, the way
//  the shipped launcher does, so the client can be run on a machine that has
//  no launcher and no login service.
//
//  It is our own tool, not part of the game server. What it does, in order:
//
//    1. reads sa-helper.ini next to the exe
//    2. binds 127.0.0.1:<local_port> and 127.0.0.1:<local_port>+1 and relays
//       both to <game_host>:<game_port>. The client opens the second port for
//       its connection-type check, and the shipped launcher relays it too
//       (docs/02-launcher-and-handoff.md, section 3.6).
//    3. CreatePipe; writes exactly 0x30 bytes: the user number as decimal text
//       at 0x00, a 20-character value at 0x15, the rest zero
//       (CShell 0x10155379..0x1015542d)
//    4. CreateProcessW with exactly one inherited handle
//       (PROC_THREAD_ATTRIBUTE_HANDLE_LIST) and the command line
//       "+LoginPipe <h> +UserNO <user_no> +GM 1 +ServerIP <host> +ServerPort <port>"
//    5. logs what the client sends and what the server answers, per frame
//
//  mode=shim additionally answers the client's own handshake itself:
//  111 -> 112 (36-byte nonce frame) and 113 -> 101 (result 0, index = user_no),
//  and does not forward those two frames to the game server. It exists so the
//  client's 111/112/113 path can be exercised while GameServer still answers
//  only the old 100/101 login. Everything else is relayed unchanged.
//
//  Build (x86, MSVC):
//    cl /nologo /EHsc /O2 sa-helper.cpp /link ws2_32.lib
// ===========================================================================

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <cctype>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <thread>
#include <chrono>

#pragma comment(lib, "ws2_32.lib")

// ---------------------------------------------------------------------------
// logging
// ---------------------------------------------------------------------------
static std::mutex g_logMutex;
static FILE* g_log = nullptr;

static void Log(const char* fmt, ...) {
    char line[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);

    SYSTEMTIME st;
    GetLocalTime(&st);
    char stamp[64];
    snprintf(stamp, sizeof stamp, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

    std::lock_guard<std::mutex> lock(g_logMutex);
    fputs(stamp, stdout);
    fputs(line, stdout);
    fputc('\n', stdout);
    fflush(stdout);
    if (g_log) {
        fputs(stamp, g_log);
        fputs(line, g_log);
        fputc('\n', g_log);
        fflush(g_log);
    }
}

static std::string HexDump(const unsigned char* p, size_t n, size_t maxBytes) {
    std::string out;
    char buf[8];
    size_t shown = n < maxBytes ? n : maxBytes;
    for (size_t i = 0; i < shown; ++i) {
        snprintf(buf, sizeof buf, "%02x ", p[i]);
        out += buf;
    }
    if (n > shown) {
        snprintf(buf, sizeof buf, "... (%zu bytes)", n);
        out += buf;
    }
    return out;
}

// ---------------------------------------------------------------------------
// ini
// ---------------------------------------------------------------------------
static std::map<std::string, std::string> ReadIni(const std::string& path) {
    std::map<std::string, std::string> kv;
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "rb") != 0 || !f) return kv;
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        std::string s(line);
        while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
        size_t b = s.find_first_not_of(" \t");
        if (b == std::string::npos) continue;
        s = s.substr(b);
        if (s.empty() || s[0] == ';' || s[0] == '#' || s[0] == '[') continue;
        size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        std::string k = s.substr(0, eq), v = s.substr(eq + 1);
        while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
        size_t vb = v.find_first_not_of(" \t");
        v = (vb == std::string::npos) ? std::string() : v.substr(vb);
        for (auto& c : k) c = (char)tolower((unsigned char)c);
        kv[k] = v;
    }
    fclose(f);
    return kv;
}

static std::string Get(const std::map<std::string, std::string>& kv, const char* key, const char* dflt) {
    auto it = kv.find(key);
    return (it == kv.end() || it->second.empty()) ? std::string(dflt) : it->second;
}

static std::string ExeDir() {
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string s(path, n);
    size_t p = s.find_last_of("\\/");
    return (p == std::string::npos) ? std::string(".") : s.substr(0, p);
}

// ---------------------------------------------------------------------------
// input injection
//
// The clicks are data, not code: one ini line per click, so the channel row,
// the room row, ready, start and the Clan button are five entries in one list
// and not five code paths.
//
//   click_1 = <screen>|<left>,<top>,<right>,<bottom>|<after_cmd>|<wait_ms>|<label>
//
// <screen>     the client screen the step belongs to. Logged, not enforced.
// <rect>       the button's rect in the client's 1024x768 space. Take it from
//              the client's own ui file (for example TBtnClanRt) rather than
//              typing a number, so it matches the build on the runner.
// <after_cmd>  the server command that must have been relayed before the click
//              is allowed. This is the wait: the screen is up when the packet
//              that draws it has arrived, not when a fixed sleep has passed.
//              0 means click straight away.
// <wait_ms>    settle time after that packet, before the click.
//
// The click is a PostMessage to the client's own window at the rect's centre,
// scaled from 1024x768 to the client area it actually has.
// ---------------------------------------------------------------------------
struct ClickStep {
    int screen = 1;
    int left = 0, top = 0, right = 0, bottom = 0;
    int afterCmd = 0;
    int waitMs = 1000;
    std::string label;
    std::string uiKey;      // when set, the rect is read from the client's own ui file by this key
    bool isType = false;    // a typing step rather than a click
    bool isEnter = false;   // a Return key press
    bool isEscape = false;  // an Escape key press
    bool isCapture = false; // write a picture now, named by text
    bool isRight = false;   // post a right click instead of a left one
    std::string text;       // what to type
};

static volatile LONG g_lastServerCmd = 0;
// Every command the server has sent, not only the newest one. A click step
// that waits on g_lastServerCmd misses its packet whenever the server sends a
// burst: the channel list is ten 201s followed by a 109 in the same instant,
// so 'last' was always 109 and click 1 never fired (run 52923682999).
static volatile LONG g_seenServerCmd[65536];
static DWORD g_childPid = 0;
// Optional placement for this client's window, from the ini. Two clients on one
// desktop at the same position cannot be told apart by eye, and a picture of
// one is a picture of the other; an offset makes each window its own.
static int g_winX = INT_MIN, g_winY = INT_MIN;
// Clicks are posted to the client window unless the ini says click_mode = real.
// Posting is what the shop runs used to reach the shop and the tabs; real input
// at screen coordinates did nothing on the lobby in run 53044076171, so posting
// stays the default.
static bool g_clickReal = false;
// This client multiplies an incoming click by 1.28 before hit-testing: a click
// posted at the Character tab's drawn position selects Item instead, because
// 317*1.28 lands on Item. So the point is divided by this before posting.
static double g_clickDiv = 1.0;
static std::string g_clientDir;

// Typing. PostMessage of WM_CHAR does nothing to this client: it takes input
// through DirectInput, which reads the device, not the window's message queue.
// So the text goes in as real input - SetForegroundWindow on the client's
// window, then SendInput per character as a unicode key event - and the log
// says what was typed so a frame can be matched against it.
static void TypeIntoWindow(HWND hwnd, const std::string& text) {
    if (!hwnd) { Log("type: no client window, nothing typed"); return; }
    ShowWindow(hwnd, SW_RESTORE);
    DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    DWORD me = GetCurrentThreadId();
    bool attached = false;
    if (fgThread && fgThread != me) attached = (AttachThreadInput(me, fgThread, TRUE) != 0);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    Sleep(250);
    int sent = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        INPUT in[2];
        ZeroMemory(in, sizeof in);
        in[0].type = INPUT_KEYBOARD;
        in[0].ki.wScan = (WORD)(unsigned char)text[i];
        in[0].ki.dwFlags = KEYEVENTF_UNICODE;
        in[1] = in[0];
        in[1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        if (SendInput(2, in, sizeof(INPUT)) == 2) ++sent;
        Sleep(40);
    }
    if (attached) AttachThreadInput(me, fgThread, FALSE);
    Log("type: sent %d of %zu characters: '%s'", sent, text.size(), text.c_str());
}

static void CaptureClientWindow(const std::string& path);
static void RaiseClientWindow(HWND hwnd);
static std::string g_captureDir;   // where an on-demand capture writes

static void SendKey(HWND hwnd, WORD vk, const char* what) {
    if (!hwnd) { Log("%s: no client window, nothing sent", what); return; }
    RaiseClientWindow(hwnd);
    ShowWindow(hwnd, SW_RESTORE);
    DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    DWORD me = GetCurrentThreadId();
    bool attached = false;
    if (fgThread && fgThread != me) attached = (AttachThreadInput(me, fgThread, TRUE) != 0);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    Sleep(120);
    INPUT in[2];
    ZeroMemory(in, sizeof in);
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = vk;
    in[1] = in[0];
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    UINT sent = SendInput(2, in, sizeof(INPUT));
    if (attached) AttachThreadInput(me, fgThread, FALSE);
    Log("%s: pressed (0x%02x), %u of 2 events accepted", what, vk, sent);
}

// Enter, as a real key event for the same reason typing is: the client reads
// the device, not the window's message queue.
static void PressEnter(HWND hwnd) {
    if (!hwnd) { Log("enter: no client window, nothing pressed"); return; }
    RaiseClientWindow(hwnd);
    ShowWindow(hwnd, SW_RESTORE);
    DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    DWORD me = GetCurrentThreadId();
    bool attached = false;
    if (fgThread && fgThread != me) attached = (AttachThreadInput(me, fgThread, TRUE) != 0);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    Sleep(150);
    INPUT in[2];
    ZeroMemory(in, sizeof in);
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_RETURN;
    in[1] = in[0];
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    UINT sent = SendInput(2, in, sizeof(INPUT));
    if (attached) AttachThreadInput(me, fgThread, FALSE);
    Log("enter: pressed Return (%u of 2 events accepted)", sent);
}

static ClickStep ParseClick(const std::string& v, bool& ok) {
    ClickStep s;
    ok = false;
    size_t p1 = v.find('|');
    if (p1 == std::string::npos) return s;
    size_t p2 = v.find('|', p1 + 1);
    if (p2 == std::string::npos) return s;
    size_t p3 = v.find('|', p2 + 1);
    if (p3 == std::string::npos) return s;
    size_t p4 = v.find('|', p3 + 1);

    // "capture|<name>|..." writes a picture right now, so a panel that is only
    // open for a few seconds does not depend on a 15 s tick landing inside it.
    if (v.compare(0, 8, "capture|") == 0) {
        // capture|<after_cmd>|<wait_ms>|<name> - no payload, like enter and
        // escape, and the label is the file name: screen-<name>.bmp.
        s.isCapture = true;
        s.afterCmd = atoi(v.substr(p1 + 1, p2 - p1 - 1).c_str());
        s.waitMs = atoi(v.substr(p2 + 1, p3 - p2 - 1).c_str());
        if (p3 != std::string::npos) s.label = v.substr(p3 + 1);
        if (s.waitMs < 0) s.waitMs = 0;
        if (s.label.empty()) s.label = "capture";
        s.text = s.label;
        ok = true;
        return s;
    }

    // "escape|..." closes whatever panel is open.
    if (v.compare(0, 7, "escape|") == 0) {
        s.isEscape = true;
        s.afterCmd = atoi(v.substr(p1 + 1, p2 - p1 - 1).c_str());
        s.waitMs = atoi(v.substr(p2 + 1, p3 - p2 - 1).c_str());
        if (p3 != std::string::npos) s.label = v.substr(p3 + 1);
        if (s.waitMs < 0) s.waitMs = 0;
        if (s.label.empty()) s.label = "escape";
        ok = true;
        return s;
    }

    // "enter|..." is a key press, not a click.
    if (v.compare(0, 6, "enter|") == 0) {
        // enter|<after_cmd>|<wait_ms>|<label> - no payload field, so the three
        // values start at the first pipe. Reading them one field late made the
        // step wait for a server command of 3000 and stall the click list
        // (run 52975827503: Record Room fired 67 s late and Return never sent).
        s.isEnter = true;
        s.afterCmd = atoi(v.substr(p1 + 1, p2 - p1 - 1).c_str());
        s.waitMs = atoi(v.substr(p2 + 1, p3 - p2 - 1).c_str());
        if (p3 != std::string::npos) s.label = v.substr(p3 + 1);
        if (s.waitMs < 0) s.waitMs = 0;
        if (s.label.empty()) s.label = "enter";
        ok = true;
        return s;
    }

    // "type|<text>|..." is a typing step, not a click.
    if (v.compare(0, 5, "type|") == 0) {
        s.isType = true;
        s.text = v.substr(5, p2 - 5);
        s.afterCmd = atoi(v.substr(p2 + 1, p3 - p2 - 1).c_str());
        s.waitMs = atoi(v.substr(p3 + 1, (p4 == std::string::npos ? v.size() : p4) - p3 - 1).c_str());
        if (p4 != std::string::npos) s.label = v.substr(p4 + 1);
        if (s.waitMs < 0) s.waitMs = 0;
        if (s.label.empty()) s.label = "type";
        ok = !s.text.empty();
        return s;
    }

    s.screen = atoi(v.substr(0, p1).c_str());
    std::string rect = v.substr(p1 + 1, p2 - p1 - 1);
    s.afterCmd = atoi(v.substr(p2 + 1, p3 - p2 - 1).c_str());
    s.waitMs = atoi(v.substr(p3 + 1, (p4 == std::string::npos ? v.size() : p4) - p3 - 1).c_str());
    if (p4 != std::string::npos) s.label = v.substr(p4 + 1);
    if (s.waitMs < 0) s.waitMs = 0;
    if (s.label.empty()) s.label = "click";

    // "right:<label>" posts a right click. The room screen opens its player menu
    // from CSaListUser::OnRButtonDown, so a left click there selects the row and
    // opens nothing (ScreenRoom.cpp: CMD_SHOW_POPUP comes from OnRButtonDown).
    if (s.label.compare(0, 6, "right:") == 0) {
        s.isRight = true;
        s.label = s.label.substr(6);
        if (s.label.empty()) s.label = "right click";
    }

    // Two forms for the rect field:
    //   rect:<left>,<top>,<right>,<bottom>   plain numbers, client coordinates
    //   ui:<KEY>                             a key the client itself uses, looked
    //                                        up in its own ui files at click time
    // The client window is a fixed 1024x768, so numbers read out of the client's
    // own data are stable; they are the form to use when the ui files are not
    // on disk to be read.
    bool corners = false;
    if (rect.compare(0, 5, "rect:") == 0) {
        rect = rect.substr(5);
    } else if (rect.compare(0, 4, "box:") == 0) {
        // box:x1,y1,x2,y2 - the form the client's own layout file uses. rect:
        // takes x,y,w,h, and feeding corner pairs to it made every box too big
        // and every click land somewhere else (run 52980260923: Shop's
        // 95,27,185,59 became 95,27..280,86 and clicked at (187,56)).
        rect = rect.substr(4);
        corners = true;
    } else if (rect.compare(0, 3, "ui:") == 0) {
        s.uiKey = rect.substr(3);
        ok = !s.uiKey.empty();
        return s;
    }

    int vals[4] = { 0, 0, 0, 0 };
    int n = 0;
    size_t start = 0;
    for (int i = 0; i < 4; ++i) {
        size_t comma = rect.find(',', start);
        std::string part = rect.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        vals[i] = atoi(part.c_str());
        ++n;
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    if (n != 4) return s;
    // The four numbers are x,y,w,h - the form the patch that added this documents
    // and the form read off a screenshot. Treating the third and fourth as right
    // and bottom rejected every line: rect:460,437,110,25 has 110 < 460, so the
    // helper logged "is not a click step" for all four and ran none (run 52935965926).
    if (corners) {
        s.left = vals[0]; s.top = vals[1];
        s.right = vals[2]; s.bottom = vals[3];
        ok = (s.right > s.left && s.bottom > s.top);
        return s;
    }
    s.left = vals[0]; s.top = vals[1];
    s.right = vals[0] + vals[2]; s.bottom = vals[1] + vals[3];
    ok = (vals[2] > 0 && vals[3] > 0);
    return s;
}

struct FindCtx {
    HWND best;
    long area;
};

static BOOL CALLBACK FindClientWindowProc(HWND hwnd, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != g_childPid) return TRUE;

    char title[256] = { 0 };
    GetWindowTextA(hwnd, title, sizeof title - 1);
    char cls[128] = { 0 };
    GetClassNameA(hwnd, cls, sizeof cls - 1);
    RECT rc;
    GetClientRect(hwnd, &rc);

    Log("window: class '%s' title '%s' visible %d client %ldx%ld",
        cls, title, IsWindowVisible(hwnd) ? 1 : 0, rc.right, rc.bottom);

    if (IsWindowVisible(hwnd) && rc.right >= 320 && rc.bottom >= 240) {
        FindCtx* ctx = (FindCtx*)lp;
        if ((long)rc.right * rc.bottom > ctx->area) {
            ctx->area = (long)rc.right * rc.bottom;
            ctx->best = hwnd;
        }
    }
    return TRUE;
}

static HWND FindClientWindow() {
    FindCtx ctx;
    ctx.best = nullptr;
    ctx.area = 0;
    EnumWindows(FindClientWindowProc, (LPARAM)&ctx);
    if (ctx.best && g_winX != INT_MIN && g_winY != INT_MIN) {
        RECT wr;
        if (GetWindowRect(ctx.best, &wr)) {
            int w = wr.right - wr.left, h = wr.bottom - wr.top;
            if (wr.left != g_winX || wr.top != g_winY) {
                SetWindowPos(ctx.best, HWND_TOP, g_winX, g_winY, w, h, SWP_NOACTIVATE);
                Log("window moved to (%d,%d) size %dx%d", g_winX, g_winY, w, h);
            }
        }
    }
    return ctx.best;
}

// Read a button's rect out of the client's own ui files: the key is a string
// the DLL pushes at 0x10065401 (BtnSERVERRt), 0x1008aeef (BtnCreateRoomRt),
// 0x1009a874 (BtnReadyRt), 0x1009b57b (BtnStartGameN), 0x102677e8
// (TBtnClanRt), and the numbers live in the client tree, not in the DLL.
//
// The format of those files is not known here, so this does not assume one: it
// finds the line that carries the key, then takes the first four integers on
// it as left, top, right, bottom, and logs the whole line so a wrong parse is
// visible in the log rather than silent.
static bool ResolveUiRect(const std::string& root, const std::string& key, int out[4], std::string& where) {
    std::vector<std::string> dirs;
    dirs.push_back(root);
    for (size_t d = 0; d < dirs.size() && d < 4096; ++d) {
        std::string pattern = dirs[d] + "\\*";
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            std::string name = fd.cFileName;
            if (name == "." || name == "..") continue;
            std::string full = dirs[d] + "\\" + name;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                dirs.push_back(full);
                continue;
            }
            std::string lower = name;
            for (auto& c : lower) c = (char)tolower((unsigned char)c);
            if (lower.size() < 4 || lower.substr(lower.size() - 4) != ".txt") continue;

            FILE* f = nullptr;
            if (fopen_s(&f, full.c_str(), "rb") != 0 || !f) continue;
            char line[2048];
            bool hit = false;
            while (!hit && fgets(line, sizeof line, f)) {
                std::string ln(line);
                if (ln.find(key) == std::string::npos) continue;
                // first four integers on the line
                int vals[4] = { 0, 0, 0, 0 };
                int n = 0;
                const char* p = ln.c_str();
                while (*p && n < 4) {
                    if (*p == '-' || (*p >= '0' && *p <= '9')) {
                        char* end = nullptr;
                        long v = strtol(p, &end, 10);
                        if (end != p) { vals[n++] = (int)v; p = end; continue; }
                    }
                    ++p;
                }
                if (n < 4) continue;
                out[0] = vals[0]; out[1] = vals[1]; out[2] = vals[2]; out[3] = vals[3];
                where = full + ": " + ln;
                while (!where.empty() && (where.back() == '\r' || where.back() == '\n')) where.pop_back();
                hit = true;
            }
            fclose(f);
            if (hit) return true;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    return false;
}

// Put this client's window at the top of the desktop's z-order. Two 1024x768
// clients cannot sit side by side on a 1024x768 desktop, so whichever window is
// on top receives a real click; a topmost window is the only way to choose.
static void RaiseClientWindow(HWND hwnd) {
    if (!hwnd) return;
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
}

// Topmost is not enough on its own. This client ignores mouse input while it is
// not the active window, and SetForegroundWindow is refused for a process that
// is not already in the foreground - the same refusal that made the raise
// necessary. AttachThreadInput lifts it, which is what SendKey has always done
// for the keyboard; the mouse path never did, so with two clients A's real
// clicks reached A's own window and were dropped (run 53288542036).
static void ActivateClientWindow(HWND hwnd) {
    if (!hwnd) return;
    RaiseClientWindow(hwnd);
    ShowWindow(hwnd, SW_RESTORE);
    DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    DWORD me = GetCurrentThreadId();
    bool attached = false;
    if (fgThread && fgThread != me) attached = (AttachThreadInput(me, fgThread, TRUE) != 0);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    if (attached) AttachThreadInput(me, fgThread, FALSE);
}

static void ClickCentre(HWND hwnd, const ClickStep& s) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;

    int cx = (s.left + s.right) / 2;
    int cy = (s.top + s.bottom) / 2;
    int x = (int)((long long)cx * rc.right / 1024);
    int y = (int)((long long)cy * rc.bottom / 768);
    if( g_clickDiv > 0.0 && g_clickDiv != 1.0 )
    {
        x = (int)( x / g_clickDiv );
        y = (int)( y / g_clickDiv );
    }
    LPARAM lp = MAKELPARAM(x, y);

    if (g_clickReal) {
        // This client ignores posted input for the keyboard (see the note on
        // typing above) and its buttons behave the same way: a PostMessage
        // press reaches the window procedure but the screen does not change.
        // So raise this window and put the real cursor on the button. Safe now
        // that the two clients sit at different screen positions.
        //
        // SetForegroundWindow alone is not enough with two clients on one
        // desktop: Windows refuses it for a process that is not already in the
        // foreground, so the other client's window stays on top and the click
        // lands on it. Run 53281587313 is exactly that - B's real clicks at
        // (400,160) and (400,400) were delivered to A's room screen, which is
        // why A's client opened its own player panel and B's client sent
        // nothing. SetWindowPos with HWND_TOPMOST has no such restriction.
        ActivateClientWindow(hwnd);
        Sleep(150);
        POINT pt;
        pt.x = x; pt.y = y;
        ClientToScreen(hwnd, &pt);
        SetCursorPos(pt.x, pt.y);
        Sleep(60);
        mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
        Sleep(70);
        mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
        Log("click: real input at screen (%ld,%ld) for client (%d,%d)", pt.x, pt.y, x, y);
    } else {
        PostMessageA(hwnd, WM_MOUSEMOVE, 0, lp);
        Sleep(30);
        if (s.isRight) {
            // A posted right click does not reach the client's list controls: the
            // room screen opens its player menu from CSaListTeam::OnRButtonDown ->
            // CLTGUIListView::OnRButtonDown, and run 53167168197 posted the button
            // at the row and the menu never appeared. So a right step goes in as
            // real input: raise the window, put the cursor on the row, click.
            ActivateClientWindow(hwnd);
            Sleep(150);
            POINT rpt;
            rpt.x = x;
            rpt.y = y;
            ClientToScreen(hwnd, &rpt);
            SetCursorPos(rpt.x, rpt.y);
            Sleep(80);
            mouse_event(MOUSEEVENTF_RIGHTDOWN, 0, 0, 0, 0);
            Sleep(90);
            mouse_event(MOUSEEVENTF_RIGHTUP, 0, 0, 0, 0);
            Log("right click: real input at screen (%ld,%ld) for client (%d,%d)", rpt.x, rpt.y, x, y);
        } else {
            PostMessageA(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lp);
            Sleep(60);
            PostMessageA(hwnd, WM_LBUTTONUP, 0, lp);
        }
    }

    DWORD wpid = 0;
    GetWindowThreadProcessId(hwnd, &wpid);
    Log("click: [screen %d] %s at (%d,%d) of %ldx%ld, rect %d,%d,%d,%d, hwnd %p pid %lu (helper pid %lu)",
        s.screen, s.label.c_str(), x, y, rc.right, rc.bottom,
        s.left, s.top, s.right, s.bottom,
        (void*)hwnd, (unsigned long)wpid, (unsigned long)GetCurrentProcessId());
}

static void ClickLoop(std::vector<ClickStep> steps) {
    // The client has no window for the first seconds; wait for one instead of
    // clicking into nothing.
    for (int waited = 0; waited < 60000; waited += 250) {
        if (FindClientWindow() != nullptr) break;
        Sleep(250);
    }

    for (size_t i = 0; i < steps.size(); ++i) {
        const ClickStep& s = steps[i];

        if (s.afterCmd != 0) {
            int waited = 0;
            while (waited < 60000 && g_seenServerCmd[s.afterCmd & 0xFFFF] == 0) {
                Sleep(100);
                waited += 100;
            }
            if (g_seenServerCmd[s.afterCmd & 0xFFFF] == 0) {
                Log("click %zu/%zu: gave up waiting for server cmd %d (last was %ld), skipping '%s'",
                    i + 1, steps.size(), s.afterCmd, (long)g_lastServerCmd, s.label.c_str());
                continue;
            }
            Log("click %zu/%zu: server cmd %d arrived, waiting %d ms for the screen",
                i + 1, steps.size(), s.afterCmd, s.waitMs);
        }

        Sleep((DWORD)s.waitMs);

        HWND hwnd = FindClientWindow();
        if (!hwnd) {
            Log("click %zu/%zu: the client has no window, skipping '%s'", i + 1, steps.size(), s.label.c_str());
            continue;
        }

        ClickStep use = s;
        if (!use.uiKey.empty()) {
            int r[4] = { 0, 0, 0, 0 };
            std::string where;
            if (!ResolveUiRect(g_clientDir, use.uiKey, r, where)) {
                Log("click %zu/%zu: the key '%s' is not in any txt file under %s, skipping '%s'",
                    i + 1, steps.size(), use.uiKey.c_str(), g_clientDir.c_str(), use.label.c_str());
                continue;
            }
            use.left = r[0]; use.top = r[1]; use.right = r[2]; use.bottom = r[3];
            Log("click %zu/%zu: '%s' rect %d,%d,%d,%d from %s",
                i + 1, steps.size(), use.uiKey.c_str(), use.left, use.top, use.right, use.bottom, where.c_str());
        }
        if (use.isType)         TypeIntoWindow(hwnd, use.text);
        else if (use.isEnter)   SendKey(hwnd, VK_RETURN, "enter");
        else if (use.isEscape)  SendKey(hwnd, VK_ESCAPE, "escape");
        else if (use.isCapture) {
            std::string path = g_captureDir + "\\screen-" + use.text + ".bmp";
            Log("capture: on demand -> %s", path.c_str());
            CaptureClientWindow(path);
        }
        else                    ClickCentre(hwnd, use);
    }

    Log("click list finished (%zu steps)", steps.size());
}

// ---------------------------------------------------------------------------
// screenshot of the client window, taken when a chosen server packet arrives
//
// A probe whose evidence needs a second run is not worth having, so the helper
// can capture the window itself: the relay watches for the command the server
// uses for the row (502), and the capture runs once, a moment later, while the
// row is on screen.
//
// PrintWindow with PW_RENDERFULLCONTENT is tried first because this client
// draws with Direct3D and a plain BitBlt from the window DC usually comes back
// black; BitBlt is the fallback. The log says which one was used and whether a
// file was written, so a black or missing capture is visible rather than
// mistaken for a clean result.
// ---------------------------------------------------------------------------
// Several captures can be armed in one run - the probe row and the record
// screen are drawn by different packets - so the arming is a small table and
// each entry gets its own file.
struct ShotSlot {
    LONG cmd;
    volatile LONG wanted;
    int delayMs;
    std::string path;
};
static ShotSlot g_shots[8];
static int g_shotCount = 0;

// 0 = failed, 1 = written with pixels in it, 2 = written but every pixel is the
// same, which for this client almost always means the surface was not readable
// through the DC we used.
static int WriteBmp(const std::string& path, HDC hdc, int w, int h) {
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;             // top-down rows
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bi.bmiHeader.biCompression = BI_RGB;

    int stride = ((w * 3 + 3) & ~3);
    std::vector<unsigned char> bits((size_t)stride * h);
    HBITMAP hbm = (HBITMAP)GetCurrentObject(hdc, OBJ_BITMAP);
    if (!GetDIBits(hdc, hbm, 0, (UINT)h, bits.data(), &bi, DIB_RGB_COLORS)) return 0;

    bool varied = false;
    for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i] != bits[0]) { varied = true; break; }
    }

    BITMAPFILEHEADER fh;
    ZeroMemory(&fh, sizeof fh);
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof fh + sizeof(BITMAPINFOHEADER);
    fh.bfSize = fh.bfOffBits + (DWORD)bits.size();

    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "wb") != 0 || !f) return false;
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&bi.bmiHeader, sizeof bi.bmiHeader, 1, f);
    fwrite(bits.data(), 1, bits.size(), f);
    fclose(f);
    return varied ? 1 : 2;
}

// A single picture answers "what is on screen"; a series answers "is it moving,
// where does it stop, and does it restart", which is the question a loading
// screen asks. screenshot_every_seconds drives this, and each file carries the
// elapsed seconds so the order is readable without the log.
static void SeriesCapture(int everySeconds, std::string dir, DWORD startTick) {
    for (int i = 1; ; i++) {
        Sleep((DWORD)(everySeconds * 1000));
        DWORD elapsed = (GetTickCount() - startTick) / 1000;
        char name[64];
        _snprintf_s(name, sizeof name, _TRUNCATE, "\\screen-series-%04lus.bmp", (unsigned long)elapsed);
        std::string path = dir + name;
        Log("screenshot: series frame %d at %lus", i, (unsigned long)elapsed);
        CaptureClientWindow(path);
    }
}

static void CaptureClientWindow(const std::string& path) {
    HWND hwnd = FindClientWindow();
    if (!hwnd) { Log("screenshot: the client has no window, nothing captured"); return; }

    // The capture is of the desktop region this window covers, so the window
    // has to be the one on top when the picture is taken.
    RaiseClientWindow(hwnd);
    Sleep(120);

    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) { Log("screenshot: the client area is empty, nothing captured"); return; }

    // Screen region FIRST. PrintWindow on this client blocks for about nineteen
    // seconds before it returns, so every capture used to be a picture of a moment
    // twenty seconds after the packet that armed it (run 52941711103: two captures
    // armed 2.0 s and 2.5 s apart both landed at 09:53:25). A prompt picture that
    // is sometimes black is worth more than a clear one that is always late.
    DWORD t0 = GetTickCount();
    POINT origin;
    origin.x = 0;
    origin.y = 0;
    ClientToScreen(hwnd, &origin);
    HDC hdcScreen = GetDC(nullptr);
    HDC hdcScreenMem = CreateCompatibleDC(hdcScreen);
    HBITMAP hbmScreen = CreateCompatibleBitmap(hdcScreen, w, h);
    HGDIOBJ oldScreen = SelectObject(hdcScreenMem, hbmScreen);
    // The window rectangle against the client origin: if these ever differ, a
    // click measured off a frame will land somewhere else, and this line says
    // so on every frame instead of being inferred from a miss.
    RECT wr;
    GetWindowRect(hwnd, &wr);
    Log("capture: window %ldx%ld at (%ld,%ld), client origin (%ld,%ld), offset (%ld,%ld), client %dx%d",
        (long)(wr.right - wr.left), (long)(wr.bottom - wr.top), (long)wr.left, (long)wr.top,
        (long)origin.x, (long)origin.y, (long)(origin.x - wr.left), (long)(origin.y - wr.top), w, h);
    // Geometry, once per capture: the design constants are 800x600 and the
    // client renders 1024x768 here, so both scales are 1.28 and the picture is
    // the client area. If a run ever uses another size this line says whether
    // the scales diverged.
    Log("geometry: client %dx%d, window %ldx%ld at (%ld,%ld), scale x %.4f y %.4f (800x600 design)",
        w, h, (long)(wr.right - wr.left), (long)(wr.bottom - wr.top), (long)wr.left, (long)wr.top,
        (double)w / 800.0, (double)h / 600.0);
    BOOL screenOk = BitBlt(hdcScreenMem, 0, 0, w, h, hdcScreen, origin.x, origin.y, SRCCOPY);
    int written = screenOk ? WriteBmp(path, hdcScreenMem, w, h) : 0;
    const char* how = "BitBlt(screen region)";
    DWORD elapsed = GetTickCount() - t0;
    SelectObject(hdcScreenMem, oldScreen);
    DeleteObject(hbmScreen);
    DeleteDC(hdcScreenMem);
    ReleaseDC(nullptr, hdcScreen);

    BOOL ok = (written == 1) ? TRUE : FALSE;
    if (written != 1) {
        DWORD t1 = GetTickCount();
        HDC hdcWin = GetDC(hwnd);
        HDC hdcMem = CreateCompatibleDC(hdcWin);
        HBITMAP hbm = CreateCompatibleBitmap(hdcWin, w, h);
        HGDIOBJ old = SelectObject(hdcMem, hbm);
        ok = PrintWindow(hwnd, hdcMem, 2);          // PW_RENDERFULLCONTENT
        how = "PrintWindow(PW_RENDERFULLCONTENT)";
        if (!ok) {
            ok = BitBlt(hdcMem, 0, 0, w, h, hdcWin, 0, 0, SRCCOPY);
            how = "BitBlt(window DC)";
        }
        written = WriteBmp(path, hdcMem, w, h);
        elapsed = GetTickCount() - t1;
        SelectObject(hdcMem, old);
        DeleteObject(hbm);
        DeleteDC(hdcMem);
        ReleaseDC(hwnd, hdcWin);
    }

    Log("screenshot: %s took %lu ms, wrote=%s %dx%d -> %s", how, (unsigned long)elapsed,
        written == 1 ? "yes" : (written == 2 ? "blank" : "NO"), w, h, path.c_str());
}

static void ScreenshotLoop(int slotIndex) {
    ShotSlot& slot = g_shots[slotIndex];
    for (int waited = 0; waited < 600000; waited += 100) {
        if (slot.wanted != 0) break;
        Sleep(100);
    }
    if (slot.wanted == 0) {
        Log("screenshot: server cmd %ld never arrived, nothing captured -> %s", slot.cmd, slot.path.c_str());
        return;
    }
    Sleep((DWORD)slot.delayMs);
    Log("screenshot: server cmd %ld arrived, capturing %d ms later", slot.cmd, slot.delayMs);
    CaptureClientWindow(slot.path);
}

// ---------------------------------------------------------------------------
// a listening socket that forwards everything to one upstream address
// ---------------------------------------------------------------------------
struct Upstream {
    std::string host;
    int port = 0;
};

static bool ConnectUpstream(const Upstream& up, SOCKET& out) {
    addrinfo hints;
    ZeroMemory(&hints, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    char portText[16];
    snprintf(portText, sizeof portText, "%d", up.port);
    if (getaddrinfo(up.host.c_str(), portText, &hints, &res) != 0 || !res) return false;
    SOCKET s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    bool ok = false;
    if (s != INVALID_SOCKET) {
        if (connect(s, res->ai_addr, (int)res->ai_addrlen) == 0) {
            out = s;
            ok = true;
        } else {
            closesocket(s);
        }
    }
    freeaddrinfo(res);
    return ok;
}

// One relayed connection. In direct mode the two directions are raw copies.
// In shim mode the client->server direction is parsed as CPacket frames so the
// login handshake can be answered locally.
struct ConnArgs {
    SOCKET client = INVALID_SOCKET;
    Upstream up;
    bool shim = false;
    std::string userNo;
    int connIndex = 0;
};

static void SendAll(SOCKET s, const unsigned char* p, size_t n) {
    size_t sent = 0;
    while (sent < n) {
        int r = send(s, (const char*)p + sent, (int)(n - sent), 0);
        if (r <= 0) return;
        sent += (size_t)r;
    }
}

// CPacket frame: u16 length (counts everything after itself), u16 command,
// payload, then the two 0x10 0x10 checksum bytes. So a frame is length + 2 bytes.
static std::vector<unsigned char> BuildFrame(unsigned short cmd, const std::vector<unsigned char>& payload) {
    unsigned short len = (unsigned short)(2 + payload.size() + 2);
    std::vector<unsigned char> f;
    f.push_back((unsigned char)(len & 0xff));
    f.push_back((unsigned char)((len >> 8) & 0xff));
    f.push_back((unsigned char)(cmd & 0xff));
    f.push_back((unsigned char)((cmd >> 8) & 0xff));
    for (unsigned char b : payload) f.push_back(b);
    f.push_back(0x10);
    f.push_back(0x10);
    return f;
}

static void RelayConn(ConnArgs* a) {
    const int idx = a->connIndex;
    SOCKET upSock = INVALID_SOCKET;
    if (!ConnectUpstream(a->up, upSock)) {
        Log("conn %d: could not reach %s:%d", idx, a->up.host.c_str(), a->up.port);
        closesocket(a->client);
        delete a;
        return;
    }
    Log("conn %d: relay open to %s:%d", idx, a->up.host.c_str(), a->up.port);

    std::vector<unsigned char> toServer;   // buffered client bytes not yet handled (shim mode)
    std::vector<unsigned char> scanC2S;    // observation only: frames read in direct mode
    std::vector<unsigned char> fromServer; // buffered server bytes, walked for their command only
    long long c2s = 0, s2c = 0;
    bool loggedFirstC2S = false, loggedFirstS2C = false;

    for (;;) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(a->client, &rfds);
        FD_SET(upSock, &rfds);
        timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;
        int r = select(0, &rfds, nullptr, nullptr, &tv);
        if (r < 0) break;
        if (r == 0) continue;

        if (FD_ISSET(a->client, &rfds)) {
            unsigned char buf[8192];
            int n = recv(a->client, (char*)buf, sizeof buf, 0);
            if (n <= 0) { Log("conn %d: client closed after %lld bytes up / %lld down", idx, c2s, s2c); break; }
            c2s += n;
            if (!loggedFirstC2S) {
                loggedFirstC2S = true;
                Log("conn %d: first client bytes: %s", idx, HexDump(buf, (size_t)n, 96).c_str());
            }
            if (!a->shim) {
                // Direct mode relays the bytes untouched, but the frames still
                // have to be read to log what the client sent. A scan buffer
                // that only observes keeps the relay byte-exact.
                scanC2S.insert(scanC2S.end(), buf, buf + n);
                size_t soff = 0;
                while (scanC2S.size() - soff >= 4) {
                    unsigned short slen = (unsigned short)(scanC2S[soff] | (scanC2S[soff + 1] << 8));
                    size_t stotal = (size_t)slen + 2;
                    if (scanC2S.size() - soff < stotal) break;
                    unsigned short scmd = (unsigned short)(scanC2S[soff + 2] | (scanC2S[soff + 3] << 8));
                    if (scmd == 409) {
                        Log("conn %d: 409 host report, %zu bytes: %s", idx, stotal,
                            HexDump(&scanC2S[soff], stotal, stotal).c_str());
                    }
                    soff += stotal;
                }
                if (soff) scanC2S.erase(scanC2S.begin(), scanC2S.begin() + soff);
                SendAll(upSock, buf, (size_t)n);
            } else {
                toServer.insert(toServer.end(), buf, buf + n);
                // Walk whole frames.
                size_t off = 0;
                while (toServer.size() - off >= 4) {
                    unsigned short len = (unsigned short)(toServer[off] | (toServer[off + 1] << 8));
                    size_t total = (size_t)len + 2;
                    if (toServer.size() - off < total) break;
                    unsigned short cmd = (unsigned short)(toServer[off + 2] | (toServer[off + 3] << 8));
                    const unsigned char* frame = &toServer[off];
                    if (cmd == 111) {
                        Log("conn %d: client sent 111 (login request, %zu bytes); answering 112 with a nonce", idx, total);
                        std::vector<unsigned char> nonce(32);
                        for (int i = 0; i < 32; ++i) nonce[i] = (unsigned char)(rand() & 0xff);
                        std::vector<unsigned char> f = BuildFrame(112, nonce);
                        SendAll(a->client, f.data(), f.size());
                        s2c += (long long)f.size();
                    } else if (cmd == 113) {
                        Log("conn %d: client sent 113 (login proof, %zu bytes); answering 101 result 0, index %s",
                            idx, total, a->userNo.c_str());
                        std::vector<unsigned char> payload;
                        payload.push_back(0);              // result 0 = success
                        payload.push_back(0); payload.push_back(0); payload.push_back(0);
                        int idxv = atoi(a->userNo.c_str());
                        payload.push_back((unsigned char)(idxv & 0xff));
                        payload.push_back((unsigned char)((idxv >> 8) & 0xff));
                        payload.push_back((unsigned char)((idxv >> 16) & 0xff));
                        payload.push_back((unsigned char)((idxv >> 24) & 0xff));
                        for (int i = 0; i < 4; ++i) payload.push_back(0);
                        std::vector<unsigned char> f = BuildFrame(101, payload);
                        SendAll(a->client, f.data(), f.size());
                        s2c += (long long)f.size();
                    } else {
                        Log("conn %d: client -> server cmd %u, %zu bytes (relayed)", idx, cmd, total);
                        // 409 is the host's port report. Dump it so the port the
                        // client claims can be read out of the log rather than
                        // guessed, and checked against what is listening.
                        if (cmd == 409) {
                            Log("conn %d: 409 host report, %zu bytes: %s", idx, total,
                                HexDump(frame, total, (size_t)total).c_str());
                        }
                        SendAll(upSock, frame, total);
                    }
                    off += total;
                }
                if (off > 0) toServer.erase(toServer.begin(), toServer.begin() + off);
            }
        }

        if (FD_ISSET(upSock, &rfds)) {
            unsigned char buf[8192];
            int n = recv(upSock, (char*)buf, sizeof buf, 0);
            if (n <= 0) { Log("conn %d: server closed after %lld bytes up / %lld down", idx, c2s, s2c); break; }
            s2c += n;
            if (!loggedFirstS2C) {
                loggedFirstS2C = true;
                Log("conn %d: first server bytes: %s", idx, HexDump(buf, (size_t)n, 96).c_str());
            }
            SendAll(a->client, buf, (size_t)n);

            // Walk the frames the server sent so a click can wait for the
            // packet that draws its screen instead of for a fixed sleep.
            // The relayed bytes are untouched; this only reads the header.
            fromServer.insert(fromServer.end(), buf, buf + n);
            size_t off = 0;
            while (fromServer.size() - off >= 4) {
                unsigned short len = (unsigned short)(fromServer[off] | (fromServer[off + 1] << 8));
                if (len > 8192) { fromServer.clear(); break; }   // not a frame header
                size_t total = (size_t)len + 2;
                if (fromServer.size() - off < total) break;
                unsigned short cmd = (unsigned short)(fromServer[off + 2] | (fromServer[off + 3] << 8));
                // 408 is the host mandate: what the client is actually told to
                // bind and connect to. Dumping the bytes it receives settles
                // which server function sent it and what it carried, without
                // having to find the sender in the server at all.
                if (cmd == 408) {
                    Log("conn %d: 408 received by the client, %zu bytes: %s", idx, total,
                        HexDump(&fromServer[off], total, total).c_str());
                }
                InterlockedExchange(&g_lastServerCmd, (LONG)cmd);
                InterlockedExchange(&g_seenServerCmd[cmd], 1);
                for (int si = 0; si < g_shotCount; ++si) {
                    if (g_shots[si].cmd == (LONG)cmd) {
                        InterlockedExchange(&g_shots[si].wanted, 1);
                    }
                }
                off += total;
            }
            if (off > 0) fromServer.erase(fromServer.begin(), fromServer.begin() + off);
        }
    }

    closesocket(a->client);
    closesocket(upSock);
    Log("conn %d: relay closed, %lld bytes client->server, %lld bytes server->client", idx, c2s, s2c);
    delete a;
}

static SOCKET BindListen(int port, int& boundPort) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return INVALID_SOCKET;
    sockaddr_in addr;
    ZeroMemory(&addr, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((u_short)port);
    if (bind(s, (sockaddr*)&addr, sizeof addr) != 0 || listen(s, 16) != 0) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    sockaddr_in got;
    int glen = sizeof got;
    getsockname(s, (sockaddr*)&got, &glen);
    boundPort = ntohs(got.sin_port);
    return s;
}

static std::string g_instance;   // "1" or "2" when two clients share one server

static void AcceptLoop(SOCKET listenSock, int listenPort, Upstream up, bool shim, std::string userNo, int baseIndex) {
    int i = baseIndex;
    for (;;) {
        sockaddr_in peer;
        int plen = sizeof peer;
        SOCKET c = accept(listenSock, (sockaddr*)&peer, &plen);
        if (c == INVALID_SOCKET) return;
        // Which connection belongs to which client, and which user number it
        // presents: with two helpers against one server this is the line that
        // pairs a ticket with a session.
        Log("accepted a client on the relay port 127.0.0.1:%d (client source port %d) instance '%s' user_no %s",
            listenPort, ntohs(peer.sin_port), g_instance.c_str(), userNo.c_str());
        auto* a = new ConnArgs();
        a->client = c;
        a->up = up;
        a->shim = shim;
        a->userNo = userNo;
        a->connIndex = i++;
        std::thread(RelayConn, a).detach();
    }
}

// ---------------------------------------------------------------------------
int main(int argc, char** argv) {
    std::string dir = ExeDir();
    std::string iniPath = dir + "\\sa-helper.ini";
    if (argc > 1) iniPath = argv[1];

    auto kv = ReadIni(iniPath);
    std::string logPath = Get(kv, "log_path", (dir + "\\sa-helper.log").c_str());
    if (fopen_s(&g_log, logPath.c_str(), "ab") != 0) g_log = nullptr;

    Log("=== sa-helper starting ===");
    Log("exe dir: %s", dir.c_str());
    Log("ini: %s (%zu keys)", iniPath.c_str(), kv.size());
    {
        auto it = kv.find("window_x");
        if (it != kv.end() && !it->second.empty()) g_winX = atoi(it->second.c_str());
        it = kv.find("window_y");
        if (it != kv.end() && !it->second.empty()) g_winY = atoi(it->second.c_str());
        it = kv.find("click_div");
        if (it != kv.end() && !it->second.empty()) g_clickDiv = atof(it->second.c_str());
        if (g_clickDiv != 1.0) Log("click divisor: %.4f", g_clickDiv);
        it = kv.find("click_mode");
        if (it != kv.end() && !it->second.empty()) g_clickReal = (it->second != "post");
        Log("click mode: %s", g_clickReal ? "real input" : "PostMessage");
        if (g_winX != INT_MIN && g_winY != INT_MIN)
            Log("window offset requested: (%d,%d)", g_winX, g_winY);
    }

    std::string gameExe = Get(kv, "game_exe", "");
    std::string gameDir = Get(kv, "game_dir", "");
    std::string gameHost = Get(kv, "game_host", "127.0.0.1");
    std::string gamePortS = Get(kv, "game_port", "12000");
    std::string userNo = Get(kv, "user_no", "1");
    std::string userToken = Get(kv, "user_token", "00000000000000000000");
    std::string mode = Get(kv, "mode", "direct");
    std::string localPortS = Get(kv, "local_port", "0");
    std::string runSecondsS = Get(kv, "run_seconds", "120");
    // Two clients share one server: each helper gets its own instance label so
    // the two logs can be read together, and the second relay port is off by
    // default for them - it would only add a connection from the same address
    // that can consume a launch ticket meant for the other client.
    std::string instanceS = Get(kv, "instance", "");
    std::string shotCmdS = Get(kv, "screenshot_after_cmd", "0");
    std::string shotDelayS = Get(kv, "screenshot_delay_ms", "800");
    std::string shotPath = Get(kv, "screenshot_path", (dir + "\\client-window.bmp").c_str());
    std::string relaySecondS = Get(kv, "relay_second_port", "1");
    std::string shotEveryS = Get(kv, "screenshot_every_seconds", "0");

    int gamePort = atoi(gamePortS.c_str());
    int localPortWanted = atoi(localPortS.c_str());
    int runSeconds = atoi(runSecondsS.c_str());
    bool shim = (mode == "shim");

    Log("game_exe: %s", gameExe.c_str());
    Log("game_dir: %s", gameDir.c_str());
    Log("game_host: %s:%d", gameHost.c_str(), gamePort);
    Log("user_no: %s", userNo.c_str());
    Log("token length: %zu", userToken.size());
    Log("mode: %s", shim ? "shim (answers 111/112/113 itself)" : "direct (relay only)");
    g_instance = instanceS;
    bool relaySecond = (relaySecondS != "0");
    int shotEvery = atoi(shotEveryS.c_str());
    g_captureDir = dir;
    if (shotEvery > 0) {
        Log("screenshot: series capture every %d s into %s", shotEvery, dir.c_str());
        std::thread(SeriesCapture, shotEvery, dir, GetTickCount()).detach();
    }
    Log("instance: '%s', relay_second_port: %s", instanceS.c_str(), relaySecond ? "yes" : "no");

    // screenshot_after_cmd takes a comma-separated list, so one run can capture
    // the probe row (502) and the record screen (661) without a second run.
    // With more than one command the file name gets -<cmd> before its extension.
    {
        std::vector<int> cmds;
        std::vector<int> delays;
        {
            std::string list = shotCmdS;
            size_t start = 0;
            while (start <= list.size()) {
                size_t comma = list.find(',', start);
                std::string part = list.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
                int v = atoi(part.c_str());
                if (v > 0 && (int)cmds.size() < 8) cmds.push_back(v);
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
            // screenshot_delay_ms may be one value for all of them or one per
            // command: the probe row needs a short settle, a screen that a click
            // has to open needs a long one.
            std::string list2 = shotDelayS;
            start = 0;
            while (start <= list2.size()) {
                size_t comma = list2.find(',', start);
                std::string part = list2.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
                delays.push_back(atoi(part.c_str()));
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
        }
        for (size_t i = 0; i < cmds.size(); ++i) {
            std::string path = shotPath;
            if (cmds.size() > 1) {
                size_t dot = path.find_last_of('.');
                char suffix[32];
                // Two captures on the same command are how a screen is compared
                // early and late, so the index has to be in the name or the second
                // one overwrites the first.
                bool dup = false;
                for (size_t j = 0; j < cmds.size(); ++j) if (j != i && cmds[j] == cmds[i]) dup = true;
                if (dup) snprintf(suffix, sizeof suffix, "-%d-%d", cmds[i], (int)(i + 1));
                else snprintf(suffix, sizeof suffix, "-%d", cmds[i]);
                path = (dot == std::string::npos) ? (path + suffix) : (path.substr(0, dot) + suffix + path.substr(dot));
            }
            g_shots[g_shotCount].cmd = (LONG)cmds[i];
            g_shots[g_shotCount].wanted = 0;
            g_shots[g_shotCount].delayMs = (delays.size() == cmds.size()) ? delays[i] : delays[0];
            g_shots[g_shotCount].path = path;
            std::thread(ScreenshotLoop, g_shotCount).detach();
            Log("screenshot: armed for server cmd %d, delay %d ms, -> %s", cmds[i], g_shots[g_shotCount].delayMs, path.c_str());
            g_shotCount++;
        }
    }

    std::vector<ClickStep> clicks;
    for (int i = 1; i <= 32; ++i) {
        char key[32];
        snprintf(key, sizeof key, "click_%d", i);
        auto it = kv.find(key);
        if (it == kv.end()) continue;
        bool ok = false;
        ClickStep st = ParseClick(it->second, ok);
        if (!ok) { Log("ini %s is not a click step: '%s'", key, it->second.c_str()); continue; }
        clicks.push_back(st);
        if (!st.uiKey.empty()) {
            Log("click step %d: screen %d, rect from ui key '%s', after server cmd %d, wait %d ms, '%s'",
                i, st.screen, st.uiKey.c_str(), st.afterCmd, st.waitMs, st.label.c_str());
        } else {
            Log("click step %d: screen %d, rect %d,%d,%d,%d, after server cmd %d, wait %d ms, '%s'",
                i, st.screen, st.left, st.top, st.right, st.bottom, st.afterCmd, st.waitMs, st.label.c_str());
        }
    }
    Log("click list: %zu step(s)", clicks.size());

    if (gameExe.empty()) { Log("FATAL: game_exe is not set in %s", iniPath.c_str()); return 2; }
    if (gameDir.empty()) { gameDir = dir; }
    if (userNo.empty() || userNo.size() > 20) { Log("FATAL: user_no must be 1..20 characters"); return 2; }
    if (userToken.size() != 20) { Log("FATAL: user_token must be exactly 20 characters"); return 2; }

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { Log("FATAL: WSAStartup failed"); return 2; }

    Upstream up;
    up.host = gameHost;
    up.port = gamePort;

    // The client talks to 127.0.0.1:<local port>; the relay carries it to the
    // game server. Both the port and the port after it are served.
    int localPort = localPortWanted;
    SOCKET l1 = INVALID_SOCKET, l2 = INVALID_SOCKET;
    int bound1 = 0, bound2 = 0;
    for (int attempt = 0; attempt < 8 && l1 == INVALID_SOCKET; ++attempt) {
        l1 = BindListen(localPort, bound1);
        if (l1 == INVALID_SOCKET) { Log("could not bind 127.0.0.1:%d, trying an ephemeral port", localPort); localPort = 0; continue; }
        if (!relaySecond) {
            bound2 = 0;
            break;
        }
        l2 = BindListen(bound1 + 1, bound2);
        if (l2 == INVALID_SOCKET) {
            Log("could not bind %d, retrying on another port", bound1 + 1);
            closesocket(l1);
            l1 = INVALID_SOCKET;
            localPort = 0;
        }
    }
    if (l1 == INVALID_SOCKET) { Log("FATAL: could not open a local port for the client"); return 2; }
    if (l2 != INVALID_SOCKET) {
        Log("relay listening on 127.0.0.1:%d and 127.0.0.1:%d -> %s:%d", bound1, bound2, gameHost.c_str(), gamePort);
    } else {
        Log("relay listening on 127.0.0.1:%d -> %s:%d (second port not relayed)", bound1, gameHost.c_str(), gamePort);
    }

    std::thread(AcceptLoop, l1, bound1, up, shim, userNo, 1).detach();
    if (l2 != INVALID_SOCKET) {
        std::thread(AcceptLoop, l2, bound2, up, shim, userNo, 100).detach();
    }

    // --- the pipe block -----------------------------------------------------
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof sa;
    sa.lpSecurityDescriptor = nullptr;
    sa.bInheritHandle = TRUE;

    HANDLE hRead = INVALID_HANDLE_VALUE, hWrite = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) {
        Log("FATAL: CreatePipe failed, error %lu", GetLastError());
        return 2;
    }
    SetHandleInformation(hWrite, HANDLE_FLAG_INHERIT, 0);

    unsigned char block[0x30];
    ZeroMemory(block, sizeof block);
    memcpy(block + 0x00, userNo.data(), userNo.size());
    memcpy(block + 0x15, userToken.data(), userToken.size());
    DWORD written = 0;
    BOOL wrote = WriteFile(hWrite, block, (DWORD)sizeof block, &written, nullptr);
    Log("pipe block written: %s (%lu bytes)", (wrote && written == sizeof block) ? "yes" : "NO", written);
    SecureZeroMemory(block, sizeof block);
    CloseHandle(hWrite);

    // --- start the client with exactly one inherited handle -----------------
    SIZE_T attrSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
    auto* attrs = (LPPROC_THREAD_ATTRIBUTE_LIST)HeapAlloc(GetProcessHeap(), 0, attrSize);
    bool attrsReady = attrs && InitializeProcThreadAttributeList(attrs, 1, 0, &attrSize);

    STARTUPINFOEXA si;
    ZeroMemory(&si, sizeof si);
    si.StartupInfo.cb = sizeof si;

    char cmd[4096];
    snprintf(cmd, sizeof cmd,
             "\"%s\" +LoginPipe %llu +UserNO %s +GM 1 +ServerIP 127.0.0.1 +ServerPort %d",
             gameExe.c_str(), (unsigned long long)(uintptr_t)hRead, userNo.c_str(), bound1);

    bool started = false;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof pi);

    if (attrsReady) {
        if (UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &hRead, sizeof(HANDLE), nullptr, nullptr)) {
            si.lpAttributeList = attrs;
            Log("command line: %s", cmd);
            started = CreateProcessA(gameExe.c_str(), cmd, nullptr, nullptr, TRUE,
                                     EXTENDED_STARTUPINFO_PRESENT, nullptr, gameDir.c_str(),
                                     &si.StartupInfo, &pi) != 0;
            if (!started) Log("CreateProcessA failed, error %lu", GetLastError());
        } else {
            Log("UpdateProcThreadAttribute failed, error %lu", GetLastError());
        }
    } else {
        Log("InitializeProcThreadAttributeList failed, error %lu", GetLastError());
    }
    if (attrs) {
        if (attrsReady) DeleteProcThreadAttributeList(attrs);
        HeapFree(GetProcessHeap(), 0, attrs);
    }
    CloseHandle(hRead);

    if (!started) { Log("FATAL: the client did not start"); return 3; }
    Log("client started, pid %lu, instance '%s', user_no %s", pi.dwProcessId, instanceS.c_str(), userNo.c_str());

    g_childPid = pi.dwProcessId;
    g_clientDir = gameDir;
    if (!clicks.empty()) {
        std::thread(ClickLoop, clicks).detach();
        Log("click list started");
    }

    DWORD waited = WaitForSingleObject(pi.hProcess, (DWORD)runSeconds * 1000);
    if (waited == WAIT_TIMEOUT) {
        Log("client still alive after %d seconds", runSeconds);
    } else {
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        Log("client exited after %d seconds with code %lu (0x%08lx)", runSeconds, code, code);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    Log("=== sa-helper done ===");
    if (g_log) fflush(g_log);
    return 0;
}
