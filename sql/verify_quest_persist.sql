/* ===========================================================================
   verify_quest_persist.sql - the proof for sql/20_quest_persist.sql

   Drives the three procedures exactly the way the server does and reads the
   rows back: write a board, read it, pay a reward, empty the board. Every
   promise is asserted, so a run that does not work fails instead of printing
   a table nobody reads.

   Run after sql/13_lowdb_procedures_adapted.sql and sql/20_quest_persist.sql.
   =========================================================================== */
SET NOCOUNT ON;
GO

/* Fail at the top if the objects this proof drives are not there - see the
   same note in verify_result_persist.sql. */
IF OBJECT_ID(N'dbo.SP_GS_QUEST_R', N'P') IS NULL
    THROW 51030, 'missing SP_GS_QUEST_R: apply sql/20_quest_persist.sql first', 1;
IF OBJECT_ID(N'dbo.SP_GS_QUEST_W', N'P') IS NULL
    THROW 51031, 'missing SP_GS_QUEST_W: apply sql/20_quest_persist.sql first', 1;
IF OBJECT_ID(N'dbo.SA_QUEST', N'U') IS NULL OR OBJECT_ID(N'dbo.SA_QUEST_DONE', N'U') IS NULL
    THROW 51032, 'missing SA_QUEST or SA_QUEST_DONE: apply sql/20_quest_persist.sql first', 1;
IF OBJECT_ID(N'dbo.SP_GM_RESULT_C', N'P') IS NULL
    THROW 51033, 'missing SP_GM_RESULT_C: apply sql/13_lowdb_procedures_adapted.sql first', 1;
IF OBJECT_ID(N'dbo.SP_GS_GM_LEVEL_SYNC', N'P') IS NULL
    THROW 51034, 'missing SP_GS_GM_LEVEL_SYNC: apply sql/21_level_sync.sql first', 1;
GO

DECLARE	@user		VARCHAR(20) = 'V90000000002',
		@rtn		INT			= -99,
		@rows		NVARCHAR(2000) = N'',
		@money		BIGINT		= -99,
		@before		BIGINT		= -99,
		@n			INT			= -99;

DELETE FROM dbo.SA_QUEST      WHERE user_no = @user;
DELETE FROM dbo.SA_QUEST_DONE WHERE user_no = @user;
DELETE FROM dbo.GM_RESULT     WHERE user_no = @user;

EXEC SP_GM_RESULT_C	@i_user_no		= @user,
					@o_user_exp		= 1000,
					@o_user_money	= 5000,
					@o_kill_cnt		= 0,
					@o_death_cnt	= 0,
					@o_h_kill_cnt	= 0,
					@o_h_death_cnt	= 0,
					@o_win_cnt		= 0,
					@o_lose_cnt		= 0,
					@o_draw_cnt		= 0,
					@o_sp_rtn		= @rtn OUTPUT;

PRINT '';
PRINT '==== 1) an empty board reads back as a day line and nothing else';
EXEC SP_GS_QUEST_R @i_user_no = @user, @o_result_str = @rows OUTPUT, @o_sp_rtn = @rtn OUTPUT;
PRINT 'SP_GS_QUEST_R returned ' + CAST(@rtn AS VARCHAR);
PRINT 'rows: ' + REPLACE(REPLACE(@rows, CHAR(13), '<CR>'), CHAR(10), '<LF>');

IF @rtn <> 0 BEGIN RAISERROR('the read of an empty board failed', 16, 1); RETURN; END
IF (LEN(@rows) - LEN(REPLACE(@rows, 'S|', ''))) / 2 <> 0
BEGIN RAISERROR('an empty board returned slot rows', 16, 1); RETURN; END
PRINT 'PASS: an empty board is empty';

