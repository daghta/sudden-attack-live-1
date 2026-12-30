/* ---------------------------------------------------------------------------
   17_mblogin_netmarble.sql

   The one procedure the server calls that this database did not have.

   Why it is here
     The server calls SP_GS_MB_LOGIN_NETMARBLE on the Netmarble login path:
       source/Server/GameServer/Player/State/Login/Init.cpp:341
         IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_MB_LOGIN_NETMARBLE" ) );
       and the same file binds the nineteen parameters in this order:
         @i_user_id (40), @i_user_no (12), @i_user_age, @i_user_name (20),
         @i_user_sex, @i_login_flag, @i_ipt_ip_addr (15), @i_ServerID (4),
         @i_comm (600), then the ten outputs @o_user_nick (40),
         the six model ids, @o_conn_no (16), @o_sp_rtn.
       Logining.cpp:115 names it again when it logs the DB result.
     sql/11 and sql/13 both record it as absent: the copy in the 2007 database
     file is cut at about 4000 characters, so its body could not be recovered
     from the MDF the way the others were.

   Where the body comes from
     daghta/sudden-attack, databases/schema.sql, the 2009 package dump
     (script header dated 2005-10-15). Copied byte for byte except for the one
     change listed below. This is the 2009 generation, which is what the server
     source in this repository is, so its signature is the one the call site
     expects.

   The one change
     The dump calls the connection log through a linked server that does not
     exist here:
       EXEC LSV_SALOGDB_TEST.TSALOGDB.dbo.SP_GM_CONN_LOG_C ...
     It now calls the local SALOGDB, the same way sql/13 adapted SP_GS_MB_LOGIN:
       EXEC SALOGDB.dbo.SP_GM_CONN_LOG_C NULL, @i_user_no, ...
     The first argument stays NULL because the Netmarble path has no conn_no to
     give: SP_GM_CONN_LOG_C generates one through SP_CM_GetSeqNo_Day when it is
     NULL, and returns it in @o_conn_no, which the server keeps for the logout.

   What it needs next to it
     MB_USR and GM_CHARACTER, both created by sql/09_accounts_schema.sql.
     SALOGDB.dbo.SP_GM_CONN_LOG_C and SP_CM_GetSeqNo_Day, created by sql/12.
     SP_MB_USR_C below, because a first Netmarble login creates the account row.

   Two things to know before running it
     - @i_user_sex is CHAR(1) in the procedure and the server binds an int
       (nSex). SQL Server converts it; a value outside 0..9 would fail.
     - The ROLLBACK TRAN after a failed SP_MB_USR_C is in the dump as it is.
       SP_MB_USR_C opens and closes its own transaction, so that ROLLBACK has
       no transaction of its own to roll back and would raise 3903. Left as
       found rather than quietly changed; the account-insert failure path is
       the only place it can be reached.

   Run order: with the other new files, after sql/09 and sql/12. It creates two
   objects and alters nothing that already exists.
   --------------------------------------------------------------------------- */
SET ANSI_NULLS ON
GO
SET QUOTED_IDENTIFIER ON
GO

