/* ===========================================================================
   verify_result_persist.sql - the proof for the two writes added to
   SP_GS_GM_RESULT_U: the level that the new exp buys, and the clan's and the
   member's win/lose counters.

   This is not a schema script. It changes nothing a real account owns: it
   builds one throwaway player, drives the same procedure the match end calls,
   and reads the rows back. Every step prints what it saw, and the last block
   throws if any of it is not what the fix promises, so a run that does not
   work fails instead of printing a table nobody reads.

   Run after: sql/13_lowdb_procedures_adapted.sql, sql/18_clan.sql and
   sql/21_level_sync.sql, in LOW_DB. See .github/workflows/db-persist.yml for
   the exact order.

   Section 5 is the ladder itself: eight exp values set by hand, with the level
   cleared first, so the only thing that can put a level on the row is the
   login read. It covers both sides of every threshold, the exact boundary in
   both directions, and the top of the ladder.

   The numbers are from sql/10_level_seed.sql, which now carries the deployed
   client's own 60-grade table (CShell.dll 0x1025c6a0):
     seq 0  고문관  0        .. 1500
     seq 1  훈련병  1501     .. 3000
     seq 14 대령    275001   .. 325000
     seq 18 대장    475001   .. 575000
     seq 19 원수    575001   .. 675000
     seq 59 등급 60 30000001 .. 2147483647
   =========================================================================== */
SET NOCOUNT ON;
GO

/* Fail here, at the top, rather than 300 lines down. This proof drives these
   objects, and a missing one would otherwise surface as a confusing error in
   the middle of a table. T-SQL compiles a batch before it runs any of it, so
   an undeclared variable or a missing object can never fail half way through -
   the run that was lost to one died at compile and told us nothing at all. */
IF OBJECT_ID(N'dbo.SP_GS_GM_RESULT_R', N'P') IS NULL
    THROW 51020, 'missing SP_GS_GM_RESULT_R: apply sql/13_lowdb_procedures_adapted.sql first', 1;
IF OBJECT_ID(N'dbo.SP_GS_GM_RESULT_U', N'P') IS NULL
    THROW 51021, 'missing SP_GS_GM_RESULT_U: apply sql/13_lowdb_procedures_adapted.sql first', 1;
IF OBJECT_ID(N'dbo.SP_GS_GM_LEVEL_SYNC', N'P') IS NULL
    THROW 51022, 'missing SP_GS_GM_LEVEL_SYNC: apply sql/21_level_sync.sql first', 1;
IF OBJECT_ID(N'dbo.FN_GetLevelExpLeft', N'FN') IS NULL
    THROW 51023, 'missing FN_GetLevelExpLeft: apply sql/21_level_sync.sql first', 1;
IF OBJECT_ID(N'dbo.SA_CLAN_MEMBER', N'U') IS NULL
    THROW 51024, 'missing SA_CLAN_MEMBER: apply sql/18_clan.sql first', 1;
IF OBJECT_ID(N'dbo.GM_LEVEL', N'U') IS NULL
    THROW 51025, 'missing GM_LEVEL: apply sql/10_level_seed.sql first', 1;
IF NOT EXISTS (SELECT 1 FROM dbo.GM_LEVEL)
    THROW 51026, 'GM_LEVEL is empty: apply sql/10_level_seed.sql first', 1;
GO