PRINT '';
PRINT '==== 2) two missions and one finished id, written the way the server writes them';
EXEC SP_GS_QUEST_W
	@i_user_no = @user, @i_day = 42,
	@i_q0 = 401100, @i_sid0 = 250100, @i_cat0 = 1, @i_cur0 = 9, @i_tgt0 = 10, @i_st0 = 1, @i_rew0 = 1200,
	@i_q1 = 401108, @i_sid1 = 250224, @i_cat1 = 4, @i_cur1 = 0, @i_tgt1 = 1,  @i_st1 = 1, @i_rew1 = 800,
	@i_q2 = 0, @i_sid2 = 0, @i_cat2 = 0, @i_cur2 = 0, @i_tgt2 = 0, @i_st2 = 0, @i_rew2 = 0,
	@i_q3 = 0, @i_sid3 = 0, @i_cat3 = 0, @i_cur3 = 0, @i_tgt3 = 0, @i_st3 = 0, @i_rew3 = 0,
	@i_done = '401126,',
	@o_sp_rtn = @rtn OUTPUT;
PRINT 'SP_GS_QUEST_W returned ' + CAST(@rtn AS VARCHAR);

SELECT user_no, slot_no, quest_id, slot_id, category, [current], target, state, reward, day_no
  FROM dbo.SA_QUEST WHERE user_no = @user ORDER BY slot_no;
SELECT user_no, quest_id, day_no FROM dbo.SA_QUEST_DONE WHERE user_no = @user;

IF @rtn <> 0 BEGIN RAISERROR('the write failed', 16, 1); RETURN; END
IF (SELECT COUNT(*) FROM dbo.SA_QUEST WHERE user_no = @user) <> 2
BEGIN RAISERROR('two missions were written but the table does not hold two rows', 16, 1); RETURN; END
IF (SELECT [current] FROM dbo.SA_QUEST WHERE user_no = @user AND slot_no = 0) <> 9
BEGIN RAISERROR('the headshot counter did not land', 16, 1); RETURN; END
IF (SELECT COUNT(*) FROM dbo.SA_QUEST_DONE WHERE user_no = @user) <> 1
BEGIN RAISERROR('the finished id did not land', 16, 1); RETURN; END
PRINT 'PASS: the board and the finished id are rows';

PRINT '';
PRINT '==== 3) the login read gets the same board back';
SET @rows = N'';
EXEC SP_GS_QUEST_R @i_user_no = @user, @o_result_str = @rows OUTPUT, @o_sp_rtn = @rtn OUTPUT;
PRINT 'rows: ' + REPLACE(REPLACE(@rows, CHAR(13), '<CR>'), CHAR(10), '<LF>');

IF @rtn <> 0 BEGIN RAISERROR('the read failed', 16, 1); RETURN; END
IF CHARINDEX('42', @rows) <> 1
BEGIN RAISERROR('the day is not the first field of the read', 16, 1); RETURN; END
IF CHARINDEX('S|0|401100|250100|1|9|10|1|1200', @rows) = 0
BEGIN RAISERROR('slot 0 does not read back as it was written', 16, 1); RETURN; END
IF CHARINDEX('S|1|401108|250224|4|0|1|1|800', @rows) = 0
BEGIN RAISERROR('slot 1 does not read back as it was written', 16, 1); RETURN; END
IF CHARINDEX('D|401126', @rows) = 0
BEGIN RAISERROR('the finished id does not read back', 16, 1); RETURN; END
PRINT 'PASS: a relog reads the same board back';

PRINT '';
PRINT '==== 4) a claim: the slot empties and the reward is paid, in one call';
SELECT @before = user_money FROM dbo.GM_RESULT WHERE user_no = @user;
PRINT 'money before: ' + CAST(@before AS VARCHAR(20));

EXEC SP_GS_QUEST_W
	@i_user_no = @user, @i_day = 42, @i_pay = 1200,
	@i_q0 = 0, @i_sid0 = 0, @i_cat0 = 0, @i_cur0 = 0, @i_tgt0 = 0, @i_st0 = 0, @i_rew0 = 0,
	@i_q1 = 401108, @i_sid1 = 250224, @i_cat1 = 4, @i_cur1 = 0, @i_tgt1 = 1, @i_st1 = 1, @i_rew1 = 800,
	@i_q2 = 0, @i_sid2 = 0, @i_cat2 = 0, @i_cur2 = 0, @i_tgt2 = 0, @i_st2 = 0, @i_rew2 = 0,
	@i_q3 = 0, @i_sid3 = 0, @i_cat3 = 0, @i_cur3 = 0, @i_tgt3 = 0, @i_st3 = 0, @i_rew3 = 0,
	@i_done = '401126,401100,',
	@o_user_money = @money OUTPUT,
	@o_sp_rtn = @rtn OUTPUT;
