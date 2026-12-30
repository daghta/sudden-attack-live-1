/* ---------------------------------------------------------------------------
   15_salogdb_serverstatus_log.sql

   SALOGDB's server status log. The procedure text is RECOVERED from the
   database file that ships with this project, not written by hand.

   Source: lowdb_2007_database_files.zip -> lowdb_data/SALOGDB_Data0_Data.MDF,
   the same file sql/12 was read from. The object in that file is
   SP_GM_ServerStatus_Log_C; sql/13 calls SALOGDB.dbo.SP_GM_SERVERSTATUS_LOG_C,
   which is the same name under the database's case-insensitive collation.

   LOW_DB.dbo.SP_GS_GM_ServerStatus_U calls it whenever the server reports its
   connection count, once at startup and then every two minutes:

       EXEC SALOGDB.dbo.SP_GM_SERVERSTATUS_LOG_C @i_ServerID, 'C', @i_UserNum,
                                                 NULL, NULL, NULL

   which lands on the recovered signature as @i_ServerID, @i_log_sort,
   @i_user_count, @i_pv_count, @i_uv_count, @o_sp_rtn. Without it the server
   writes "Could not find stored procedure" to Event.txt and records nothing.

   HOW THE TEXT WAS RECOVERED. Three copies of the module text sit in the MDF
   at offsets 1123753, 1230249 and 1836875. They were read out and voted
   character by character over the part they share; the longest copy supplies
   the rest. The vote fixed positions where single copies were wrong:
   GM_ServerSuatus_LOG -> GM_ServerStatus_LOG and SEMECT -> SELECT. Two
   corruptions survived the vote and were repaired by hand, because no valid
   T-SQL is possible otherwise: CHAQ(4) -> CHAR(4) and SELECT!@v_seq_no ->
   SELECT @v_seq_no. Nothing else was altered.

   The table the body writes, GM_ServerStatus_LOG, is the one it names; the
   columns are taken from its own INSERT list.

   Run against SALOGDB, after 12_salogdb_procedures.sql (it calls FN_GetAutoNo).
   --------------------------------------------------------------------------- */
USE SALOGDB
GO

IF OBJECT_ID(N'dbo.GM_ServerStatus_LOG', N'U') IS NULL
CREATE TABLE dbo.GM_ServerStatus_LOG(
    seq_no      CHAR(10)    NOT NULL CONSTRAINT PK_GM_ServerStatus_LOG PRIMARY KEY,
    ServerID    CHAR(4)     NULL,
    log_sort    CHAR(1)     NULL,
    user_count  INT         NULL,
    pv_count    INT         NULL,
    uv_count    INT         NULL
)
GO

IF OBJECT_ID(N'dbo.SP_GM_ServerStatus_Log_C', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SP_GM_ServerStatus_Log_C
GO

CREATE PROCEDURE dbo.SP_GM_ServerStatus_Log_C
	@i_ServerID		CHAR(4)	,
	@i_log_sort		CHAR(1)	,
	@i_user_count	INT		,
	@i_pv_count		INT		,
	@i_uv_count		INT		,
	@o_sp_rtn		INT	OUT
AS

	DECLARE @v_seq_no 	CHAR(10)
	DECLARE @v_date 	DATETIME

BEGIN

	SELECT @o_sp_rtn = -1
	SELECT @v_date = GETDATE()
	SELECT @v_seq_no = 	RIGHT(CAST(DATEPART(yy, @v_date) AS VARCHAR), 2) + 
						dbo.FN_GetAutoNo(DATEPART(mm, @v_date), 2) +
						dbo.FN_GetAutoNo(DATEPART(dd, @v_date), 2) +
						dbo.FN_GetAutoNo(DATEPART(hh, @v_date), 2) +
						dbo.FN_GetAutoNo(DATEPART(mi, @v_date), 2) 

	INSERT INTO dbo.GM_ServerStatus_LOG 
	(
		seq_no		,
		ServerID	,
		log_sort	,
		user_count	,
		pv_count	,
		uv_count	
	)
	VALUES
	(
		@v_seq_no		,
		@i_ServerID		,
		@i_log_sort		,
		@i_user_count	,
		@i_pv_count		,
		@i_uv_count	
	)

	IF @@ERROR <> 0 BEGIN
		SELECT @o_sp_rtn = -2
		RETURN
	END

	SELECT @o_sp_rtn = 0

END
GO

IF OBJECT_ID(N'dbo.SP_GM_ServerStatus_Log_C', N'P') IS NULL
    RAISERROR('SP_GM_ServerStatus_Log_C was not created', 16, 1)
GO