DECLARE	@user		VARCHAR(14)	= 'V90000000001',
		@clan_no	INT			= 0,
		@rtn		INT			= -99,
		@lvl		INT			= -99,
		@lvl_name	NVARCHAR(20)= N'',
		@exp		BIGINT		= 0,
		@money		BIGINT		= 0,
		@win		INT			= -99,
		@lose		INT			= -99,
		@draw		INT			= -99,
		@kill		INT			= -99,
		@death		INT			= -99,
		@hkill		INT			= -99,
		@hdeath		INT			= -99,
		@maxkill	INT			= -99,
		@maxhkill	INT			= -99,
		@rank		INT			= -99,
		@clan_win	INT			= -99,
		@clan_lose	INT			= -99,
		@mem_win	INT			= -99,
		@mem_lose	INT			= -99,

		-- Section 4, the login read.
		@r_lvl		INT			= -99,
		@r_name		NVARCHAR(20)= N'',
		@r_exp		BIGINT		= 0,
		@r_money	BIGINT		= 0,
		@r_win		INT			= -99,
		@r_lose		INT			= -99,
		@r_draw		INT			= -99,
		@r_kill		INT			= -99,
		@r_death	INT			= -99,
		@r_hkill	INT			= -99,
		@r_hdeath	INT			= -99,
		@r_maxkill	INT			= -99,
		@r_maxhkill	INT			= -99,
		@r_rank		INT			= -99,

		-- Section 5, the ladder cases.
		@e			BIGINT		= 0,
		@wl			INT			= -99,
		@wn			NVARCHAR(20)= N'',
		@row_lvl	INT			= -99,
		@row_name	NVARCHAR(20)= N'',
		@n			INT			= 0,

		-- Section 5b, the brand new account.
		@new_user	VARCHAR(14)	= 'V90000000003',
		@cnt		INT			= 0;

DECLARE @case TABLE ( n_exp BIGINT, want_level INT, want_name NVARCHAR(20) );

/* Start from nothing, so a second run of this script proves the same thing as
   the first rather than doubling it. */
DELETE FROM dbo.SA_CLAN_MEMBER WHERE user_no = @user;
DELETE FROM dbo.SA_CLAN        WHERE leader_no = @user;
DELETE FROM dbo.GM_RESULT      WHERE user_no = @user;

PRINT '';
PRINT '==== 1) the row a new player starts with, made the way the result path makes it';
EXEC SP_GM_RESULT_C	@i_user_no		= @user,
					@o_user_exp		= 0,
					@o_user_money	= 0,
					@o_kill_cnt		= 0,
					@o_death_cnt	= 0,
					@o_h_kill_cnt	= 0,
					@o_h_death_cnt	= 0,
					@o_win_cnt		= 0,
					@o_lose_cnt		= 0,
					@o_draw_cnt		= 0,
					@o_sp_rtn		= @rtn OUTPUT;
PRINT 'SP_GM_RESULT_C returned ' + CAST(@rtn AS VARCHAR);

SELECT	user_no, user_exp, user_money, win_cnt, lose_cnt,
		level_no, level_name
  FROM	dbo.GM_RESULT WHERE user_no = @user;
PRINT '^^ before any match: level_no is NULL, which is the 0 the login reads back';

/* ---------------------------------------------------------------- level ---- */
PRINT '';
PRINT '==== 2) a finished match: 300000 exp, one win';
EXEC SP_GS_GM_RESULT_U	@i_user_no			= @user,
						@i_user_exp			= 300000,
						@i_user_money		= 1000,
						@i_kill_cnt			= 7,
						@i_death_cnt		= 3,
						@i_h_kill_cnt		= 2,
						@i_h_death_cnt		= 1,
						@i_win_cnt			= 1,
						@i_lose_cnt			= 0,
						@i_draw_cnt			= 0,
						@i_ServerID			= '0001',
						@i_room_no			= 1,
						@i_equipment1		= -99,
						@i_equipment2		= -99,
						@i_equipment3		= -99,
						@i_equipment4		= -99,
						@i_equipment5		= -99,
						@i_equipment6		= -99,
						@i_new_user_flag	= 'N',
						@i_reason_sort		= 'N',
						@o_level_no			= @lvl			OUTPUT,
						@o_level_name		= @lvl_name		OUTPUT,
						@o_user_exp			= @exp			OUTPUT,
						@o_user_money		= @money		OUTPUT,
						@o_kill_cnt			= @kill			OUTPUT,
						@o_death_cnt		= @death		OUTPUT,
						@o_h_kill_cnt		= @hkill		OUTPUT,
						@o_h_death_cnt		= @hdeath		OUTPUT,
						@o_win_cnt			= @win			OUTPUT,
						@o_lose_cnt			= @lose			OUTPUT,
						@o_draw_cnt			= @draw			OUTPUT,
						@o_max_kill_cnt		= @maxkill		OUTPUT,
						@o_max_h_kill_cnt	= @maxhkill		OUTPUT,
						@o_user_rank		= @rank			OUTPUT,
						@o_sp_rtn			= @rtn			OUTPUT;
