/* ============================================================================
   Friends (buddy list) - storage and the four calls the lobby makes.

   The client side of this is the revo client, CShell.dll
   (md5 5467eece716992ec2b609c45b88ea035). What it sends and what it reads is
   in Buddy.h next to this file; nothing in this script invents a number.

   Table layout
     TB_BUDDY holds one row per direction that exists:
       state 0 = a request is waiting (only the requester's row exists)
       state 1 = accepted (both rows exist)
     A friendship is therefore always two rows, and removing one side removes
     both. The list a player sees is the rows where user_no = that player.

   Result codes, per call, are documented above each procedure. They are the
   server's own codes; the client only ever sees the codes Buddy.h lists.
   ============================================================================ */

IF OBJECT_ID( N'dbo.TB_BUDDY', N'U' ) IS NULL
BEGIN
    CREATE TABLE dbo.TB_BUDDY
    (
        --
        -- the collation is spelled out because the joins compare these columns
        -- with MB_USR.user_no, which the dumped schema declares as
        -- Korean_Wansung_CI_AS. Two columns of different collations in one
        -- comparison is error 468, so the two sides have to match.
        --
        user_no         VARCHAR(20)     COLLATE Korean_Wansung_CI_AS NOT NULL,
        buddy_no        VARCHAR(20)     COLLATE Korean_Wansung_CI_AS NOT NULL,
        state           TINYINT         NOT NULL,
        reg_date        DATETIME        NOT NULL DEFAULT GETDATE(),
        CONSTRAINT PK_TB_BUDDY PRIMARY KEY CLUSTERED ( user_no, buddy_no )
    );
    CREATE INDEX IX_TB_BUDDY_BUDDY ON dbo.TB_BUDDY ( buddy_no );
END
GO

/* ---------------------------------------------------------------------------
   SP_GS_BUDDY_LIST_R
     @i_user_no      the player asking
     @o_result_str   "user_no|nick" per row, rows separated by CR
     @o_sp_rtn       0 ok, -99 failure

   Only accepted rows come back. The nickname is read live from MB_USR so a
   renamed player shows the new name on the next list.
   --------------------------------------------------------------------------- */
IF OBJECT_ID( N'dbo.SP_GS_BUDDY_LIST_R', N'P' ) IS NOT NULL
    DROP PROCEDURE dbo.SP_GS_BUDDY_LIST_R;
GO
CREATE PROCEDURE dbo.SP_GS_BUDDY_LIST_R
    @i_user_no      VARCHAR(20),
    @o_result_str   VARCHAR(8000)   = '' OUTPUT,
    @o_sp_rtn       INT             = 0  OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @o_result_str = '';
    SET @o_sp_rtn = -99;

    BEGIN TRY
        SELECT @o_result_str = ISNULL( @o_result_str + CHAR(13), '' )
                             + RTRIM( b.buddy_no ) + '|' + RTRIM( ISNULL( u.user_nick, '' ) )
          FROM dbo.TB_BUDDY b
          LEFT JOIN dbo.MB_USR u ON u.user_no = b.buddy_no
         WHERE b.user_no = @i_user_no
           AND b.state   = 1;

        SET @o_sp_rtn = 0;
    END TRY
    BEGIN CATCH
        SET @o_sp_rtn = -99;
    END CATCH
END
GO

/* ---------------------------------------------------------------------------
   SP_GS_BUDDY_WATCH_R
     @i_user_no      the player who just came online
     @o_result_str   "user_no|nick" of everyone who has this player as an
                     accepted friend, i.e. the players who need to be told
                     that he is now online
     @o_sp_rtn       0 ok, -99 failure
   --------------------------------------------------------------------------- */
IF OBJECT_ID( N'dbo.SP_GS_BUDDY_WATCH_R', N'P' ) IS NOT NULL
    DROP PROCEDURE dbo.SP_GS_BUDDY_WATCH_R;
GO
CREATE PROCEDURE dbo.SP_GS_BUDDY_WATCH_R
    @i_user_no      VARCHAR(20),
    @o_result_str   VARCHAR(8000)   = '' OUTPUT,
    @o_sp_rtn       INT             = 0  OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @o_result_str = '';
    SET @o_sp_rtn = -99;

    BEGIN TRY
        SELECT @o_result_str = ISNULL( @o_result_str + CHAR(13), '' )
                             + RTRIM( b.user_no ) + '|' + RTRIM( ISNULL( u.user_nick, '' ) )
          FROM dbo.TB_BUDDY b
          LEFT JOIN dbo.MB_USR u ON u.user_no = b.user_no
         WHERE b.buddy_no = @i_user_no
           AND b.state    = 1;

        SET @o_sp_rtn = 0;
    END TRY
    BEGIN CATCH
        SET @o_sp_rtn = -99;
    END CATCH
