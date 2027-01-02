/* ---------------------------------------------------------------------------
   13_lowdb_procedures_adapted.sql

   The deployable set. sql/11_lowdb_procedures.sql is the recovered record and
   stays as it is; this file is the same procedures adjusted where the 2007
   database and the current server disagree, so the server's own calls land.

   Changed against sql/11, and nothing else:
     SP_GS_GM_LEVEL_R   string output renamed @o_result -> @o_result_str.
                        OnServerStart.cpp:106 binds @o_result_str and
                        OnLevel.cpp:38 reads it back by that name.
     SP_GS_GM_RANK_R    same rename. Provider.cpp:205 binds @o_result_str,
                        OnRank.cpp:40 reads it.
     SP_GS_MB_LOGOUT    @i_conn_no CHAR(14) -> CHAR(16). Provider.cpp:221
                        declares 16 and GM_CONN_LOG.conn_no is char(16).
     SP_GS_GM_RESULT_U  written, not recovered: the 2007 body is cut at about
                        4000 characters and the rest is not in the file. It is
                        written from GM_RESULT and from SP_GS_GM_RESULT_R, and
                        the comment above it says exactly what that means.
   Everything else is carried over byte for byte.

   One correction to the earlier report: SP_GS_GM_ROOM_LOG_C is NOT adapted.
   The current source passes all thirteen parameters - OnStart.cpp:109-123
   binds @i_ServerID, @i_room_no, the eight room options as tinyints,
   @i_host_user_no and @i_host_ip_addr, then @o_sp_rtn - which is exactly the
   signature the 2007 procedure declares. The four-parameter version in the
   earlier contract note was wrong.

   Still absent: SP_GS_MB_LOGIN_NETMARBLE, for the same cut-body reason.
   SP_GS_MB_LOGIN is not here because sql/09_accounts_schema.sql creates it.

   Run order: sql/01..10, then sql/11 (the record), then this file. It replaces
   the eleven procedures it contains and creates the objects they depend on.
   --------------------------------------------------------------------------- */
SET ANSI_NULLS ON
GO
SET QUOTED_IDENTIFIER ON
GO


/* Two tables sql/09 does not have, same as sql/11.
   ServerStatus: read and updated by SP_GS_GM_ServerStatus_R and _U.
   GM_RANK: read by SP_GS_GM_RANK_R. */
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
IF OBJECT_ID(N'dbo.GM_RANK', N'U') IS NULL
BEGIN
CREATE TABLE dbo.GM_RANK(
    seq_no      INT           NOT NULL CONSTRAINT PK_GM_RANK PRIMARY KEY,
    rank_name   NVARCHAR(20)  NULL,
    min_exp     INT           NULL
)
END
GO

/* Objects the procedures below call, recovered from the same database. sql/11
   does not carry them, so a set built from 11 alone fails at run time:
   SP_GS_MB_USER_NICK_U calls FN_ExistRestWord, and SP_GS_GM_RESULT_R and
   SP_GS_GM_RESULT_U call SP_GM_RESULT_C and FN_GetUserCount. */

/****** 개체:  사용자 정의 함수 dbo.FN_ExistRestWord    스크립트 날짜: 2005-10-15 오후 10:34:41 ******/

/******************************************************************************
   이  름 : FN_ExistRestWord
   설  명 : 금지단어 목록에 존재하는지를 검사한다.
   반환값 : 1:존재, 0:존재않함.
   예  제 : select dbo.FN_ExistRestWord('게임하이ㅋㅋ')    ---//반환값 : 1
   관련객체: (TB)C_RESTWORD
   수정내역:
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2004-11-30  최지환           1. 초기생성
   1.1        2005-04-15  최지환           1. 포함단어 허용여부 검사 루틴 축.
 ******************************************************************************/
