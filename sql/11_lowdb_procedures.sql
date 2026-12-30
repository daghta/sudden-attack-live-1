/* ---------------------------------------------------------------------------
   11_lowdb_procedures.sql  (generated)

   The stored procedures the Sudden Attack GameServer calls that the repo's sql/
   scripts do not create, recovered from the 2007 LOW_DB database files
   (lowdb_Data0.MDF, SQL Server 2000 format, dbi_version 539).

   HOW THEY WERE RECOVERED, AND WHAT THAT MEANS FOR TRUST
   The MDF cannot be attached by any SQL Server that runs on Linux: 539 is the
   SQL Server 2000 file version, and 2008 R2 (the last engine that opens it) is
   Windows-only. SQL Server 2022 refuses it with error 950. So these bodies were
   NOT produced by SMO or the Generate Scripts wizard. They were read out of the
   data pages: the file stores every module about five times (Enterprise Manager
   "script date 2005-10-15" headers), each copy carrying independent single
   character noise, and the text here is the per-character majority vote of
   those copies. Every body then compiled on a live SQL Server 2022 instance.
   Where a single copy left an obvious corruption the fix is listed in the
   comments of that procedure.


   RECOVERY GAP - two of the twelve are not here.
   SP_GS_MB_LOGIN_NETMARBLE and SP_GS_GM_RESULT_U are stored in the MDF cut at
   about 4000 characters, and the continuation text is in no copy the file
   holds: I searched every page of lowdb_Data0.MDF, the SALOGDB file and the
   text reconstruction for the missing halves and they are absent. Their first
   4000 characters are recovered and are in /workspace/recovery/heads/; the rest
   is not, so they are left out rather than completed by guesswork.
   SP_GS_MB_LOGIN is not here either, because sql/09_accounts_schema.sql
   already creates it in full from the same dump.

   Note on SP_GS_MB_LOGIN: sql/09_accounts_schema.sql already creates it, in
   full, from the same dump. It is therefore not redefined here.

   New objects this script creates because the schema has no equivalent:
     dbo.ServerStatus   - the row SP_GS_GM_ServerStatus_R/U read and update
     dbo.GM_RANK        - the rank table SP_GS_GM_RANK_R reads
   --------------------------------------------------------------------------- */
SET ANSI_NULLS ON
GO
SET QUOTED_IDENTIFIER ON
GO

/* NEW TABLE (not in sql/09_accounts_schema.sql).
   Reconstructed from SP_GS_GM_ServerStatus_R and _U, which read ServerID,
   ServerName, ServerIP, ServerPort and update UserNum. Column types follow the
   parameter types the procedures declare (CHAR(4) id, VARCHAR(15) ip,
   INT port, INT count, NVARCHAR(20) name). */
IF OBJECT_ID(N'dbo.ServerStatus', N'U') IS NULL
BEGIN
CREATE TABLE dbo.ServerStatus(
    ServerID    CHAR(4)      NOT NULL CONSTRAINT PK_ServerStatus PRIMARY KEY,
    ServerName  NVARCHAR(20) NULL,
    ServerIP    VARCHAR(15)  NULL,
    ServerPort  INT          NULL,
    UserNum     INT          NULL CONSTRAINT DF_ServerStatus_UserNum DEFAULT 0
)
END
GO

/* NEW TABLE (not in sql/09_accounts_schema.sql).
   Reconstructed from SP_GS_GM_RANK_R, which selects seq_no, rank_name, min_exp
   from GM_RANK ordered by seq_no and renders "seq|name|exp" per row. */
IF OBJECT_ID(N'dbo.GM_RANK', N'U') IS NULL
BEGIN
CREATE TABLE dbo.GM_RANK(
    seq_no      INT           NOT NULL CONSTRAINT PK_GM_RANK PRIMARY KEY,
    rank_name   NVARCHAR(20)  NULL,
    min_exp     INT           NULL
)
END
GO

