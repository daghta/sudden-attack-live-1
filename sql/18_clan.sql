/* ===========================================================================
   18_clan.sql  -  the clan tables and procedures for the revo client.

   What this file is based on
   --------------------------
   1. The shape is clan-src/clan3.sql from the 2009 repository: CLAN,
      CLAN_MEMBER and CLAN_APPLY, user_no as varchar(14), ranks 0 master,
      1 vice master, 2 officer, 3 active member, 4 member, and the result
      convention @o_sp_rtn plus @o_result_str rows separated by CHAR(13) with
      fields separated by '|', the same convention SP_GS_GM_LEVEL_R uses and
      the server reads with ReadRawString.
   2. The fields are the ones the revo client actually draws, read out of
      CShell.dll (see Share/Packet/Service/Clan.h and flows/04-clan.md): 540 carries the clan name, the owner's
      nick, a message, the member count, wins, losses, the owner's grade and
      four emblem numbers (back, emblem, back id, emblem id); 541 carries one
      member's nick, grade and two record figures.
   3. The key type is the one the login path already uses: MB_USR.user_no is
      varchar(14), so every user_no column here is varchar(14) as well.
   4. The name length is the client's own rule, not the 2009 one: it refuses a
      clan name shorter than 4 or longer than 16 characters and refuses spaces
      (its own messages, 0x1026b7ec and 0x1026b818), so the column is
      nvarchar(20) and the check is in SP_GS_CLAN_C.

   What is and is not wired
   ------------------------
   These tables and procedures are not called by the server yet. The clan
   store the server runs on in this build is in memory
   (source/Server/GameServer/Clan.h) and that is what the client run
   exercises. The procedures here are the persistence the next step needs;
   applying this file is safe and does nothing on its own.
   =========================================================================== */

/* ---------------------------------------------------------------------------
   SA_CLAN - one row per clan.
   clan_notice is 200 characters because 540's message field is 202 bytes; the
   four emblem columns are the four numbers 540 carries and 648 sends back.
   --------------------------------------------------------------------------- */
