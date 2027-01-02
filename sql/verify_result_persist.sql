/* ===========================================================================
   verify_result_persist.sql - the proof for the two writes added to
   SP_GS_GM_RESULT_U: the level that the new exp buys, and the clan's and the
   member's win/lose counters.

   This is not a schema script. It changes nothing a real account owns: it
   builds one throwaway player, drives the same procedure the match end calls,
   and reads the rows back. Every step prints what it saw, and the last block
   throws if any of it is not what the fix promises, so a run that does not
   work fails instead of printing a table nobody reads.

   Run after: sql/13_lowdb_procedures_adapted.sql and sql/18_clan.sql, in
   LOW_DB. See .github/workflows/db-persist.yml for the exact order.

   The numbers are from sql/10_level_seed.sql, the recovered GM_LEVEL:
     seq 9  소위   255001 .. 425000
     seq 10 중위   425001 .. 775000
   =========================================================================== */
SET NOCOUNT ON;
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
		@mem_lose	INT			= -99;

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

IF @lvl <> 9 OR @lvl_name <> N'소위'
BEGIN
	RAISERROR('after 300000 exp the level is not 9 / 소위', 16, 1);
	RETURN;
END
IF @exp <> 300000 OR @win <> 1
BEGIN
	RAISERROR('the exp or the win count did not land', 16, 1);
	RETURN;
END
IF (SELECT level_no FROM dbo.GM_RESULT WHERE user_no = @user) <> 9
BEGIN
	RAISERROR('the stored level_no is not 9', 16, 1);
	RETURN;
END
PRINT 'PASS 1: exp 300000 is stored, and so is the level it buys (9, 소위)';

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

IF @lvl <> 10 OR @lvl_name <> N'중위'
BEGIN
	RAISERROR('after 500000 exp the level is not 10 / 중위', 16, 1);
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
DECLARE	@r_lvl		INT			= -99,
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
		@r_rank		INT			= -99;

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

IF @r_lvl <> 10 OR @r_name <> N'중위'
BEGIN
	RAISERROR('a login reads back a level that is not 10 / 중위', 16, 1);
	RETURN;
END
PRINT 'PASS 3: the next login reads level 10 / 중위, not the 0 the row started with';

/* --------------------------------------------------------------- the view --- */
PRINT '';
PRINT '==== the rows, one table each';
SELECT	user_no, user_exp, user_money, kill_cnt, death_cnt,
		win_cnt, lose_cnt, draw_cnt, level_no, level_name, max_kill_cnt
  FROM	dbo.GM_RESULT WHERE user_no = @user;
SELECT	clan_no, clan_name, leader_no, win, lose FROM dbo.SA_CLAN WHERE clan_no = @clan_no;
SELECT	user_no, clan_no, clan_rank, win, lose FROM dbo.SA_CLAN_MEMBER WHERE user_no = @user;

PRINT '';
PRINT 'ALL THREE CHECKS PASSED';
GO
