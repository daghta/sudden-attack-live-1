// Smoke test for the sign-in endpoint, with the database stubbed.
//
// It proves the HTTP layer, the password path, the ticket, and the refusals -
// everything except the SQL itself, which needs a real SQL Server.
//
//   node test_smoke.js
const http = require('http');
const crypto = require('crypto');
const path = require('path');

const hash = require('./hash');

// --- the account rows the stub hands out -----------------------------------
const GOOD = { account: 'good@example.com', pw: 'secret123' };
const BANNED = { account: 'banned@example.com', pw: 'secret123' };
const FLOOD = { account: 'flood@example.com', pw: 'secret123' };

function rowFor(account) {
  if (account === GOOD.account) return { user_no: 1041, banned: false, verified: true };
  if (account === BANNED.account) return { user_no: 1042, banned: true, verified: true };
  if (account === FLOOD.account) return { user_no: 1043, banned: false, verified: true };
  return null;
}

let issued = null;

function stubDb() {
  const sql = new Proxy({}, { get: () => () => ({}) });
  return {
    sql,
    query: async (text, params) => {
      if (text.includes('FROM dbo.SA_USERS')) {
        const account = params.a.value;
        const row = rowFor(account);
        if (!row) return { recordset: [] };
        const salt = crypto.randomBytes(16);      // same password for all three
        return {
          recordset: [{
            user_no: row.user_no,
            pw_salt: salt,
            pw_hash: hash.derive(GOOD.pw, salt, hash.ITER),
            pw_iter: hash.ITER,
            email_verified: row.verified,
            banned: row.banned
          }]
        };
      }
      if (text.includes('SA_EnsureGameRow')) return { recordset: [{ rtn: 0 }] };
      if (text.includes('SA_IssueLaunchTicket')) {
        issued = { user_no: params.u.value, hash: params.h.value, ttl: params.t.value, ip: params.ip.value };
        return { recordset: [{ rtn: 0, expires_at: new Date() }] };
      }
      throw new Error('unexpected query: ' + text);
    }
  };
}

const dbPath = require.resolve('./db.js');
require.cache[dbPath] = { id: dbPath, filename: dbPath, loaded: true, exports: stubDb() };

process.env.PORT = '18443';
process.env.GAME_HOST = '127.0.0.1';
process.env.GAME_PORT = '10000';
process.env.DB_CONN = 'stub';
require('./server.js');

function post(body) {
  return new Promise((resolve, reject) => {
    const data = new URLSearchParams(body).toString();
    const req = http.request({
      host: '127.0.0.1', port: 18443, path: '/api/launch', method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded', 'Content-Length': Buffer.byteLength(data) }
    }, (res) => {
      let out = '';
      res.on('data', (c) => out += c);
      res.on('end', () => {
        let json = null;
        try { json = JSON.parse(out); } catch (e) { /* leave null */ }
        resolve({ status: res.statusCode, json });
      });
    });
    req.on('error', reject);
    req.write(data);
    req.end();
  });
}

let failures = 0;
function check(name, cond, extra) {
  if (cond) console.log('  ok   ' + name);
  else { console.log('  FAIL ' + name + (extra ? ' :: ' + extra : '')); failures++; }
}

(async () => {
  await new Promise((r) => setTimeout(r, 400));   // let it listen

  console.log('success');
  const good = await post({ account: GOOD.account, password: GOOD.pw });
  check('200', good.status === 200, JSON.stringify(good.json));
  check('ok:true', good.json && good.json.ok === true);
  check('user_no 1041', good.json && good.json.user_no === '1041');
  check('ticket is 64 hex', good.json && /^[0-9a-f]{64}$/.test(good.json.ticket || ''));
  check('expires_in 180', good.json && good.json.expires_in === 180);
  check('game address passed through', good.json && good.json.game_host === '127.0.0.1' && good.json.game_port === 10000);

  console.log('what the database was asked for');
  const ticketHex = (good.json && good.json.ticket) || '';
  const expected = crypto.createHash('sha256').update(Buffer.from(ticketHex, 'hex')).digest();
  check('the stored value is the SHA-256 of the ticket',
        issued !== null && ticketHex.length === 64 && Buffer.compare(issued.hash, expected) === 0);
  check('the ticket is stored against the right user', issued && issued.user_no === '1041');

  console.log('refusals');
  const wrong = await post({ account: GOOD.account, password: 'not-the-password' });
  check('wrong password is 401', wrong.status === 401, JSON.stringify(wrong.json));
  check('with the stable code bad_credentials', wrong.json && wrong.json.code === 'bad_credentials');
  check('the player reads Arabic', wrong.json && /[\u0600-\u06FF]/.test(wrong.json.message || ''), wrong.json && wrong.json.message);
  check('the log gets English', wrong.json && wrong.json.message_en === 'Wrong account or password.');

  const unknown = await post({ account: 'nobody@example.com', password: 'secret123' });
  check('unknown account is 401', unknown.status === 401);
  check('with the same code and the same words',
        unknown.json && unknown.json.code === 'bad_credentials' && unknown.json.message === wrong.json.message);

  const banned = await post({ account: BANNED.account, password: BANNED.pw });
  check('banned account is 403', banned.status === 403, JSON.stringify(banned.json));

  const short = await post({ account: GOOD.account, password: 'x' });
  check('a too-short password is 400', short.status === 400);

  console.log('the per-account limiter');
  let last = null;
  for (let i = 0; i < 5; i++) last = await post({ account: FLOOD.account, password: 'wrong' });
  const blocked = await post({ account: FLOOD.account, password: 'wrong' });
  check('the sixth failure for one account is 429', blocked.status === 429, JSON.stringify(blocked.json));

  console.log(failures ? '\n' + failures + ' FAILURE(S)' : '\nall good');
  process.exit(failures ? 1 : 0);
})().catch((e) => { console.error(e); process.exit(1); });
