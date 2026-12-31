// One pool, opened once. DB_CONN is a standard mssql connection string, e.g.
// Server=localhost;Database=SA;User Id=sa;Password=***;Encrypt=false
const sql = require('mssql');

let pool = null;

async function getPool() {
  if (pool) return pool;
  if (!process.env.DB_CONN) throw new Error('DB_CONN is not set');
  pool = await sql.connect(process.env.DB_CONN);
  return pool;
}

async function query(text, params) {
  const p = await getPool();
  const req = p.request();
  for (const k of Object.keys(params || {})) {
    // Callers pass either a plain value or mssql's { type, value } pair. The
    // pair has to be handed over as two arguments: passing the object itself
    // makes mssql validate it as the value and it fails with
    // "Validation failed for parameter 'a'. Invalid string." - which is what
    // stopped every launch in run 52920818439.
    const v = params[k];
    if (v && typeof v === 'object' && 'type' in v && 'value' in v) req.input(k, v.type, v.value);
    else req.input(k, v);
  }
  return req.query(text);
}

module.exports = { getPool, query, sql };
