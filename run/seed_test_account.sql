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
