# Client packet table

`client-packet-table.csv` is the shipped revo client's own list of outgoing packets, read out of its packet-table function rather than from any source file.

## Where the values come from

The client is `CShell.dll` from the revo client distribution (the SAREVO archive), **3,973,120 bytes, md5 `5467eece716992ec2b609c45b88ea035`**, built 2026-12-17. Image base `0x10000000`.

`CNetwork::SetPacketValue` (in the range `0x10161400`-`0x10161a00`) writes every packet member's command and length as one dword:

```
mov dword ptr [this + <member_offset>], (<command> << 16 | <length>)
```

Each row in the CSV is one such store:

| column | meaning |
| --- | --- |
| `command` | the opcode the client puts on the wire (`value >> 16`) |
| `length` | the total packet length in bytes, header included (`value & 0xffff`) |
| `client_member_offset` | the offset of that packet member inside the client's network object |
| `client_code_addr` | the address of the `mov` that writes it |
| `client_binary` | the exact binary, by size and md5, the value was read from |

The table has **102 entries**, command numbers 103 to 737. There are gaps: this function only covers packets the client keeps as members, so a packet built on the stack (the login request, for one) is not in it. A command missing here is **unknown**, not zero-length.

## What is still missing

**The code address is filled in for 4 of the 102 entries only**: 584 (`0x10161771`), 610 (`0x101615a5`), 620 (`0x101615c3`), 707 (`0x10161825`). Those four were re-read from the binary byte by byte and confirmed.

The other 98 rows carry the command and length that were read from the binary, but not the address of the store: the binary was not reachable when this file was written (the archive's download quota is exhausted), so the address column could not be re-derived. An empty `client_code_addr` means **not recovered yet**, not "no address". Until each one is filled in from the binary, treat those rows as unverified for traceability and do not build a definition on them without re-reading the client first.

## Log strings

The client's own log string for a packet (for example `Send BuyItem ... Price(%d) ... Cash(%d)`) is a second, independent anchor for the same packet. That column is not filled in yet either; it needs the same read of the binary.