-- ============ SP_MB_USR_C (dependency: the login creates the row) ============
IF OBJECT_ID(N'dbo.SP_MB_USR_C', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_MB_USR_C
GO
CREATE  PROC [SP_MB_USR_C](
	@i_user_no			varchar(20)		,
	@i_user_id			nvarchar(40)	,
	@i_user_name		NVARCHAR(20)	,
	@i_user_age			INT				,
	@i_user_pwd			nvarchar(20)	,	
	@i_user_nick		nvarchar(40)	,	
	@i_user_sex			char(1)			,
	@i_user_type		char(1)			,	
	@i_ipt_time			datetime		,	
	@i_ipt_ip_addr		varchar(15)		,	
	@o_sp_rtn			int			OUTPUT		
)
AS
BEGIN
	
	BEGIN TRAN
	INSERT INTO MB_USR(
			user_no			,
			user_id			,
			[user_name]		,
			[user_age]		,
			user_pwd		,
			user_nick		,
			user_sex		,
			user_type		,
			login_flag		,
			login_time		,
			logout_time		,
			ipt_time		,
			ipt_ip_addr		
		   )
	VALUES (
			@i_user_no		,
			@i_user_id		,
			@i_user_name	,
			@i_user_age		,
			@i_user_pwd		,
			@i_user_nick	,
			@i_user_sex		,
			@i_user_type	,
			0				,
			NULL			,
			NULL			,
			@i_ipt_time		,
			@i_ipt_ip_addr		 
		   )
	IF @@Error <> 0 
	BEGIN
		ROLLBACK TRAN
		SET @o_sp_rtn = -1
		RETURN
	END
	COMMIT TRAN
	SET @o_sp_rtn = 0
	RETURN
END




GO

-- ============ SP_GS_MB_LOGIN_NETMARBLE ============
IF OBJECT_ID(N'dbo.SP_GS_MB_LOGIN_NETMARBLE', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_MB_LOGIN_NETMARBLE
GO
CREATE           PROC [SP_GS_MB_LOGIN_NETMARBLE](
	@i_user_id			NVARCHAR(40)	,
	@i_user_no			varchar(20)		,
	@i_user_age			INT				,
	@i_user_name		NVARCHAR(20)	,
	@i_user_sex			CHAR(1)			,
	@i_login_flag		int				,
	@i_ipt_ip_addr		varchar(15)		,
	@i_ServerID			CHAR(4)			= NULL		,
	@i_comm				VARCHAR(600)	= NULL	,
	---Character_Info
	@o_user_nick		nvarchar(40)	OUTPUT ,	-- nickname(닉네임)
	@o_a_model_id		int   			OUTPUT ,	-- A Team Model ID
	@o_a_headskin_id	int   			OUTPUT ,	-- A Team Head skin ID
	@o_a_bodyskin_id	int   			OUTPUT ,	-- A Team Body skin ID
	@o_b_model_id		int   			OUTPUT ,	-- B Team Model ID
	@o_b_headskin_id	int   			OUTPUT ,	-- B Team Head skin ID
	@o_b_bodyskin_id	int   			OUTPUT ,	-- B Team Body skin ID
	@o_conn_no			CHAR(16)		OUTPUT	,
	@o_sp_rtn			int			OUTPUT		
)
AS
DECLARE	
	@v_count			INT,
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
	-- 1. 기존사용자인지 판단해서 아닐경우 생성
    --***********************************
	SELECT	@v_count = COUNT(*)
	FROM	MB_USR
	WHERE	user_no = @i_user_no
	IF @v_count = 0 BEGIN
		EXEC SP_MB_USR_C	@i_user_no		,
							@i_user_id		,
							@i_user_name	,
							@i_user_age		,
							NULL			,
							NULL			,
							@i_user_sex		,
							'0'				,
							@v_ipt_time		,
							@i_ipt_ip_addr	,
							@o_sp_rtn 	OUT
		
		IF @o_sp_rtn <> 0 BEGIN
			SELECT @o_sp_rtn = -5
			ROLLBACK TRAN
			RETURN
		END
	END
	
	--***********************************
	-- 2. login_flag check
    --***********************************
	SELECT 	@v_login_flag	= login_flag	,
			@o_user_nick	= user_nick
	FROM	mb_usr WITH(NOLOCK)
	WHERE 	user_no = @i_user_no
	
	-- user exist check
	IF @@ROWCOUNT = 0
		BEGIN
			SET @o_sp_rtn = -2
			RETURN
		END
	-- login_flag check
	
	IF @v_login_flag <> 0
		BEGIN
			SET @o_sp_rtn = 1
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
	
	--***********************************
	-- 3. connection log insert
    --***********************************
	EXEC SALOGDB.dbo.SP_GM_CONN_LOG_C	NULL,			-- @i_conn_no: NULL, the log procedure generates it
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
	RETURN
	
END





GO