IF OBJECT_ID(N'dbo.SA_CLAN', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.SA_CLAN (
        clan_no         INT             IDENTITY(1,1) NOT NULL,
        clan_name       NVARCHAR(20)    NOT NULL,
        leader_no       VARCHAR(14)     NOT NULL,
        clan_notice     NVARCHAR(200)   NULL,
        win             INT             NOT NULL CONSTRAINT DF_SA_CLAN_win   DEFAULT 0,
        lose            INT             NOT NULL CONSTRAINT DF_SA_CLAN_lose  DEFAULT 0,
        emblem_back     INT             NOT NULL CONSTRAINT DF_SA_CLAN_eb    DEFAULT 0,
        emblem          INT             NOT NULL CONSTRAINT DF_SA_CLAN_e     DEFAULT 0,
        emblem_back_id  INT             NOT NULL CONSTRAINT DF_SA_CLAN_ebid  DEFAULT 0,
        emblem_id       INT             NOT NULL CONSTRAINT DF_SA_CLAN_eid   DEFAULT 0,
        create_time     DATETIME        NOT NULL CONSTRAINT DF_SA_CLAN_time  DEFAULT GETDATE(),
        CONSTRAINT PK_SA_CLAN PRIMARY KEY CLUSTERED (clan_no ASC)
    )
END
GO

IF NOT EXISTS (SELECT 1 FROM sys.indexes WHERE name = 'UQ_SA_CLAN_name')
    CREATE UNIQUE NONCLUSTERED INDEX UQ_SA_CLAN_name ON dbo.SA_CLAN (clan_name ASC)
GO

/* ---------------------------------------------------------------------------
   SA_CLAN_MEMBER - one row per player, so a player can be in one clan only.
   clan_rank is the grade 541 carries: 0 owner, 1 to 4 the lower grades.
   --------------------------------------------------------------------------- */
IF OBJECT_ID(N'dbo.SA_CLAN_MEMBER', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.SA_CLAN_MEMBER (
        user_no     VARCHAR(14)     NOT NULL,
        clan_no     INT             NOT NULL,
        clan_rank   INT             NOT NULL CONSTRAINT DF_SA_CM_rank DEFAULT 4,
        win         INT             NOT NULL CONSTRAINT DF_SA_CM_win  DEFAULT 0,
        lose        INT             NOT NULL CONSTRAINT DF_SA_CM_lose DEFAULT 0,
        join_time   DATETIME        NOT NULL CONSTRAINT DF_SA_CM_time DEFAULT GETDATE(),
        CONSTRAINT PK_SA_CLAN_MEMBER PRIMARY KEY CLUSTERED (user_no ASC)
    )
END
GO

IF NOT EXISTS (SELECT 1 FROM sys.indexes WHERE name = 'IX_SA_CLAN_MEMBER_clan')
    CREATE NONCLUSTERED INDEX IX_SA_CLAN_MEMBER_clan ON dbo.SA_CLAN_MEMBER (clan_no ASC)
GO

/* ---------------------------------------------------------------------------
   SA_CLAN_APPLY - kept from the 2009 shape. This client joins through an
   invitation (526 invite, 546 accept), not through an application, so nothing
   writes here yet; the table is here so the two flows can share one store
   later.
   --------------------------------------------------------------------------- */
IF OBJECT_ID(N'dbo.SA_CLAN_APPLY', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.SA_CLAN_APPLY (
        user_no     VARCHAR(14)     NOT NULL,
        clan_no     INT             NOT NULL,
        apply_time  DATETIME        NOT NULL CONSTRAINT DF_SA_CA_time DEFAULT GETDATE(),
        CONSTRAINT PK_SA_CLAN_APPLY PRIMARY KEY CLUSTERED (user_no ASC)
    )
END
GO

/* ===========================================================================
   SP_GS_CLAN_C - create a clan.
     0  created, @o_clan_no is the new clan
    -1  the player is already in a clan
    -2  the name is taken
    -3  the name breaks the client's own rule (4 to 16 characters, no spaces)
   =========================================================================== */
IF OBJECT_ID(N'dbo.SP_GS_CLAN_C', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_CLAN_C
GO
CREATE PROCEDURE dbo.SP_GS_CLAN_C
    @i_user_no      VARCHAR(14),
    @i_name         NVARCHAR(20),
    @i_nick         NVARCHAR(40),
    @o_clan_no      INT OUT,
    @o_sp_rtn       INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SET XACT_ABORT ON
    SET @o_sp_rtn = -1
    SET @o_clan_no = 0

    IF @i_name IS NULL OR LEN(@i_name) < 4 OR LEN(@i_name) > 16 OR CHARINDEX(N' ', @i_name) > 0
    BEGIN
        SET @o_sp_rtn = -3
        RETURN
    END

    BEGIN TRY
        BEGIN TRANSACTION

        /* one clan per player: the lock makes a racing second call wait here
           and then see the member row */
        IF EXISTS (SELECT 1 FROM dbo.SA_CLAN_MEMBER WITH (UPDLOCK, HOLDLOCK) WHERE user_no = @i_user_no)
        BEGIN
            SET @o_sp_rtn = -1
            ROLLBACK TRANSACTION
            RETURN
        END

        IF EXISTS (SELECT 1 FROM dbo.SA_CLAN WITH (UPDLOCK, HOLDLOCK) WHERE clan_name = @i_name)
        BEGIN
            SET @o_sp_rtn = -2
            ROLLBACK TRANSACTION
            RETURN
        END

        INSERT INTO dbo.SA_CLAN (clan_name, leader_no, clan_notice)
        VALUES (@i_name, @i_user_no, N'')

        SET @o_clan_no = CAST(SCOPE_IDENTITY() AS INT)

        INSERT INTO dbo.SA_CLAN_MEMBER (user_no, clan_no, clan_rank)
        VALUES (@i_user_no, @o_clan_no, 0)

        COMMIT TRANSACTION
        SET @o_sp_rtn = 0
    END TRY
    BEGIN CATCH
        IF @@TRANCOUNT > 0 ROLLBACK TRANSACTION
        SET @o_sp_rtn = -1
        SET @o_clan_no = 0
    END CATCH
END
GO

/* ===========================================================================
   SP_GS_CLAN_JOIN - add a player to a clan by name.
     0  joined, @o_clan_no is the clan
    -1  no clan by that name
    -2  the player is already in a clan
   =========================================================================== */
IF OBJECT_ID(N'dbo.SP_GS_CLAN_JOIN', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_CLAN_JOIN
GO
CREATE PROCEDURE dbo.SP_GS_CLAN_JOIN
    @i_user_no      VARCHAR(14),
    @i_name         NVARCHAR(20),
    @o_clan_no      INT OUT,
    @o_sp_rtn       INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SET XACT_ABORT ON
    SET @o_sp_rtn = -1
    SET @o_clan_no = 0

    BEGIN TRY
        BEGIN TRANSACTION

        SELECT @o_clan_no = clan_no
        FROM dbo.SA_CLAN WITH (UPDLOCK, HOLDLOCK)
        WHERE clan_name = @i_name

        IF @o_clan_no = 0
        BEGIN
            SET @o_sp_rtn = -1
            ROLLBACK TRANSACTION
            RETURN
        END

        IF EXISTS (SELECT 1 FROM dbo.SA_CLAN_MEMBER WITH (UPDLOCK, HOLDLOCK) WHERE user_no = @i_user_no)
        BEGIN
            SET @o_sp_rtn = -2
            SET @o_clan_no = 0
            ROLLBACK TRANSACTION
            RETURN
        END

        INSERT INTO dbo.SA_CLAN_MEMBER (user_no, clan_no, clan_rank)
        VALUES (@i_user_no, @o_clan_no, 4)

        COMMIT TRANSACTION
        SET @o_sp_rtn = 0
    END TRY
    BEGIN CATCH
        IF @@TRANCOUNT > 0 ROLLBACK TRANSACTION
        SET @o_sp_rtn = -1
        SET @o_clan_no = 0
    END CATCH
END
GO

/* ===========================================================================
   SP_GS_CLAN_LEAVE - take one player out of his clan.
     0  left, @o_disbanded says whether the clan is gone
    -1  the player is not in a clan
   The last member out erases the clan; if the owner leaves while others stay,
   the member with the lowest rank number takes the clan, so no clan is ever
   left without an owner.
   =========================================================================== */
IF OBJECT_ID(N'dbo.SP_GS_CLAN_LEAVE', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_CLAN_LEAVE
GO
CREATE PROCEDURE dbo.SP_GS_CLAN_LEAVE
    @i_user_no      VARCHAR(14),
    @o_disbanded    INT OUT,
    @o_sp_rtn       INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SET XACT_ABORT ON
    SET @o_sp_rtn = -1
    SET @o_disbanded = 0

    DECLARE @v_clan_no   INT
    DECLARE @v_rank      INT
    DECLARE @v_left      INT

    BEGIN TRY
        BEGIN TRANSACTION

        SELECT @v_clan_no = clan_no, @v_rank = clan_rank
        FROM dbo.SA_CLAN_MEMBER WITH (UPDLOCK, HOLDLOCK)
        WHERE user_no = @i_user_no

        IF @v_clan_no IS NULL
        BEGIN
            SET @o_sp_rtn = -1
            ROLLBACK TRANSACTION
            RETURN
        END

        DELETE FROM dbo.SA_CLAN_MEMBER WHERE user_no = @i_user_no

        SELECT @v_left = COUNT(*) FROM dbo.SA_CLAN_MEMBER WHERE clan_no = @v_clan_no

        IF @v_left = 0
        BEGIN
            DELETE FROM dbo.SA_CLAN WHERE clan_no = @v_clan_no
            SET @o_disbanded = 1
        END
        ELSE IF @v_rank = 0
        BEGIN
            UPDATE dbo.SA_CLAN
            SET leader_no = (SELECT TOP 1 user_no FROM dbo.SA_CLAN_MEMBER
                             WHERE clan_no = @v_clan_no ORDER BY clan_rank ASC, join_time ASC)
            WHERE clan_no = @v_clan_no

            UPDATE dbo.SA_CLAN_MEMBER
            SET clan_rank = 0
            WHERE clan_no = @v_clan_no
              AND user_no = (SELECT leader_no FROM dbo.SA_CLAN WHERE clan_no = @v_clan_no)
        END

        COMMIT TRANSACTION
        SET @o_sp_rtn = 0
    END TRY
    BEGIN CATCH
        IF @@TRANCOUNT > 0 ROLLBACK TRANSACTION
        SET @o_sp_rtn = -1
        SET @o_disbanded = 0
    END CATCH
END
GO

/* ===========================================================================
   SP_GS_CLAN_KICK_U - the clan owner removes one member (client 644).
   Kick is not a leave for someone else: SP_GS_CLAN_LEAVE disbands an empty
   clan and hands the lead to the next member, and neither may happen here.
   The clan always keeps at least the owner, so no row is ever orphaned.
   @o_sp_rtn is 0 on success, 1 the caller is in no clan, 2 the target is not
   in the caller's clan, 3 the caller is not the owner, 4 the target is the
   owner. Those numbers are the server's own; the client's 645 result byte is
   decided in Lobby, not here.
   =========================================================================== */
IF OBJECT_ID(N'dbo.SP_GS_CLAN_KICK_U', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_CLAN_KICK_U
GO
CREATE PROCEDURE dbo.SP_GS_CLAN_KICK_U
    @i_user_no      VARCHAR(14),
    @i_target_no    VARCHAR(14),
    @o_sp_rtn       INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SET XACT_ABORT ON
    SET @o_sp_rtn = -1

    DECLARE @v_clan_no   INT
    DECLARE @v_rank      INT
    DECLARE @v_t_clan    INT
    DECLARE @v_t_rank    INT

    BEGIN TRY
        BEGIN TRANSACTION

        SELECT @v_clan_no = clan_no, @v_rank = clan_rank
        FROM dbo.SA_CLAN_MEMBER WITH (UPDLOCK, HOLDLOCK)
        WHERE user_no = @i_user_no

        IF @v_clan_no IS NULL
        BEGIN
            SET @o_sp_rtn = 1
            ROLLBACK TRANSACTION
            RETURN
        END

        IF @v_rank <> 0
        BEGIN
            SET @o_sp_rtn = 3
            ROLLBACK TRANSACTION
            RETURN
        END

        SELECT @v_t_clan = clan_no, @v_t_rank = clan_rank
        FROM dbo.SA_CLAN_MEMBER WITH (UPDLOCK, HOLDLOCK)
        WHERE user_no = @i_target_no

        IF @v_t_clan IS NULL OR @v_t_clan <> @v_clan_no
        BEGIN
            SET @o_sp_rtn = 2
            ROLLBACK TRANSACTION
            RETURN
        END

        IF @v_t_rank = 0 OR @i_target_no = @i_user_no
        BEGIN
            SET @o_sp_rtn = 4
            ROLLBACK TRANSACTION
            RETURN
        END

        DELETE FROM dbo.SA_CLAN_MEMBER
        WHERE clan_no = @v_clan_no AND user_no = @i_target_no

        COMMIT TRANSACTION
        SET @o_sp_rtn = 0
    END TRY
    BEGIN CATCH
        IF @@TRANCOUNT > 0 ROLLBACK TRANSACTION
        SET @o_sp_rtn = -1
    END CATCH
END
GO

/* ===========================================================================
   SP_GS_CLAN_INFO_R - the clan row 540 is built from.
   One row, fields separated by '|':
     clan_no|name|leader_no|leader_nick|notice|members|win|lose|
     emblem_back|emblem|emblem_back_id|emblem_id
   @o_sp_rtn is 0 with a row, -1 when the player is in no clan.
   =========================================================================== */
IF OBJECT_ID(N'dbo.SP_GS_CLAN_INFO_R', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_CLAN_INFO_R
GO
CREATE PROCEDURE dbo.SP_GS_CLAN_INFO_R
    @i_user_no      VARCHAR(14),
    @o_result_str   NVARCHAR(2000) OUT,
    @o_sp_rtn       INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SELECT @o_result_str = ''
    SELECT @o_sp_rtn = -1

    SELECT @o_result_str =
            CAST(c.clan_no AS VARCHAR) + '|' +
            c.clan_name + '|' +
            c.leader_no + '|' +
            ISNULL(u.user_nick, N'') + '|' +
            ISNULL(c.clan_notice, N'') + '|' +
            CAST((SELECT COUNT(*) FROM dbo.SA_CLAN_MEMBER m WHERE m.clan_no = c.clan_no) AS VARCHAR) + '|' +
            CAST(c.win AS VARCHAR) + '|' +
            CAST(c.lose AS VARCHAR) + '|' +
            CAST(c.emblem_back AS VARCHAR) + '|' +
            CAST(c.emblem AS VARCHAR) + '|' +
            CAST(c.emblem_back_id AS VARCHAR) + '|' +
            CAST(c.emblem_id AS VARCHAR) + CHAR(13)
    FROM dbo.SA_CLAN c
    JOIN dbo.SA_CLAN_MEMBER me ON me.clan_no = c.clan_no AND me.user_no = @i_user_no
    LEFT JOIN dbo.MB_USR u ON u.user_no = c.leader_no

    IF @@ROWCOUNT > 0
        SELECT @o_sp_rtn = 0
END
GO

/* ===========================================================================
   SP_GS_CLAN_MEMBER_R - the rows 541 is built from, owner first.
   One row per member: user_no|nick|rank|win|lose
   user_no is there for the server's own index, not for the client: 541 carries
   the nick only, but the store has to know which account a row belongs to.
   =========================================================================== */
IF OBJECT_ID(N'dbo.SP_GS_CLAN_MEMBER_R', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_CLAN_MEMBER_R
GO
CREATE PROCEDURE dbo.SP_GS_CLAN_MEMBER_R
    @i_user_no      VARCHAR(14),
    @o_result_str   NVARCHAR(8000) OUT,
    @o_sp_rtn       INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SELECT @o_result_str = ''
    SELECT @o_sp_rtn = -1

    SELECT @o_result_str = @o_result_str +
            m.user_no + '|' +
            ISNULL(u.user_nick, N'') + '|' +
            CAST(m.clan_rank AS VARCHAR) + '|' +
            CAST(m.win AS VARCHAR) + '|' +
            CAST(m.lose AS VARCHAR) + CHAR(13)
    FROM dbo.SA_CLAN_MEMBER m
    JOIN dbo.SA_CLAN_MEMBER me ON me.clan_no = m.clan_no AND me.user_no = @i_user_no
    LEFT JOIN dbo.MB_USR u ON u.user_no = m.user_no
    ORDER BY m.clan_rank ASC, m.join_time ASC

    SELECT @o_sp_rtn = 0
END
GO

/* ===========================================================================
   SP_GS_CLAN_SEARCH_R - one clan by name, for 584.
   One row: clan_no|name|leader_nick|members
   @o_sp_rtn is 0 with a row, -1 when there is no clan by that name.
   =========================================================================== */
IF OBJECT_ID(N'dbo.SP_GS_CLAN_SEARCH_R', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_CLAN_SEARCH_R
GO
CREATE PROCEDURE dbo.SP_GS_CLAN_SEARCH_R
    @i_user_no      VARCHAR(14),        -- unused: every clan procedure takes it
                                        -- first so the answer can be routed to
                                        -- the player who asked
    @i_name         NVARCHAR(20),
    @o_result_str   NVARCHAR(2000) OUT,
    @o_sp_rtn       INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SELECT @o_result_str = ''
    SELECT @o_sp_rtn = -1

    SELECT @o_result_str =
            CAST(c.clan_no AS VARCHAR) + '|' +
            c.clan_name + '|' +
            ISNULL(u.user_nick, N'') + '|' +
            CAST((SELECT COUNT(*) FROM dbo.SA_CLAN_MEMBER m WHERE m.clan_no = c.clan_no) AS VARCHAR) + CHAR(13)
    FROM dbo.SA_CLAN c
    LEFT JOIN dbo.MB_USR u ON u.user_no = c.leader_no
    WHERE c.clan_name = @i_name

    IF @@ROWCOUNT > 0
        SELECT @o_sp_rtn = 0
END
GO

/* ===========================================================================
   SP_GS_CLAN_MARK_U and SP_GS_CLAN_NAME_U - the two writes the clan page makes
   besides leaving: 648 (four emblem numbers) and 672 (a new name).
   =========================================================================== */
IF OBJECT_ID(N'dbo.SP_GS_CLAN_MARK_U', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_CLAN_MARK_U
GO
CREATE PROCEDURE dbo.SP_GS_CLAN_MARK_U
    @i_user_no      VARCHAR(14),
    @i_back         INT,
    @i_back_id      INT,
    @i_emblem       INT,
    @i_emblem_id    INT,
    @o_sp_rtn       INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SET @o_sp_rtn = -1

    /* only the owner may change the emblem: the client checks the same rule
       itself (0x1027d302), and a server that trusted it would be open */
    UPDATE c
    SET emblem_back = @i_back, emblem_back_id = @i_back_id,
        emblem = @i_emblem, emblem_id = @i_emblem_id
    FROM dbo.SA_CLAN c
    JOIN dbo.SA_CLAN_MEMBER m ON m.clan_no = c.clan_no
    WHERE m.user_no = @i_user_no AND m.clan_rank = 0

    IF @@ROWCOUNT > 0
        SET @o_sp_rtn = 0
END
GO

IF OBJECT_ID(N'dbo.SP_GS_CLAN_NAME_U', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_CLAN_NAME_U
GO
CREATE PROCEDURE dbo.SP_GS_CLAN_NAME_U
    @i_user_no      VARCHAR(14),
    @i_name         NVARCHAR(20),
    @o_sp_rtn       INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SET XACT_ABORT ON
    SET @o_sp_rtn = -1

    IF @i_name IS NULL OR LEN(@i_name) < 4 OR LEN(@i_name) > 16 OR CHARINDEX(N' ', @i_name) > 0
        RETURN

    BEGIN TRY
        BEGIN TRANSACTION

        IF EXISTS (SELECT 1 FROM dbo.SA_CLAN WITH (UPDLOCK, HOLDLOCK) WHERE clan_name = @i_name)
        BEGIN
            ROLLBACK TRANSACTION
            RETURN
        END

        UPDATE c
        SET clan_name = @i_name
        FROM dbo.SA_CLAN c
        JOIN dbo.SA_CLAN_MEMBER m ON m.clan_no = c.clan_no
        WHERE m.user_no = @i_user_no AND m.clan_rank = 0

        IF @@ROWCOUNT > 0
        BEGIN
            COMMIT TRANSACTION
            SET @o_sp_rtn = 0
        END
        ELSE
        BEGIN
            ROLLBACK TRANSACTION
        END
    END TRY
    BEGIN CATCH
        IF @@TRANCOUNT > 0 ROLLBACK TRANSACTION
        SET @o_sp_rtn = -1
    END CATCH
END
GO
