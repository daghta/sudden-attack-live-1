/* ---------------------------------------------------------------------------
   15_salogdb_serverstatus_log.sql

   Makes SALOGDB.dbo.SP_GM_SERVERSTATUS_LOG_C exist. LOW_DB's
   SP_GS_GM_ServerStatus_U calls it by three-part name whenever the server
   reports its connection count, which it does once at startup and then every
   two minutes:

       EXEC SALOGDB.dbo.SP_GM_SERVERSTATUS_LOG_C @i_ServerID, 'C', @i_UserNum,
                                                 NULL, NULL, NULL

   Without this procedure the server writes to Event.txt:
       Dev  [LOW_DB] Detail: 80040e14, Could not find stored procedure
            'SALOGDB.dbo.SP_GM_SERVERSTATUS_LOG_C'.
   and no server status row is ever recorded, while SP_GS_GM_ServerStatus_U
   itself still reports success to the server.

   WHERE THIS TEXT COMES FROM. Read this before trusting it as the original:
   - The signature is read off the call site in sql/13_lowdb_procedures_adapted.sql:
     six parameters, the second a one-letter sort code, the last three NULL.
   - The table and the body are modelled on SP_GM_CONN_LOG_C in
     sql/12_salogdb_procedures.sql, the same author's logging procedure for the
     login log: same sequence-number helper, same insert-then-update shape.
   - It is NOT the recovered original. sql/12's header says its procedures were
     read out of SALOGDB_Data0_Data.MDF page by page; this one was not among
     them, and no archive available here carries SQL: SA_NEW.7z holds no .sql,
     .bak or .mdf at all, and the KillerStefan package sits behind Cloudflare.
     If the real text turns up, replace this file with it.

   Run against SALOGDB, after 12_salogdb_procedures.sql.
   --------------------------------------------------------------------------- */
USE SALOGDB
GO

IF OBJECT_ID(N'dbo.GM_SERVERSTATUS_LOG', N'U') IS NULL
CREATE TABLE dbo.GM_SERVERSTATUS_LOG(
    log_no          CHAR(16)     NOT NULL CONSTRAINT PK_GM_SERVERSTATUS_LOG PRIMARY KEY,
    ServerID        CHAR(4)      NULL,
    conn_sort       VARCHAR(1)   NULL,
    UserNum         INT          NULL,
    ipt_time        DATETIME     NULL,
    upt_time        DATETIME     NULL
)
GO

IF OBJECT_ID(N'dbo.SP_GM_SERVERSTATUS_LOG_C', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SP_GM_SERVERSTATUS_LOG_C
GO

CREATE PROC dbo.SP_GM_SERVERSTATUS_LOG_C(
    @i_ServerID     CHAR(4)         = NULL,
    @i_conn_sort    VARCHAR(1)      = NULL,
    @i_UserNum      INT             = NULL,
    @i_etc1         VARCHAR(15)     = NULL,
    @i_etc2         VARCHAR(15)     = NULL,
    @i_etc3         VARCHAR(100)    = NULL
)
AS
DECLARE
    @v_log_no       CHAR(16),
    @v_in_sp_rtn    INT,
    @v_ipt_time     DATETIME
BEGIN
    SET @i_ServerID  = ISNULL(@i_ServerID, '')
    SET @i_conn_sort = ISNULL(@i_conn_sort, '')
    SET @v_ipt_time  = GETDATE()

    IF LEN(@i_ServerID) < 1 OR LEN(@i_conn_sort) < 1
        RETURN

    IF @i_conn_sort = 'C'
    BEGIN
        EXEC SP_CM_GetSeqNo_Day 'GM_SERVERSTATUS_LOG', @v_ipt_time, 12, @v_log_no OUTPUT, @v_in_sp_rtn OUTPUT

        IF @v_in_sp_rtn <> 0
            RETURN

        INSERT INTO GM_SERVERSTATUS_LOG (log_no, ServerID, conn_sort, UserNum, ipt_time)
        VALUES (@v_log_no, @i_ServerID, @i_conn_sort, @i_UserNum, @v_ipt_time)
    END
    ELSE
    BEGIN
        UPDATE GM_SERVERSTATUS_LOG
        SET    upt_time = @v_ipt_time,
               UserNum  = ISNULL(@i_UserNum, UserNum)
        WHERE  ServerID = @i_ServerID
    END
END
GO

IF OBJECT_ID(N'dbo.SP_GM_SERVERSTATUS_LOG_C', N'P') IS NULL
    RAISERROR('SP_GM_SERVERSTATUS_LOG_C was not created', 16, 1)
GO
