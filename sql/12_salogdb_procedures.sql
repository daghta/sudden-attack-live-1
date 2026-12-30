/* ---------------------------------------------------------------------------
   12_salogdb_procedures.sql

   LOW_DB's game procedures call across to SALOGDB by three-part name on the
   same instance (not a linked server):
       SP_GS_MB_LOGIN          -> SALOGDB.dbo.SP_GM_CONN_LOG_C
       SP_GS_MB_LOGOUT         -> SALOGDB.dbo.SP_GM_CONN_LOG_C
       SP_GS_GM_ROOM_LOG_C     -> SALOGDB.dbo.SP_GM_ROOM_LOG_C
       SP_GS_GM_ServerStatus_U -> SALOGDB.dbo.SP_GM_SERVERSTATUS_LOG_C

   Everything here was recovered from SALOGDB_Data0_Data.MDF the same way as
   sql/11: the pages were read and the copies the file holds were voted
   character by character. The tables are the ones the recovered procedures
   reference (GM_CONN_LOG columns come from the LOW_DB DDL of the same name;
   CM_SEQ needs tab_nm, reg_date, seq_no and upt_time, which SP_CM_GetSeqNo_CRU
   reads and updates).

   Run against the SALOGDB database. This file is what makes the login path
   work end to end, so it is not optional.
   --------------------------------------------------------------------------- */
USE SALOGDB
GO

/* Tables the recovered SALOGDB procedures need. */
IF OBJECT_ID(N'dbo.GM_CONN_LOG', N'U') IS NULL
CREATE TABLE dbo.GM_CONN_LOG(
    conn_no             CHAR(16)      NOT NULL CONSTRAINT PK_GM_CONN_LOG PRIMARY KEY,
    user_no             VARCHAR(14)   NULL,
    ServerID            CHAR(4)       NULL,
    conn_sort           CHAR(1)       NULL,
    login_flag          INT           NULL,
    conn_ip_addr        VARCHAR(15)   NULL,
    ipt_time            DATETIME      NULL,
    comm_cpu            VARCHAR(100)  NULL,
    comm_graphic_card   VARCHAR(100)  NULL,
    comm_os             VARCHAR(100)  NULL,
    comm_ram            VARCHAR(100)  NULL,
    comm_directx        VARCHAR(100)  NULL,
    comm_sound_card     VARCHAR(100)  NULL,
    upt_time            DATETIME      NULL
)
GO
IF OBJECT_ID(N'dbo.CM_SEQ', N'U') IS NULL
CREATE TABLE dbo.CM_SEQ(
    tab_nm      VARCHAR(50)  NOT NULL,
    reg_date    VARCHAR(8)   NOT NULL,
    seq_no      INT          NOT NULL,
    upt_time    DATETIME     NULL,
    CONSTRAINT PK_CM_SEQ PRIMARY KEY (tab_nm, reg_date)
)
GO

/****** 개체:  사용자 정의 함수 dbo.FN_GetAutoNo    스크립트 날짜: 2005-10-15 오후 10:36:52 ******/
/******************************************************************************
   이  름 : FN_GetAutoNo
   설  명 : 숫자를 원하는만큼의 문자열로 반환하다.
   반환값 : 
   예  제 : FN_GetAutoNo(1234,8)	---//반환값 : 00001234
   수정내역:
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2004-11-26  채성영           1. 초기생성
 ******************************************************************************/
CREATE FUNCTION dbo.FN_GetAutoNo( 
	@i_seq_no 		numeric		,
	@i_ncount 		tinyint
)
RETURNS varchar(30)
AS
BEGIN
	DECLARE @v_ipt_value varchar(30)
	SELECT @v_ipt_value = REPLACE(STR(@i_seq_no,@i_ncount),' ','0')
	RETURN @v_ipt_value
END
GO

/****** 개체:  사용자 정의 함수 dbo.FN_ToStrDate    스크립트 낢짜: 2005-10-15 오후 10:36:52 ******/
/******************************************************************************
   이  름 : FN_ToStrDate
   설  명 : 시간이 포함된 일자를 입력하면 일자만 반환한다.
   반환값 : 'YYYY-MM-DD'형식의 Varchar
   예  제 : select FN_ToStrDate(getdate())   "---//반환값 : '2004-10-10'
   수정내역:
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2004-11-22  최지환           1. 초기생성
 ******************************************************************************/
CREATE   Function dbo.FN_ToStrDate(
	@i_date datetime 	--일자.
) RETURNS varchar(10) 
AS
BEGIN
	RETURN CONVERT(VARCHAR(10), @i_date, 120)
