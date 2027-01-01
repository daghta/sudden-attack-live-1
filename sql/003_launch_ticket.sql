/* ---------------------------------------------------------------------------
   003_launch_ticket.sql

   The launch ticket: the one thing the launcher can present that a stranger
   cannot. Additive only - nothing here drops or alters an existing table.

   Life of a ticket:
     the login service mints it after a password check   SA_IssueLaunchTicket
     the launcher carries it to the game server          server/preauth
     the game server consumes it, once                   SA_ConsumeLaunchTicket

   It is stored as a SHA-256 of the ticket, never as the ticket, so a copy of
   this table does not let anybody log in.

   Every procedure here answers with a rowset, not with output parameters:
     rtn = 0    accepted, the other column carries the answer
     rtn < 0    refused, and the reason is in the log of the caller
   A rowset is what every database layer can read - the Node login service and
   the C++ game server both - without output-parameter quirks.
   --------------------------------------------------------------------------- */
SET ANSI_NULLS ON
GO
SET QUOTED_IDENTIFIER ON
GO

IF OBJECT_ID(N'dbo.SA_LAUNCH_TICKET', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.SA_LAUNCH_TICKET
    (
        ticket_id    BIGINT IDENTITY(1,1) NOT NULL CONSTRAINT PK_SA_LAUNCH_TICKET PRIMARY KEY,
        user_no      VARCHAR(20)   NOT NULL,
        token_hash   BINARY(32)    NOT NULL,
        created_at   DATETIME2(3)  NOT NULL CONSTRAINT DF_SA_LAUNCH_TICKET_created DEFAULT SYSUTCDATETIME(),
        expires_at   DATETIME2(3)  NOT NULL,
        consumed_at  DATETIME2(3)  NULL,
        consumed_ip  VARCHAR(45)   NULL,
        issued_ip    VARCHAR(45)   NULL
    );
END
GO

IF NOT EXISTS (SELECT 1 FROM sys.indexes WHERE name = 'UX_SA_LAUNCH_TICKET_hash' AND object_id = OBJECT_ID('dbo.SA_LAUNCH_TICKET'))
    CREATE UNIQUE INDEX UX_SA_LAUNCH_TICKET_hash ON dbo.SA_LAUNCH_TICKET (token_hash);
GO

IF NOT EXISTS (SELECT 1 FROM sys.indexes WHERE name = 'IX_SA_LAUNCH_TICKET_expiry' AND object_id = OBJECT_ID('dbo.SA_LAUNCH_TICKET'))
    CREATE INDEX IX_SA_LAUNCH_TICKET_expiry ON dbo.SA_LAUNCH_TICKET (expires_at) INCLUDE (consumed_at);
GO

-- ---------------------------------------------------------------------------
--  SA_IssueLaunchTicket
--  Called by the login service, once, after the password has been checked.
--  Returns the moment the ticket dies. It is deliberately short: the ticket
--  only has to survive the walk from the login response to the game connection.
--
--  rtn:  0 issued, expires_at is set
--       -1 bad input (no user number, or a token hash that is not 32 bytes)
-- ---------------------------------------------------------------------------
IF OBJECT_ID(N'dbo.SA_IssueLaunchTicket', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SA_IssueLaunchTicket;
GO
CREATE PROCEDURE dbo.SA_IssueLaunchTicket
    @i_user_no     VARCHAR(20),
    @i_token_hash  BINARY(32),
    @i_ttl_seconds INT = 180,
    @i_issued_ip   VARCHAR(45) = NULL
AS
BEGIN
    SET NOCOUNT ON;

    IF @i_user_no IS NULL OR LEN(LTRIM(RTRIM(@i_user_no))) = 0
    BEGIN
        SELECT -1 AS rtn, CAST(NULL AS DATETIME2(3)) AS expires_at;
        RETURN;
    END

    IF @i_token_hash IS NULL OR DATALENGTH(@i_token_hash) <> 32
    BEGIN
        SELECT -1 AS rtn, CAST(NULL AS DATETIME2(3)) AS expires_at;
        RETURN;
    END

    IF @i_ttl_seconds IS NULL OR @i_ttl_seconds < 30 OR @i_ttl_seconds > 3600
        SET @i_ttl_seconds = 180;

    -- housekeeping on the way past: a ticket that expired more than an hour ago
    -- is of no use to anybody, including us.
    DELETE FROM dbo.SA_LAUNCH_TICKET
     WHERE expires_at < DATEADD(HOUR, -1, SYSUTCDATETIME());

    DECLARE @expires_at DATETIME2(3) = DATEADD(SECOND, @i_ttl_seconds, SYSUTCDATETIME());

    INSERT INTO dbo.SA_LAUNCH_TICKET (user_no, token_hash, expires_at, issued_ip)
    VALUES (@i_user_no, @i_token_hash, @expires_at, @i_issued_ip);

    SELECT 0 AS rtn, @expires_at AS expires_at;
END
GO

-- ---------------------------------------------------------------------------
--  SA_ConsumeLaunchTicket
--  Called by the game server, once per preauth frame. One statement decides,
--  so two connections racing for the same ticket cannot both win.
--
--  rtn:  0 consumed, user_no is the player
--       -1 unknown or expired
--       -2 already used
--  The caller treats -1 and -2 the same towards the player. The difference is
--  only for the server's own log.
-- ---------------------------------------------------------------------------
IF OBJECT_ID(N'dbo.SA_ConsumeLaunchTicket', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SA_ConsumeLaunchTicket;
GO
CREATE PROCEDURE dbo.SA_ConsumeLaunchTicket
    @i_token_hash BINARY(32),
    @i_ip         VARCHAR(45) = NULL
AS
BEGIN
    SET NOCOUNT ON;

    IF @i_token_hash IS NULL OR DATALENGTH(@i_token_hash) <> 32
    BEGIN
        SELECT -1 AS rtn, CAST('' AS VARCHAR(20)) AS user_no;
        RETURN;
    END

    DECLARE @hit TABLE (user_no VARCHAR(20));

    UPDATE dbo.SA_LAUNCH_TICKET
       SET consumed_at = SYSUTCDATETIME(),
           consumed_ip = @i_ip
     OUTPUT inserted.user_no INTO @hit
     WHERE token_hash  = @i_token_hash
       AND consumed_at IS NULL
       AND expires_at  > SYSUTCDATETIME();

    IF EXISTS (SELECT 1 FROM @hit)
    BEGIN
        SELECT 0 AS rtn, user_no FROM @hit;
        RETURN;
    END

    IF EXISTS (SELECT 1 FROM dbo.SA_LAUNCH_TICKET WHERE token_hash = @i_token_hash)
        SELECT -2 AS rtn, CAST('' AS VARCHAR(20)) AS user_no;
    ELSE
        SELECT -1 AS rtn, CAST('' AS VARCHAR(20)) AS user_no;
END
GO

-- ---------------------------------------------------------------------------
--  SA_EnsureGameRow
--  The game reads MB_USR, GM_CHARACTER and GM_RESULT. An account that exists
--  in SA_USERS but has no game rows logs in and then has no character, so the
--  login service calls this before it mints a ticket. Idempotent.
--
--  rtn:  0 ready, -1 bad user number or no game tables in this database
-- ---------------------------------------------------------------------------
IF OBJECT_ID(N'dbo.SA_EnsureGameRow', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SA_EnsureGameRow;
GO
CREATE PROCEDURE dbo.SA_EnsureGameRow
    @i_user_no VARCHAR(20),
    @i_account NVARCHAR(120) = N''
AS
BEGIN
    SET NOCOUNT ON;

    IF @i_user_no IS NULL OR LEN(LTRIM(RTRIM(@i_user_no))) = 0
    BEGIN
        SELECT -1 AS rtn;
        RETURN;
    END

    IF OBJECT_ID(N'dbo.MB_USR', N'U') IS NULL
    BEGIN
        SELECT -1 AS rtn;
        RETURN;
    END

    DECLARE @id INT = TRY_CONVERT(INT, @i_user_no);
    IF @id IS NULL
    BEGIN
        SELECT -1 AS rtn;
        RETURN;
    END

    DECLARE @no VARCHAR(14) = CONVERT(VARCHAR(14), @id);

    IF NOT EXISTS (SELECT 1 FROM dbo.MB_USR WHERE user_no = @no)
        INSERT INTO dbo.MB_USR (user_no, user_id, user_type, login_flag, user_age,
                                user_nick, user_sex, ipt_time)
        VALUES (@no, @i_account, 0, 0, 0, LEFT(@i_account, 40), 'M', SYSDATETIME());

    IF OBJECT_ID(N'dbo.GM_CHARACTER', N'U') IS NOT NULL
       AND NOT EXISTS (SELECT 1 FROM dbo.GM_CHARACTER WHERE user_no = @no)
        INSERT INTO dbo.GM_CHARACTER (user_no, a_model_id, a_headskin_id, a_bodyskin_id,
                                      b_model_id, b_headskin_id, b_bodyskin_id,
                                      ipt_time, upt_time)
        VALUES (@no, -1, -1, -1, -1, -1, -1, SYSDATETIME(), SYSDATETIME());

    IF OBJECT_ID(N'dbo.GM_RESULT', N'U') IS NOT NULL
       AND NOT EXISTS (SELECT 1 FROM dbo.GM_RESULT WHERE user_no = @no)
        INSERT INTO dbo.GM_RESULT (user_no, user_exp, user_money, kill_cnt, death_cnt,
                                   h_kill_cnt, h_death_cnt, win_cnt, lose_cnt, draw_cnt,
                                   ipt_time, upt_time, level_no, max_kill_cnt, max_h_kill_cnt, user_rank)
        VALUES (@no, 0, 43210, 0, 0, 0, 0, 0, 0, 0,
                SYSDATETIME(), SYSDATETIME(), 0, 0, 0, 0);

    SELECT 0 AS rtn;
END
GO

-- ---------------------------------------------------------------------------
--  A look at what is outstanding, for the operator:
--    EXEC dbo.SA_LaunchTicketReport;
-- ---------------------------------------------------------------------------
IF OBJECT_ID(N'dbo.SA_LaunchTicketReport', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SA_LaunchTicketReport;
GO
CREATE PROCEDURE dbo.SA_LaunchTicketReport
AS
BEGIN
    SET NOCOUNT ON;
    SELECT ticket_id, user_no, created_at, expires_at, consumed_at, consumed_ip, issued_ip
      FROM dbo.SA_LAUNCH_TICKET
     WHERE created_at > DATEADD(HOUR, -1, SYSUTCDATETIME())
     ORDER BY ticket_id DESC;
END
GO
