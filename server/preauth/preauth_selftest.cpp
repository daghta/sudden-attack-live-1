// Proves the byte layouts. Build and run:
//   g++ -std=c++17 -Wall -Wextra -O2 preauth.cpp preauth_selftest.cpp -o preauth_selftest && ./preauth_selftest
#include "preauth.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace sarevo;

static int failures = 0;

static void expect(bool cond, const char* what) {
    if (cond) {
        std::printf("  ok   %s\n", what);
    } else {
        std::printf("  FAIL %s\n", what);
        ++failures;
    }
}

static std::string hexdump(const std::string& s) {
    static const char* d = "0123456789abcdef";
    std::string out;
    for (unsigned char c : s) {
        out += d[c >> 4];
        out += d[c & 15];
        out += ' ';
    }
    return out;
}

int main() {
    const std::string token =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

    std::printf("preauth frame\n");
    {
        const std::string line = "RVPA 1 " + token + "\n";
        PreAuthFrame f = ParsePreAuth(line.data(), line.size());
        expect(f.is_preauth && f.valid, "a well formed frame is accepted");
        expect(f.token_hex == token, "the token comes back unchanged");
    }
    {
        const std::string line = "RVPA 1 " + token + "\n";
        PreAuthFrame f = ParsePreAuth(line.data(), line.size());
        unsigned char raw[32];
        expect(HexToToken(f.token_hex, raw), "the token converts to 32 bytes");
        expect(raw[0] == 0x01 && raw[1] == 0x23 && raw[31] == 0xef, "the bytes are big endian hex pairs");
    }
    {
        const std::string line = "RVPA 1 deadbeef\n";
        PreAuthFrame f = ParsePreAuth(line.data(), line.size());
        expect(f.is_preauth && !f.valid && f.error == "token-length", "a short token is refused");
    }
    {
        const std::string line = "RVPA 2 " + token + "\n";
        PreAuthFrame f = ParsePreAuth(line.data(), line.size());
        expect(f.is_preauth && !f.valid && f.error == "version", "an unknown version is refused");
    }
    {
        const char pkt[4] = {0x04, 0x00, 0x6f, 0x00};   // a real 111 packet
        PreAuthFrame f = ParsePreAuth(pkt, sizeof pkt);
        expect(!f.is_preauth, "a game packet is not a preauth frame");
    }
    {
        const std::string line = "RVPA 1 " + token;      // no newline yet
        PreAuthFrame f = ParsePreAuth(line.data(), line.size());
        expect(f.is_preauth && !f.valid && f.error == "unterminated", "an incomplete line waits");
    }

    std::printf("112\n");
    {
        unsigned char nonce[32];
        for (int i = 0; i < 32; ++i) nonce[i] = static_cast<unsigned char>(i);
        const std::string p = Build112(nonce);
        expect(p.size() == 36, "36 bytes");
        expect(static_cast<unsigned char>(p[0]) == 0x24 && static_cast<unsigned char>(p[1]) == 0x00,
               "length 0x24");
        expect(static_cast<unsigned char>(p[2]) == 0x70 && static_cast<unsigned char>(p[3]) == 0x00,
               "command 0x70 (112)");
        expect(std::memcmp(p.data() + 4, nonce, 32) == 0, "the nonce is at +4");
    }

    std::printf("101\n");
    {
        const std::string p = Build101Ok(1041);
        expect(p.size() == 16, "16 bytes");
        expect(hexdump(p) == "10 00 65 00 00 00 00 00 11 04 00 00 00 00 00 00 ",
               "success: 0x10, 0x65, result 0 at +4, user_no 1041 at +8");
    }
    {
        const std::string p = Build101Refused("Sign in again.");
        const unsigned short len = static_cast<unsigned char>(p[0]) |
                                   (static_cast<unsigned char>(p[1]) << 8);
        expect(len == p.size(), "the length field matches the bytes sent");
        expect(len == 0x0c + 14 + 1, "length is 0x0c + text + NUL");
        expect(static_cast<unsigned char>(p[2]) == 0x65, "command 101");
        expect(static_cast<unsigned char>(p[4]) == 12, "result 12");
        expect(std::strcmp(p.data() + 0x0c, "Sign in again.") == 0, "the text is at +0xc");
    }

    std::printf("replies\n");
    {
        expect(PreAuthReply(true, "1041") == "OK 1041\n", "OK line");
        expect(PreAuthReply(false, "expired") == "ERR expired\n", "ERR line");
    }

    std::printf(failures ? "\n%d FAILURE(S)\n" : "\nall good\n", failures);
    return failures ? 1 : 0;
}