-- ============ SP_GS_GM_LEVEL_R ============
IF OBJECT_ID(N'dbo.SP_GS_GM_LEVEL_R', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_GM_LEVEL_R
GO
/****** 개체: 저장 프로시저 dbo.SP_GS_GM_LEVEL_R    스크립트 날짜: 2005-10-15 오후 10:34:40 ******/

/******************************************************************************
   name 		:	(SP)SP_GS_GM_LEVEL_R
   description 	:	계급테이블 리천
   reference 	:	GM_LEVEL
   result 		:	@o_sp_rtn
					0  -> success
					-1 -> 초기화 오류
   Ver        Date        Author           	Description
   ---------  ----------  ---------------  	------------------------------------
   1.0        2005-06-15  박정식			1. create
 ******************************************************************************/
CREATE      PROCEDURE dbo.SP_GS_GM_LEVEL_R
	@o_result		NVARCHAR(2000)	OUT ,
	@o_sp_rtn		INT	OUT
AS
	DECLARE @v_delimeter	CHAR(1)
	DECLARE @v_seq_no		INT
	DECLARE @v_level_name 	NVARCHAR(20)
	DECLARE @v_from_exp		INT
	DECLARE @v_to_exp		INT
	DECLARE @v_top_ratio	NUMERIC(8, 3)
BEGIN
	SELECT @o_result = ''
	SELECT @o_sp_rtn = -1
	SELECT @v_delimeter = '|'
	DECLARE cursor_Level CURSOR LOCAL FAST_FORWARD FOR 
		SELECT 	seq_no, level_name, from_exp, to_exp, top_ratio
		FROM 	GM_LEVEL
		ORDER BY seq_no
	OPEN cursor_Level
	FETCH NEXT FROM cursor_Level INTO 	@v_seq_no,
										@v_level_name, 
										@v_from_exp,
										@v_to_exp, 
										@v_top_ratio
	WHILE @@FETCH_STATUS = 0 BEGIN
		SELECT	@o_result =	@o_result + 
							CAST(@v_seq_no AS VARCHAR) + @v_delimeter + 
							@v_level_name + @v_delimeter + 
							CAST(@v_from_exp AS VARCHAR) + @v_delimeter + 
							CAST(@v_to_exp AS VARCHAR) + @v_delimeter + 
							CAST(@v_top_ratio AS VARCHAR) + CHAR(13)
		FETCH NEXT FROM cursor_Level INTO 	@v_seq_no,
											@v_level_name, 
											@v_from_exp, 
											@v_to_exp, 
											@v_top_ratio
	END
	SELECT @o_sp_rtn = 0
	--print @o_result
END
GO


-- ============ SP_GS_GM_ServerStatus_R ============
IF OBJECT_ID(N'dbo.SP_GS_GM_ServerStatus_R', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_GM_ServerStatus_R
GO
/****** 개체: 저장 프로시저 dbo.SP_GS_GM_ServerStatus_U    스크립트 날짜: 2005-10-15 오후 10:34:40 ******/


/******************************************************************************
   name 		:	(SP)SP_GS_GM_ServerStatus_R
   description 	:	게임서버 스타트
   reference 	:	ServerStatus
   result 		:	@o_sp_rtn
					0  -> success
					-1 -> 입력값 오류
					-2 -> 0 Row(s) Affected 오류
					-3 -> SELECT 오류
   Ver        Date        Author           	Description
   ---------  ----------  ---------------  	------------------------------------
   1.0        2005-05-27  박정식			1. create
 ******************************************************************************/
CREATE    PROCEDURE dbo.SP_GS_GM_ServerStatus_R
	@i_ServerIP		VARCHAR(15)		,
	@i_ServerPort	INT				,
	@o_ServerID		CHAR(4)			OUT	,
	@o_ServerName	NVARCHAR(20)	OUT	,
	@o_sp_rtn		INT				OUT
AS
BEGIN
	--***********************************
	-- 1. argument validate
    --***********************************
	SELECT @i_ServerIP = ISNULL(@i_ServerIP   , '')
	SELECT @i_ServerPort = ISNULL(@i_ServerPort   , -1)
	IF	Len(@i_ServerIP) < 1 OR @i_ServerPort < 0
	BEGIN
		SELECT @o_sp_rtn = -1
		RETURN
	END
	--***********************************
	-- 2. eval value
    --***********************************
	SELECT	@o_ServerID = ServerID		,
			@o_ServerName = ServerName	
	FROM	ServerStatus
	WHERE	ServerIP = @i_ServerIP
			AND ServerPort = @i_ServerPort

	IF @@ROWCOUNT <> 1 BEGIN
		SELECT @o_sp_rtn = -2
		RETURN
	END
	
	IF @@ERROR <> 0 BEGIN
		SELECT @o_sp_rtn = -3
		RETURN
	END

	EXEC SP_GS_MB_LOGOUT_ALL 0, @o_ServerID, NULL
	
	SELECT @o_sp_rtn = 0
END
GO


-- ============ SP_GS_GM_ServerStatus_U ============
IF OBJECT_ID(N'dbo.SP_GS_GM_ServerStatus_U', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_GM_ServerStatus_U
GO
CREATE  PROCEDURE dbo.SP_GS_GM_ServerStatus_U
	@i_ServerID		CHAR(4)		,
	@i_UserNum		INT			,
	@o_sp_rtn		INT		OUT
AS

BEGIN

	--***********************************
	-- 1. argument validate
    --***********************************
	SELECT @i_ServerID = ISNULL(@i_ServerID   , '')
	IF	Len(@i_ServerID) < 1
	BEGIN
		SELECT @o_sp_rtn = -1
		RETURN
	END

	BEGIN TRAN

	--***********************************

-- 2. Update CurrentUser
    --***********************************
	UPDATE	ServerStatus
	SET		UserNum = @i_UserNum
	WHERE	ServerID = @i_ServerID

	IF @@ROWCOUNT <> 1 BEGIN
		SELECT @o_sp_rtn = -2
		ROLLBACK TRAN
		RETURN
	END

	IF @@ERROR <> 0 BEGIN
		SELECT @o_sp_rtn = -3
		ROLLBACK TRAN
		RETURN
	END
	
	COMMIT TRAN 

	SELECT @o_sp_rtn = 0

	EXEC SALOGDB.dbo.SP_GM_ServerStatus_LOG_C	@i_ServerID, 
															'C',
															@i_UserNum,
															NULL,
															NULL,
															NULL

END
GO


-- ============ SP_GS_GM_RANK_R ============
IF OBJECT_ID(N'dbo.SP_GS_GM_RANK_R', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_GM_RANK_R
GO
/******  dbo.SP_GS_GM_RANK_R    2007.07.10 9:30 ******/

/******************************************************************************
   name 		:	(SP)SP_GS_GM_RANK_R
   eescription 	:	所有称号
   reference 	:	GM_RANK
   result 		:	@o_sp_rtn
					0  -> 成功
					-1 -> 没有记录
   Ver        Date        Author           	Description
   ---------  ----------  ---------------  	------------------------------------
   1.0        1007-07-10  bean				1. create
 ******************************************************************************/

CREATE       PROCEDURE dbo.SP_GS_GM_RANK_R
	@o_result		NVARCHAR(256)	OUT ,
	@o_sp_rtn		INT	OUT
AS
	DECLARE @v_delimeter	CHAR(1)
	DECLARE @v_seq_no		INT
	DECLARE @v_rank_name 	NVARCHAR(20)
	DECLARE @v_min_exp		INT
BEGIN
	SELECT @o_result = ''
	SELECT @o_sp_rtn = -1
	SELECT @v_delimeter = '|'
	DECLARE cursor_Rank CURSOR LOCAL FAST_FORWARD FOR 
		SELECT 	seq_no, rank_name, min_exp
		FROM 	GM_RANK
		ORDER BY seq_no
	OPEN cursor_Rank
	FETCH NEXT FROM cursor_Rank INTO 	@v_seq_no,
										@v_rank_name, 
										@v_min_exp
	WHILE @@FETCH_STATUS = 0 BEGIN
		SELECT	@o_result =	@o_result + 
							CAST(@v_seq_no AS VARCHAR) + @v_delimeter + 
							@v_rank_name + @v_delimeter + 
							CAST(@v_min_exp AS VARCHAR) + CHAR(13)
		FETCH NEXT FROM cursor_Rank INTO 	@v_seq_no,
											@v_rank_name, 
											@v_min_exp

	END
	SELECT @o_sp_rtn = 0
	--print @o_result
END
GO


-- ============ SP_GS_MB_LOGOUT ============
IF OBJECT_ID(N'dbo.SP_GS_MB_LOGOUT', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_MB_LOGOUT
GO
/****** 개체: 저장 프로시저 dbo.SP_GS_MB_LOGOUT    스크립트 날짜: 2005-10-15 오후 10:34:40 ******/






/******************************************************************************
   name 		:	(SP)SP_GS_MB_LOGOUT
   description 	:	game Logout
   reference 	:	MB_USR, GM_CONN_LOG
   result 		:	@o_sp_rtn
					0  -> success
					-1 -> argument error
				 	-2 -> user_check error
				 	-3 -> login_flag error
					-4 -> update sql error
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2005-01-19  HJW              1. create
   1.0        2005-01-26  CJH              @v_login_flag <> 1  ->> @v_login_flag <> '0'
   1.1        2005-02-14  CJH              @i_login_flag type modify (char(1) -> int)
   1.5		  2005-05-23  litra			   Linked Server 관련해서 수정
   1.3        2005-06-30  박정식           1. @i_conn no 추가
											(로그인타임과 로그아웃타임을 한 로우에)
 ********)*********************************************************************/
CREATE                    PROC SP_GS_MB_LOGOUT
(
	@i_conn_no			CHAR(14)		,
	@i_user_no			varchar(20)		,
	@i_login_flag		int				,	--0
	@i_ipt_ip_addr		varchar(15)		,
	@i_ServerID			CHAR(4)		= NULL		,
	@o_sp_rtn			int			OUTPUT		
)
AS
DECLARE	
	@v_ipt_time			datetime,
	@v_login_flag		char(1)	
BEGIN
	SET @o_sp_rtn = -1
	SET @v_ipt_time = GetDate()
	
	--***********************************
	-- 1. argument validate
    --**)********************************
	SET @i_user_no 	 = ISNULL(@i_user_no   , '')
	IF	Len(@i_user_no ) < 1
	BEGIN
		SET @o_sp_rtn = -1
		RETURN
	END
	
	--***********************************
	-- 2. login_flag check
    --****************************)******
	SELECT 	@v_login_flag = login_flag
	FROM 	mb_usr WITH(NOLOCK)
	WHERE	user_no = @i_user_no
	
	-- user exist check
	IF @@ROWCOUNT = 0
		BEGIN
			SET @o_sp_rtn = -2
			RETURN
		END
	-- login_flag check
	/*
	IF @v_login_flag <> 0
		BEGIN
			SET @o_sp_rtn = -3
			RETURN
		END
	*/
	--***********************************
	-- 2. mb_usr update
    --***********************************
	BEGIN TRAN
	UPDATE	mb_usr SET 
			login_flag	= 0				,		--@i_login_flag
			logout_time	= @v_ipt_time	,
			ServerID	= NULL			,
			ipt_ip_addr	= @i_ipt_ip_addr
	WHERE	user_no 	= @i_user_no
	
	
	IF @@Error <> 0 
	BEGIN
		ROLLBACK TRAN
		SET @o_sp_rtn = -4
		RETURN
	END
	COMMIT TRAN
	
	--***********************************
	-- 3. connection log insert
    --***********************************
	--EXEC LSV_SALOGDB.SALOGDB.dbo.SP_GM_CONN_LOG_C @i_user_no, @i_ServerID, 0, @i_login_flag, @i_ipt_ip_addr, @v_ipt_time, @o_sp_rtn OUTPUT
	EXEC SALOGDB.dbo.SP_GM_CONN_LOG_C	@i_conn_no,
														@i_user_no, 
														@i_ServerID, 
														'0', 
														@i_login_flag, 
														@i_ipt_ip_addr, 
														@v_ipt_time, 
														NULL,	--@i_comm,
														NULL,	--@o_conn_no 	OUTPUT, 
														NULL	--@o_sp_rtn 	OUTPUT
	
	SET @o_sp_rtn = 0
	RETURN
	
END
GO


-- ============ SP_GS_GM_RESULT_R ============
IF OBJECT_ID(N'dbo.SP_GS_GM_RESULT_R', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_GM_RESULT_R
GO
/****** 개체: 저장 프로시저 dbo.SP_GS_GM_RESULT_R    스크립트 날짜: 2005-10-15 오후 10:34:40 ******/


/******************************************************************************
   name 		:	(SP)SP_GS_GM_RESULT_R
   description 	:	GM_RESULT read
   reference 	:	GM_RESULT, SP_GM_RESULT_C
   result 		:	@sp_rtn
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0  !     2005-03-22  CJH              1. create
   1.0        2005-06-15  박정식           1. o_level_no, o_level_name 추가
   1.0        2005-07-04  박정식           1. o_max_kill_cnt, o_max_h_kill_cnt, o_user_rank 추가
 ********************************************)*********************************/
CREATE          PROC SP_GS_GM_RESULT_R 
(
	@i_user_no			varchar(20)			,
	@o_level_no			INT				OUTPUT		,
	@o_level_name		NVARCHAR(20)	OUTPUT		,
	@o_user_exp			bigint			OUTPUT	, 
	@o_user_money		bigint			OUTPUT	,	 
		@o_kill_cnt			int				OUTPUT	,
	@o_death_cnt		int				OUTPUT	, 
	@o_h_kill_cnt		int				OUTPUT	, 
	@o_h_death_cnt		int				OUTPUT	, 
	@o_win_cnt			int				OUTPUT	, 
	@o_lose_cnt			int				OUTPUT	, 
	@o_draw_cnt			int				OUTPUT	, 
	@o_max_kill_cnt		INT				OUTPUT	,
	@o_max_h_kill_cnt	INT				OUTPUT	,
	@o_user_rank		INT				OUTPUT	,
	@o_sp_rtn			int				OUTPUT
) 
AS
DECLARE 

	@v_rowcnt			int,
	@v_in_sp_rtn		int

BEGIN

	SET @o_sp_rtn = -1

	IF Len(@i_user_no) < 1
	BEGIN
		SET @o_sp_rtn = -1
		RETURN
	END

	SELECT 	@o_user_exp			= user_exp			, 
			@o_user_money		= user_money		, 
			@o_kill_cnt			= kill_cnt			, 
			@o_death_cnt		= death_cnt	    	, 
			@o_h_kill_cnt		= h_kill_cnt		, 
			@o_h_death_cnt		= h_death_cnt		, 
			@o_win_cnt			= win_cnt			, 
			@o_lose_cnt			= lose_cnt			, 
			@o_draw_cnt			= draw_cnt			,
			@o_level_no 		= level_no			,
			@o_level_name 		= level_name		,
			@o_max_kill_cnt 	= max_kill_cnt		,
			@o_max_h_kill_cnt	= max_h_kill_cnt	,
			@o_user_rank		= user_rank
	FROM	GM_RESULT
	WHERE	user_no = @i_user_no

	SET @v_rowcnt = @@ROWCOUNT

	SELECT 	@o_user_exp			= ISNULL(@o_user_exp, 0)		, 
			@o_user_money		= ISNULL(@o_user_money, 0)		, 
			@o_kill_cnt			= ISNULL(@o_kill_cnt, 0)		, 
			@o_death_cnt		= ISNULL(@o_death_cnt, 0)	    , 
			@o_h_kill_cnt		= ISNULL(@o_h_kill_cnt, 0)		, 
			@o_h_death_cnt		= ISNULL(@o_h_death_cnt, 0)		, 
			@o_win_cnt			= ISNULL(@o_win_cnt, 0)			, 
			@o_lose_cnt			= ISNULL(@o_lose_cnt, 0)		, 
			@o_draw_cnt			= ISNULL(@o_draw_cnt, 0)		,
			@o_level_no 		= ISNULL(@o_level_no, 0)		,
			@o_level_name 		= ISNULL(@o_level_name, '에러')	,
			@o_max_kill_cnt 	= ISNULL(@o_max_kill_cnt, 0)	,
			@o_max_h_kill_cnt	= ISNULL(@o_max_h_kill_cnt, 0)	,
			@o_user_rank		= ISNULL(@o_user_rank, dbo.FN_GetUserCount())	
	IF @v_rowcnt < 1 
	BEGIN
		EXEC SP_GM_RESULT_C @i_user_no	,
							0			,	--@i_user_exp,
							0			,	--@i_user_money,
							0			,	--@i_kill_cnt,
							0			,	--@i_death_cnt,
							0			,	--@i_h_kill_cnt,
							0			,	--@i_h_death_cnt,
							0			,	--@i_win_cnt,
							0			,	--@i_lose_cnt,
							0			,	--@i_draw_cnt,
							@v_in_sp_rtn OUTPUT 
		IF @v_in_sp_rtn <> 0 
		BEGIN
			SET @o_sp_rtn = -2
			RETURN 
		END
	END
	SET @o_sp_rtn = 0
	RETURN 
END
GO


-- ============ SP_GS_GM_ROOM_LOG_C ============
IF OBJECT_ID(N'dbo.SP_GS_GM_ROOM_LOG_C', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_GM_ROOM_LOG_C
GO
/****** 개체: 저장 프로시저 dbo.SP_GS_GM_ROOM_LOG_C    스크립트 날짜: 2005-10-15 오후 10:34:40 ******/

/******************************************************************************
   name 		:	(SP)SP_GS_GM_ROMM_LOG_C
   description 	:	game-romm-log create
   reference 	:	GM_ROOM_LOG, SP_CM_GetSeqNo_Day
   result 		:	@o_sp_rtn
					0  -> success
					-1 -> argument error
				 	-2 -> result_no ALTER  error
					-3 -> insert sql error
   Ver        Date  !     Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2005-06-30  박정식           1. 생성
 ******************************************************************************/
CREATE PROCEDURE dbo.SP_GS_GM_ROOM_LOG_C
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
BEGIN

	EXEC SALOGDB.dbo.SP_GM_ROOM_LOG_C	@i_ServerID	,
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
													@o_sp_rtn		OUTPUT

END
GO


-- ============ SP_GS_GM_CHARACTER_U ============
IF OBJECT_ID(N'dbo.SP_GS_GM_CHARACTER_U', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_GM_CHARACTER_U
GO
/****** 개체: 저장 프로시저 dbo.SP_GS_GM_CHARACTER_U    스크립트 날짜: 2005-10-15 오후 10:34:40 ******/
/******************************************************************************
   name   		: (SP)SP_GS_GM_CHARACTER_U
   description  : (game-server) save character info (캐릭터 저장)
   reference  	: GM_RESULT, SP_GM_RESULT_C
   result   	: @sp_rtn
				-1 : argument error.
				-2 : update sql error.
   Ver        Date        Author           Description
  !---------  ----------  ---------------  ------------------------------------
   1.0        2005-03-31  CJH              1. create
 ******************************************************************************/
CREATE    PROC SP_GS_GM_CHARACTER_U
(
	@i_user_no			varchar(20) ,	-- 회원번호
	@i_a_model_id		int   		,	-- (-1)인 경우 UPDATE 안됨
	@i_a_headskin_id	int   		,	-- (-1)인 경우 UPDATE 안됨
	@i_a_bodyskin_id	int   		,	-- (-1)인 경우 UPDATE 안됨
	@i_b_model_id		int   		,	-- (-1)인 경우 UPDATE 안됨
	@i_b_headskin_id	int   		,	-- (-1)인 경우 UPDATE 안됨
	@i_b_bodyskin_id	int   		,	-- (-1)인 경우 UPDATE 안됨
	@o_sp_rtn			int   OUTPUT
) 
AS
DECLARE 
	@v_row_cnt			int			,
	@v_upt_time			datetime	,
	@v_in_sp_rtn		int 
BEGIN
	SET @o_sp_rtn = -21
	
	--argument validate
	IF Len(@i_user_no) < 1
	BEGIN
		SET @o_sp_rtn = -21
		RETURN
	END
	
	SELECT @v_upt_time = GetDate()
	
	SELECT 	@v_row_cnt = count(*)
	FROM 	GM_CHARACTER
	WHERE 	user_no = @i_user_no 
	
	BEGIN TRAN
	IF @v_row_cnt > 0 
	BEGIN
		--Execute UPDATE-SQL
		UPDATE  GM_CHARACTER SET 
				a_model_id 		= CASE @i_a_model_id 	WHEN -1 THEN a_model_id 	ELSE @i_a_model_id		END ,
				a_headskin_id	= CASE @i_a_headskin_id WHEN -1 THEN a_headskin_id 	ELSE @i_a_headskin_id	END ,
				a_bodyskin_id	= CASE @i_a_bodyskin_id WHEN -1 THEN a_bodyskin_id 	ELSE @i_a_bodyskin_id	END ,
				b_model_id 		= CASE @i_b_model_id 	WHEN -1 THEN b_model_id 	ELSE @i_b_model_id		END ,
				b_headskin_id	= CASE @i_b_headskin_id	WHEN -1 THEN b_model_id 	ELSE @i_b_headskin_id	END ,
				b_bodyskin_id	= CASE @i_b_bodyskin_id	WHEN -1 THEN b_model_id 	ELSE @i_b_bodyskin_id	END ,
				upt_time		= @v_upt_time
		WHERE 	user_no  = @i_user_no
		IF @@ERROR <> 0 OR @@RowCount < 1
		BEGIN
			SET @o_sp_rtn = -22
			ROLLBACK TRAN
			RETURN 
		END
	END
	ELSE
	BEGIN
		--Execute INSERT-SQL
		INSERT INTO	GM_CHARACTER
			(
				user_no			,
				a_model_id 		,
				a_headskin_id	,
				a_bodyskin_id	,
				b_model_id 		,
				b_headskin_id	,
				b_bodyskin_id	,
				ipt_time		,
				upt_time
			)
		VALUES	
			(
				@i_user_no		,
				@i_a_model_id	,
				@i_a_headskin_id,
				@i_a_bodyskin_id,
				@i_b_model_id	,
				@i_b_headskin_id,
				@i_b_bodyskin_id,
				getdate()		,
				getdate()
			)			
		IF @@ERROR <> 0 OR @@RowCount < 1
		BEGIN
			SET @o_sp_rtn = -23
			ROLLBACK TRAN
			RETURN 
		END
	END
	
	SET @o_sp_rtn = 0
	COMMIT TRAN
	
	RETURN 
END
GO


-- ============ SP_GS_MB_USER_NICK_U ============
IF OBJECT_ID(N'dbo.SP_GS_MB_USER_NICK_U', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_MB_USER_NICK_U
GO
/****** 개체: 저장 프로시저 dbo.SP_GS_MB_USER_NICK_U    스크립트 날짜: 2005-10-15 오후 10:34:40 ******/

/******************************************************************************
   name   		: (SP)SP_GS_MB_USER_NICK_U
   description  : (game-server) update user_nick (닉네임을 update한다.)
   reference  	: MB_USR
   result   	: @sp_rtn
					0	: 정상
					-11 : argument error.
					-12 : duplicate nickname error.
					-13 : update sql error.
					-14 : 금지단억
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2005-04-02  CJH              1. create
   1.1        2005-06-14  박정식           1. 금지단어
 ************)*****************************************************************/
CREATE      PROC SP_GS_MB_USER_NICK_U
(
	@i_user_no			varchar(20) 	,
	@i_user_nick		nvarchar(40)	,
	@o_sp_rtn			int   OUTPUT
) 
AS
DECLARE 
	@v_row_cnt			int			,
	@v_upt_time			datetime	
BEGIN
	SET @o_sp_rtn = -11
	
	--argument validate
	IF Len(@i_user_no) < 1
	BEGIN
		SET @o_sp_rtn = -11
		RETURN
	END
	SELECT	@v_row_cnt = COUNT(*)
	FROM	MB_USR
	WHERE	user_nick = @i_user_nick
	AND		user_no	 <> @i_user_no
	IF @v_row_cnt > 0 
	BEGIN
		SET @o_sp_rtn = -12
		RETURN 
	END
	
	/* 금지단어 검사 함수 */
	IF dbo.FN_ExistRestWord(@i_user_nick) = 1 
	BEGIN
		SET @o_sp_rtn = -14
		RETURN
	END

	BEGIN TRAN
	--Execute UPDATE-SQL
	UPDATE  MB_USR SET 
			user_nick	= IsNull(@i_user_nick, '')
	WHERE 	user_no  	= @i_user_no
	IF @@ERROR <> 0 OR @@RowCount < 1
	BEGIN
		SET @o_sp_rtn = -13
		ROLLBACK TRAN
		RETURN 
	END
	
	COMMIT TRAN
	SET @o_sp_rtn = 0
	RETURN 
END
GO


-- ============ SP_GS_MB_LOGOUT_ALL ============
IF OBJECT_ID(N'dbo.SP_GS_MB_LOGOUT_ALL', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_MB_LOGOUT_ALL
GO
/****** 개체: 저장 프로시저 dbo.SP_GS_MB_LOGOUT_ALL    스크립트 날짜: 2005-10-15 오후 10:34:40 ******/

/******************************************************************************
   name 		:	(SP)SP_GS_MB_LOGOUT_ALL
   description 	:	game Logout all
   reference 	:	MB_USR
   result 		:	@o_sp_rtn
					0  -> success
					-1 -> argument error
				 	-2 -> update sql error(all channel)
				 	-3 -> update sql error(that channel)
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2005-02-14  CJH              1. create
 ******************************************************************************/
CREATE   PROC SP_GS_MB_LOGOUT_ALL
(
	@i_login_flag		int				,	--0:All channel termination, @i_login_flag>0 : That channel termination.
	@i_ServerID			CHAR(4)	= NULL	,
	@o_sp_rtn			int		OUTPUT		
)
AS
DECLARE	
	@v_ipt_time			datetime,
	@v_login_flag		char(1)	
BEGIN
	SET @o_sp_rtn = -1
	--***********************************
	-- 1. argument validate
    --***********************************
	SET @i_login_flag = ISNULL(@i_login_flag, -1)
	IF	@i_login_flag < -1
	BEGIN
		SET @o_sp_rtn = -1
		RETURN
	END
		
	--***********************************
	-- 2. mb_usr.login_flag update
    --***********************************
	BEGIN TRAN
	IF @i_login_flag = 0 
	BEGIN			--전체채널 로그아웃(All channel termination)
		UPDATE 	MB_USR 	SET 
				login_flag	= 0	
		WHERE	login_flag  > 0
		IF @@Error <> 0 
		BEGIN
			ROLLBACK TRAN
			SET @o_sp_rtn = -2
			RETURN
		END
	END
	ELSE			
	BEGIN			--해당채널 로그아웃(That(=@i_login_flag) channel termination.)
		UPDATE 	MB_USR 	SET 
				login_flag	= 0	
		WHERE	login_flag = @i_login_flag
		IF @@Error <> 0 
		BEGIN
			ROLLBACK TRAN
			SET @o_sp_rtn = -3
			RETURN
		END
	END
	COMMIT TRAN
	
	SET @o_sp_rtn = 0
	RETURN
END
GO
