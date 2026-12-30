// The launcher's sign-in endpoint.
//
//   POST /api/launch   { account, password }
//     -> { ok:true, user_no, ticket, expires_in, game_host, game_port }
//     -> 401/403/429 { ok:false, message }
//
// It does three things and nothing else:
//   1. checks the password against the same account store the game reads
//   2. makes sure the game rows exist for that account
//   3. mints a launch ticket - 32 random bytes, stored only as their SHA-256
//
// The ticket is what the launcher carries to the game server (server/preauth).
// It is short-lived and single use; see db/003_launch_ticket.sql.
const crypto = require('crypto');
const fs = require('fs');
const http = require('http');
const https = require('https');
const express = require('express');
const rateLimit = require('express-rate-limit');
const { query, sql } = require('./db');
const hash = require('./hash');

const app = express();
app.set('trust proxy', 1);
// The launcher posts form-encoded, the way the original launcher_api.php was
// called. JSON is accepted too, for a hand test.
app.use(express.urlencoded({ extended: false, limit: '8kb' }));
app.use(express.json({ limit: '8kb' }));

const PORT = Number(process.env.PORT || 8443);
const TICKET_TTL = Math.min(3600, Math.max(30, Number(process.env.TICKET_TTL_SECONDS || 180)));
const GAME_HOST = process.env.GAME_HOST || '';
const GAME_PORT = Number(process.env.GAME_PORT || 0);

// The account table is the registration site's (db/001_users.sql), where the
// number is `id`. A deployment built on the 2009-style schema (sql/09) calls
// the same column `user_no`. One name, one place.
const USER_NO_COLUMN = (process.env.USER_NO_COLUMN || 'id').toLowerCase() === 'user_no' ? 'user_no' : 'id';

if (!GAME_HOST || !GAME_PORT) {
  console.error('GAME_HOST and GAME_PORT must be set: the launcher is told where the game is.');
  process.exit(1);
}

const launchLimiter = rateLimit({ windowMs: 15 * 60 * 1000, max: 10, standardHeaders: true, legacyHeaders: false });

// Per-account failures, in this process. Behind more than one instance this
// belongs in the database; for one server it does not.
const FAILS = new Map();
const FAIL_WINDOW = 10 * 60 * 1000;
const FAIL_MAX = 5;

function accountBlocked(key) {
  const f = FAILS.get(key);
  if (!f) return false;
  if (Date.now() - f.first > FAIL_WINDOW) { FAILS.delete(key); return false; }
  return f.count >= FAIL_MAX;
}
function accountFailed(key) {
  const f = FAILS.get(key);
  if (!f || Date.now() - f.first > FAIL_WINDOW) FAILS.set(key, { count: 1, first: Date.now() });
  else f.count++;
}
function accountSucceeded(key) { FAILS.delete(key); }
setInterval(() => {
  const now = Date.now();
  for (const [k, v] of FAILS) if (now - v.first > FAIL_WINDOW) FAILS.delete(k);
}, 60 * 1000).unref();

function normalizeAccount(raw) {
  const s = String(raw || '').trim();
  if (/^[^@\s]+@[^@\s]+\.[^@\s]+$/.test(s)) return { account: s.toLowerCase(), kind: 'email' };
  const digits = s.replace(/[^\d+]/g, '').replace(/^\+/, '');
  if (/^\d{8,15}$/.test(digits)) return { account: digits, kind: 'phone' };
  return null;
}

function badPassword(pw) {
  return typeof pw !== 'string' || pw.length < 8 || pw.length > 128;
}

function clientIp(req) {
  const xf = String(req.headers['x-forwarded-for'] || '').split(',')[0].trim();
  return (xf || req.socket.remoteAddress || '').replace(/^::ffff:/, '').slice(0, 45);
}

app.get('/health', (req, res) => res.json({ ok: true }));

