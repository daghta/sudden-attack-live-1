// SAREVO launcher.
//
// What it does, in order:
//   1. asks for an account and a password
//   2. posts them to our login service over HTTPS
//   3. on success, hands the client the two strings it reads from a pipe
//      (user number at +0x00, a 20-character value at +0x15, block of 0x30)
//   4. starts the client pointed at 127.0.0.1 and relays its connection to the
//      game server, presenting the launch ticket on that connection first
//
// The client-side facts behind 3 and 4 are in docs/02-launcher-and-handoff.md
// with the CShell.dll addresses they came from. Two of them are load-bearing
// here and are easy to break:
//   - each pipe field is at most 20 characters (CShell 0x101553e9, 0x10155419)
//   - the client reads its address from the ServerIP/ServerPort console
//     variables (CShell 0x102738e4, 0x102738f0), which is why +ServerIP and
//     +ServerPort are on its command line.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>

#include <cstdio>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")

#ifndef LAUNCHER_VERSION
#define LAUNCHER_VERSION "dev"
#endif

// ---------------------------------------------------------------------------
// small helpers
// ---------------------------------------------------------------------------
static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static std::wstring Trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n')) ++a;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n')) --b;
    return s.substr(a, b - a);
}

static std::string HexLower(const unsigned char* p, size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    s.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        s += d[p[i] >> 4];
        s += d[p[i] & 15];
    }
    return s;
}

// ---------------------------------------------------------------------------
// log: one file, and the window
// ---------------------------------------------------------------------------
#define WM_APP_LOG (WM_APP + 1)

static HWND g_hwndMain = nullptr;

static volatile LONG g_busy = 0;       // the sign-in button is disabled while set
static volatile LONG g_stopRelay = 0;  // set when the client exits or the window closes
static CRITICAL_SECTION g_logCs;
static std::wstring g_logPath;

// Initialised before wWinMain runs, so LogLine is safe from the very first call.
struct LogCsInit {
    LogCsInit() { InitializeCriticalSection(&g_logCs); }
};
static LogCsInit g_logCsInit;

static void LogLine(const std::wstring& text) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t stamp[32];
    swprintf_s(stamp, L"%02d:%02d:%02d ", st.wHour, st.wMinute, st.wSecond);
    std::wstring line = stamp + text;

    {
        EnterCriticalSection(&g_logCs);
        HANDLE h = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            std::string utf8 = WideToUtf8(line) + "\r\n";
            DWORD written = 0;
            WriteFile(h, utf8.data(), (DWORD)utf8.size(), &written, nullptr);
            CloseHandle(h);
        }
        LeaveCriticalSection(&g_logCs);
    }

    if (g_hwndMain != nullptr) {
        PostMessageW(g_hwndMain, WM_APP_LOG, 0, (LPARAM)new std::wstring(line));
    }
}

// ---------------------------------------------------------------------------
// config: launcher.ini next to the exe
// ---------------------------------------------------------------------------
struct Config {
    std::wstring loginUrl;      // https://host:port/api/launch
    std::wstring gameExe;       // absolute path
    std::wstring gameDir;       // working directory
    bool allowHttp = false;     // only for a local test
};

static std::wstring ExeDir() {
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring p(path, n);
    size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring(L".") : p.substr(0, slash);
}

static bool LoadConfig(Config& cfg, std::wstring& err) {
    const std::wstring dir = ExeDir();
    const std::wstring ini = dir + L"\\launcher.ini";

    cfg.gameExe = dir + L"\\SuddenAttackFinal.exe";
    cfg.gameDir = dir;

    HANDLE h = CreateFileW(ini.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        err = L"launcher.ini is missing next to the launcher.";
        return false;
    }
    std::string raw;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(h, buf, sizeof buf, &got, nullptr) && got > 0) raw.append(buf, got);
    CloseHandle(h);

    if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF)
        raw.erase(0, 3);

    std::wstring text = Utf8ToWide(raw);
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find(L'\n', pos);
        if (nl == std::wstring::npos) nl = text.size();
        std::wstring line = Trim(text.substr(pos, nl - pos));
        pos = nl + 1;
        if (line.empty() || line[0] == L'#' || line[0] == L';') continue;
        size_t eq = line.find(L'=');
        if (eq == std::wstring::npos) continue;
        std::wstring key = Trim(line.substr(0, eq));
        std::wstring val = Trim(line.substr(eq + 1));
        if (key == L"login_url") {
            cfg.loginUrl = val;
        } else if (key == L"game_exe") {
            if (!val.empty()) {
                if (val.size() > 2 && val[1] == L':') cfg.gameExe = val;   // absolute
                else cfg.gameExe = dir + L"\\" + val;
            }
        } else if (key == L"game_dir") {
            cfg.gameDir = val.empty() ? dir : (val.size() > 2 && val[1] == L':' ? val : dir + L"\\" + val);
        } else if (key == L"allow_http") {
            cfg.allowHttp = (val == L"1" || val == L"true" || val == L"yes");
        }
    }

    if (cfg.loginUrl.empty()) {
        err = L"launcher.ini has no login_url.";
        return false;
    }
    if (!cfg.allowHttp && cfg.loginUrl.rfind(L"https://", 0) != 0) {
        err = L"login_url must start with https:// (set allow_http=1 only for a local test).";
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// HTTP POST, no redirects followed on purpose
// ---------------------------------------------------------------------------
static bool HttpPost(const std::wstring& url, const std::string& body, std::string& response,
                     int& status, std::wstring& err) {
    response.clear();
    status = 0;

    URL_COMPONENTS uc;
    ZeroMemory(&uc, sizeof uc);
    uc.dwStructSize = sizeof uc;
    uc.dwSchemeLength = (DWORD)-1;
    uc.dwHostNameLength = (DWORD)-1;
    uc.dwUrlPathLength = (DWORD)-1;
    uc.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(url.c_str(), (DWORD)url.size(), 0, &uc)) {
        err = L"login_url is not a usable URL.";
        return false;
    }
    const std::wstring host(uc.lpszHostName, uc.dwHostNameLength);
    std::wstring path(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (uc.dwExtraInfoLength > 0) path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);

    const std::wstring agent = std::wstring(L"SAREVO-Launcher/") + Utf8ToWide(LAUNCHER_VERSION);
    HINTERNET session = WinHttpOpen(agent.c_str(),
                                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == nullptr) {
        err = L"WinHttpOpen failed.";
        return false;
    }
    WinHttpSetTimeouts(session, 5000, 5000, 10000, 15000);

    HINTERNET conn = WinHttpConnect(session, host.c_str(), uc.nPort, 0);
    if (conn == nullptr) {
        err = L"Could not reach the sign-in server.";
        WinHttpCloseHandle(session);
        return false;
    }

    const DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(conn, L"POST", path.c_str(), nullptr,
                                       WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (req == nullptr) {
        err = L"Could not build the sign-in request.";
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        return false;
    }

    const wchar_t* headers =
        L"Content-Type: application/x-www-form-urlencoded\r\n"
        L"Accept: application/json\r\n"
        L"Accept-Language: ar, en\r\n";
    BOOL ok = WinHttpSendRequest(req, headers, (DWORD)-1L,
                                 (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0);
    if (ok) ok = WinHttpReceiveResponse(req, nullptr);

    if (ok) {
        DWORD code = 0, len = sizeof code;
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX);
        status = (int)code;
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail) || avail == 0) break;
            std::string chunk(avail, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(req, &chunk[0], avail, &read) || read == 0) break;
            chunk.resize(read);
            response += chunk;
            if (response.size() > 64 * 1024) break;
        }
    } else {
        err = L"Could not reach the sign-in server.";
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return ok ? true : false;
}

