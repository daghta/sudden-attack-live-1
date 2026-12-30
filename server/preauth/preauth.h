// preauth - the launcher-to-game-server handoff, and the login handshake the
// revo client expects.
//
// This module is deliberately self-contained: it opens no sockets, owns no
// database handle and knows nothing about the rest of the server. The caller
// keeps doing its own I/O and its own SQL, and calls in at three points:
//
//   1. on accept, with the first bytes of the connection   -> ParsePreAuth
//   2. to consume the ticket in its own database           -> ConsumeTicketSql
//   3. to answer the client's login handshake              -> Build112/Build101*
//
// Everything the client side of this depends on was read out of the deployed
// CShell.dll (md5 5467eece716992ec2b609c45b88ea035); the addresses are in
// docs/02-launcher-and-handoff.md.
#ifndef SAREVO_PREAUTH_H
#define SAREVO_PREAUTH_H

#include <string>
#include <cstddef>

namespace sarevo {

// The launcher sends, as the first bytes on the connection it opened for the
// client:   "RVPA 1 <64 lowercase hex characters>\n"
struct PreAuthFrame {
    bool        is_preauth = false;  // false: not a preauth frame, treat as a bare client
    bool        valid      = false;  // true only when the token is well formed
    std::string token_hex;           // 64 hex characters when valid
    std::string error;               // short reason when is_preauth && !valid
};

// data/n are the first bytes received on the connection. The frame is a single
// line of at most 128 bytes; a connection that does not start with "RVPA " is
// not a preauth frame at all (is_preauth stays false) and must be handled as a
// client that arrived without a launcher.
PreAuthFrame ParsePreAuth(const char* data, std::size_t n);

// "OK <user_no>\n" or "ERR <reason>\n" - one line, then the connection carries
// game packets.
std::string PreAuthReply(bool ok, const std::string& user_no_or_reason);

// The one statement that decides. Run it with the SHA-256 of the token the
// frame carried (32 bytes) and the connection's address.
//
//   EXEC dbo.SA_ConsumeLaunchTicket @i_token_hash = @hash, @i_ip = @ip
//
// It answers with one row: rtn and user_no.
//   rtn 0  consumed - bind the connection to user_no
//   rtn -1 unknown or expired
//   rtn -2 already used
// -1 and -2 are the same answer to the player; the difference is for the log.
const char* ConsumeTicketSql();

// 112: 36 bytes, length 0x24, command 0x70, the 32 nonce bytes at +4.
// The client requires the incoming length to be 0x24 (CShell 0x1015ede7).
std::string Build112(const unsigned char nonce[32]);

// 101 success: length 0x10, command 0x65, result 0 at +4, the user number as a
// dword at +8. That dword is the client's unique index (CShell 0x1015f21d).
std::string Build101Ok(unsigned int user_no);

// 101 refusal: length 0x0c + text + 1, result 12 at +4, the text at +0xc.
// Result 12 is the only result the client renders from text we choose
// (CShell 0x1015f30b), which is why every refusal uses it. Keep the text
// short and plain: it is shown to the player as-is.
std::string Build101Refused(const std::string& text);

// Lowercase hex -> 32 bytes. False on any malformed input.
bool HexToToken(const std::string& hex, unsigned char out[32]);

}  // namespace sarevo

#endif  // SAREVO_PREAUTH_H
