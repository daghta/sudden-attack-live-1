/* ===========================================================================
   21_level_sync.sql - one ladder, one place, and it runs wherever exp moves

   The level a player sees is GM_RESULT.level_no / level_name, read straight
   back by the login (SP_GS_GM_RESULT_R -> Logined::setUserResult) and drawn
   next to the nickname. Until now only SP_GS_GM_RESULT_U computed it, at the
   end of a match, so an account whose exp came from anywhere else - seeded by
   hand, granted, moved between databases - kept whatever level its row was
   created with, which is none at all.

   Three objects, and nothing else computes a level:

     FN_GetLevelNo(exp)    the seq_no GM_LEVEL gives that exp
     FN_GetLevelName(exp)  the name of that row
     FN_GetLevelFromExp    the exp that level starts at
     FN_GetLevelToExp      the exp that level ends at (inclusive)
     FN_GetLevelExpLeft    how many more points reach the next level
     SP_GS_GM_LEVEL_SYNC   read a player's exp, write his level, hand it back

   GM_LEVEL is the authority and is not touched here: twenty rows, from_exp and
   to_exp inclusive and contiguous (sql/10_level_seed.sql, recovered from the
   2007 database). The comparison is BETWEEN, so an exp exactly on from_exp
   belongs to the higher level and an exp exactly on to_exp belongs to that
   level - which is what "contiguous" means for a ladder stored this way.

   An exp above the last row (원수 ends at 99,999,999) takes the top level
   rather than falling back to zero, and an exp below the first row takes zero.

   Called from:
     SP_GS_GM_RESULT_R   the login read        (this file, wired in sql/13)
     SP_GS_GM_RESULT_U   the match end         (this file, wired in sql/13)
     SP_GS_QUEST_W       the mission payout    (sql/20)
   =========================================================================== */
SET NOCOUNT ON;
GO

IF OBJECT_ID(N'dbo.FN_GetLevelNo', N'FN') IS NOT NULL DROP FUNCTION dbo.FN_GetLevelNo
GO
CREATE FUNCTION dbo.FN_GetLevelNo( @i_exp BIGINT )
RETURNS INT
AS
BEGIN
    DECLARE @v_level INT

    SELECT @v_level = seq_no
      FROM dbo.GM_LEVEL
     WHERE @i_exp BETWEEN from_exp AND to_exp

    /* Above the top of the ladder: the top level, not zero. Below it: zero,
       which is the first row anyway. */
    IF @v_level IS NULL
        SELECT @v_level = MAX(seq_no) FROM dbo.GM_LEVEL WHERE to_exp < @i_exp

    RETURN ISNULL(@v_level, 0)
END
GO

IF OBJECT_ID(N'dbo.FN_GetLevelName', N'FN') IS NOT NULL DROP FUNCTION dbo.FN_GetLevelName
GO
CREATE FUNCTION dbo.FN_GetLevelName( @i_exp BIGINT )
RETURNS NVARCHAR(20)
AS
BEGIN
    DECLARE @v_name NVARCHAR(20)

    SELECT @v_name = level_name
      FROM dbo.GM_LEVEL
     WHERE @i_exp BETWEEN from_exp AND to_exp

    IF @v_name IS NULL
        SELECT @v_name = level_name
          FROM dbo.GM_LEVEL
         WHERE seq_no = ( SELECT MAX(seq_no) FROM dbo.GM_LEVEL WHERE to_exp < @i_exp )

    RETURN ISNULL(@v_name, N'')
END
GO

/* ---------------------------------------------------------------------------
   The two ends of the level a player is on, and what is left of it. The
   profile's exp bar needs three numbers - the exp he has, the exp the level
   starts at, and the exp the next one starts at - and these hand them out, so
   the bar reads the same ladder the rank does instead of computing a second
   copy of it.

   FN_GetLevelExpLeft is to_exp - exp + 1, because both ends of a GM_LEVEL row
   are inclusive: at exp = to_exp exactly one more point moves the player up.
   At the top level there is no next one, so it returns 0.
   --------------------------------------------------------------------------- */
IF OBJECT_ID(N'dbo.FN_GetLevelFromExp', N'FN') IS NOT NULL DROP FUNCTION dbo.FN_GetLevelFromExp
GO
CREATE FUNCTION dbo.FN_GetLevelFromExp( @i_exp BIGINT )
RETURNS BIGINT
AS
BEGIN
    DECLARE @v BIGINT
    SELECT @v = from_exp FROM dbo.GM_LEVEL WHERE seq_no = dbo.FN_GetLevelNo( @i_exp )
    RETURN ISNULL( @v, 0 )