// ---------------------------------------------------------------------------
// just enough JSON for our own response
// ---------------------------------------------------------------------------
static bool JsonFind(const std::string& body, const char* key, size_t& at) {
    const std::string needle = std::string("\"") + key + "\"";
    size_t p = body.find(needle);
    if (p == std::string::npos) return false;
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t' || body[p] == '\r' || body[p] == '\n')) ++p;
    at = p;
    return true;
}

static bool JsonString(const std::string& body, const char* key, std::string& out) {
    size_t p = 0;
    if (!JsonFind(body, key, p)) return false;
    if (p >= body.size() || body[p] != '"') return false;
    ++p;
    out.clear();
    while (p < body.size() && body[p] != '"') {
        if (body[p] == '\\' && p + 1 < body.size()) {
            ++p;
            switch (body[p]) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                default: out += body[p]; break;
            }
            ++p;
        } else {
            out += body[p++];
        }
    }
    return true;
}

static bool JsonInt(const std::string& body, const char* key, long long& out) {
    size_t p = 0;
    if (!JsonFind(body, key, p)) return false;
    bool neg = false;
    if (p < body.size() && body[p] == '-') { neg = true; ++p; }
    long long v = 0;
    bool any = false;
    while (p < body.size() && body[p] >= '0' && body[p] <= '9') { v = v * 10 + (body[p] - '0'); ++p; any = true; }
    if (!any) return false;
    out = neg ? -v : v;
    return true;
}

static std::string UrlEncode(const std::string& in) {
    static const char* d = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : in) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out += (char)c;
        } else {
            out += '%';
            out += d[c >> 4];
            out += d[c & 15];
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// relay: the client talks to us on 127.0.0.1, we talk to the game server and
// present the launch ticket on that connection before any client byte
// ---------------------------------------------------------------------------
static bool SendAll(SOCKET s, const char* data, int len) {
    int sent = 0;
    while (sent < len) {
        int n = send(s, data + sent, len - sent, 0);
        if (n <= 0) return false;
        sent += n;
    }
    return true;
}

static bool RecvLine(SOCKET s, std::string& line, int timeoutMs) {
    line.clear();
    const DWORD deadline = GetTickCount() + (DWORD)timeoutMs;
    for (;;) {
        DWORD left = 0;
        DWORD now = GetTickCount();
        if ((int)(deadline - now) <= 0) return false;
        left = deadline - now;

        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(s, &rfds);
        timeval tv;
        tv.tv_sec = (long)(left / 1000);
        tv.tv_usec = (long)((left % 1000) * 1000);
        int r = select(0, &rfds, nullptr, nullptr, &tv);
        if (r <= 0) return false;

        char c = 0;
        int n = recv(s, &c, 1, 0);
        if (n <= 0) return false;
        if (c == '\n') return true;
        line += c;
        if (line.size() > 128) return false;
    }
}

static SOCKET ConnectWithTimeout(const std::string& host, int port, int timeoutMs, std::wstring& err) {
    addrinfo hints;
    ZeroMemory(&hints, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    char portText[16];
    sprintf_s(portText, "%d", port);

    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), portText, &hints, &res) != 0 || res == nullptr) {
        err = L"Could not resolve the game server address.";
        return INVALID_SOCKET;
    }

    SOCKET s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (s == INVALID_SOCKET) {
        freeaddrinfo(res);
        err = L"Could not open a socket.";
        return INVALID_SOCKET;
    }

    u_long nonBlocking = 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);
    int rc = connect(s, res->ai_addr, (int)res->ai_addrlen);
    freeaddrinfo(res);

    if (rc != 0) {
        if (WSAGetLastError() != WSAEWOULDBLOCK) {
            closesocket(s);
            err = L"Could not reach the game server.";
            return INVALID_SOCKET;
        }
        fd_set wfds, efds;
        FD_ZERO(&wfds);
        FD_ZERO(&efds);
        FD_SET(s, &wfds);
        FD_SET(s, &efds);
        timeval tv;
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;
        int r = select(0, nullptr, &wfds, &efds, &tv);
        if (r <= 0) {
            closesocket(s);
            err = L"The game server did not answer.";
            return INVALID_SOCKET;
        }
        int soErr = 0;
        int len = sizeof soErr;
        getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&soErr, &len);
        if (soErr != 0) {
            closesocket(s);
            err = L"The game server refused the connection.";
            return INVALID_SOCKET;
        }
    }

    nonBlocking = 0;
    ioctlsocket(s, FIONBIO, &nonBlocking);
    return s;
}

static void Pump(SOCKET a, SOCKET b) {
    char buf[16384];
    for (;;) {
        if (g_stopRelay != 0) break;
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(a, &rfds);
        FD_SET(b, &rfds);
        timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;
        int r = select(0, &rfds, nullptr, nullptr, &tv);
        if (r < 0) break;
        if (r == 0) continue;

        if (FD_ISSET(a, &rfds)) {
            int n = recv(a, buf, sizeof buf, 0);
            if (n <= 0) break;
            if (!SendAll(b, buf, n)) break;
        }
        if (FD_ISSET(b, &rfds)) {
            int n = recv(b, buf, sizeof buf, 0);
            if (n <= 0) break;
            if (!SendAll(a, buf, n)) break;
        }
    }
    shutdown(a, SD_BOTH);
    shutdown(b, SD_BOTH);
}

