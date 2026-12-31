// The one place the password format lives. The game server does exactly this:
//   input = sha256(password)          (what travels on the wire)
//   hash  = pbkdf2-sha256(input, salt, 210000, 32)
// Copied from the registration site so a password set there works here, and
// here works there.
const crypto = require('crypto');

const ALGO = 'pbkdf2-sha256';
const ITER = 210000;
const SALT_BYTES = 16;
const KEY_BYTES = 32;

function digest(password) {
  return crypto.createHash('sha256').update(password, 'utf8').digest();
}

function derive(password, salt, iter) {
  return crypto.pbkdf2Sync(digest(password), salt, iter || ITER, KEY_BYTES, 'sha256');
}

// The database stores both values as text: pw_salt VARCHAR(64) is the salt as
// its own text (which is what derive() has always done with a string), and
// pw_hash VARCHAR(200) is the hex of the 32 bytes it produced. A Buffer is
// accepted too, which is what the smoke test passes.
function hashBytes(h) {
  if (Buffer.isBuffer(h)) return h;
  if (typeof h === 'string' && /^[0-9a-fA-F]{64}$/.test(h)) return Buffer.from(h, 'hex');
  return null;
}

function verify(password, salt, hash, iter) {
  const want = hashBytes(hash);
  if (!want) return false;
  const got = derive(password, salt, iter || ITER);
  if (!got || got.length !== want.length) return false;
  return crypto.timingSafeEqual(got, want);
}

module.exports = { ALGO, ITER, SALT_BYTES, KEY_BYTES, digest, derive, verify };
