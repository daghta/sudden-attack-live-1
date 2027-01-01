-- Seeds the rows GameServer needs before it can start.
-- IP and port come from sqlcmd variables, and must match IP/Port in the
-- Config.ini the run writes: SP_GS_GM_ServerStatus_R looks the row up by
-- ServerIP and ServerPort and returns -2 when it finds no match.
--   sqlcmd -v ServerIP=127.0.0.1 ServerPort=12000 -i run/seed_test_account.sql

USE LOW_DB;
GO

-- The row SP_GS_GM_ServerStatus_R reads at startup and SP_GS_GM_ServerStatus_U
-- updates two minutes later.
IF NOT EXISTS (SELECT 1 FROM dbo.ServerStatus WHERE ServerID = '0001')
INSERT INTO dbo.ServerStatus (ServerID, ServerName, ServerIP, ServerPort, UserNum)
VALUES ('0001', N'LocalTest', '$(ServerIP)', $(ServerPort), 0);
GO

-- One test account. login_flag starts at 1 on purpose: startup calls
-- SP_GS_MB_LOGOUT_ALL, which sets login_flag to 0 for every logged-in row,
-- so a 1 turning into a 0 proves the server reached the database.
IF NOT EXISTS (SELECT 1 FROM dbo.MB_USR WHERE user_no = '1')
INSERT INTO dbo.MB_USR (user_no, user_id, user_pwd, user_nick, user_sex, user_type, login_flag, login_time, logout_time, ipt_time, ipt_ip_addr, user_name, user_age, ServerID, bad_player_log)
VALUES ('1', N'testuser', N'test', N'TestUser', 'M', 0, 1, GETDATE(), NULL, GETDATE(), '$(ServerIP)', N'Test', 20, '0001', NULL);
GO

-- The character row the login procedure reads for that account.
IF NOT EXISTS (SELECT 1 FROM dbo.GM_CHARACTER WHERE user_no = '1')
INSERT INTO dbo.GM_CHARACTER (user_no, a_model_id, a_headskin_id, a_bodyskin_id, b_model_id, b_headskin_id, b_bodyskin_id, ipt_time, upt_time)
VALUES ('1', 0, 0, 0, 0, 0, 0, GETDATE(), GETDATE());
GO

SELECT ServerID, ServerName, ServerIP, ServerPort, UserNum FROM dbo.ServerStatus;
SELECT user_no, user_id, login_flag, ServerID FROM dbo.MB_USR;
GO

-- ---------------------------------------------------------------------------
--  The account the launch-ticket proof signs in as.
--
--  It is deliberately NOT user 1. Until now the server logged every client in
--  as whatever Config.ini said (PreAuthUserNo = 1), so a run that ends up as 1
--  proves nothing about identity. This account is 1041, it exists only in
--  SA_USERS and its game rows, and the only way a session can become 1041 is a
--  launch ticket the sign-in service minted for it.
--
--  The password hash is what server/login/hash.js computes:
--    input = sha256(password)            pbkdf2-sha256, 210000 iterations, 32 bytes
--    salt  = the salt text as its own bytes
--  with
--    account  pilot@sa.test
--    password Sa-Ticket-2026
--    salt     a1b2c3d4e5f60718293a4b5c6d7e8f90
--    hash     5b308e4dd709754a51c7744826d5b53ed82215b0ce78e6afa894e8971fb19629
-- ---------------------------------------------------------------------------
IF NOT EXISTS (SELECT 1 FROM dbo.SA_USERS WHERE user_no = 1041)
BEGIN
    SET IDENTITY_INSERT dbo.SA_USERS ON;
    INSERT INTO dbo.SA_USERS (user_no, account, pw_salt, pw_iter, pw_hash, banned, email_verified)
    VALUES (1041, N'pilot@sa.test', 'a1b2c3d4e5f60718293a4b5c6d7e8f90', 210000,
            '5b308e4dd709754a51c7744826d5b53ed82215b0ce78e6afa894e8971fb19629', 0, 1);
    SET IDENTITY_INSERT dbo.SA_USERS OFF;
END;
GO