END
GO

/****** 개체:  사용자 정의 함수 dbo.FN_ToStrDate2    스크립트 날짜: 2005-10-15 오후 10:36:52 ******/
/******************************************************************************
   이  름 : FN_ToStrDate2
   설  명 : 시간이 포함된 일자를 입력하면 일자만 반환한다.
   반환값 : 'YYYYMMDD'형식의 Varchar
   예  제 : select FN_ToStrDate2(getdate())    ---//반환값 : '20041010'
   수정내역:
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2004-11-22  최지환           1. 초기생성
 ******************************************************************************/
CREATE   Function dbo.FN_ToStrDate2(
	@i_date		datetime 	--일자.
) RETURNS varchar(10) 
AS
BEGIN
	RETURN REPLACE(dbo.FN_ToStrDate(@i_date), '-', '')
END
GO

/****** 개체:  사용자 정의 함수 dbo.FN_GetSplitText    스크립트 날짜: 2005-10-15 오후 10:36:52 ******/

/******************************************************************************
	이  름 : FN_GetSplitText
	설  명 : 주어진 문자열에서 해당 value를 추출한다.
	반환값 : 
	예  제 : 
	수정내역:
		Ver		Date		Author	Description
		----	----------	------  ------------------------------------------
		1.0		2005-07-01	박정식	1. 초기생성
******************************************************************************/
CREATE  FUNCTION dbo.FN_GetSplitText
(
	@i_string		VARCHAR(600)	,
	@i_key			VARCHAR(10)		,
	@i_splitter		VARCHAR(5)		,
	@i_default		VARCHAR(100)
)
RETURNS VARCHAR(100)
AS
BEGIN
	DECLARE @o_result 		VARCHAR(100)
	DECLARE @v_start_pos	INT
	DECLARE @v_tmp_str		VARCHAR(600)
	DECLARE @v_length		INT

	SELECT @i_string = @i_string + @i_splitter
	SELECT @v_start_pos = CHARINDEX(@i_key, @i_string) + LEN(@i_key) + 1
	SELECT @v_tmp_str = SUBSTRING(@i_string, @v_start_pos, 600)
	SELECT @v_length = CHARINDEX(@i_splitter, @v_tmp_str) - 1
	
	IF CHARINDEX(@i_key, @i_string) = 0 
		SELECT @o_result = @i_default
	ELSE
		SELECT @o_result = SUBSTRING(@i_string, @v_start_pos, @v_length)

	RETURN @o_result
END
GO

/****** 개체: 저장 프로시저 dbo.SP_CM_GetSeqNo_CRU    스크립트 날짜: 2005-10-15 오후 10:36:50 ******/



/******************************************************************************
   이  름 : SP_CM_GetSeqNo_CRU
   설  명 : 일련번호를 반환한다.
   반환값 : 	양수 : 반환될 신규 일련번호  
		-1: 테이블명 인자값 NULL 또는 ''
		-2: 등록일자 인자값 NULL
		-3: sql 실행오류
   예  제 : EXEC CM_GetSeqNo_CRU 'CS_QNA','20041124',@o_result OUTPUT
   수정내역:
   Ver        	Date        	Author           Descripuion
   ---------  ----------  ---------------  ------------------------------------
   1.0        2004-11-24  	채성영         	1. 초기생성
 ******************************************************************************/
CREATE   PROCEDURE SP_CM_GetSeqNo_CRU 
	@i_tab_nm 		varchar(20) 		,
	@i_reg_date 		char(8) 		,
	@o_result	 	decimal 	output	
AS
DECLARE @v_seq_no numeric			---일련번호
BEGIN
	
	---인자값 검사	
	IF @i_tab_nm IS Null BEGIN
		SELECT @o_Result = -1
		RETURN 
	END
	ELSE IF Len(@i_tab_nm) < 1 BEGIN
		SELECT @o_Result = -1
		RETURN 
	END
	IF @i_reg_date IS Null BEGIN
		SELECT @o_Result = -2
		RETURN -2
	END
	SELECT @i_tab_nm = UPPER(LTrim(RTrim(@i_tab_nm)))
	BEGIN TRANSACTION
	---해당 TABLE의 현재일자로 일련번호의 최대값 조회한다.
	SELECT @v_seq_no = MAX(SEQ_NO)
	  FROM CM_SEQ
	 WHERE tab_nm = @i_tab_nm
	   AND reg_date= @i_reg_date
	
	IF @v_seq_no IS Null BEGIN		---로우가 존재하지 않는 경우 일련번호 1로 등록
		SELECT @v_seq_no = 1
		INSERT INTO CM_SEQ
				  ( tab_nm		, reg_date	, seq_no	)
			VALUES(	@i_tab_nm		, @i_reg_date	, @v_seq_no	)
	END
	ELSE BEGIN						---로우가 존재하면 일련번호 증가
		SELECT @v_seq_no = @v_seq_no + 1
		UPDATE CM_SEQ SET 
			   seq_no	= @v_seq_no	,
			   upt_time	= getdate()
		 WHERE tab_nm	= @i_tab_nm
		   AND reg_date	= @i_reg_date
	END
	
	IF @@error <> 0 OR @@rowcount < 1 BEGIN
		ROLLBACK TRANSACTION
		SELECT @o_Result = -3
		RETURN 
	END 
	COMMIT TRANSACTION
	SELECT @o_Result = @v_seq_no
	RETURN @v_seq_no
