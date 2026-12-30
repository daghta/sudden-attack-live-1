// A tiny server that speaks the module's contract over a real socket, so the
// handoff can be exercised without the game server.
//
// It is not the game server. It exists to prove that preauth.cpp behaves the way
// the interface note says, in a real conversation:
//
//   client -> "RVPA 1 <64 hex>\n"     server -> "OK 1041\n"   (or "ERR ...")
//   client -> 111 (4 bytes)           server -> 112 (36 bytes, nonce at +4)
//   client -> 113 (388 bytes)         server -> 101 (success, or result 12)
//
// Build and run (Linux, for the test only):
//   g++ -std=c++17 -Wall -Wextra -O2 preauth.cpp preauth_testsrv.cpp -o preauth_testsrv
//   ./preauth_testsrv 19000 <64-hex token>
#include "preauth.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <string>

static bool ReadFully(int fd, void* buf, size_t n) {
    size_t got = 0;
    while (got < n) {
        ssize_t r = ::recv(fd, static_cast<char*>(buf) + got, n - got, 0);
        if (r <= 0) return false;
        got += static_cast<size_t>(r);
    }
    return true;
}

static bool WriteAll(int fd, const std::string& s) {
    size_t sent = 0;
    while (sent < s.size()) {
        ssize_t w = ::send(fd, s.data() + sent, s.size() - sent, 0);
        if (w <= 0) return false;
        sent += static_cast<size_t>(w);
    }
    return true;
}

static unsigned short Word(const char* p) {
    return static_cast<unsigned short>(static_cast<unsigned char>(p[0]) |
                                       (static_cast<unsigned char>(p[1]) << 8));
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s <port> <64-hex token>\n", argv[0]);
        return 2;
    }
    const int port = std::atoi(argv[1]);
    const std::string goodToken = argv[2];

    int listener = ::socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    ::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(static_cast<unsigned short>(port));
    if (::bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 ||
        ::listen(listener, 4) != 0) {
        std::perror("bind/listen");
        return 1;
    }
    std::printf("test server on 127.0.0.1:%d\n", port);
    std::fflush(stdout);

    for (int connection = 0; connection < 4; ++connection) {
        int fd = ::accept(listener, nullptr, nullptr);
        if (fd < 0) break;

        // --- the preauth line -------------------------------------------------
        char buf[128];
        std::memset(buf, 0, sizeof buf);
        ssize_t n = ::recv(fd, buf, sizeof buf - 1, 0);
        if (n <= 0) { ::close(fd); continue; }

        sarevo::PreAuthFrame frame = sarevo::ParsePreAuth(buf, static_cast<size_t>(n));
        std::printf("frame: is_preauth=%d valid=%d error=%s\n",
                    frame.is_preauth ? 1 : 0, frame.valid ? 1 : 0, frame.error.c_str());

        bool authenticated = false;
        std::string userNo;
        if (frame.is_preauth && frame.valid && frame.token_hex == goodToken) {
            authenticated = true;
            userNo = "1041";
            WriteAll(fd, sarevo::PreAuthReply(true, userNo));
            std::printf("answered OK %s\n", userNo.c_str());
        } else if (frame.is_preauth) {
            const std::string why = frame.valid ? "expired" : (frame.error.empty() ? "malformed" : frame.error);
            WriteAll(fd, sarevo::PreAuthReply(false, why));
            std::printf("answered ERR %s\n", why.c_str());
        } else {
            // Not a preauth frame at all: a bare client. Say nothing and go
            // straight to the handshake, which is what the interface note says.
            std::printf("not a preauth frame: bare client\n");
        }

        // --- the handshake ----------------------------------------------------
        for (;;) {
            char header[4];
            if (!ReadFully(fd, header, 4)) break;
            const unsigned short len = Word(header);
            const unsigned short cmd = Word(header + 2);
            std::string body;
            if (len > 4) {
                body.resize(len - 4);
                if (!ReadFully(fd, &body[0], body.size())) break;
            }
            std::printf("packet: length=%u command=%u\n", len, cmd);

            if (cmd == 111) {
                unsigned char nonce[32];
                for (int i = 0; i < 32; ++i) nonce[i] = static_cast<unsigned char>(0xA0 + i);
                WriteAll(fd, sarevo::Build112(nonce));
                std::printf("sent 112, 36 bytes\n");
            } else if (cmd == 113) {
                if (authenticated) {
                    const std::string p = sarevo::Build101Ok(1041);
                    WriteAll(fd, p);
                    std::printf("sent 101 success, %zu bytes\n", p.size());
                } else {
                    const std::string p = sarevo::Build101Refused("Sign in again from the launcher.");
                    WriteAll(fd, p);
                    std::printf("sent 101 refusal, %zu bytes\n", p.size());
                }
                break;
            } else {
                break;
            }
        }

        ::shutdown(fd, SHUT_RDWR);
        ::close(fd);
        std::fflush(stdout);
    }

    ::close(listener);
    return 0;
}