struct RelayTarget {
    std::string host;
    int port = 0;
    std::string ticket;   // empty: this listener does not present a ticket
};

static void HandleConnection(SOCKET client, const RelayTarget& target) {
    std::wstring err;
    SOCKET server = ConnectWithTimeout(target.host, target.port,
                                       8000, err);
    if (server == INVALID_SOCKET) {
        LogLine(L"relay: " + err);
        closesocket(client);
        return;
    }
    LogLine(L"relay: connected to " + Utf8ToWide(target.host) + L":" + std::to_wstring(target.port));

    if (!target.ticket.empty()) {
        const std::string frame = "RVPA 1 " + target.ticket + "\n";
        if (!SendAll(server, frame.data(), (int)frame.size())) {
            LogLine(L"relay: could not send the ticket to the game server");
            closesocket(server);
            closesocket(client);
            return;
        }
        std::string reply;
        if (RecvLine(server, reply, 5000)) {
            LogLine(L"relay: game server answered \"" + Utf8ToWide(reply) + L"\"");
        } else {
            LogLine(L"relay: no answer to the ticket within 5 seconds");
        }
    } else {
        LogLine(L"relay: secondary connection (port+1), no ticket");
    }

    Pump(client, server);
    closesocket(server);
    closesocket(client);
    LogLine(L"relay: connection closed");
}

struct ConnArg {
    SOCKET client;
    RelayTarget target;
};

static DWORD WINAPI ConnThreadProc(LPVOID param) {
    ConnArg* a = static_cast<ConnArg*>(param);
    HandleConnection(a->client, a->target);
    delete a;
    return 0;
}

struct AcceptArg {
    SOCKET listen;
    RelayTarget target;
};

static DWORD WINAPI AcceptThreadProc(LPVOID param) {
    AcceptArg* arg = static_cast<AcceptArg*>(param);
    const SOCKET listen = arg->listen;
    const RelayTarget target = arg->target;
    delete arg;

    for (;;) {
        if (g_stopRelay != 0) return 0;
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(listen, &rfds);
        timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;
        int r = select(0, &rfds, nullptr, nullptr, &tv);
        if (r <= 0) continue;

        SOCKET client = accept(listen, nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;
        LogLine(L"relay: the client connected");
        auto* arg = new ConnArg{client, target};
        HANDLE h = CreateThread(nullptr, 0, ConnThreadProc, arg, 0, nullptr);
        if (h != nullptr) CloseHandle(h);
        else { closesocket(client); delete arg; }
    }
}

// Binds 127.0.0.1 on an ephemeral port, and the next port if it is free (the
// client also opens ServerPort+1 for its connection-type check).
static bool BindRelay(int& port, SOCKET& main_, SOCKET& plus, std::wstring& err) {
    main_ = INVALID_SOCKET;
    plus = INVALID_SOCKET;
    for (int attempt = 0; attempt < 8; ++attempt) {
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) break;

        sockaddr_in addr;
        ZeroMemory(&addr, sizeof addr);
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        if (bind(s, (sockaddr*)&addr, sizeof addr) != 0 || listen(s, 8) != 0) {
            closesocket(s);
            continue;
        }

        sockaddr_in bound;
        int len = sizeof bound;
        getsockname(s, (sockaddr*)&bound, &len);
        const int p = ntohs(bound.sin_port);

        SOCKET s2 = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in addr2 = addr;
        addr2.sin_port = htons((u_short)(p + 1));
        if (s2 != INVALID_SOCKET && bind(s2, (sockaddr*)&addr2, sizeof addr2) == 0 && listen(s2, 8) == 0) {
            main_ = s;
            plus = s2;
            port = p;
            return true;
        }
        if (s2 != INVALID_SOCKET) closesocket(s2);
        closesocket(s);
    }
    err = L"Could not open a local port for the client.";
    return false;
}

// ---------------------------------------------------------------------------
// the pipe block and the client process
// ---------------------------------------------------------------------------
static bool StartClient(const Config& cfg, const std::string& userNo, const std::string& field2,
                        int localPort, PROCESS_INFORMATION& pi, std::wstring& err) {
    ZeroMemory(&pi, sizeof pi);

    // The client refuses a field of 21 characters or more (CShell 0x101553e9,
    // 0x10155419), so this is checked before anything is created.
    if (userNo.empty() || userNo.size() > 20) {
        err = L"The user number does not fit the 20 characters the client accepts.";
        return false;
    }
    if (field2.size() != 20) {
        err = L"Internal: the second pipe field must be exactly 20 characters.";
        return false;
    }

    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof sa;
    sa.lpSecurityDescriptor = nullptr;
    sa.bInheritHandle = TRUE;

    HANDLE hRead = INVALID_HANDLE_VALUE, hWrite = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) {
        err = L"Could not create the sign-in pipe.";
        return false;
    }
    // Only the read end is inherited; the write end stays ours.
    SetHandleInformation(hWrite, HANDLE_FLAG_INHERIT, 0);

    unsigned char block[0x30];
    ZeroMemory(block, sizeof block);
    memcpy(block + 0x00, userNo.data(), userNo.size());          // user number, decimal ASCII
    memcpy(block + 0x15, field2.data(), field2.size());          // second field, exactly 20 chars

    DWORD written = 0;
    BOOL wrote = WriteFile(hWrite, block, (DWORD)sizeof block, &written, nullptr);
    SecureZeroMemory(block, sizeof block);

    if (!wrote || written != (DWORD)sizeof block) {
        err = L"Could not pass the sign-in to the game.";
        CloseHandle(hRead);
        CloseHandle(hWrite);
        return false;
    }
    CloseHandle(hWrite);

    // Exactly one inherited handle: the read end of the pipe.
    SIZE_T attrSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
    auto* attrs = (LPPROC_THREAD_ATTRIBUTE_LIST)HeapAlloc(GetProcessHeap(), 0, attrSize);
    bool attrsReady = false;
    bool started = false;
    if (attrs != nullptr && InitializeProcThreadAttributeList(attrs, 1, 0, &attrSize)) {
        attrsReady = true;
    }
    if (attrsReady &&
        UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                  &hRead, sizeof(HANDLE), nullptr, nullptr)) {
        STARTUPINFOEXW si;
        ZeroMemory(&si, sizeof si);
        si.StartupInfo.cb = sizeof si;
        si.lpAttributeList = attrs;

        wchar_t portText[16];
        swprintf_s(portText, L"%d", localPort);

        std::wstring cmd = L"\"" + cfg.gameExe + L"\""
                           L" +LoginPipe " + std::to_wstring((unsigned long long)(uintptr_t)hRead) +
                           L" +UserNO " + Utf8ToWide(userNo) +
                           L" +GM 1 +ServerIP 127.0.0.1 +ServerPort " + portText;

        LogLine(L"starting the client with: " + cmd);

        std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back(L'\0');

        started = CreateProcessW(cfg.gameExe.c_str(), cmdBuf.data(), nullptr, nullptr, TRUE,
                                 EXTENDED_STARTUPINFO_PRESENT, nullptr, cfg.gameDir.c_str(),
                                 &si.StartupInfo, &pi) != 0;
        if (!started) {
            wchar_t msg[256];
            swprintf_s(msg, L"CreateProcessW failed, error %lu", GetLastError());
            err = msg;
        }
    } else {
        err = L"Could not prepare the client's startup.";
    }

    if (attrs != nullptr) {
        if (attrsReady) DeleteProcThreadAttributeList(attrs);
        HeapFree(GetProcessHeap(), 0, attrs);
    }
    CloseHandle(hRead);

    if (!started && pi.hProcess != nullptr) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return started;
}