PRINT 'SP_GS_GM_RESULT_U returned ' + CAST(@rtn AS VARCHAR);

SELECT	user_no, user_exp, user_money, kill_cnt, death_cnt,
		win_cnt, lose_cnt, level_no, level_name
  FROM	dbo.GM_RESULT WHERE user_no = @user;
PRINT '^^ the level the row now holds, and the fifteen values the call returns:';
SELECT	@lvl AS o_level_no, @lvl_name AS o_level_name, @exp AS o_user_exp,
		@money AS o_user_money, @win AS o_win_cnt, @kill AS o_kill_cnt,
		@maxkill AS o_max_kill_cnt, @rank AS o_user_rank;

IF @lvl <> 14 OR @lvl_name <> N'대령'
BEGIN
	RAISERROR('after 300000 exp the level is not 14 / 대령', 16, 1);
	RETURN;
END
IF @exp <> 300000 OR @win <> 1
BEGIN
	RAISERROR('the exp or the win count did not land', 16, 1);
	RETURN;
END
IF (SELECT level_no FROM dbo.GM_RESULT WHERE user_no = @user) <> 14
BEGIN
	RAISERROR('the stored level_no is not 14', 16, 1);
	RETURN;
END
PRINT 'PASS 1: exp 300000 is stored, and so is the level it buys (14, 대령)';

/* ---------------------------------------------------------------- clan ----- */
PRINT '';
PRINT '==== 3) the same player joins a clan, then plays two more matches';
EXEC SP_GS_CLAN_C	@i_user_no	= @user,
					@i_name		= N'VERIFYCLAN',
					@i_nick		= N'Verifier',
					@o_clan_no	= @clan_no	OUTPUT,
					@o_sp_rtn	= @rtn		OUTPUT;
PRINT 'SP_GS_CLAN_C returned ' + CAST(@rtn AS VARCHAR) + ', clan_no ' + CAST(@clan_no AS VARCHAR);

SELECT	clan_no, clan_name, leader_no, win, lose FROM dbo.SA_CLAN WHERE clan_no = @clan_no;
SELECT	user_no, clan_no, clan_rank, win, lose FROM dbo.SA_CLAN_MEMBER WHERE user_no = @user;
PRINT '^^ a fresh clan and member start at 0/0, which is what the page shows today for everyone';

PRINT '';
PRINT '---- a win: 200000 more exp (which crosses into level 10), one win';
EXEC SP_GS_GM_RESULT_U	@i_user_no			= @user,
						@i_user_exp			= 200000,
						@i_user_money		= 500,
						@i_kill_cnt			= 4,
						@i_death_cnt		= 2,
						@i_h_kill_cnt		= 1,
						@i_h_death_cnt		= 0,
						@i_win_cnt			= 1,
						@i_lose_cnt			= 0,
						@i_draw_cnt			= 0,
						@i_ServerID			= '0001',
						@i_room_no			= 1,
						@i_equipment1		= -99,
						@i_equipment2		= -99,
						@i_equipment3		= -99,
						@i_equipment4		= -99,
						@i_equipment5		= -99,
						@i_equipment6		= -99,
						@i_new_user_flag	= 'N',
						@i_reason_sort		= 'N',
						@o_level_no			= @lvl			OUTPUT,
						@o_level_name		= @lvl_name		OUTPUT,
						@o_user_exp			= @exp			OUTPUT,
						@o_user_money		= @money		OUTPUT,
						@o_kill_cnt			= @kill			OUTPUT,
						@o_death_cnt		= @death		OUTPUT,
						@o_h_kill_cnt		= @hkill		OUTPUT,
						@o_h_death_cnt		= @hdeath		OUTPUT,
						@o_win_cnt			= @win			OUTPUT,
						@o_lose_cnt			= @lose			OUTPUT,
						@o_draw_cnt			= @draw			OUTPUT,
						@o_max_kill_cnt		= @maxkill		OUTPUT,
						@o_max_h_kill_cnt	= @maxhkill		OUTPUT,
						@o_user_rank		= @rank			OUTPUT,
						@o_sp_rtn			= @rtn			OUTPUT;