END
GO

/****** 개체: 저장 프로시저 dbo.SP_CM_GetSeqNo_Day    스크립트 날짜: 2005-10-15 오후 10:36:50 ******/






/******************************************************************************
   이  름 : SP_CM_GetSeqNo_Day
   설  명 : 일단위로 생성하는 일련번호를 반환한다.
   			형식 : 등록일자(YYMMDD) + 일련번호[@i_num_len - 등록일자길이[6] ]
   사용예 : SP_CM_GetSeqNo_Day 'MB_LOGINLOG', getdate(), 12, @v_seq_no OUTPUT, @sp_rtn OUTPUT
			--@v_seq_no = '041126000001'
   관련객체 : (SP)CM_GetSeqNo_CQU, FN_GetAutoNo
   실행결과 : @o_sp_rtn
			   0 : 정상.
			  -1 : 인자 오류.
			  -2 : 최소길이(7이상-YYMMDD보다길어야함.)오류.
			  -3 : CM_GetSeqNo_CRU 실행 오류.
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2004-11-26  최지환           1. 초기생성
 ******************************************************************************/
CREATE   PROC SP_CM_GetSeqNo_Day (
	@i_tab_nm		varchar(50)			,	--테이블명
	@i_reg_date		datetime			,	--일자
	@i_num_len		int					,	--전체 일련번호 길이:지정한길이만큼의 일련번호 반환함.
	@o_seq_no		varchar(30)	OUTPUT	,	--생성한 일련번호.
	@o_sp_rtn		int			OUTPUT
) AS
DECLARE 
	@v_reg_date		varchar(8)	,
	@v_seq_no		numeric		,
	@v_front_len	int		
BEGIN
	SELECT @v_front_len = 6

		SELECT @i_tab_nm = ISNULL(@i_tab_nm, '')
	IF LEN(@i_tab_nm) < 1 OR @i_reg_date IS NULL 
	BEGIN
		SELECT @o_sp_rtn = -1
		RETURN @o_sp_rtn
	END

	IF @i_num_len <= @v_front_len
	BEGIN
		SELECT @o_sp_rtn = -2
		RETURN @o_sp_rtn		
	END

	--*****)*****************************
	-- 1. 일련번호 체번
    --***********************************
	SELECT @v_reg_date = dbo.FN_ToStrDate2(@i_reg_date)
	EXEC SP_CM_GetSeqNo_CRU @i_tab_nm, @v_reg_date, @v_seq_no OUTPUT
	IF @v_seq_no < 1
	BEGIN
		SELECT @o_sp_rtn = -3
		RETURN @o_sp_rtn
	END

	SELECT @o_seq_no = SubString(@v_reg_date, 3, @v_front_len) + dbo.FN_GetAutoNo(@v_seq_no, @i_num_len-@v_front_len)

	SELECT @o_sp_rtn = 0
	RETURN @o_sp_rtn
END
GO

/****** 개체: 저장 프로시저 dbo.SP_GM_CONN_LOG_C    스크립트 날짜: 2005-10-15 오후 10:36:51 ******/




/******************************************************************************
   name 		:	(SP)SP_GM_CONN_LOG_C
   description 	:	game-connection-log create
   reference 	:	GM_CONN_LOG
   result 		:	@o_sp_rtn
					0  -> success
					-1 -> insert error
					-2 -> update error
   Ver        Date        Author           Description
   ---------  ----------  ---------------  ------------------------------------
   1.0        2005-01-18  CJH              1. create
   1.1        2005-02-14  CJH              1. @i_login_flag type modify (char(1) -> int)
   1.2        2005-06-15  박정식           1. @i_SeruerID CHAR(4) 추가
   1.3        2005-06-30  박정식           1. @i_comm spec, @i_conn_no 추가
											(로그인타임과 로그아웃타임을 한 로우에)
 ******************************************************************************/