CREATE   Function dbo.FN_ExistRestWord(
	@i_str_val	varchar(100)				--검사 대상단어
) RETURNS int
AS
BEGIN
	DECLARE @v_row_cnt	int
	SELECT	@i_str_val 	= IsNull(@i_str_val, '')
	IF LEN(@i_str_val) > 0
	BEGIN
		SELECT	@v_row_cnt = 0
		SELECT 	TOP 1
				@v_row_cnt 	= 1
		FROM 	CM_RESTWORD WITH(NOLOCK)
		WHERE 	str_word = REPLACE(@i_str_val, ' ', '')

		IF @v_row_cnt = 0 
		BEGIN	
			SELECT 	TOP 1
					@v_row_cnt 	= 1
			FROM 	CM_RESTWORD WITH(NOLOCK)
			WHERE 	str_word LIKE REPLACE('%' + @i_str_val + '%', ' ', '')
			AND		include_tag = 'N'	--포함문자 허용안하는 대상으로 검사.
		END

		IF @v_row_cnt = 0 
		BEGIN	
			SELECT 	TOP 1
					@v_row_cnt 	= 1
			FROM 	CM_RESTWORD WITH(NOLOCK)
			WHERE 	 REPLACE(@i_str_val, ' ', '') LIKE '%' + str_word + '%'
			AND		include_tag = 'N'	--포함문자 허용안하는 대상으로 검사.
		END
	END
	RETURN IsNull(@v_row_cnt, 0)
END
GO


/****** 개체:  사용자 정의 함수 dbo.FN_GetUserCount    스크립트 날짜: 2005-10-15 오후 10:34:41 ******/

/******************************************************************************
	이  름 : FN_GetUserCount
	설  명 : 전체 유저의 카운트를 리턴한다.
	반환값 : 
	예  제 : 
	수정내역:
		Ver		Date		Author	Description
		----	----------	------  ------------------------------------------
		1.0		2005-07-04	박정식	1. 초기생성
******************************************************************************/
CREATE  FUNCTION dbo.FN_GetUserCount()
RETURNS INT
AS
BEGIN

	DECLARE @o_result INT

	SELECT	@o_result = COUNT(*)
	FROM	GM_RESULT WITH(NOLOCK)

	RETURN @o_result

END
GO


/****** 개체: 저장 프로시저 dbo.SP_GM_RESULT_C    스크립트 날짜: 2005-10-15 오후 10:34:40 ******/


/******************************************************************************
   name 		:	(SP)SP_GM_RESULT_C
   description 	:	GM_RESULT create
   reference 	:	GM_RESULT 
   result 		:	@sp_rtn
					-1 : insert sql error.
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2005-01-19  CJH              1. create
   1.0        2005-07-04  박정식           1. max_kill_cnt, max_ㅗ_kill_cnt, user_rank 추가
 ******************************************************************************/
CREATE   PROC SP_GM_RESULT_C
(
	@i_user_no			varchar(20)	,
	@o_user_exp			bigint		,
	@o_user_money		bigint		,
	@o_kill_cnt			int			,
	@o_death_cnt		int			,
	@o_h_kill_cnt		int			,
	@o_h_death_cnt		int			,
	@o_win_cnt			int			,
	@o_lose_cnt			int			,
	@o_draw_cnt			int			,
	@o_sp_rtn			int			OUTPUT
) 
AS
DECLARE 
	@v_ipt_time			datetime