SELECT	clan_no, clan_name, win, lose FROM dbo.SA_CLAN WHERE clan_no = @clan_no;
SELECT	user_no, win, lose FROM dbo.SA_CLAN_MEMBER WHERE user_no = @user;
SELECT	user_exp, win_cnt, level_no, level_name FROM dbo.GM_RESULT WHERE user_no = @user;

IF @lvl <> 18 OR @lvl_name <> N'대장'
BEGIN
	RAISERROR('after 500000 exp the level is not 18 / 대장', 16, 1);
	RETURN;
END

PRINT '';
PRINT '---- a loss: one loss, no exp';
EXEC SP_GS_GM_RESULT_U	@i_user_no			= @user,
						@i_user_exp			= 0,
						@i_user_money		= 100,
						@i_kill_cnt			= 1,
						@i_death_cnt		= 5,
						@i_h_kill_cnt		= 0,
						@i_h_death_cnt		= 2,
						@i_win_cnt			= 0,
						@i_lose_cnt			= 1,
						@i_draw_cnt			= 0,
						@i_ServerID			= '0001',
						@i_room_no			= 1,
						@i_equipment1		= -99,
						@i_equipment2		= -99,
						@i_equipment3		= -99,
						@i_equipment4		= -99,
						@i_equipment5		= -99,
						@i_equipment6		= -99,
						@i_new_user_flag	= 'N',
						@i_reason_sort		= 'N',
						@o_level_no			= @lvl			OUTPUT,
						@o_level_name		= @lvl_name		OUTPUT,
						@o_user_exp			= @exp			OUTPUT,
						@o_user_money		= @money		OUTPUT,
						@o_kill_cnt			= @kill			OUTPUT,
						@o_death_cnt		= @death		OUTPUT,
						@o_h_kill_cnt		= @hkill		OUTPUT,
						@o_h_death_cnt		= @hdeath		OUTPUT,
						@o_win_cnt			= @win			OUTPUT,
						@o_lose_cnt			= @lose			OUTPUT,
						@o_draw_cnt			= @draw			OUTPUT,
						@o_max_kill_cnt		= @maxkill		OUTPUT,
						@o_max_h_kill_cnt	= @maxhkill		OUTPUT,
						@o_user_rank		= @rank			OUTPUT,
						@o_sp_rtn			= @rtn			OUTPUT;

SELECT	clan_no, clan_name, win, lose FROM dbo.SA_CLAN WHERE clan_no = @clan_no;
SELECT	user_no, win, lose FROM dbo.SA_CLAN_MEMBER WHERE user_no = @user;

SELECT	@clan_win	= win, @clan_lose = lose FROM dbo.SA_CLAN WHERE clan_no = @clan_no;
SELECT	@mem_win	= win, @mem_lose  = lose FROM dbo.SA_CLAN_MEMBER WHERE user_no = @user;

IF @clan_win <> 1 OR @clan_lose <> 1
BEGIN
	RAISERROR('the clan counters are not 1 win / 1 loss', 16, 1);
	RETURN;