app.post('/api/launch', launchLimiter, async (req, res) => {
  const acc = normalizeAccount(req.body && req.body.account);
  const pw = req.body && req.body.password;
  const ip = clientIp(req);

  // `message` is what the player reads and is Arabic. `message_en` and `code`
  // are for the launcher's log, which is for us.
  const fail = (status, code, message, messageEn) =>
    res.status(status).json({ ok: false, code, message, message_en: messageEn });

  if (!acc || badPassword(pw)) {
    return fail(400, 'bad_input',
      '\u0627\u0643\u062a\u0628 \u0627\u0644\u062d\u0633\u0627\u0628 \u0648\u0643\u0644\u0645\u0629 \u0645\u0631\u0648\u0631 \u0644\u0627 \u062a\u0642\u0644 \u0639\u0646 8 \u0623\u062d\u0631\u0641.',
      'Enter a valid account and a password of at least 8 characters.');
  }
  if (accountBlocked(acc.account)) {
    return fail(429, 'rate_limited',
      '\u0645\u062d\u0627\u0648\u0644\u0627\u062a \u0643\u062b\u064a\u0631\u0629. \u0627\u0646\u062a\u0638\u0631 \u0642\u0644\u064a\u0644\u0627\u064b \u062b\u0645 \u062d\u0627\u0648\u0644 \u0645\u0631\u0629 \u0623\u062e\u0631\u0649.',
      'Too many attempts. Wait a few minutes and try again.');
  }

  let row;
  try {
    const r = await query(
      `SELECT ${USER_NO_COLUMN} AS user_no, pw_salt, pw_hash, pw_iter, email_verified, banned
         FROM dbo.SA_USERS WHERE account = @a`,
      { a: { type: sql.NVarChar(120), value: acc.account } }
    );
    row = r.recordset && r.recordset[0];
  } catch (e) {
    console.error('[launch] account lookup failed: ' + e.message);
    return fail(500, 'service_unavailable',
      '\u062e\u062f\u0645\u0629 \u0627\u0644\u062f\u062e\u0648\u0644 \u063a\u064a\u0631 \u0645\u062a\u0627\u062d\u0629 \u0627\u0644\u0622\u0646. \u062d\u0627\u0648\u0644 \u0628\u0639\u062f \u0642\u0644\u064a\u0644.',
      'The sign-in server is not available. Try again in a moment.');
  }

  if (!row) {
    // same work, same answer: an unknown account must not be cheaper than a wrong password
    hash.derive(pw, Buffer.alloc(16), hash.ITER);
    accountFailed(acc.account);
    console.log(`[launch] no such account (${acc.account}) from ${ip}`);
    return fail(401, 'bad_credentials',
      '\u0627\u0644\u062d\u0633\u0627\u0628 \u0623\u0648 \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631 \u063a\u064a\u0631 \u0635\u062d\u064a\u062d.',
      'Wrong account or password.');
  }

  const ok = hash.verify(pw, row.pw_salt, row.pw_hash, row.pw_iter);
  if (!ok) {
    accountFailed(acc.account);
    console.log(`[launch] wrong password for ${acc.account} (user_no ${row.user_no}) from ${ip}`);
    return fail(401, 'bad_credentials',
      '\u0627\u0644\u062d\u0633\u0627\u0628 \u0623\u0648 \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631 \u063a\u064a\u0631 \u0635\u062d\u064a\u062d.',
      'Wrong account or password.');
  }
  if (row.banned) {
    console.log(`[launch] banned account ${acc.account} (user_no ${row.user_no}) from ${ip}`);
    return fail(403, 'banned',
      '\u0647\u0630\u0627 \u0627\u0644\u062d\u0633\u0627\u0628 \u0645\u062d\u0638\u0648\u0631.',
      'This account is banned.');
  }
  if (row.email_verified === false) {
    console.log(`[launch] unverified account ${acc.account} (user_no ${row.user_no}) from ${ip}`);
    return fail(403, 'not_verified',
      '\u0641\u0639\u0651\u0644 \u0627\u0644\u062d\u0633\u0627\u0628 \u0645\u0646 \u0627\u0644\u0628\u0631\u064a\u062f \u0623\u0648\u0644\u0627\u064b.',
      'Activate the account from the email first.');
  }

  const user_no = String(row.user_no);
  if (user_no.length > 20) {
    // the client's pipe block holds 20 characters (0x101553e9)
    console.error(`[launch] user_no ${user_no} is longer than the 20 characters the client accepts`);
    return fail(500, 'bad_user_no',
      '\u0631\u0642\u0645 \u0627\u0644\u062d\u0633\u0627\u0628 \u063a\u064a\u0631 \u0645\u0646\u0627\u0633\u0628 \u0644\u0644\u0639\u0628\u0629.',
      'This account number cannot be used by the game.');
  }

  try {
    const g = await query(
      'EXEC dbo.SA_EnsureGameRow @i_user_no = @u, @i_account = @a',
      {
        u: { type: sql.VarChar(20), value: user_no },
        a: { type: sql.NVarChar(120), value: acc.account }
      }
    );
    const rtn = g.recordset && g.recordset[0] ? g.recordset[0].rtn : -1;
    if (rtn !== 0) {
      console.error(`[launch] SA_EnsureGameRow returned ${rtn} for user_no ${user_no}`);
      return fail(500, 'account_not_ready',
        '\u0627\u0644\u062d\u0633\u0627\u0628 \u063a\u064a\u0631 \u062c\u0627\u0647\u0632 \u0644\u0644\u0639\u0628. \u062d\u0627\u0648\u0644 \u0628\u0639\u062f \u0642\u0644\u064a\u0644.',
        'This account is not ready to play yet. Try again in a moment.');
    }
  } catch (e) {
    console.error('[launch] SA_EnsureGameRow failed: ' + e.message);
    return fail(500, 'service_unavailable',
      '\u062e\u062f\u0645\u0629 \u0627\u0644\u062f\u062e\u0648\u0644 \u063a\u064a\u0631 \u0645\u062a\u0627\u062d\u0629 \u0627\u0644\u0622\u0646. \u062d\u0627\u0648\u0644 \u0628\u0639\u062f \u0642\u0644\u064a\u0644.',
      'The sign-in server is not available. Try again in a moment.');
  }

  const ticket = crypto.randomBytes(32).toString('hex');
  const token_hash = crypto.createHash('sha256').update(Buffer.from(ticket, 'hex')).digest();

  try {
    const r = await query(
      'EXEC dbo.SA_IssueLaunchTicket @i_user_no = @u, @i_token_hash = @h, ' +
      '@i_ttl_seconds = @t, @i_issued_ip = @ip',
      {
        u: { type: sql.VarChar(20), value: user_no },
        h: { type: sql.Binary(32), value: token_hash },
        t: { type: sql.Int, value: TICKET_TTL },
        ip: { type: sql.VarChar(45), value: ip }
      }
    );
    const issued = r.recordset && r.recordset[0] ? r.recordset[0].rtn : -1;
    if (issued !== 0) {
      console.error('[launch] SA_IssueLaunchTicket refused for user_no ' + user_no);
      return fail(500, 'service_unavailable',
        '\u062e\u062f\u0645\u0629 \u0627\u0644\u062f\u062e\u0648\u0644 \u063a\u064a\u0631 \u0645\u062a\u0627\u062d\u0629 \u0627\u0644\u0622\u0646. \u062d\u0627\u0648\u0644 \u0628\u0639\u062f \u0642\u0644\u064a\u0644.',
        'The sign-in server is not available. Try again in a moment.');
    }
  } catch (e) {
    console.error('[launch] SA_IssueLaunchTicket failed: ' + e.message);
    return fail(500, 'service_unavailable',
      '\u062e\u062f\u0645\u0629 \u0627\u0644\u062f\u062e\u0648\u0644 \u063a\u064a\u0631 \u0645\u062a\u0627\u062d\u0629 \u0627\u0644\u0622\u0646. \u062d\u0627\u0648\u0644 \u0628\u0639\u062f \u0642\u0644\u064a\u0644.',
      'The sign-in server is not available. Try again in a moment.');
  }

  accountSucceeded(acc.account);
  console.log(`[launch] ticket issued for ${acc.account} (user_no ${user_no}) from ${ip}, ${TICKET_TTL}s`);
  return res.json({
    ok: true,
    user_no,
    ticket,
    expires_in: TICKET_TTL,
    game_host: GAME_HOST,
    game_port: GAME_PORT
  });
});

app.use((req, res) => res.status(404).json({ ok: false, message: 'Not found.' }));

let server;
if (process.env.TLS_KEY && process.env.TLS_CERT) {
  server = https.createServer(
    { key: fs.readFileSync(process.env.TLS_KEY), cert: fs.readFileSync(process.env.TLS_CERT) },
    app
  );
  server.listen(PORT, () => console.log(`launch api on https://0.0.0.0:${PORT}`));
} else {
  console.warn('TLS_KEY/TLS_CERT are not set: serving plain HTTP. Put this behind a TLS terminator before it leaves the machine.');
  server = http.createServer(app);
  server.listen(PORT, () => console.log(`launch api on http://0.0.0.0:${PORT}`));
}

for (const sig of ['SIGINT', 'SIGTERM']) {
  process.on(sig, () => { console.log(`${sig}: closing`); server.close(() => process.exit(0)); });
}