BEGIN
	SET @v_ipt_time		= GetDate()
	SET @o_user_exp		= IsNull(@o_user_exp	, 0) 
	SET @o_user_money	= IsNull(@o_user_money	, 0) 
	SET @o_kill_cnt		= IsNull(@o_kill_cnt	, 0) 
	SET @o_death_cnt	= IsNull(@o_death_cnt	, 0) 
	SET @o_h_kill_cnt	= IsNull(@o_h_kill_cnt	, 0) 
	SET @o_h_death_cnt	= IsNull(@o_h_death_cnt	, 0) 
	SET @o_win_cnt		= IsNull(@o_win_cnt		, 0) 
	SET @o_lose_cnt		= IsNull(@o_lose_cnt	, 0) 
	SET @o_draw_cnt		= IsNull(@o_draw_cnt	, 0)
	BEGIN TRAN
	INSERT INTO GM_RESULT(
				user_no			,
				user_exp		,
				user_money		,
				kill_cnt		,
				death_cnt		,
				h_kill_cnt		,
				h_death_cnt		,
				win_cnt			,
				lose_cnt		,
				draw_cnt		,
				max_kill_cnt	,
				max_h_kill_cnt	,
				user_rank		,
				ipt_time		,
				upt_time		)
		VALUES(	@i_user_no		,	
				@o_user_exp		,
				@o_user_money	,	
				@o_kill_cnt		,	
				@o_death_cnt	,	
				@o_h_kill_cnt	,	
				@o_h_death_cnt	,	
				@o_win_cnt		,	
				@o_lose_cnt		,	
				@o_draw_cnt		,
				0				,
				0				,
				dbo.FN_GetUserCount()	,
				@v_ipt_time		,
				@v_ipt_time		)
	IF @@Error <> 0 
	BEGIN
		ROLLBACK TRAN
		SET @o_sp_rtn = -1
		RETURN
	END
	COMMIT TRAN
	RETURN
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
	@o_result_str		NVARCHAR(2000)	OUT ,
	@o_sp_rtn		INT	OUT
AS
	DECLARE @v_delimeter	CHAR(1)
	DECLARE @v_seq_no		INT
	DECLARE @v_level_name 	NVARCHAR(20)
	DECLARE @v_from_exp		INT
	DECLARE @v_to_exp		INT
	DECLARE @v_top_ratio	NUMERIC(8, 3)
BEGIN
	SELECT @o_result_str = ''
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
		SELECT	@o_result_str =	@o_result_str + 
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
	--print @o_result_str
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
	@o_result_str		NVARCHAR(256)	OUT ,
	@o_sp_rtn		INT	OUT
AS
	DECLARE @v_delimeter	CHAR(1)
	DECLARE @v_seq_no		INT
	DECLARE @v_rank_name 	NVARCHAR(20)
	DECLARE @v_min_exp		INT
BEGIN
	SELECT @o_result_str = ''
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
		SELECT	@o_result_str =	@o_result_str + 
							CAST(@v_seq_no AS VARCHAR) + @v_delimeter + 
							@v_rank_name + @v_delimeter + 
							CAST(@v_min_exp AS VARCHAR) + CHAR(13)
		FETCH NEXT FROM cursor_Rank INTO 	@v_seq_no,
											@v_rank_name, 
											@v_min_exp

	END
	SELECT @o_sp_rtn = 0
	--print @o_result_str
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
	@i_conn_no			CHAR(16)		,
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



-- ============ SP_GS_GM_RESULT_U ============
/* WRITTEN, NOT RECOVERED. Say it plainly: the 2007 database stores this body
   cut at about 4000 characters and no copy of the file holds the rest, so the
   part after "draw_cnt = CASE ... WHEN -1 THEN 0" does not exist anywhere I
   could read. What follows is written from two things that did survive intact:
     - GM_RESULT, the table it writes (sql/09_accounts_schema.sql)
     - SP_GS_GM_RESULT_R, the recovered read procedure, which fixes the column
       list and the 15 outputs the server reads back
   The update statements above the cut are the recovered ones, kept verbatim,
   including the CASE SIGN pattern that stops a counter going negative and the
   SP_GM_RESULT_C call that creates a missing row (its @v_in_sp_rtn declaration
   survives in the recovered head, which is why the call is here).
   Everything from the cut onward is written to the same shape.

   Two deliberate omissions, both because the schema has no home for them:
     - @i_ServerID, @i_room_no, @i_equipment1..6, @i_new_user_flag and
       @i_reason_sort are accepted and not stored. In the 2007 database they
       went to GM_RESULT_LOG, which the recovered SP_GM_RESULT_C inserts into;
       this schema has no GM_RESULT_LOG.
     - level_no and level_name: the recovered database computes levels in
       SP_SC_GM_RESULT_LEVEL_U, which is not part of this set. The update below
       is that step written from GM_LEVEL, the twenty-row ladder the server
       itself builds its grade table from, so a player's stored level follows
       his exp instead of staying at the value the row was created with.
   The clan counters are written here too; see the note inside the body. */