-- login_flag 0: SP_GS_MB_LOGIN refuses a row that is still flagged as logged in,
-- and startup calls SP_GS_MB_LOGOUT_ALL, which clears the flag for every row.
IF NOT EXISTS (SELECT 1 FROM dbo.MB_USR WHERE user_no = '1041')
INSERT INTO dbo.MB_USR (user_no, user_id, user_pwd, user_nick, user_sex, user_type, login_flag, login_time, logout_time, ipt_time, ipt_ip_addr, user_name, user_age, ServerID, bad_player_log)
VALUES ('1041', N'pilot@sa.test', N'x', N'Pilot1041', 'M', 0, 0, NULL, NULL, GETDATE(), '$(ServerIP)', N'Pilot', 20, '0001', NULL);
GO

-- A character with real model ids. SP_GS_MB_LOGIN answers 2 ("no character")
-- when either team's model is -1, which is what SA_EnsureGameRow would leave
-- behind, so the row has to be here before the site mints the ticket.
IF NOT EXISTS (SELECT 1 FROM dbo.GM_CHARACTER WHERE user_no = '1041')
INSERT INTO dbo.GM_CHARACTER (user_no, a_model_id, a_headskin_id, a_bodyskin_id, b_model_id, b_headskin_id, b_bodyskin_id, ipt_time, upt_time)
VALUES ('1041', 0, 0, 0, 0, 0, 0, GETDATE(), GETDATE());
GO

-- ---------------------------------------------------------------------------
--  The second account, for the two-client run.
--
--  Same shape as 1041 and the same password, different account, different salt.
--  Two live tickets need two accounts: with one, the second client would be
--  refused or, worse, both would land on the same user number and a swap would
--  look like success.
-- ---------------------------------------------------------------------------
IF NOT EXISTS (SELECT 1 FROM dbo.SA_USERS WHERE user_no = 1042)
BEGIN
    SET IDENTITY_INSERT dbo.SA_USERS ON;
    INSERT INTO dbo.SA_USERS (user_no, account, pw_salt, pw_iter, pw_hash, banned, email_verified)
    VALUES (1042, N'wing@sa.test', '0f1e2d3c4b5a69788796a5b4c3d2e1f0', 210000,
            '569b950ace323363fa75ca44abc7cd026adee9e85910bb0460e29163637af575', 0, 1);
    SET IDENTITY_INSERT dbo.SA_USERS OFF;
END;
GO

IF NOT EXISTS (SELECT 1 FROM dbo.MB_USR WHERE user_no = '1042')
INSERT INTO dbo.MB_USR (user_no, user_id, user_pwd, user_nick, user_sex, user_type, login_flag, login_time, logout_time, ipt_time, ipt_ip_addr, user_name, user_age, ServerID, bad_player_log)
VALUES ('1042', N'wing@sa.test', N'x', N'Wing1042', 'M', 0, 0, NULL, NULL, GETDATE(), '$(ServerIP)', N'Wing', 20, '0001', NULL);
GO

IF NOT EXISTS (SELECT 1 FROM dbo.GM_CHARACTER WHERE user_no = '1042')
INSERT INTO dbo.GM_CHARACTER (user_no, a_model_id, a_headskin_id, a_bodyskin_id, b_model_id, b_headskin_id, b_bodyskin_id, ipt_time, upt_time)
VALUES ('1042', 0, 0, 0, 0, 0, 0, GETDATE(), GETDATE());
GO

SELECT user_no, account, banned, email_verified FROM dbo.SA_USERS;
SELECT user_no, user_id, user_nick, login_flag FROM dbo.MB_USR;
GO

-- ---------------------------------------------------------------------------
--  A test balance, so the shop's Purchase Window can clear its own balance
--  check. The value is deliberately odd (43210) so a frame showing it proves
--  the number travelled from this row to the client, and a frame showing 0
--  proves it did not. In-game points on a throwaway test server; no cash.
-- ---------------------------------------------------------------------------
UPDATE dbo.GM_RESULT SET user_money = 43210 WHERE user_no IN ('1041', '1042');
GO
