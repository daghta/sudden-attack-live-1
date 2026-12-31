-- ===========================================================================
--  004_ticket_consume_by_ip.sql
--
--  Identity for the revo login (111 -> 112 -> 113 -> 101).
--
--  003_launch_ticket.sql issues a ticket against a token hash, and the game
--  server can consume one by hash. The revo client never sends a hash: its 384
--  bytes are opaque and we hold no key for them (see flows/01-login.md). So the
--  game server has to find the ticket another way - by the address the launcher
--  connected from, inside a short window - and consume it in the same statement
--  that finds it, so two connections racing for one ticket cannot both win.
--
--  This file adds one procedure and one index. 003 is not edited.
--
--  Convention: unlike 003's procedures, this one answers with OUTPUT parameters,
--  not a rowset, because its caller is the game server's ADO layer, which
--  builds @o_ parameters and reads them back (see Init.cpp onGamehiLogin).
--
--  rtn:  0 consumed, @o_user_no is the account
--       -1 no candidate, bad input, or the candidate was taken by another
--          connection between the read and the update
-- ===========================================================================
SET ANSI_NULLS ON
GO
SET QUOTED_IDENTIFIER ON
GO

-- ---------------------------------------------------------------------------
--  The lookup is: unconsumed, unexpired, this IP, oldest first, inside the
--  window. A filtered index on exactly that shape keeps it to one seek instead
--  of a scan of every ticket ever issued.
--
--  IX_SA_LAUNCH_TICKET_expiry (003) cannot serve this: it is keyed on
--  expires_at and does not carry issued_ip.
-- ---------------------------------------------------------------------------
IF NOT EXISTS (SELECT 1 FROM sys.indexes
                WHERE name = 'IX_SA_LAUNCH_TICKET_ip_open'
                  AND object_id = OBJECT_ID('dbo.SA_LAUNCH_TICKET'))
    CREATE INDEX IX_SA_LAUNCH_TICKET_ip_open
        ON dbo.SA_LAUNCH_TICKET (issued_ip, created_at DESC)
        INCLUDE (user_no, expires_at)
        WHERE consumed_at IS NULL;
GO

-- ---------------------------------------------------------------------------
--  SA_ConsumeLaunchTicketByIp
--
--  One statement decides. The UPDATE takes the row with UPDLOCK and READPAST,
--  sets consumed_at, and returns the account, so a second connection arriving
--  at the same moment either sees no row or skips the locked one - it can never
--  consume the same ticket twice.
-- ---------------------------------------------------------------------------
IF OBJECT_ID(N'dbo.SA_ConsumeLaunchTicketByIp', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SA_ConsumeLaunchTicketByIp;
GO
CREATE PROCEDURE dbo.SA_ConsumeLaunchTicketByIp
    @i_ip             VARCHAR(45),
    @i_window_seconds INT = 180,
    @o_rtn            INT = -1 OUTPUT,
    @o_user_no        VARCHAR(20) = NULL OUTPUT
AS
BEGIN
    SET NOCOUNT ON;

    SET @o_rtn     = -1;
    SET @o_user_no = NULL;

    IF @i_ip IS NULL OR LEN(LTRIM(RTRIM(@i_ip))) = 0
        RETURN;

    IF @i_window_seconds IS NULL OR @i_window_seconds < 30 OR @i_window_seconds > 600
        SET @i_window_seconds = 180;

    DECLARE @hit TABLE (user_no VARCHAR(20));

    ;WITH candidate AS
    (
        SELECT TOP (1)
               ticket_id,
               user_no,
               consumed_at,
               consumed_ip
          FROM dbo.SA_LAUNCH_TICKET WITH (UPDLOCK, ROWLOCK, READPAST)
         WHERE issued_ip   = @i_ip
           AND consumed_at IS NULL
           AND expires_at  > SYSUTCDATETIME()
           AND created_at  >= DATEADD(SECOND, -@i_window_seconds, SYSUTCDATETIME())
         -- Oldest first, and that is a test convenience, not a fix. Two clients
         -- behind one address are told apart by nothing but the order they
         -- arrive in, so the first connection takes the first ticket minted.
         -- It is only right when sign-in order and connection order agree, and
         -- it hands an orphaned ticket to the next player who connects. The
         -- real fix is a ticket bound to the connection, which needs the
         -- launcher. See docs/02, "The by-address hole".
         ORDER BY created_at ASC, ticket_id ASC
    )
    UPDATE candidate
       SET consumed_at = SYSUTCDATETIME(),
           consumed_ip = @i_ip
     OUTPUT inserted.user_no INTO @hit;

    IF EXISTS (SELECT 1 FROM @hit)
    BEGIN
        SELECT TOP (1) @o_user_no = user_no FROM @hit;
        SET @o_rtn = 0;
    END
END
GO