// ---------------------------------------------------------------------------
// the window
//
// The look is the original launcher's: the artwork from its own resources, the
// news panel, the banner, the two small buttons, the status line, the progress
// bar, the marks line and GAME START, with the sign-in dialog floating over it.
// The behaviour is ours and is unchanged: our service, our ticket, our pipe.
//
// Nothing here is mirrored RTL: the artwork is laid out left to right like the
// original, and the Arabic text is drawn right to left inside its own box.
// ---------------------------------------------------------------------------
#include <objidl.h>
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
using namespace Gdiplus;

#define WM_APP_STATUS   (WM_APP + 2)
#define WM_APP_PROGRESS (WM_APP + 3)
#define WM_APP_FAILED   (WM_APP + 4)
#define WM_APP_DONE     (WM_APP + 5)

// control ids
#define ID_START     2001
#define ID_WEB       2002
#define ID_SIGNUP    2003
#define ID_DLG       2010
#define ID_DLG_ID    2011
#define ID_DLG_PW    2012
#define ID_DLG_LOGIN 2013
#define ID_DLG_CANCEL 2014

// ---- layout, client coordinates -------------------------------------------
static const int CW = 1024, CH = 552;

struct Box { int x, y, w, h; };
static const Box R_LOGO   = {18, 12, 380, 127};
static const Box R_PANEL  = {24, 120, 380, 214};
static const Box R_BANNER = {24, 342, 380, 66};
static const Box R_WEB    = {24, 416, 118, 28};
static const Box R_SIGNUP = {150, 416, 118, 28};
static const Box R_STATUS = {24, 452, 380, 20};
static const Box R_BAR    = {24, 478, 380, 8};
static const Box R_MARKS  = {24, 518, 420, 18};
static const Box R_START  = {764, 466, 236, 58};
static const Box R_DIALOG = {302, 176, 420, 200};

// ---- state ----------------------------------------------------------------
static HWND g_hwndDialog = nullptr;
static HWND g_editId = nullptr;
static HWND g_editPw = nullptr;

static volatile LONG g_progress = 0;

static std::wstring g_mainStatus;          // Arabic, under the panel
static std::wstring g_dialogStatus;        // Arabic, under the dialog's buttons
static std::vector<std::wstring> g_notices;

static Bitmap* g_bg = nullptr;
static Bitmap* g_logo = nullptr;

static HFONT g_fUi = nullptr, g_fBold = nullptr, g_fSmall = nullptr;
static HFONT g_fTitle = nullptr, g_fStart = nullptr;
static ULONG_PTR g_gdiplusToken = 0;

static Config g_cfg;

// ---- Arabic text -----------------------------------------------------------
static const wchar_t* S_READY     = L"\u0627\u0636\u063a\u0637 GAME START \u0644\u0644\u0628\u062f\u0621.";             // اضغط GAME START للبدء.
static const wchar_t* S_SIGNING   = L"\u062c\u0627\u0631\u064a \u062a\u0633\u062c\u064a\u0644 \u0627\u0644\u062f\u062e\u0648\u0644...";  // جاري تسجيل الدخول...
static const wchar_t* S_LAUNCHING = L"\u062c\u0627\u0631\u064a \u062a\u0634\u063a\u064a\u0644 \u0627\u0644\u0644\u0639\u0628\u0629...";    // جاري تشغيل اللعبة...
static const wchar_t* S_RUNNING   = L"\u0627\u0644\u0644\u0639\u0628\u0629 \u0634\u063a\u0627\u0644\u0629.";              // اللعبة شغالة.
static const wchar_t* S_NOSERVER  = L"\u062a\u0639\u0630\u0631 \u0627\u0644\u0627\u062a\u0635\u0627\u0644 \u0628\u0627\u0644\u0633\u064a\u0631\u0641\u0631."; // تعذر الاتصال بالسيرفر.
static const wchar_t* S_NOGAME    = L"\u062a\u0639\u0630\u0631 \u062a\u0634\u063a\u064a\u0644 \u0627\u0644\u0644\u0639\u0628\u0629.";      // تعذر تشغيل اللعبة.
static const wchar_t* S_FAILED    = L"\u062a\u0639\u0630\u0631 \u062a\u0633\u062c\u064a\u0644 \u0627\u0644\u062f\u062e\u0648\u0644.";      // تعذر تسجيل الدخول.

// ---- helpers ---------------------------------------------------------------
static void SetProgress(int pct) {
    InterlockedExchange(&g_progress, pct < 0 ? 0 : (pct > 100 ? 100 : pct));
    if (g_hwndMain) PostMessageW(g_hwndMain, WM_APP_PROGRESS, 0, 0);
}

static void SetMainStatus(const wchar_t* text) {
    g_mainStatus = text;
    if (g_hwndMain) InvalidateRect(g_hwndMain, nullptr, FALSE);
}

