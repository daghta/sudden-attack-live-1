/* ---------------------------------------------------------------------------
  16_mblogin_14params.sql

  SP_GS_MB_LOGIN, rebuilt to the signature this server build actually calls.

  Why this file exists
  --------------------
  The running server binds fourteen parameters for SP_GS_MB_LOGIN, in this
  order, at GameServer/Player/State/Login/Init.cpp:114-129:

    @i_user_no, @i_login_flag, @i_ipt_ip_addr, @i_ServerID, @i_comm,
    @o_user_nick, @o_a_model_id, @o_a_headskin_id, @o_a_bodyskin_id,
    @o_b_model_id, @o_b_headskin_id, @o_b_bodyskin_id, @o_conn_no, @o_sp_rtn

  sql/09_accounts_schema.sql creates a fifteen-parameter version taken from the
  4ever script dump, with a trailing @o_user_type int OUTPUT. SQL Server then
  answers the server's call with

    80040e10, Procedure or function 'SP_GS_MB_LOGIN' expects parameter
    '@o_user_type', which was not supplied.

  and the login returns a reply with no account data in it.

  What the 2007 procedure says
  ----------------------------
  The 2007 LOW_DB stores SP_GS_MB_LOGIN in lowdb_Data0.MDF in five copies, at
  byte offsets 1059223, 1149335, 1722775, 1976727 and 1968539. All five agree
  on the same fourteen parameters, in the same order, with the same types and
  sizes as the call site above, and none of them has @o_user_type. So the 2007
  procedure is the one this server build calls, and the 4ever dump is the later
  revision.

  One reading note: the stored name of the first parameter comes back as
  "@i_user_mo" in four copies and "@i_urer_no" in the fifth. Both are byte
  damage; the call site and the 4ever dump both read "@i_user_no", which is the
  name used here.

  The body
  --------
  The 2007 stored body is cut off at 2832 characters, right after a comment
  banner, so it cannot be recovered whole from these files. The body below is
  therefore the 4ever dump's text with two changes and nothing else: the
  @o_user_type parameter is removed from the signature, and the two statements
  that only ever assigned it are removed. It is never read anywhere in the
  procedure, so no logic depends on it.
  --------------------------------------------------------------------------- */