PRINT 'SP_GS_QUEST_W returned ' + CAST(@rtn AS VARCHAR) + ', balance ' + CAST(@money AS VARCHAR(20));

SELECT user_no, slot_no, quest_id, [current], state FROM dbo.SA_QUEST WHERE user_no = @user ORDER BY slot_no;
SELECT user_no, quest_id FROM dbo.SA_QUEST_DONE WHERE user_no = @user ORDER BY quest_id;
SELECT user_no, user_money FROM dbo.GM_RESULT WHERE user_no = @user;

IF @rtn <> 0 BEGIN RAISERROR('the claim write failed', 16, 1); RETURN; END
IF (SELECT COUNT(*) FROM dbo.SA_QUEST WHERE user_no = @user) <> 1
BEGIN RAISERROR('the emptied slot is still a row', 16, 1); RETURN; END
IF (SELECT COUNT(*) FROM dbo.SA_QUEST_DONE WHERE user_no = @user) <> 2
BEGIN RAISERROR('the finished list is not two ids', 16, 1); RETURN; END
IF @money <> @before + 1200
BEGIN RAISERROR('the balance after the claim is not the balance before plus the reward', 16, 1); RETURN; END
IF (SELECT user_money FROM dbo.GM_RESULT WHERE user_no = @user) <> @money
BEGIN RAISERROR('the row does not hold the balance the procedure returned', 16, 1); RETURN; END
PRINT 'PASS: the slot emptied and the reward landed in GM_RESULT, in one transaction';

PRINT '';
PRINT '==== 5) a write with no reward moves no money';
SET @before = @money;
EXEC SP_GS_QUEST_W
	@i_user_no = @user, @i_day = 42, @i_pay = 0,
	@i_q0 = 0, @i_sid0 = 0, @i_cat0 = 0, @i_cur0 = 0, @i_tgt0 = 0, @i_st0 = 0, @i_rew0 = 0,
	@i_q1 = 401108, @i_sid1 = 250224, @i_cat1 = 4, @i_cur1 = 1, @i_tgt1 = 1, @i_st1 = 2, @i_rew1 = 800,
	@i_q2 = 0, @i_sid2 = 0, @i_cat2 = 0, @i_cur2 = 0, @i_tgt2 = 0, @i_st2 = 0, @i_rew2 = 0,
	@i_q3 = 0, @i_sid3 = 0, @i_cat3 = 0, @i_cur3 = 0, @i_tgt3 = 0, @i_st3 = 0, @i_rew3 = 0,
	@i_done = '401126,401100,',
	@o_user_money = @money OUTPUT,
	@o_sp_rtn = @rtn OUTPUT;

IF @rtn <> 0 BEGIN RAISERROR('the counter write failed', 16, 1); RETURN; END
IF @money <> @before
BEGIN RAISERROR('a write with no reward moved the money', 16, 1); RETURN; END
IF (SELECT [current] FROM dbo.SA_QUEST WHERE user_no = @user AND slot_no = 1) <> 1
BEGIN RAISERROR('the bomb mission counter did not land', 16, 1); RETURN; END
PRINT 'PASS: a plain write leaves the money alone and still stores the counter';

PRINT '';
PRINT '==== the rows, one table each';
SELECT user_no, slot_no, quest_id, slot_id, category, [current], target, state, reward, day_no
  FROM dbo.SA_QUEST WHERE user_no = @user ORDER BY slot_no;
SELECT user_no, quest_id, day_no FROM dbo.SA_QUEST_DONE WHERE user_no = @user ORDER BY quest_id;
SELECT user_no, user_exp, user_money, level_no, level_name FROM dbo.GM_RESULT WHERE user_no = @user;

PRINT '';
PRINT 'ALL FIVE CHECKS PASSED';
GO