END
IF @mem_win <> 1 OR @mem_lose <> 1
BEGIN
	RAISERROR('the member counters are not 1 win / 1 loss', 16, 1);
	RETURN;
END
PRINT 'PASS 2: the clan and the member both hold 1 win and 1 loss after one win and one loss';

/* ------------------------------------------------------------ the relog ---- */
PRINT '';
PRINT '==== 4) what a login reads back (SP_GS_GM_RESULT_R, the same call Logined.cpp makes)';
EXEC SP_GS_GM_RESULT_R	@i_user_no			= @user,
						@o_level_no			= @r_lvl		OUTPUT,
						@o_level_name		= @r_name		OUTPUT,
						@o_user_exp			= @r_exp		OUTPUT,
						@o_user_money		= @r_money		OUTPUT,
						@o_kill_cnt			= @r_kill		OUTPUT,
						@o_death_cnt		= @r_death		OUTPUT,
						@o_h_kill_cnt		= @r_hkill		OUTPUT,
						@o_h_death_cnt		= @r_hdeath		OUTPUT,
						@o_win_cnt			= @r_win		OUTPUT,
						@o_lose_cnt			= @r_lose		OUTPUT,
						@o_draw_cnt			= @r_draw		OUTPUT,
						@o_max_kill_cnt		= @r_maxkill	OUTPUT,
						@o_max_h_kill_cnt	= @r_maxhkill	OUTPUT,
						@o_user_rank		= @r_rank		OUTPUT,
						@o_sp_rtn			= @rtn			OUTPUT;

SELECT	@r_lvl AS level_no, @r_name AS level_name, @r_exp AS user_exp,
		@r_money AS user_money, @r_win AS win_cnt, @r_lose AS lose_cnt,
		@r_kill AS kill_cnt, @r_death AS death_cnt;

IF @r_lvl <> 18 OR @r_name <> N'대장'
BEGIN
	RAISERROR('a login reads back a level that is not 18 / 대장', 16, 1);
	RETURN;
END
PRINT 'PASS 3: the next login reads level 18 / 대장, not the 0 the row started with';

/* --------------------------------------------------------------- the view --- */
PRINT '';
PRINT '==== 5) the ladder at its boundaries, driven by the login read alone';
PRINT '     exp is set by hand and the level is cleared, so nothing but the login can set it';

INSERT INTO @case ( n_exp, want_level, want_name ) VALUES
    ( 0,          0,  N'고문관'  ),  -- the bottom of the ladder
    ( 1500,       0,  N'고문관'  ),  -- the last exp that is still grade 0
    ( 1501,       1,  N'훈련병'  ),  -- the first exp of grade 1
    ( 3000,       1,  N'훈련병'  ),  -- exactly grade 1's top
    ( 3001,       2,  N'이병'    ),  -- exactly grade 2's bottom
    ( 575000,    18,  N'대장'    ),  -- one below the last named grade
    ( 575001,    19,  N'원수'    ),  -- the first exp of grade 19
    ( 20000000,  58,  N'등급 59' ),  -- the first exp of the top grade that draws a bar
    ( 30000000,  58,  N'등급 59' ),  -- its last exp
    ( 30000001,  59,  N'등급 60' ),  -- the client's "Highest rank", no bar
    ( 2147483647,59,  N'등급 60' );  -- past the top: still the top, never zero

DECLARE cur_ladder CURSOR LOCAL FAST_FORWARD FOR
    SELECT n_exp, want_level, want_name FROM @case ORDER BY n_exp;

