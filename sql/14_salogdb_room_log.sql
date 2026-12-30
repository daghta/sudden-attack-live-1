/* ---------------------------------------------------------------------------
   14_salogdb_room_log.sql

   The last piece of the room path. sql/11's SP_GS_GM_ROOM_LOG_C is a thin
   wrapper that calls SALOGDB.dbo.SP_GM_ROOM_LOG_C with all thirteen
   parameters, and sql/12 does not create that procedure or the table it
   writes to, so a rebuild from the repo stopped there at run time.

   Both objects here come from SALOGDB_Data0_Data.MDF, recovered the same way
   as sql/11 and sql/12: the pages were read and the copies the file holds were
   voted character by character. The procedure body is complete, not cut.

   GM_ROOM_LOG's own CREATE TABLE text did not survive in either file, so the
   column list and types are taken from the recovered procedure itself: the
   fourteen columns it INSERTs, each typed as the parameter that fills it
   (seq_no as CHAR(16), the length SP_GM_ROOM_LOG_C asks SP_CM_GetSeqNo_Day
   for). Say it plainly: the table is reconstructed from the procedure's use,
   not recovered as DDL.

   Run against the SALOGDB database, after sql/12, which creates CM_SEQ and
   the SP_CM_GetSeqNo_Day / SP_CM_GetSeqNo_CRU / FN_GetAutoNo / FN_ToStrDate2
   chain this procedure calls.
   --------------------------------------------------------------------------- */
USE SALOGDB
GO

/* Table SP_GM_ROOM_LOG_C writes to. Columns from its INSERT list. */
IF OBJECT_ID(N'dbo.GM_ROOM_LOG', N'U') IS NULL
CREATE TABLE dbo.GM_ROOM_LOG(
    seq_no              CHAR(16)      NOT NULL CONSTRAINT PK_GM_ROOM_LOG PRIMARY KEY,
    ServerID            CHAR(4)       NULL,
    room_no             INT           NULL,
    room_secret_flag    TINYINT       NULL,
    join_user_count     TINYINT       NULL,
    map_code            TINYINT       NULL,
    time_limit          TINYINT       NULL,
    kill_limit          TINYINT       NULL,
    round_limit         TINYINT       NULL,
    join_in_battle      TINYINT       NULL,
    team_balance        TINYINT       NULL,
    host_user_no        VARCHAR(14)   NULL,
    host_ip_addr        VARCHAR(15)   NULL,
    ipt_time            DATETIME      NULL
)
GO

-- ============ SP_GM_ROOM_LOG_C ============
IF OBJECT_ID(N'dbo.SP_GM_ROOM_LOG_C', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GM_ROOM_LOG_C
GO
/****** 개체: 저장 프로시저 dbo.SP_GM_ROOM_LOG_C    스크립트 날짜: 2005-10-15 오후 10:36:51 ******/


/******************************************************************************
   name 		:	(SP)SP_GM_ROOM_LOG_C
   description 	:	game-romm-log create
   reference 	:	GM_ROOM_LOG, SP_CM_GetSeqNo_Day
   result 		:	@o_sp_rtn
					0  -> success
					-1 -> argument error
				 	-2 -> result_no ALTER  error
					-3 -> insert sql error
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2005-06-30  박정식           1. 생성
 ******************************************************************************/
CREATE PROCEDURE dbo.SP_GM_ROOM_LOG_C
	@i_ServerID			CHAR(4)		,
	@i_room_no			INT			,
	@i_room_secret_flag	TINYINT		,
	@i_join_user_count	TINYINT		,
	@i_map_code			TINYINT		,
	@i_time_limit		TINYINT		,
	@i_kill_limit		TINYINT		,
	@i_round_limit		TINYINT		,
	@i_join_in_battle	TINYINT		,
	@i_team_balance		TINYINT		,
	@i_host_user_no		VARCHAR(14)	,
	@i_host_ip_addr		VARCHAR(15)	,
	@o_sp_rtn			INT		OUTPUT
AS

	DECLARE @v_seq_no		CHAR(16)
	DECLARE @v_in_sp_rtn	INT
	DECLARE @v_ipt_time		DATETIME

BEGIN

	SELECT @v_ipt_time = GETDATE()

	-- argument validate
	IF LEN(@i_ServerID) = 0 OR @i_ServerID IS NULL
		OR LEN(@i_room_no) = 0 OR @i_room_no IS NULL BEGIN
		SELECT @o_sp_rtn = -1
		RETURN
	END

	-- seq_no Create
	EXEC SP_CM_GetSeqNo_Day	'GM_ROOM_LOG', 
							@v_ipt_time, 
							16, 
							@v_seq_no OUTPUT, 
							@v_in_sp_rtn OUTPUT
	IF @v_in_sp_rtn <> 0 OR @@ERROR <> 0 BEGIN
		SELECT @o_sp_rtn = -2
		RETURN
	END

	-- INSERT
	BEGIN TRAN

	INSERT INTO GM_ROOM_LOG
	(
		seq_no				,
		ServerID			,
		room_no				,
		room_secret_flag	,
		join_user_count		,
		map_code			,
		time_limit			,
		kill_limit			,
		round_limit			,
		join_in_battle		,
		team_balance		,
		host_user_no		,
		host_ip_addr		,
		ipt_time
	)
	VALUES
	(
		@v_seq_no			,
		@i_ServerID			,
		@i_room_no			,
		@i_room_secret_flag	,
		@i_join_user_count	,
		@i_map_code			,
		@i_time_limit		,
		@i_kill_limit		,
		@i_round_limit		,
		@i_join_in_battle	,
		@i_team_balance		,
		@i_host_user_no		,
		@i_host_ip_addr		,
		@v_ipt_time
	)	

	IF @@ERROR <> 0 BEGIN
		ROLLBACK TRAN
		SELECT @o_sp_rtn = -3
		RETURN
	END

	COMMIT TRAN
	SELECT @o_sp_rtn = 0
END
GO