END
GO

/* ---------------------------------------------------------------------------
   SP_GS_BUDDY_ADD
     @i_user_no          the player adding
     @i_nick             the nickname the client typed
     @o_target_user_no   resolved target, '' when not resolved
     @o_target_nick      the nickname as stored
     @o_sp_rtn           0  request row written
                        -1  no such nickname
                        -2  already a friend
                        -3  a request already waits between these two
                        -4  that nickname is the caller
                        -5  the caller's friend list is full
                       -99  database failure

   A request row is written only for the requester. The target's row appears
   when he accepts, so a pending request is never shown as a friend.
   --------------------------------------------------------------------------- */
IF OBJECT_ID( N'dbo.SP_GS_BUDDY_ADD', N'P' ) IS NOT NULL
    DROP PROCEDURE dbo.SP_GS_BUDDY_ADD;
GO
CREATE PROCEDURE dbo.SP_GS_BUDDY_ADD
    @i_user_no          VARCHAR(20),
    @i_nick             NVARCHAR(40),
    @o_target_user_no   VARCHAR(20)     = '' OUTPUT,
    @o_target_nick      NVARCHAR(40)    = '' OUTPUT,
    @o_sp_rtn           INT             = 0  OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @o_target_user_no = '';
    SET @o_target_nick    = '';
    SET @o_sp_rtn = -99;

    DECLARE @target VARCHAR(20), @count INT;

    BEGIN TRY
        SELECT TOP 1 @target = user_no, @o_target_nick = RTRIM( ISNULL( user_nick, '' ) )
          FROM dbo.MB_USR
         WHERE user_nick = @i_nick;

        IF @target IS NULL
        BEGIN
            SET @o_sp_rtn = -1;
            RETURN;
        END

        IF @target = @i_user_no
        BEGIN
            SET @o_sp_rtn = -4;
            RETURN;
        END

        IF EXISTS ( SELECT 1 FROM dbo.TB_BUDDY WHERE user_no = @i_user_no AND buddy_no = @target )
        BEGIN
            SET @o_sp_rtn = -3;
            RETURN;
        END

        IF EXISTS ( SELECT 1 FROM dbo.TB_BUDDY WHERE user_no = @target AND buddy_no = @i_user_no AND state = 1 )
        BEGIN
            SET @o_sp_rtn = -2;
            RETURN;
        END

        SELECT @count = COUNT( * ) FROM dbo.TB_BUDDY WHERE user_no = @i_user_no AND state = 1;
        IF @count >= 50
        BEGIN
            SET @o_sp_rtn = -5;
            RETURN;
        END

        INSERT INTO dbo.TB_BUDDY ( user_no, buddy_no, state )
        VALUES ( @i_user_no, @target, 0 );

        SET @o_target_user_no = @target;
        SET @o_sp_rtn = 0;
    END TRY
    BEGIN CATCH
        SET @o_sp_rtn = -99;
    END CATCH
END
GO

/* ---------------------------------------------------------------------------
   SP_GS_BUDDY_ACCEPT
     @i_user_no          the player who was asked
     @i_nick             the nickname of the player who asked
     @i_accept           1 yes, 0 no
     @o_target_user_no   the asker
     @o_target_nick      the asker's nickname
     @o_accept           the answer, echoed back so the caller can read it in
                         the response instead of keeping state
     @o_sp_rtn           0  answered (see @i_accept)
                        -1  no such nickname
                        -2  no request from that player
                       -99  database failure

   On accept the asker's row becomes state 1 and the answering row is written.
   On decline the asker's row is deleted, so a later request can be made again.
   --------------------------------------------------------------------------- */
IF OBJECT_ID( N'dbo.SP_GS_BUDDY_ACCEPT', N'P' ) IS NOT NULL
    DROP PROCEDURE dbo.SP_GS_BUDDY_ACCEPT;