static void SetDialogStatus(const std::wstring& text) {
    g_dialogStatus = text;
    if (g_hwndDialog) InvalidateRect(g_hwndDialog, nullptr, FALSE);
}

static void DrawArabic(HDC dc, const std::wstring& text, const Box& box, COLORREF colour, HFONT font) {
    RECT r = {box.x, box.y, box.x + box.w, box.y + box.h};
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, colour);
    DrawTextW(dc, text.c_str(), (int)text.size(), &r, DT_RIGHT | DT_RTLREADING | DT_SINGLELINE | DT_VCENTER);
    SelectObject(dc, old);
}

static void DrawTextLeft(HDC dc, const std::wstring& text, const Box& box, COLORREF colour, HFONT font) {
    RECT r = {box.x, box.y, box.x + box.w, box.y + box.h};
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, colour);
    DrawTextW(dc, text.c_str(), (int)text.size(), &r, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}

static void FillRectColour(HDC dc, const Box& b, COLORREF fill, COLORREF border) {
    RECT r = {b.x, b.y, b.x + b.w, b.y + b.h};
    HBRUSH br = CreateSolidBrush(fill);
    FillRect(dc, &r, br);
    DeleteObject(br);
    if (border != fill) {
        HBRUSH bb = CreateSolidBrush(border);
        FrameRect(dc, &r, bb);
        DeleteObject(bb);
    }
}

static bool LoadNotices() {
    g_notices.clear();
    const std::wstring path = ExeDir() + L"\\notices.txt";
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        g_notices.push_back(L"Welcome to SAREVO");
        return false;
    }
    std::string raw;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(h, buf, sizeof buf, &got, nullptr) && got > 0) raw.append(buf, got);
    CloseHandle(h);
    if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF)
        raw.erase(0, 3);

    std::wstring all = Utf8ToWide(raw);
    size_t pos = 0;
    while (pos <= all.size() && g_notices.size() < 6) {
        size_t nl = all.find(L'\n', pos);
        if (nl == std::wstring::npos) nl = all.size();
        std::wstring line = Trim(all.substr(pos, nl - pos));
        pos = nl + 1;
        if (line.empty() || line[0] == L'#') continue;
        g_notices.push_back(line);
    }
    if (g_notices.empty()) g_notices.push_back(L"Welcome to SAREVO");
    return true;
}

static bool LoadImages() {
    const std::wstring dir = ExeDir() + L"\\skin\\";
    g_bg = Bitmap::FromFile((dir + L"background.png").c_str());
    if (g_bg != nullptr && g_bg->GetLastStatus() != Ok) { delete g_bg; g_bg = nullptr; }
    g_logo = Bitmap::FromFile((dir + L"logo.png").c_str());
    if (g_logo != nullptr && g_logo->GetLastStatus() != Ok) { delete g_logo; g_logo = nullptr; }

    LogLine(std::wstring(L"skin: background ") + (g_bg ? L"loaded" : L"MISSING (skin\\background.png)")); 
    LogLine(std::wstring(L"skin: logo ") + (g_logo ? L"loaded" : L"MISSING (skin\\logo.png)"));
    return g_bg != nullptr;
}

// ---- the sign-in thread ----------------------------------------------------
struct SignInArg {
    std::wstring account;
    std::wstring password;
};

static void SignInWorker(std::wstring account, std::wstring password);

static DWORD WINAPI SignInThreadProc(LPVOID param) {
    SignInArg* a = static_cast<SignInArg*>(param);
    SignInWorker(a->account, a->password);
    delete a;
    return 0;
}