CREATE           PROC SP_GM_CONN_LOG_C(
	@i_conn_no				CHAR(16)	= NULL	,
	@i_user_no				varchar(20)		,
	@i_ServerID				CHAR(4)		= NULL	,
	@i_conn_sort			varchar(1)		,	
	@i_login_flag			int				,	
	@i_conn_ip_addr			varchar(15)		,
	@i_ipt_time				datetime		,	
	@i_comm					VARCHAR(600) 	= NULL	,
	@o_conn_no				CHAR(16)	OUTPUT,
	@o_sp_rtn				int			OUTPUT		
)
AS
	DECLARE	@v_in_sp_rtn	INT			

	DECLARE	@v_splitter				VARCHAR(4)
	DECLARE	@v_comm_cpu				VARCHAR(100)
	DECLARE	@v_comm_graphic_card	VARCHAR(100)
	DECLARE	@v_comm_os				VARCHAR(100)
	DECLARE	@v_comm_ram				VARCHAR(100)
	DECLARE	@v_comm_directx			VARCHAR(100)
	DECLARE	@v_comm_sound_card		VARCHAR(100)

	
BEGIN
	SET @o_sp_rtn = -1
	--***********************************
	-- 1. argument validate
    --******************************)****
	SET @i_user_no 	 = ISNULL(@i_user_no   , '')
	SET @i_conn_sort = ISNULL(@i_conn_sort , '')
	IF	Len(@i_user_no ) < 1 OR Len(@i_conn_sort) < 1
	BEGIN
		SET @o_sp_rtn = -1
		RETURN
	END

	BEGIN TRAN

	IF @i_conn_no IS NULL BEGIN
		--*******)***************************
		-- 2. conn_no create
	    --***********************************
		EXEC SP_CM_GetSeqNo_Day 'GM_CONN_LOG', @i_ipt_time, 12, @o_conn_no OUTPUT, @v_in_sp_rtn OUTPUT
		IF @v_in_sp_rtn <> 0
		BEGIN
			SELECT @o_sp_rtn = -2
			RETURN
		END

		SELECT @v_splitter = '|'	
		SELECT @v_comm_cpu			= dbo.FN_GetSplitText(@i_comm, 'cpu', @v_splitter, NULL)
		SELECT @v_comm_graphic_card	= dbo.FN_GetSplitText(@i_comm, 'graphic', @v_splitter, NULL)
		SELECT @v_comm_os			= dbo.FN_GetSplitText(@i_comm, 'os', @v_splitter, NULL)
		SELECT @v_comm_ram			= dbo.FN_GetSplitText(@i_comm, 'ram', @v_splitter, NULL)
		SELECT @v_comm_directx		= dbo.FN_GetSplitText(@i_comm, 'directx', @v_splitter, NULL)
		SELECT @v_comm_sound_card	= dbo.FN_GetSplitText(@i_comm, 'sound', @v_splitter, NULL)

		INSERT INTO GM_CONN_LOG
		(
			conn_no				,
			user_no				,
			ServerID			,
			conn_sort			,
			login_flag			,
			conn_ip_addr		,
			ipt_time			,
			comm_cpu			,
			comm_graphic_card	,
			comm_os				,
			comm_ram			,
			comm_directx		,
			comm_sound_card
		
		)
		VALUES 
		(
			@o_conn_no				,
			@i_user_no				,
			@i_ServerID				,
			@i_conn_sort			,
			@i_login_flag			,
			@i_conn_ip_addr			,
			@i_ipt_time				,
			@v_comm_cpu				,
			@v_comm_graphic_card	,
			@v_comm_os				,
			@v_comm_ram				,
			@v_comm_directx			,
			@v_comm_sound_card
		
		)

		IF @@Error <> 0 
		BEGIN
			ROLLBACK TRAN
			SET @o_sp_rtn = -1
			RETURN
		END

	END
	ELSE BEGIN

		UPDATE	GM_CONN_LOG
		SET		upt_time = @i_ipt_time	
		WHERE	conn_no = @i_conn_no
				AND user_no = @i_user_no
				AND ServerID = @i_ServerID
				AND conn_ip_addr = @i_conn_ip_addr

		IF @@Error <> 0 
		BEGIN
			ROLLBACK TRAN
			SET @o_sp_rtn = -2
			RETURN
		END

	END

	COMMIT TRAN
	SET @o_sp_rtn = 0
	RETURN
END
GO