GO
CREATE PROCEDURE dbo.SP_GS_BUDDY_ACCEPT
    @i_user_no          VARCHAR(20),
    @i_nick             NVARCHAR(40),
    @i_accept           INT,
    @o_target_user_no   VARCHAR(20)     = '' OUTPUT,
    @o_target_nick      NVARCHAR(40)    = '' OUTPUT,
    @o_accept           INT             = 0  OUTPUT,
    @o_sp_rtn           INT             = 0  OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @o_target_user_no = '';
    SET @o_target_nick    = '';
    SET @o_accept         = ISNULL( @i_accept, 0 );
    SET @o_sp_rtn = -99;

    DECLARE @asker VARCHAR(20);

    BEGIN TRY
        SELECT TOP 1 @asker = user_no, @o_target_nick = RTRIM( ISNULL( user_nick, '' ) )
          FROM dbo.MB_USR
         WHERE user_nick = @i_nick;

        IF @asker IS NULL
        BEGIN
            SET @o_sp_rtn = -1;
            RETURN;
        END

        IF NOT EXISTS ( SELECT 1 FROM dbo.TB_BUDDY WHERE user_no = @asker AND buddy_no = @i_user_no AND state = 0 )
        BEGIN
            SET @o_sp_rtn = -2;
            RETURN;
        END

        IF @i_accept = 1
        BEGIN
            UPDATE dbo.TB_BUDDY SET state = 1 WHERE user_no = @asker AND buddy_no = @i_user_no;
            IF NOT EXISTS ( SELECT 1 FROM dbo.TB_BUDDY WHERE user_no = @i_user_no AND buddy_no = @asker )
            BEGIN
                INSERT INTO dbo.TB_BUDDY ( user_no, buddy_no, state ) VALUES ( @i_user_no, @asker, 1 );
            END
            ELSE
            BEGIN
                UPDATE dbo.TB_BUDDY SET state = 1 WHERE user_no = @i_user_no AND buddy_no = @asker;
            END
        END
        ELSE
        BEGIN
            DELETE FROM dbo.TB_BUDDY WHERE user_no = @asker AND buddy_no = @i_user_no;
        END

        SET @o_target_user_no = @asker;
        SET @o_sp_rtn = 0;
    END TRY
    BEGIN CATCH
        SET @o_sp_rtn = -99;
    END CATCH
END
GO

/* ---------------------------------------------------------------------------
   SP_GS_BUDDY_DEL
     @i_user_no          the player removing
     @i_nick             the nickname to remove
     @o_target_user_no   the removed player
     @o_target_nick      the removed player's nickname
     @o_sp_rtn           0  removed (both directions)
                        -1  no such nickname
                        -2  not in the caller's list
                       -99  database failure
   --------------------------------------------------------------------------- */
IF OBJECT_ID( N'dbo.SP_GS_BUDDY_DEL', N'P' ) IS NOT NULL
    DROP PROCEDURE dbo.SP_GS_BUDDY_DEL;
GO
CREATE PROCEDURE dbo.SP_GS_BUDDY_DEL
    @i_user_no          VARCHAR(20),
    @i_nick             NVARCHAR(40),
    @o_target_user_no   VARCHAR(20)     = '' OUTPUT,
    @o_target_nick      NVARCHAR(40)    = '' OUTPUT,
    @o_sp_rtn           INT             = 0  OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @o_target_user_no = '';
    SET @o_target_nick    = '';
    SET @o_sp_rtn = -99;

    DECLARE @target VARCHAR(20);

    BEGIN TRY
        SELECT TOP 1 @target = user_no, @o_target_nick = RTRIM( ISNULL( user_nick, '' ) )
          FROM dbo.MB_USR
         WHERE user_nick = @i_nick;

        IF @target IS NULL
        BEGIN
            SET @o_sp_rtn = -1;
            RETURN;
        END

        IF NOT EXISTS ( SELECT 1 FROM dbo.TB_BUDDY WHERE user_no = @i_user_no AND buddy_no = @target )
        BEGIN
            SET @o_sp_rtn = -2;
            RETURN;
        END

        DELETE FROM dbo.TB_BUDDY
         WHERE ( user_no = @i_user_no AND buddy_no = @target )
            OR ( user_no = @target    AND buddy_no = @i_user_no );

        SET @o_target_user_no = @target;
        SET @o_sp_rtn = 0;
    END TRY
    BEGIN CATCH
        SET @o_sp_rtn = -99;
    END CATCH
END
GO