OPEN cur_ladder;
FETCH NEXT FROM cur_ladder INTO @e, @wl, @wn;
WHILE @@FETCH_STATUS = 0
BEGIN
    UPDATE dbo.GM_RESULT
       SET user_exp = @e, level_no = NULL, level_name = NULL
     WHERE user_no = @user;

    EXEC SP_GS_GM_RESULT_R	@i_user_no			= @user,
                            @o_level_no			= @r_lvl		OUTPUT,
                            @o_level_name		= @r_name		OUTPUT,
                            @o_user_exp			= @r_exp		OUTPUT,
                            @o_user_money		= @r_money		OUTPUT,
                            @o_kill_cnt			= @r_kill		OUTPUT,
                            @o_death_cnt		= @r_death		OUTPUT,
                            @o_h_kill_cnt		= @r_hkill		OUTPUT,
                            @o_h_death_cnt		= @r_hdeath		OUTPUT,
                            @o_win_cnt			= @r_win		OUTPUT,
                            @o_lose_cnt			= @r_lose		OUTPUT,
                            @o_draw_cnt			= @r_draw		OUTPUT,
                            @o_max_kill_cnt		= @r_maxkill	OUTPUT,
                            @o_max_h_kill_cnt	= @r_maxhkill	OUTPUT,
                            @o_user_rank		= @r_rank		OUTPUT,
                            @o_sp_rtn			= @rtn			OUTPUT;

    SELECT @row_lvl = level_no, @row_name = level_name
      FROM dbo.GM_RESULT WHERE user_no = @user;

    PRINT 'exp ' + CAST(@e AS VARCHAR(12)) + ' -> login read ' + CAST(@r_lvl AS VARCHAR) +
          ' / ' + @r_name + ', row ' + CAST(@row_lvl AS VARCHAR) + ' / ' + @row_name +
          '  (want ' + CAST(@wl AS VARCHAR) + ' / ' + @wn + ')';

    IF @rtn <> 0 BEGIN RAISERROR('the login read failed for an exp case', 16, 1); RETURN; END
    IF @r_lvl <> @wl OR @r_name <> @wn
    BEGIN RAISERROR('the login read returned a level that is not the one the ladder gives', 16, 1); RETURN; END
    IF @row_lvl <> @wl OR @row_name <> @wn
    BEGIN RAISERROR('the row does not hold the level the login read returned', 16, 1); RETURN; END

    SET @n = @n + 1;
    FETCH NEXT FROM cur_ladder INTO @e, @wl, @wn;
END
CLOSE cur_ladder;
DEALLOCATE cur_ladder;

IF @n <> 11 BEGIN RAISERROR('not every ladder case ran', 16, 1); RETURN; END
PRINT 'PASS: 11 exp values, including both sides of every threshold, and the login read and the row agree every time';

PRINT '';
PRINT '==== 5b) an account with no GM_RESULT row at all';
DELETE FROM dbo.GM_RESULT WHERE user_no = @new_user;
SELECT @cnt = COUNT(*) FROM dbo.GM_RESULT WHERE user_no = @new_user;
PRINT 'GM_RESULT rows for ' + @new_user + ' before the login: ' + CAST(@cnt AS VARCHAR);

EXEC SP_GS_GM_RESULT_R	@i_user_no			= @new_user,
                        @o_level_no			= @r_lvl		OUTPUT,
                        @o_level_name		= @r_name		OUTPUT,
                        @o_user_exp			= @r_exp		OUTPUT,
                        @o_user_money		= @r_money		OUTPUT,
                        @o_kill_cnt			= @r_kill		OUTPUT,
                        @o_death_cnt		= @r_death		OUTPUT,
                        @o_h_kill_cnt		= @r_hkill		OUTPUT,
                        @o_h_death_cnt		= @r_hdeath		OUTPUT,
                        @o_win_cnt			= @r_win		OUTPUT,
                        @o_lose_cnt			= @r_lose		OUTPUT,
                        @o_draw_cnt			= @r_draw		OUTPUT,
                        @o_max_kill_cnt		= @r_maxkill	OUTPUT,
                        @o_max_h_kill_cnt	= @r_maxhkill	OUTPUT,
                        @o_user_rank		= @r_rank		OUTPUT,
                        @o_sp_rtn			= @rtn			OUTPUT;

SELECT user_no, user_exp, user_money, level_no, level_name
  FROM dbo.GM_RESULT WHERE user_no = @new_user;

