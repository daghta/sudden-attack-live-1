// ===========================================================================
//  packets/login.h  -  the login flow, written from the deployed client.
//
//  Read from SAREVO/game/CShell.dll, 3,973,120 bytes,
//  md5 5467eece716992ec2b609c45b88ea035, image base 0x10000000.
//  Every field carries the client address that writes or reads it.
//  See flows/01-login.md for the full account.
//
//  Not written from the 2009 source. Where the two disagree, this file wins.
// ===========================================================================
#pragma once

#pragma pack(push, 1)

// ---------------------------------------------------------------------------
//  111 CQ_LoginRequest - client -> server, the first packet on a connection.
//  Built as the dword 0x006F0004 at 0x10155435, sent with length 4 at
//  0x1015546e. There is no payload and no account name in it.
// ---------------------------------------------------------------------------
struct CQ_LoginRequest
{
    enum { s_nCode = 111 };

    unsigned short  wLength;    // 0x000  2  always 4
    unsigned short  wCommand;   // 0x002  2  111
};

// ---------------------------------------------------------------------------
//  112 SN_LoginNonce - server -> client. The client requires exactly 0x24
//  bytes (0x1015ede7) and takes the 32 bytes at +4 and +0x14 as the nonce
//  (0x1015edf1, 0x1015ee02). Handler at 0x1015ed30, dispatched from
//  0x10155510 (case 112 -> 0x10155589).
// ---------------------------------------------------------------------------
struct SN_LoginNonce
{
    enum { s_nCode = 112 };

    unsigned short  wLength;    // 0x000   2  must be 0x24
    unsigned short  wCommand;   // 0x002   2  112
    unsigned char   byNonce[32];// 0x004  32  random, echoed back inside the ciphertext
};

// ---------------------------------------------------------------------------
//  113 CQ_LoginProof - client -> server, 388 bytes.
//  Header written as 0x710184 at 0x1015f024, sent with length 388 at
//  0x1015f074. The payload is RSA-3072 OAEP-SHA256 over 283 bytes, of which
//  the first 155 are structured; bytes 155-282 are outside the zeroed region
//  and must be ignored.
//
//  The public key is the BCRYPT_RSAKEY_BLOB at 0x1027aa18: magic "RSA1",
//  3072 bits, exponent 65537, modulus
//    c0b0ab028cb339d13596589bd79b9224f058e3d10d188055b34765907048c4be
//    ... ca658bba93e061a07ba2ab2046fdfadd47fc9daf1f08ce777aec42ba30396879
//
//  Decrypting it needs the private key, which is NOT in the client.
// ---------------------------------------------------------------------------
struct CQ_LoginProof
{
    enum { s_nCode = 113 };

    unsigned short  wLength;    // 0x000   2  388 (0x184)
    unsigned short  wCommand;   // 0x002   2  113 (0x71)
    unsigned char   byCipher[384];// 0x004 384  RSA-3072-OAEP-SHA256 ciphertext
};

// The plaintext, after decryption (155 bytes; the client assembles it at
// 0x1015edb5..0x1015eedd and the buffer is zeroed with 0x9b bytes at 0x1015ed7f).
struct CQ_LoginProofPlain
{
    unsigned char   byNonce[32];    // 0x00  32  must equal SN_LoginNonce::byNonce
    char            szAccount[21];  // 0x20  21  this+0x124d, read from the launcher's memory
    char            szToken[21];    // 0x35  21  this+0x1262, read from the launcher's memory
    char            szA[65];        // 0x4a  65  from 0x100091f0 -> 0x100c5130, meaning unknown
    char            szB[16];        // 0x8b  16  from a virtual call on this+0x594, meaning unknown
};

// ---------------------------------------------------------------------------
//  101 SA_Login - server -> client. What the client expects back.
//  Handler at 0x1015f180, dispatched from 0x10155510 (case 101 -> 0x10155594).
//  Result byte read at 0x1015f1d7, switch table 0x1015f494 (0..12),
//  index at 0x1015f21d, text at 0x1015f30b.
// ---------------------------------------------------------------------------
struct SA_Login
{
    enum { s_nCode = 101 };

    struct E_RESULT { enum ENUM {
        SUCCESS                 = 0,    // sets the index, shows "Please wait." (0x1027b840)
        FAIL_LOGINED            = 1,
        FAIL_LOGINED_DB         = 2,
        FAIL_WRONG_ID           = 3,
        FAIL_DB                 = 4,
        FAIL_ADO                = 5,
        FAIL_QUERY              = 6,
        FAIL_DB_ERROR           = 7,
        FAIL_NETMARBLE_TIMEOUT  = 8,
        FAIL_NETMARBLE_DEC      = 9,
        FAIL_NETMARBLE_WRONG_IP = 10,
        FAIL_BAD_PLAYER         = 11,
        FAIL_BANNED             = 12,   // the client compares the text with "banned" (0x1027b850)
    }; };

    unsigned short  wLength;    // 0x000   2
    unsigned short  wCommand;   // 0x002   2  101
    unsigned char   byResult;   // 0x004   1  0x1015f1d7
    unsigned char   byPad[3];   // 0x005   3
    int             nIndex;     // 0x008   4  0x1015f21d, logged as "My Unique Index: %d"
    char            szText[201];// 0x00c 201  0x1015f30b
};

#pragma pack(pop)

// ---------------------------------------------------------------------------
//  Before login the client answers only these commands (dispatcher at
//  0x10155510, jump tables 0x1015a784 / 0x1015a7b8):
//    101, 102, 104, 106, 107, 109, 110, 112, 200, 201, 203, 207
//  Anything else, including 100 and 111 and 113 from the server side, falls to
//  the unknown-command path at 0x1015a60f.
// ---------------------------------------------------------------------------
