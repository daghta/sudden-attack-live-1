# The launcher's sign-in service

One endpoint, three jobs: check the password, make sure the game rows exist, mint
a launch ticket. It writes into the same database the game server reads, so there
is one identity, not two.

## Run it

```
npm install
DB_CONN='Server=localhost;Database=SA;User Id=sa;Password=***;Encrypt=false' \
GAME_HOST=1.2.3.4 GAME_PORT=10000 \
TLS_KEY=/etc/ssl/private/game.key TLS_CERT=/etc/ssl/certs/game.crt \
node server.js
```

| variable | what it is |
| --- | --- |
| `DB_CONN` | mssql connection string, same database as the game |
| `GAME_HOST`, `GAME_PORT` | what the launcher is told to connect to; required |
| `PORT` | listen port, default `8443` |
| `TICKET_TTL_SECONDS` | ticket lifetime, default `180`, clamped to 30..3600 |
| `TLS_KEY`, `TLS_CERT` | serve HTTPS directly. Without them it serves HTTP and says so in the log - put it behind a TLS terminator, the launcher will not send a password over plain HTTP |
| `USER_NO_COLUMN` | `id` (default, the registration site's table) or `user_no` (the 2009-style schema) |

Apply [`../../db/003_launch_ticket.sql`](../../db/003_launch_ticket.sql) once.

## The endpoint

```
POST /api/launch          application/x-www-form-urlencoded: account, password
```

```json
200 { "ok": true, "user_no": "1041", "ticket": "<64 hex>", "expires_in": 180,
      "game_host": "1.2.3.4", "game_port": 10000 }
401 { "ok": false, "code": "bad_credentials",
      "message": "الحساب أو كلمة المرور غير صحيح.",        // the player reads this
      "message_en": "Wrong account or password." }        // the launcher logs this
```

| HTTP | `code` |
| --- | --- |
| 400 | `bad_input` |
| 401 | `bad_credentials` (the same answer for a wrong password and an unknown account) |
| 403 | `not_verified` or `banned` |
| 429 | `rate_limited` |
| 500 | `service_unavailable`, `bad_user_no`, `account_not_ready` |

`message` is Arabic, because the player reads it and the whole launcher is Arabic.
`message_en` and `code` are for the launcher's log, which is for us.

The password check is the registration site's: `pbkdf2-sha256(sha256(password),
salt, 210000, 32)`, compared in constant time. A password set on the site works
here, and the bytes the game derives with CNG match.

## What it deliberately does not do

* **It never logs a password or a ticket.** It logs the account, the `user_no`,
  the source address and the outcome.
* **It does not trust the launcher for anything.** The `user_no` in the response
  comes from the account row, never from the request.
* **It does not mint a ticket without a password check.** There is no endpoint
  that takes a user number and returns a ticket.

## The ticket

32 random bytes, handed to the launcher as 64 hex characters, stored only as
their SHA-256 in `SA_LAUNCH_TICKET`. Single use, `TICKET_TTL_SECONDS` long,
consumed by the game server (`../preauth`). The launcher carries it; nothing else
can use it, and a copy of the table cannot be replayed.

## Rate limits

10 requests per 15 minutes per address, and 5 failures per 10 minutes per account
(in this process; behind more than one instance that counter belongs in the
database).
