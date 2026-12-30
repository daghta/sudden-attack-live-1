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

static void AcceptLoop(SOCKET listenSock, int listenPort, Upstream up, bool shim, std::string userNo, int baseIndex) {
    int i = baseIndex;
    for (;;) {
        sockaddr_in peer;
        int plen = sizeof peer;
        SOCKET c = accept(listenSock, (sockaddr*)&peer, &plen);
        if (c == INVALID_SOCKET) return;
        Log("accepted a client on the relay port 127.0.0.1:%d (client source port %d)", listenPort, ntohs(peer.sin_port));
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

    std::string gameExe = Get(kv, "game_exe", "");
    std::string gameDir = Get(kv, "game_dir", "");
    std::string gameHost = Get(kv, "game_host", "127.0.0.1");
    std::string gamePortS = Get(kv, "game_port", "12000");
    std::string userNo = Get(kv, "user_no", "1");
    std::string userToken = Get(kv, "user_token", "00000000000000000000");
    std::string mode = Get(kv, "mode", "direct");
    std::string localPortS = Get(kv, "local_port", "0");
    std::string runSecondsS = Get(kv, "run_seconds", "120");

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
        l2 = BindListen(bound1 + 1, bound2);
        if (l2 == INVALID_SOCKET) {
            Log("could not bind %d, retrying on another port", bound1 + 1);
            closesocket(l1);
            l1 = INVALID_SOCKET;
            localPort = 0;
        }
    }
    if (l1 == INVALID_SOCKET) { Log("FATAL: could not open a local port for the client"); return 2; }
    Log("relay listening on 127.0.0.1:%d and 127.0.0.1:%d -> %s:%d", bound1, bound2, gameHost.c_str(), gamePort);

    std::thread(AcceptLoop, l1, bound1, up, shim, userNo, 1).detach();
    std::thread(AcceptLoop, l2, bound2, up, shim, userNo, 100).detach();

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
    Log("client started, pid %lu", pi.dwProcessId);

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