IF OBJECT_ID(N'dbo.SP_GS_MB_LOGIN', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SP_GS_MB_LOGIN
GO
CREATE                 PROC [SP_GS_MB_LOGIN](
	@i_user_no			varchar(20)		,
	@i_login_flag		int				,
	@i_ipt_ip_addr		varchar(15)		,
	@i_ServerID			CHAR(4)			= NULL	,
	@i_comm				VARCHAR(600)	= NULL	,
	---Character_Info
	@o_user_nick		nvarchar(40)	OUTPUT 	,	-- nickname(닉네임)
	@o_a_model_id		int   			OUTPUT 	,	-- A Team Model ID
	@o_a_headskin_id	int   			OUTPUT 	,	-- A Team Head skin ID
	@o_a_bodyskin_id	int   			OUTPUT 	,	-- A Team Body skin ID
	@o_b_model_id		int   			OUTPUT 	,	-- B Team Model ID
	@o_b_headskin_id	int   			OUTPUT 	,	-- B Team Head skin ID
	@o_b_bodyskin_id	int   			OUTPUT 	,	-- B Team Body skin ID
	@o_conn_no			CHAR(16)		OUTPUT	,
	@o_sp_rtn			int			OUTPUT
)
AS
DECLARE	
	@v_ipt_time			datetime,
	@v_login_flag		int	
BEGIN
	SELECT @o_sp_rtn = -1
	SELECT @o_a_model_id 	= -1
	SELECT @o_a_headskin_id = -1
	SELECT @o_a_bodyskin_id = -1
	SELECT @o_b_model_id 	= -1
	SELECT @o_b_headskin_id = -1
	SELECT @o_b_bodyskin_id = -1
	SET @v_ipt_time = GetDate()
	
	--***********************************
	-- 1. argument validate
    --***********************************
	SET @i_user_no 	 = ISNULL(@i_user_no   , '')
	IF	Len(@i_user_no ) < 1
	BEGIN
		SET @o_sp_rtn = -1
		RETURN
	END
	
	--***********************************
	-- 2. login_flag check
    --***********************************
	SELECT 	@v_login_flag	= login_flag	,
			@o_user_nick	= user_nick		,
	FROM	mb_usr WITH(NOLOCK)
	WHERE 	user_no = @i_user_no

	-- user exist check
	IF @@ROWCOUNT = 0
		BEGIN
			SET @o_sp_rtn = -2
			PRINT 'mb_usr表中没有该角色' 
			RETURN
		END

	-- login_flag check
	IF @v_login_flag <> 0
		BEGIN
			SET @o_sp_rtn = 1
			PRINT '该角色已经在游戏中'
			RETURN
		END

	/*별명검사*/
	SET @o_user_nick = RTrim(@o_user_nick)
	SET @o_user_nick = IsNull(@o_user_nick, '')
	IF @o_user_nick IS NULL OR Len(@o_user_nick) < 1
	BEGIN
		SET @o_sp_rtn = 2
		RETURN
	END
	

	/*캐릭터정보 조회*/
	SELECT 	@o_a_model_id	 = a_model_id	, 
			@o_a_headskin_id = a_headskin_id,  
			@o_a_bodyskin_id = a_bodyskin_id,  
			@o_b_model_id	 = b_model_id	, 
			@o_b_headskin_id = b_headskin_id,  
			@o_b_bodyskin_id = b_bodyskin_id  
	FROM	GM_CHARACTER
	WHERE	user_no = @i_user_no

	SELECT @o_a_model_id 	= IsNull(@o_a_model_id 	 , -1)
	SELECT @o_a_headskin_id = IsNull(@o_a_headskin_id, -1)
	SELECT @o_a_bodyskin_id = IsNull(@o_a_bodyskin_id, -1)
	SELECT @o_b_model_id 	= IsNull(@o_b_model_id 	 , -1)
	SELECT @o_b_headskin_id = IsNull(@o_b_headskin_id, -1)
	SELECT @o_b_bodyskin_id = IsNull(@o_b_bodyskin_id, -1)

	IF @@RowCount < 1 OR @o_a_model_id = -1 OR @o_b_model_id =-1
	BEGIN
		SELECT @o_a_model_id 	= -1
		SELECT @o_a_headskin_id = -1
		SELECT @o_a_bodyskin_id = -1
		SELECT @o_b_model_id 	= -1
		SELECT @o_b_headskin_id = -1
		SELECT @o_b_bodyskin_id = -1
		SET @o_sp_rtn = -12
		SET @o_sp_rtn = 2
		PRINT 'GM_CHARACTER没有该角色内容'
		RETURN
	END

	--***********************************
	-- 2. mb_usr update
    --***********************************
	BEGIN TRAN
	UPDATE	mb_usr SET 
			login_flag	= @i_login_flag	,
			login_time	= @v_ipt_time	,
			ServerID	= @i_ServerID	,
			ipt_ip_addr	= @i_ipt_ip_addr
	WHERE 	user_no 	= @i_user_no
	
	IF @@Error <> 0 
	BEGIN
		ROLLBACK TRAN
		SET @o_sp_rtn = -4
		RETURN
	END
	COMMIT TRAN

	PRINT 'step3'	
	--***********************************
	-- 3. connection log insert
    --***********************************
	--EXEC LSV_SALOGDB.SALOGDB.dbo.SP_GM_CONN_LOG_C @i_user_no, @i_ServerID, '1', @i_login_flag, @i_ipt_ip_addr, @v_ipt_time, @o_sp_rtn OUTPUT
	EXEC SALOGDB.dbo.SP_GM_CONN_LOG_C	NULL,
														@i_user_no, 
														@i_ServerID, 
														'1', 
														@i_login_flag, 
														@i_ipt_ip_addr, 
														@v_ipt_time, 
														@i_comm,
														@o_conn_no 	OUTPUT, 
														@o_sp_rtn 	OUTPUT
	
	SET @o_sp_rtn = 0
PRINT 'step4'	
	RETURN
	
END







GO