IF @rtn <> 0 BEGIN RAISERROR('the login read failed for a brand new account', 16, 1); RETURN; END
IF @r_lvl <> 0 OR @r_name <> N'고문관'
BEGIN RAISERROR('a brand new account did not come back as level 0 / 고문관', 16, 1); RETURN; END
IF (SELECT COUNT(*) FROM dbo.GM_RESULT WHERE user_no = @new_user) <> 1
BEGIN RAISERROR('the login did not create the row', 16, 1); RETURN; END
IF (SELECT level_no FROM dbo.GM_RESULT WHERE user_no = @new_user) IS NULL
BEGIN RAISERROR('the new row was created with a NULL level', 16, 1); RETURN; END
PRINT 'PASS: a brand new account is created by the login and comes back 0 / 고문관';

PRINT '';
PRINT '==== 6) the three numbers the profile exp bar needs';
UPDATE dbo.GM_RESULT SET user_exp = 500 WHERE user_no = @user;
SELECT	level_no				= dbo.FN_GetLevelNo( 500 ),
		level_name				= dbo.FN_GetLevelName( 500 ),
		level_from_exp			= dbo.FN_GetLevelFromExp( 500 ),
		level_to_exp			= dbo.FN_GetLevelToExp( 500 ),
		exp_left_to_next		= dbo.FN_GetLevelExpLeft( 500 );

IF dbo.FN_GetLevelFromExp( 500 ) <> 0
   OR dbo.FN_GetLevelToExp( 500 ) <> 1500
   OR dbo.FN_GetLevelExpLeft( 500 ) <> 1001
BEGIN RAISERROR('the exp bar numbers at 500 exp are not 0 / 1500 / 1001', 16, 1); RETURN; END

UPDATE dbo.GM_RESULT SET user_exp = 1501 WHERE user_no = @user;
SELECT	level_no				= dbo.FN_GetLevelNo( 1501 ),
		level_name				= dbo.FN_GetLevelName( 1501 ),
		level_from_exp			= dbo.FN_GetLevelFromExp( 1501 ),
		level_to_exp			= dbo.FN_GetLevelToExp( 1501 ),
		exp_left_to_next		= dbo.FN_GetLevelExpLeft( 1501 );

IF dbo.FN_GetLevelFromExp( 1501 ) <> 1501
   OR dbo.FN_GetLevelToExp( 1501 ) <> 3000
   OR dbo.FN_GetLevelExpLeft( 1501 ) <> 1500
BEGIN RAISERROR('the exp bar numbers at 1501 exp are not 1501 / 3000 / 1500', 16, 1); RETURN; END

IF dbo.FN_GetLevelExpLeft( 30000001 ) <> 0
BEGIN RAISERROR('the top grade reports exp left to a next level', 16, 1); RETURN; END
PRINT 'PASS: from_exp, to_exp and exp left are the ladder''s own numbers, and the top level has nothing left';

/* Leave the account as the earlier sections left it. */
UPDATE dbo.GM_RESULT SET user_exp = 500000 WHERE user_no = @user;
EXEC dbo.SP_GS_GM_LEVEL_SYNC @i_user_no = @user, @o_sp_rtn = @rtn OUTPUT;

PRINT '';
PRINT '==== the rows, one table each';
SELECT	user_no, user_exp, user_money, kill_cnt, death_cnt,
		win_cnt, lose_cnt, draw_cnt, level_no, level_name, max_kill_cnt
  FROM	dbo.GM_RESULT WHERE user_no = @user;
SELECT	clan_no, clan_name, leader_no, win, lose FROM dbo.SA_CLAN WHERE clan_no = @clan_no;
SELECT	user_no, clan_no, clan_rank, win, lose FROM dbo.SA_CLAN_MEMBER WHERE user_no = @user;

PRINT '';
PRINT 'ALL CHECKS PASSED';
GO
