#include "preauth.h"

#include <cstring>

namespace sarevo {
namespace {

const char* const kMagic = "RVPA ";
const std::size_t kMaxLine = 128;
const std::size_t kTokenHex = 64;

void PutWord(std::string& s, std::size_t at, unsigned short v) {
    s[at + 0] = static_cast<char>(v & 0xff);
    s[at + 1] = static_cast<char>((v >> 8) & 0xff);
}

void PutDword(std::string& s, std::size_t at, unsigned int v) {
    s[at + 0] = static_cast<char>(v & 0xff);
    s[at + 1] = static_cast<char>((v >> 8) & 0xff);
    s[at + 2] = static_cast<char>((v >> 16) & 0xff);
    s[at + 3] = static_cast<char>((v >> 24) & 0xff);
}

int HexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

}  // namespace

PreAuthFrame ParsePreAuth(const char* data, std::size_t n) {
    PreAuthFrame f;
    if (data == nullptr || n < 5) return f;
    if (std::memcmp(data, kMagic, 5) != 0) return f;

    f.is_preauth = true;

    const char* nl = static_cast<const char*>(std::memchr(data, '\n', n < kMaxLine ? n : kMaxLine));
    if (nl == nullptr) {
        f.error = "unterminated";
        return f;
    }

    std::string line(data, static_cast<std::size_t>(nl - data));
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();

    // "RVPA <version> <token>"
    std::size_t p = 5;
    std::size_t sp = line.find(' ', p);
    if (sp == std::string::npos) {
        f.error = "malformed";
        return f;
    }
    const std::string version = line.substr(p, sp - p);
    if (version != "1") {
        f.error = "version";
        return f;
    }
    const std::string token = line.substr(sp + 1);
    if (token.size() != kTokenHex) {
        f.error = "token-length";
        return f;
    }
    unsigned char raw[32];
    if (!HexToToken(token, raw)) {
        f.error = "token-format";
        return f;
    }

    f.valid = true;
    f.token_hex = token;
    return f;
}

std::string PreAuthReply(bool ok, const std::string& user_no_or_reason) {
    std::string s = ok ? "OK " : "ERR ";
    s += user_no_or_reason;
    s += '\n';
    return s;
}

const char* ConsumeTicketSql() {
    return "EXEC dbo.SA_ConsumeLaunchTicket @i_token_hash = @hash, @i_ip = @ip";
}

std::string Build112(const unsigned char nonce[32]) {
    std::string p(36, '\0');
    PutWord(p, 0x00, 0x0024);
    PutWord(p, 0x02, 0x0070);
    std::memcpy(&p[4], nonce, 32);
    return p;
}

std::string Build101Ok(unsigned int user_no) {
    std::string p(16, '\0');
    PutWord(p, 0x00, 0x0010);
    PutWord(p, 0x02, 0x0065);
    p[0x04] = 0;                       // result 0: accepted
    PutDword(p, 0x08, user_no);        // the client's unique index
    return p;
}

std::string Build101Refused(const std::string& text) {
    std::string t = text;
    if (t.size() > 200) t.resize(200);
    std::string p(0x0c + t.size() + 1, '\0');
    PutWord(p, 0x00, static_cast<unsigned short>(p.size()));
    PutWord(p, 0x02, 0x0065);
    p[0x04] = 12;                      // result 12: show the text at +0xc
    std::memcpy(&p[0x0c], t.c_str(), t.size() + 1);
    return p;
}

bool HexToToken(const std::string& hex, unsigned char out[32]) {
    if (hex.size() != kTokenHex) return false;
    for (std::size_t i = 0; i < 32; ++i) {
        const int hi = HexVal(hex[i * 2]);
        const int lo = HexVal(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<unsigned char>((hi << 4) | lo);
    }
    return true;
}

}  // namespace sarevo
