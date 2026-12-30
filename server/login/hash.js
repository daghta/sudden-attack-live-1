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

function verify(password, salt, hash, iter) {
  const got = derive(password, salt, iter || ITER);
  if (!got || !hash || got.length !== hash.length) return false;
  return crypto.timingSafeEqual(got, hash);
}

module.exports = { ALGO, ITER, SALT_BYTES, KEY_BYTES, digest, derive, verify };
