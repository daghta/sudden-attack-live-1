// Drives preauth_testsrv over a socket, the way the launcher and the client do.
//
//   node preauth_test.js 19000 <64-hex token>
//
// It checks the four things that matter and prints one line each:
//   a good ticket gets "OK 1041"
//   a bad ticket gets "ERR ..."
//   111 is answered with a 36-byte 112 carrying a nonce at +4
//   113 is answered with 101 - success with the user number at +8, or result 12
const net = require('net');

const port = Number(process.argv[2] || 19000);
const token = process.argv[3] || '';

let failures = 0;
function check(name, cond, extra) {
  if (cond) console.log('  ok   ' + name);
  else { console.log('  FAIL ' + name + (extra ? ' :: ' + extra : '')); failures++; }
}

function session(frame, expect) {
  return new Promise((resolve, reject) => {
    const sock = net.connect(port, '127.0.0.1');
    let stage = 'line';
    let acc = Buffer.alloc(0);
    const result = { line: '', p112: null, p101: null };

    sock.on('connect', () => sock.write(frame + '\n'));
    sock.on('data', (chunk) => {
      acc = Buffer.concat([acc, chunk]);
      for (;;) {
        if (stage === 'line') {
          const nl = acc.indexOf(0x0a);
          if (nl < 0) return;
          result.line = acc.slice(0, nl).toString('ascii');
          acc = acc.slice(nl + 1);
          stage = 'hello';
          sock.write(Buffer.from([0x04, 0x00, 0x6f, 0x00]));   // 111
        } else if (stage === 'hello') {
          if (acc.length < 36) return;
          result.p112 = acc.slice(0, 36);
          acc = acc.slice(36);
          stage = 'reply';
          const pkt = Buffer.alloc(388);
          pkt.writeUInt16LE(388, 0);
          pkt.writeUInt16LE(113, 2);
          pkt.fill(0x5a, 4);                                    // stand-in ciphertext
          sock.write(pkt);
        } else {
          if (acc.length < 12) return;
          const len = acc.readUInt16LE(0);
          if (acc.length < len) return;
          result.p101 = acc.slice(0, len);
          sock.end();
          resolve(result);
          return;
        }
      }
    });
    sock.on('error', reject);
    sock.on('close', () => resolve(result));
  });
}

(async () => {
  console.log('a good ticket');
  {
    const r = await session('RVPA 1 ' + token, true);
    check('the server answered OK 1041', r.line === 'OK 1041', r.line);
    check('112 is 36 bytes, length 0x24, command 0x70',
          r.p112 && r.p112.length === 36 && r.p112.readUInt16LE(0) === 0x24 && r.p112.readUInt16LE(2) === 0x70);
    check('112 carries a nonce that is not all zeros',
          r.p112 && r.p112.slice(4).some((b) => b !== 0));
    check('101 success: length 0x10, command 101, result 0, user_no 1041 at +8',
          r.p101 && r.p101.readUInt16LE(0) === 0x10 && r.p101.readUInt16LE(2) === 101 &&
          r.p101[4] === 0 && r.p101.readUInt32LE(8) === 1041,
          r.p101 && r.p101.toString('hex'));
  }

  console.log('a ticket the server does not know');
  {
    const r = await session('RVPA 1 ' + '00'.repeat(32), false);
    check('the server answered ERR', r.line.startsWith('ERR '), r.line);
    check('101 refusal: result 12', r.p101 && r.p101[4] === 12, r.p101 && r.p101.toString('hex'));
    check('the text at +0xc is what the player reads',
          r.p101 && r.p101.slice(12).toString('ascii').replace(/\0+$/, '') === 'Sign in again from the launcher.',
          r.p101 && r.p101.slice(12).toString('ascii'));
    check('the length field matches the bytes sent', r.p101 && r.p101.readUInt16LE(0) === r.p101.length);
  }

  console.log('a connection that is not a launcher at all');
  {
    const sock = net.connect(port, '127.0.0.1');
    const got = await new Promise((resolve) => {
      let acc = Buffer.alloc(0);
      sock.on('connect', () => sock.write(Buffer.from([0x04, 0x00, 0x6f, 0x00])));
      sock.on('data', (c) => { acc = Buffer.concat([acc, c]); if (acc.length >= 36) { sock.end(); resolve(acc); } });
      sock.on('close', () => resolve(acc));
    });
    check('a bare 111 still gets its 112', got.length >= 36 && got.readUInt16LE(2) === 0x70);
  }

  console.log(failures ? '\n' + failures + ' FAILURE(S)' : '\nall good');
  process.exit(failures ? 1 : 0);
})().catch((e) => { console.error(e); process.exit(1); });