END
GO

IF OBJECT_ID(N'dbo.FN_GetLevelToExp', N'FN') IS NOT NULL DROP FUNCTION dbo.FN_GetLevelToExp
GO
CREATE FUNCTION dbo.FN_GetLevelToExp( @i_exp BIGINT )
RETURNS BIGINT
AS
BEGIN
    DECLARE @v BIGINT
    SELECT @v = to_exp FROM dbo.GM_LEVEL WHERE seq_no = dbo.FN_GetLevelNo( @i_exp )
    RETURN ISNULL( @v, 0 )
END
GO

IF OBJECT_ID(N'dbo.FN_GetLevelExpLeft', N'FN') IS NOT NULL DROP FUNCTION dbo.FN_GetLevelExpLeft
GO
CREATE FUNCTION dbo.FN_GetLevelExpLeft( @i_exp BIGINT )
RETURNS BIGINT
AS
BEGIN
    DECLARE @v_level INT, @v_top INT, @v_to BIGINT
    SET @v_level = dbo.FN_GetLevelNo( @i_exp )
    SELECT @v_top = MAX(seq_no) FROM dbo.GM_LEVEL
    IF @v_level >= @v_top
        RETURN 0
    SET @v_to = dbo.FN_GetLevelToExp( @i_exp )
    RETURN CASE WHEN @v_to - @i_exp + 1 > 0 THEN @v_to - @i_exp + 1 ELSE 0 END
END
GO

/* ===========================================================================
   SP_GS_GM_LEVEL_SYNC - the only statement that writes a player's level.
     0   synced, @o_level_no / @o_level_name are what the row now holds
    -1   no player number
    -2   the player has no GM_RESULT row
   The UPDATE is skipped when the row already holds the right level, so calling
   this often costs one read and no write.
   =========================================================================== */
IF OBJECT_ID(N'dbo.SP_GS_GM_LEVEL_SYNC', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_GM_LEVEL_SYNC
GO
CREATE PROCEDURE dbo.SP_GS_GM_LEVEL_SYNC
    @i_user_no      VARCHAR(20),
    @o_level_no     INT = 0 OUT,
    @o_level_name   NVARCHAR(20) = N'' OUT,
    @o_sp_rtn       INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SET @o_sp_rtn = -1
    SET @o_level_no = 0
    SET @o_level_name = N''

    IF @i_user_no IS NULL OR LEN(@i_user_no) < 1
        RETURN

    DECLARE @v_exp BIGINT
    SELECT @v_exp = user_exp FROM dbo.GM_RESULT WHERE user_no = @i_user_no
    IF @v_exp IS NULL
    BEGIN
        SET @o_sp_rtn = -2
        RETURN
    END

    DECLARE @v_level INT, @v_name NVARCHAR(20)
    SET @v_level = dbo.FN_GetLevelNo( @v_exp )
    SET @v_name  = dbo.FN_GetLevelName( @v_exp )

    UPDATE dbo.GM_RESULT
       SET level_no   = @v_level,
           level_name = @v_name
     WHERE user_no = @i_user_no
       AND ( level_no   IS NULL OR level_no   <> @v_level
          OR level_name IS NULL OR level_name <> @v_name )

    SET @o_level_no = @v_level
    SET @o_level_name = @v_name
    SET @o_sp_rtn = 0
END
GO

/* ---------------------------------------------------------------------------
   The install-time catch-up, the same rule applied to every row that already
   exists: an account whose exp qualifies gets its level now rather than at its
   next match. Set-based and idempotent - it only touches rows that disagree.
   --------------------------------------------------------------------------- */
IF OBJECT_ID(N'dbo.GM_LEVEL', N'U') IS NOT NULL
BEGIN
    UPDATE	r
       SET	level_no	= dbo.FN_GetLevelNo( r.user_exp ),
			level_name	= dbo.FN_GetLevelName( r.user_exp )
      FROM	dbo.GM_RESULT r
     WHERE	r.level_no   IS NULL
        OR	r.level_name IS NULL
        OR	r.level_no   <> dbo.FN_GetLevelNo( r.user_exp )
        OR	r.level_name <> dbo.FN_GetLevelName( r.user_exp )

    PRINT 'GM_RESULT levels set from GM_LEVEL: ' + CONVERT(VARCHAR(10), @@ROWCOUNT)
END
GO

PRINT 'FN_GetLevelNo, FN_GetLevelName, SP_GS_GM_LEVEL_SYNC ready'
GO