// ---- the sign-in dialog (a child window over the artwork) -------------------
static LRESULT CALLBACK DialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            const int lx = 16, fx = 96, fw = 308;
            g_editId = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL,
                                     fx, 42, fw, 26, hwnd, (HMENU)ID_DLG_ID, nullptr, nullptr);
            g_editPw = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
                                     fx, 78, fw, 26, hwnd, (HMENU)ID_DLG_PW, nullptr, nullptr);
            CreateWindowW(L"BUTTON", L"Login", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                          fx, 120, 140, 30, hwnd, (HMENU)ID_DLG_LOGIN, nullptr, nullptr);
            CreateWindowW(L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                          fx + 150, 120, 140, 30, hwnd, (HMENU)ID_DLG_CANCEL, nullptr, nullptr);
            (void)lx;
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            RECT client = {0, 0, R_DIALOG.w, R_DIALOG.h};

            HBRUSH panel = CreateSolidBrush(RGB(26, 26, 30));
            FillRect(dc, &client, panel);
            DeleteObject(panel);

            RECT title = {0, 0, R_DIALOG.w, 28};
            HBRUSH bar = CreateSolidBrush(RGB(58, 48, 30));
            FillRect(dc, &title, bar);
            DeleteObject(bar);

            Box t = {10, 2, 300, 24};
            DrawTextLeft(dc, L"SAREVO Login", t, RGB(240, 225, 190), g_fBold);

            Box lid = {16, 42, 76, 26};
            Box lpw = {16, 78, 76, 26};
            DrawTextLeft(dc, L"ID", lid, RGB(200, 200, 205), g_fBold);
            DrawTextLeft(dc, L"PASSWORD", lpw, RGB(200, 200, 205), g_fBold);

            Box st = {14, 160, R_DIALOG.w - 28, 26};
            if (!g_dialogStatus.empty())
                DrawArabic(dc, g_dialogStatus, st, RGB(240, 200, 160), g_fUi);

            HPEN pen = CreatePen(PS_SOLID, 1, RGB(140, 120, 80));
            HGDIOBJ oldPen = SelectObject(dc, pen);
            HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Rectangle(dc, 0, 0, R_DIALOG.w, R_DIALOG.h);
            SelectObject(dc, oldBrush);
            SelectObject(dc, oldPen);
            DeleteObject(pen);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DRAWITEM: {
            auto* dis = (DRAWITEMSTRUCT*)lp;
            const bool login = dis->CtlID == ID_DLG_LOGIN;
            RECT r = dis->rcItem;
            const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
            const bool disabled = (dis->itemState & ODS_DISABLED) != 0;

            COLORREF fill = login ? RGB(196, 150, 40) : RGB(58, 58, 62);
            if (disabled) fill = RGB(90, 90, 95);
            else if (pressed) fill = login ? RGB(160, 122, 32) : RGB(44, 44, 48);
            HBRUSH b = CreateSolidBrush(fill);
            FillRect(dis->hDC, &r, b);
            DeleteObject(b);

            const wchar_t* label = login ? L"Login" : L"Cancel";
            RECT tr = r;
            HGDIOBJ old = SelectObject(dis->hDC, g_fBold);
            SetBkMode(dis->hDC, TRANSPARENT);
            SetTextColor(dis->hDC, login ? RGB(20, 16, 8) : RGB(215, 215, 215));
            DrawTextW(dis->hDC, label, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dis->hDC, old);
            return TRUE;
        }

        case WM_COMMAND:
            if (LOWORD(wp) == ID_DLG_CANCEL) {
                ShowWindow(hwnd, SW_HIDE);
                SetFocus(GetParent(hwnd));
                return 0;
            }
            if (LOWORD(wp) == ID_DLG_LOGIN) {
                if (g_busy != 0) return 0;
                wchar_t account[256] = {0};
                wchar_t password[256] = {0};
                GetDlgItemTextW(hwnd, ID_DLG_ID, account, 256);
                GetDlgItemTextW(hwnd, ID_DLG_PW, password, 256);
                std::wstring acc = Trim(account);
                if (acc.empty()) {
                    SetDialogStatus(S_FAILED);
                    return 0;
                }
                SetDialogStatus(S_SIGNING);
                SetMainStatus(S_SIGNING);
                SetProgress(15);
                InterlockedExchange(&g_busy, 1);
                EnableWindow(GetDlgItem(hwnd, ID_DLG_LOGIN), FALSE);
                EnableWindow(GetDlgItem(hwnd, ID_DLG_CANCEL), FALSE);

                auto* arg = new SignInArg{acc, std::wstring(password)};
                SecureZeroMemory(password, sizeof password);
                HANDLE th = CreateThread(nullptr, 0, SignInThreadProc, arg, 0, nullptr);
                if (th != nullptr) CloseHandle(th);
                else {
                    delete arg;
                    InterlockedExchange(&g_busy, 0);
                    SetDialogStatus(S_FAILED);
                    SetProgress(0);
                    EnableWindow(GetDlgItem(hwnd, ID_DLG_LOGIN), TRUE);
                    EnableWindow(GetDlgItem(hwnd, ID_DLG_CANCEL), TRUE);
                }
                return 0;
            }
            break;

        case WM_CTLCOLORSTATIC:
            SetBkMode((HDC)wp, TRANSPARENT);
            return (LRESULT)GetStockObject(NULL_BRUSH);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---- the main window -------------------------------------------------------
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            CreateWindowW(L"BUTTON", L"WEBSITE", WS_CHILD | WS_VISIBLE | WS_DISABLED | BS_OWNERDRAW,
                          R_WEB.x, R_WEB.y, R_WEB.w, R_WEB.h, hwnd, (HMENU)ID_WEB, nullptr, nullptr);
            CreateWindowW(L"BUTTON", L"SIGN UP", WS_CHILD | WS_VISIBLE | WS_DISABLED | BS_OWNERDRAW,
                          R_SIGNUP.x, R_SIGNUP.y, R_SIGNUP.w, R_SIGNUP.h, hwnd, (HMENU)ID_SIGNUP, nullptr, nullptr);
            CreateWindowW(L"BUTTON", L"GAME START", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                          R_START.x, R_START.y, R_START.w, R_START.h, hwnd, (HMENU)ID_START, nullptr, nullptr);

            g_hwndDialog = CreateWindowExW(WS_EX_CONTROLPARENT, L"SAREVODialog", L"", WS_CHILD,
                                           R_DIALOG.x, R_DIALOG.y, R_DIALOG.w, R_DIALOG.h,
                                           hwnd, (HMENU)ID_DLG, nullptr, nullptr);
            SetMainStatus(S_READY);
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);

            if (g_bg != nullptr) {
                Graphics g(dc);
                g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                g.DrawImage(g_bg, 0, 0, CW, CH);
            } else {
                RECT all = {0, 0, CW, CH};
                HBRUSH b = CreateSolidBrush(RGB(18, 18, 20));
                FillRect(dc, &all, b);
                DeleteObject(b);
            }

            if (g_logo != nullptr) {
                Graphics g(dc);
                g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                g.DrawImage(g_logo, R_LOGO.x, R_LOGO.y, R_LOGO.w, R_LOGO.h);
            }

            // news panel
            FillRectColour(dc, R_PANEL, RGB(12, 12, 14), RGB(120, 96, 60));
            Box titleBar = {R_PANEL.x, R_PANEL.y, R_PANEL.w, 26};
            FillRectColour(dc, titleBar, RGB(28, 24, 18), RGB(28, 24, 18));
            Box tTitle = {R_PANEL.x + 10, R_PANEL.y + 3, 240, 20};
            DrawTextLeft(dc, L"Sudden Attack : Message", tTitle, RGB(235, 210, 150), g_fBold);
            Box tMore = {R_PANEL.x + R_PANEL.w - 60, R_PANEL.y + 3, 50, 20};
            DrawTextLeft(dc, L"MORE", tMore, RGB(140, 120, 90), g_fSmall);

            int lineY = R_PANEL.y + 34;
            for (const auto& n : g_notices) {
                Box marker = {R_PANEL.x + 12, lineY, 10, 18};
                DrawTextLeft(dc, L"\u25aa", marker, RGB(190, 160, 100), g_fSmall);
                Box line = {R_PANEL.x + 26, lineY, R_PANEL.w - 38, 18};
                DrawTextLeft(dc, n, line, RGB(225, 225, 225), g_fSmall);
                lineY += 24;
                if (lineY > R_PANEL.y + R_PANEL.h - 22) break;
            }

            // banner
            FillRectColour(dc, R_BANNER, RGB(70, 20, 18), RGB(140, 60, 40));
            Box bHead = {R_BANNER.x + 12, R_BANNER.y + 8, R_BANNER.w - 24, 26};
            DrawTextLeft(dc, L"SEASON 1 IS LIVE", bHead, RGB(255, 235, 200), g_fTitle);
            Box bSub = {R_BANNER.x + 12, R_BANNER.y + 36, R_BANNER.w - 24, 20};
            DrawTextLeft(dc, L"01.01 - 02.28", bSub, RGB(240, 200, 170), g_fSmall);

            // status line, Arabic, right to left inside its own box
            DrawArabic(dc, g_mainStatus, R_STATUS, RGB(215, 215, 215), g_fUi);

            // progress bar: real progress, no animation
            FillRectColour(dc, R_BAR, RGB(30, 30, 34), RGB(90, 90, 95));
            const LONG pct = InterlockedCompareExchange(&g_progress, 0, 0);
            if (pct > 0) {
                Box fill = {R_BAR.x + 1, R_BAR.y + 1, (int)((R_BAR.w - 2) * pct / 100), R_BAR.h - 2};
                FillRectColour(dc, fill, RGB(210, 170, 70), RGB(210, 170, 70));
            }

            // marks: no artwork for these, so they are text and say only what we know
            DrawTextLeft(dc, L"Interpark  \u00b7  GameHI  \u00b7  \u00a9 SAREVO", R_MARKS,
                         RGB(160, 160, 160), g_fSmall);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DRAWITEM: {
            auto* dis = (DRAWITEMSTRUCT*)lp;
            RECT r = dis->rcItem;
            const bool start = dis->CtlID == ID_START;
            const bool disabled = (dis->itemState & ODS_DISABLED) != 0;
            const bool pressed = (dis->itemState & ODS_SELECTED) != 0;

            COLORREF fill;
            if (start) fill = pressed ? RGB(160, 122, 32) : RGB(196, 150, 40);
            else fill = RGB(48, 48, 52);
            if (disabled) fill = RGB(40, 40, 44);

            HBRUSH b = CreateSolidBrush(fill);
            FillRect(dis->hDC, &r, b);
            DeleteObject(b);

            if (start) {
                HPEN pen = CreatePen(PS_SOLID, 2, RGB(255, 220, 140));
                HGDIOBJ op = SelectObject(dis->hDC, pen);
                HGDIOBJ ob = SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
                Rectangle(dis->hDC, r.left + 1, r.top + 1, r.right - 1, r.bottom - 1);
                SelectObject(dis->hDC, ob);
                SelectObject(dis->hDC, op);
                DeleteObject(pen);
            }

            const wchar_t* label = start ? L"GAME START" : (dis->CtlID == ID_WEB ? L"WEBSITE" : L"SIGN UP");
            HGDIOBJ old = SelectObject(dis->hDC, start ? g_fStart : g_fSmall);
            SetBkMode(dis->hDC, TRANSPARENT);
            SetTextColor(dis->hDC, start ? RGB(20, 16, 8) : RGB(150, 150, 155));
            RECT tr = r;
            DrawTextW(dis->hDC, label, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dis->hDC, old);
            return TRUE;
        }

        case WM_APP_PROGRESS:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_APP_STATUS: {
            auto* text = (std::wstring*)lp;
            if (text != nullptr) {
                g_mainStatus = *text;
                delete text;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_APP_FAILED: {
            auto* text = (std::wstring*)lp;
            if (text != nullptr) {
                SetDialogStatus(*text);
                delete text;
            }
            InterlockedExchange(&g_busy, 0);
            SetProgress(0);
            if (g_hwndDialog) {
                EnableWindow(GetDlgItem(g_hwndDialog, ID_DLG_LOGIN), TRUE);
                EnableWindow(GetDlgItem(g_hwndDialog, ID_DLG_CANCEL), TRUE);
                SetFocus(g_editId);
            }
            return 0;
        }

        case WM_APP_DONE:
            InterlockedExchange(&g_busy, 0);
            SetProgress(0);
            if (g_hwndDialog) {
                EnableWindow(GetDlgItem(g_hwndDialog, ID_DLG_LOGIN), TRUE);
                EnableWindow(GetDlgItem(g_hwndDialog, ID_DLG_CANCEL), TRUE);
            }
            return 0;

        case WM_APP_LOG: {
            auto* line = (std::wstring*)lp;
            delete line;
            return 0;
        }

        case WM_COMMAND:
            if (LOWORD(wp) == ID_START && HIWORD(wp) == BN_CLICKED) {
                if (g_busy != 0) return 0;
                g_dialogStatus.clear();
                ShowWindow(g_hwndDialog, SW_SHOW);
                SetWindowPos(g_hwndDialog, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
                SetFocus(g_editId);
                InvalidateRect(g_hwndDialog, nullptr, TRUE);
                return 0;
            }
            break;

        case WM_CLOSE:
            InterlockedExchange(&g_stopRelay, 1);
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---- the worker ------------------------------------------------------------
static void SignInWorker(std::wstring account, std::wstring password) {
    const std::string accU8 = WideToUtf8(account);
    std::string pwU8 = WideToUtf8(password);
    SecureZeroMemory(password.data(), password.size() * sizeof(wchar_t));

    std::string body = "account=" + UrlEncode(accU8) + "&password=" + UrlEncode(pwU8);
    if (!pwU8.empty()) SecureZeroMemory(&pwU8[0], pwU8.size());

    std::string response;
    int status = 0;
    std::wstring err;
    LogLine(L"signing in as " + account);
    const bool reachable = HttpPost(g_cfg.loginUrl, body, response, status, err);
    if (!body.empty()) SecureZeroMemory(&body[0], body.size());

    auto failWith = [](const wchar_t* text) {
        PostMessageW(g_hwndMain, WM_APP_FAILED, 0, (LPARAM)new std::wstring(text));
    };

    if (!reachable) {
        LogLine(L"sign-in failed: " + err);
        SetMainStatus(S_NOSERVER);
        failWith(S_NOSERVER);
        return;
    }

    std::string message, messageEn, code;
    JsonString(response, "message", message);
    JsonString(response, "message_en", messageEn);
    JsonString(response, "code", code);
    if (messageEn.empty()) messageEn = "sign-in refused";
    if (message.empty()) message = WideToUtf8(S_FAILED);   // never an empty line to the player

    if (status != 200) {
        LogLine(L"sign-in refused (HTTP " + std::to_wstring(status) + L", " + Utf8ToWide(code) +
                L"): " + Utf8ToWide(messageEn));
        SetMainStatus(S_FAILED);
        failWith(Utf8ToWide(message).c_str());
        return;
    }

    std::string userNo, ticket, gameHost;
    long long gamePort = 0, expiresIn = 0;
    if (!JsonString(response, "user_no", userNo) || !JsonString(response, "ticket", ticket) ||
        !JsonString(response, "game_host", gameHost) || !JsonInt(response, "game_port", gamePort) ||
        userNo.empty() || ticket.size() != 64 || gamePort <= 0 || gamePort > 65535) {
        LogLine(L"sign-in answered 200 but the response is not usable");
        SetMainStatus(S_FAILED);
        failWith(S_FAILED);
        return;
    }
    JsonInt(response, "expires_in", expiresIn);
    LogLine(L"signed in, user_no " + Utf8ToWide(userNo) + L", ticket valid " +
            std::to_wstring(expiresIn) + L"s, game " + Utf8ToWide(gameHost) + L":" +
            std::to_wstring(gamePort));

    unsigned char rnd[10];
    std::string field2;
    if (BCryptGenRandom(nullptr, rnd, sizeof rnd, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0)
        field2 = HexLower(rnd, sizeof rnd);
    else
        field2 = "00000000000000000000";

    SetProgress(40);

    int localPort = 0;
    SOCKET listenMain = INVALID_SOCKET, listenPlus = INVALID_SOCKET;
    if (!BindRelay(localPort, listenMain, listenPlus, err)) {
        LogLine(L"relay: " + err);
        SetMainStatus(S_NOGAME);
        failWith(S_NOGAME);
        return;
    }
    LogLine(L"relay: listening on 127.0.0.1:" + std::to_wstring(localPort) +
            (listenPlus != INVALID_SOCKET ? L" (and the next port)" : L""));

    InterlockedExchange(&g_stopRelay, 0);
    RelayTarget mainTarget{gameHost, (int)gamePort, ticket};
    RelayTarget plusTarget{gameHost, (int)gamePort + 1, std::string()};

    auto* a1 = new AcceptArg{listenMain, mainTarget};
    HANDLE h1 = CreateThread(nullptr, 0, AcceptThreadProc, a1, 0, nullptr);
    if (h1 != nullptr) CloseHandle(h1); else delete a1;
    if (listenPlus != INVALID_SOCKET) {
        auto* a2 = new AcceptArg{listenPlus, plusTarget};
        HANDLE h2 = CreateThread(nullptr, 0, AcceptThreadProc, a2, 0, nullptr);
        if (h2 != nullptr) CloseHandle(h2); else delete a2;
    }

    SetMainStatus(S_LAUNCHING);
    SetProgress(70);

    PROCESS_INFORMATION pi;
    if (!StartClient(g_cfg, userNo, field2, localPort, pi, err)) {
        LogLine(L"could not start the client: " + err);
        SetMainStatus(S_NOGAME);
        failWith(S_NOGAME);
        InterlockedExchange(&g_stopRelay, 1);
        closesocket(listenMain);
        if (listenPlus != INVALID_SOCKET) closesocket(listenPlus);
        return;
    }

    LogLine(L"client started, pid " + std::to_wstring(pi.dwProcessId));
    // the dialog closes only now, and the player is in the game
    if (g_hwndDialog) {
        ShowWindow(g_hwndDialog, SW_HIDE);
        SetDlgItemTextW(g_hwndDialog, ID_DLG_ID, L"");
        SetDlgItemTextW(g_hwndDialog, ID_DLG_PW, L"");
    }
    SetMainStatus(S_RUNNING);
    SetProgress(100);
    PostMessageW(g_hwndMain, WM_APP_DONE, 0, 0);

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    InterlockedExchange(&g_stopRelay, 1);
    closesocket(listenMain);
    if (listenPlus != INVALID_SOCKET) closesocket(listenPlus);

    LogLine(L"the client exited (" + std::to_wstring(exitCode) + L")");
    SetMainStatus(S_READY);
    SetProgress(0);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    SetProcessDPIAware();

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        MessageBoxW(nullptr, L"Winsock could not start.", L"SAREVO", MB_ICONERROR);
        return 1;
    }

    GdiplusStartupInput gsi;
    GdiplusStartup(&g_gdiplusToken, &gsi, nullptr);

    g_logPath = ExeDir() + L"\\launcher.log";
    LogLine(std::wstring(L"launcher ") + Utf8ToWide(LAUNCHER_VERSION) + L" starting");

    std::wstring cfgErr;
    if (!LoadConfig(g_cfg, cfgErr)) {
        LogLine(L"configuration: " + cfgErr);
        MessageBoxW(nullptr, cfgErr.c_str(), L"SAREVO", MB_ICONERROR);
        return 1;
    }
    LogLine(L"login service: " + g_cfg.loginUrl);
    LogLine(L"game executable: " + g_cfg.gameExe);

    LoadImages();
    if (!LoadNotices())
        LogLine(L"notices.txt is missing, showing the built-in line");

    g_fUi = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                        DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fBold = CreateFontW(-14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fSmall = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fTitle = CreateFontW(-18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fStart = CreateFontW(-22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));   // the icon set, from launcher.rc
    wc.hIconSm = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"SAREVOMain";
    RegisterClassExW(&wc);

    WNDCLASSEXW dc2;
    ZeroMemory(&dc2, sizeof dc2);
    dc2.cbSize = sizeof dc2;
    dc2.lpfnWndProc = DialogProc;
    dc2.hInstance = inst;
    dc2.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    dc2.hbrBackground = nullptr;
    dc2.lpszClassName = L"SAREVODialog";
    RegisterClassExW(&dc2);

    RECT rc = {0, 0, CW, CH};
    AdjustWindowRect(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);

    g_hwndMain = CreateWindowExW(0, L"SAREVOMain", L"SAREVO",
                                 WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                                 CW_USEDEFAULT, CW_USEDEFAULT,
                                 rc.right - rc.left, rc.bottom - rc.top,
                                 nullptr, nullptr, inst, nullptr);
    if (g_hwndMain == nullptr) {
        MessageBoxW(nullptr, L"The window could not be created.", L"SAREVO", MB_ICONERROR);
        return 1;
    }

    ShowWindow(g_hwndMain, show);
    UpdateWindow(g_hwndMain);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        // While the sign-in dialog is up it owns the keyboard: this is what makes
        // Tab walk ID -> PASSWORD -> Login -> Cancel.
        if (g_hwndDialog != nullptr && IsWindowVisible(g_hwndDialog) &&
            IsDialogMessageW(g_hwndDialog, &msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    InterlockedExchange(&g_stopRelay, 1);
    delete g_bg;
    delete g_logo;
    GdiplusShutdown(g_gdiplusToken);
    WSACleanup();
    return 0;
}