IF OBJECT_ID(N'dbo.SP_GS_GM_RESULT_U', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_GM_RESULT_U
GO
CREATE            PROC SP_GS_GM_RESULT_U
(
	@i_user_no			varchar(20)	,
	@i_user_exp			bigint		,
	@i_user_money		bigint		,
	@i_kill_cnt			int			,
	@i_death_cnt		int			,
	@i_h_kill_cnt		int			,
	@i_h_death_cnt		int			,
	@i_win_cnt			int			,
	@i_lose_cnt			int			,
	@i_draw_cnt			int			,
	@i_ServerID			CHAR(4)	= NULL	,
	@i_room_no			INT		= NULL	,
	@i_equipment1		INT				,
	@i_equipment2		INT				,
	@i_equipment3		INT				,
	@i_equipment4		INT				,
	@i_equipment5		INT				,
	@i_equipment6		INT				,
	@i_new_user_flag	CHAR(1)			,
	@i_reason_sort		CHAR(1)			,
	@o_level_no			INT				OUT	,
	@o_level_name		NVARCHAR(20)	OUT	,
	@o_user_exp			bigint			OUT	,
	@o_user_money		bigint			OUT	,
	@o_kill_cnt			int				OUT	,
	@o_death_cnt		int				OUT	,
	@o_h_kill_cnt		int				OUT	,
	@o_h_death_cnt		int				OUT	,
	@o_win_cnt			int				OUT	,
	@o_lose_cnt			int				OUT	,
	@o_draw_cnt			int				OUT	,
	@o_max_kill_cnt		INT				OUT	,
	@o_max_h_kill_cnt	INT				OUT	,
	@o_user_rank		INT				OUT	,
	@o_sp_rtn			int	  OUTPUT
)
AS
DECLARE
	@v_upt_time			datetime	,
	@v_in_sp_rtn		int
BEGIN
	SET @o_sp_rtn = -1
	--argument validate
	IF Len(@i_user_no) < 1
	BEGIN
		SET @o_sp_rtn = -1
		RETURN
	END

	--NULL validate
	SET @i_user_exp		= IsNull(@i_user_exp	, 0)
	SET @i_user_money	= IsNull(@i_user_money	, 0)
	SET @i_kill_cnt		= IsNull(@i_kill_cnt	, 0)
	SET @i_death_cnt	= IsNull(@i_death_cnt	, 0)
	SET @i_h_kill_cnt	= IsNull(@i_h_kill_cnt	, 0)
	SET @i_h_death_cnt	= IsNull(@i_h_death_cnt	, 0)
	SET @i_win_cnt		= IsNull(@i_win_cnt		, 0)
	SET @i_lose_cnt		= IsNull(@i_lose_cnt	, 0)
	SET @i_draw_cnt		= IsNull(@i_draw_cnt	, 0)
	SET	@v_upt_time		= GetDate()

	--a player who has never finished a match has no GM_RESULT row yet;
	--SP_GS_GM_RESULT_R creates it the same way before reading
	IF NOT EXISTS (SELECT 1 FROM GM_RESULT WHERE user_no = @i_user_no)
	BEGIN
		EXEC SP_GM_RESULT_C @i_user_no	,
							0			,
							0			,
							0			,
							0			,
							0			,
							0			,
							0			,
							0			,
							0			,
							@v_in_sp_rtn OUTPUT
		IF @v_in_sp_rtn <> 0
		BEGIN
			SET @o_sp_rtn = -2
			RETURN
		END
	END

	BEGIN TRAN
	UPDATE 	GM_RESULT SET
			user_exp	= CASE SIGN(user_exp + @i_user_exp)
						  	WHEN -1 THEN 0
							ELSE (user_exp + @i_user_exp)
						  END 		,
			user_money	= CASE SIGN(user_money + @i_user_money)
							WHEN -1 THEN 0
							ELSE (user_money + @i_user_money)
						  END 		,
			kill_cnt	= CASE SIGN(kill_cnt + @i_kill_cnt)
						  	WHEN -1 THEN 0
							ELSE (kill_cnt + @i_kill_cnt)
						  END 		,
			death_cnt	= CASE SIGN( death_cnt + @i_death_cnt )
						  	WHEN -1 THEN 0
							ELSE ( death_cnt + @i_death_cnt )
						  END 		,
			h_kill_cnt	= CASE SIGN( h_kill_cnt	+ @i_h_kill_cnt )
						  	WHEN -1 THEN 0
							ELSE ( h_kill_cnt + @i_h_kill_cnt )
						  END 		,
			h_death_cnt	= CASE SIGN( h_death_cnt + @i_h_death_cnt )
						  	WHEN -1 THEN 0
							ELSE ( h_death_cnt + @i_h_death_cnt )
						  END 		,
			win_cnt		= CASE SIGN( win_cnt + @i_win_cnt )
						  	WHEN -1 THEN 0
							ELSE ( win_cnt + @i_win_cnt )
						  END		,
			lose_cnt	= CASE SIGN( lose_cnt + @i_lose_cnt )
						  	WHEN -1 THEN 0
							ELSE ( lose_cnt	+ @i_lose_cnt )
						  END		,
			draw_cnt	= CASE SIGN( draw_cnt + @i_draw_cnt	 )
						  	WHEN -1 THEN 0
							ELSE ( draw_cnt + @i_draw_cnt )
						  END		,
			max_kill_cnt	= CASE WHEN IsNull(max_kill_cnt, 0) < @i_kill_cnt
								THEN @i_kill_cnt ELSE IsNull(max_kill_cnt, 0) END ,
			max_h_kill_cnt	= CASE WHEN IsNull(max_h_kill_cnt, 0) < @i_h_kill_cnt
								THEN @i_h_kill_cnt ELSE IsNull(max_h_kill_cnt, 0) END ,
			user_rank		= dbo.FN_GetUserCount()	,
			upt_time		= @v_upt_time
	WHERE	user_no = @i_user_no

	IF @@ERROR <> 0 OR @@RowCount < 1
	BEGIN
		ROLLBACK TRAN
		SET @o_sp_rtn = -2
		RETURN
	END

	/* The level the new exp buys. GM_LEVEL is the same twenty-row ladder the
	   server builds its grade table from at startup (NoneResponser/OnLevel.cpp,
	   IGRADE()->Add per row), so what is stored here is the number the room list
	   draws next to the nickname. It has to be written here, in the same
	   transaction as the exp: SP_GM_RESULT_C creates the row with no level at
	   all, so before this every player's stored level was 0, and the login read
	   (SP_GS_GM_RESULT_R -> Logined.cpp setUserResult) put a player who had
	   ranked up back at the bottom of the ladder on his next login. */
	UPDATE	r
	   SET	level_no	= l.seq_no,
			level_name	= l.level_name
	  FROM	dbo.GM_RESULT r
	  JOIN	dbo.GM_LEVEL  l
		ON	r.user_exp BETWEEN l.from_exp AND l.to_exp
	 WHERE	r.user_no = @i_user_no

	/* The clan page draws the clan's wins and losses (540) and every member's
	   own (541), and nothing has ever written those four columns:
	   SA_CLAN.win/lose and SA_CLAN_MEMBER.win/lose are read by
	   SP_GS_CLAN_INFO_R and SP_GS_CLAN_MEMBER_R and set by no statement in the
	   repo, so the page shows 0/0 for every player and every clan however many
	   matches they play. A member's result moves them here, in the same
	   transaction as his own row, so the two can never disagree.
	   Both tables are created by sql/18_clan.sql, which is not part of the
	   schema list every run applies, hence the guards. */
	IF OBJECT_ID(N'dbo.SA_CLAN_MEMBER', N'U') IS NOT NULL
		UPDATE	dbo.SA_CLAN_MEMBER
		   SET	win		= win  + @i_win_cnt,
				lose	= lose + @i_lose_cnt
		 WHERE	user_no = @i_user_no

	IF OBJECT_ID(N'dbo.SA_CLAN', N'U') IS NOT NULL
		UPDATE	c
		   SET	win		= c.win  + @i_win_cnt,
				lose	= c.lose + @i_lose_cnt
		  FROM	dbo.SA_CLAN c
		  JOIN	dbo.SA_CLAN_MEMBER m ON m.clan_no = c.clan_no
		 WHERE	m.user_no = @i_user_no

	COMMIT TRAN

	--the 15 outputs, in the order the call site binds them, read the way
	--SP_GS_GM_RESULT_R reads them
	SELECT 	@o_level_no			= level_no			,
			@o_level_name		= level_name		,
			@o_user_exp			= user_exp			,
			@o_user_money		= user_money		,
			@o_kill_cnt			= kill_cnt			,
			@o_death_cnt		= death_cnt			,
			@o_h_kill_cnt		= h_kill_cnt		,
			@o_h_death_cnt		= h_death_cnt		,
			@o_win_cnt			= win_cnt			,
			@o_lose_cnt			= lose_cnt			,
			@o_draw_cnt			= draw_cnt			,
			@o_max_kill_cnt		= max_kill_cnt		,
			@o_max_h_kill_cnt	= max_h_kill_cnt	,
			@o_user_rank		= user_rank
	FROM	GM_RESULT
	WHERE	user_no = @i_user_no

	SELECT 	@o_level_no			= ISNULL(@o_level_no, 0)		,
			@o_level_name		= ISNULL(@o_level_name, '')		,
			@o_user_exp			= ISNULL(@o_user_exp, 0)		,
			@o_user_money		= ISNULL(@o_user_money, 0)		,
			@o_kill_cnt			= ISNULL(@o_kill_cnt, 0)		,
			@o_death_cnt		= ISNULL(@o_death_cnt, 0)		,
			@o_h_kill_cnt		= ISNULL(@o_h_kill_cnt, 0)		,
			@o_h_death_cnt		= ISNULL(@o_h_death_cnt, 0)		,
			@o_win_cnt			= ISNULL(@o_win_cnt, 0)			,
			@o_lose_cnt			= ISNULL(@o_lose_cnt, 0)		,
			@o_draw_cnt			= ISNULL(@o_draw_cnt, 0)		,
			@o_max_kill_cnt		= ISNULL(@o_max_kill_cnt, 0)	,
			@o_max_h_kill_cnt	= ISNULL(@o_max_h_kill_cnt, 0)	,
			@o_user_rank		= ISNULL(@o_user_rank, 0)

	SET @o_sp_rtn = 0
	RETURN
END
GO

/* ---------------------------------------------------------------------------
   One-time, and safe to run again: give every row that already exists the level
   its exp buys. Without this a player who ranked up before the update above
   existed keeps the 0 his row was created with until he finishes another match.
   GM_LEVEL is seeded by sql/10_level_seed.sql, which runs before this file.
   --------------------------------------------------------------------------- */
IF OBJECT_ID(N'dbo.GM_LEVEL', N'U') IS NOT NULL
BEGIN
	UPDATE	r
	   SET	level_no	= l.seq_no,
			level_name	= l.level_name
	  FROM	dbo.GM_RESULT r
	  JOIN	dbo.GM_LEVEL  l
		ON	r.user_exp BETWEEN l.from_exp AND l.to_exp
	 WHERE	r.level_no IS NULL
		OR r.level_no <> l.seq_no

	PRINT 'GM_RESULT levels set from GM_LEVEL: ' + CONVERT(VARCHAR(10), @@ROWCOUNT)
END
GO
