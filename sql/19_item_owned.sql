-- =====================================================================
-- 19_item_owned.sql - what a player owns, and buying it
--
-- The shop has been a catalogue only: the server answers 700 with the list
-- (587/588/589) and 704 with an exit result, and it has nowhere to record a
-- purchase. There is no owned-item concept anywhere in this server - the only
-- inventory code is a relay of the client's own NN_Inventory packet - so this
-- file is the store, and nothing else yet.
--
-- Two procedures:
--   SP_GS_ITEM_OWNED_R  read one player's owned items, one row per item and
--                       period, "item|period|expire" with CR between rows -
--                       the same shape SP_GS_GM_ACH_CLIENT_R and
--                       SP_GS_GM_LEVEL_R use, so the server reads it with the
--                       same tool.
--   SP_GS_ITEM_BUY      buy one row of the catalogue: check the money in
--                       GM_RESULT, deduct it, and record the ownership, all in
--                       one transaction, so a crash between the two cannot
--                       leave a player charged with nothing to show for it.
--
-- Money is GM_RESULT.user_money, the same column the login reads and the
-- starting-balance default writes. Nothing here invents a second wallet.
--
-- NOT WIRED YET, deliberately: the client's buy request has not been decoded.
-- Item.h says the buy and inventory messages are not documented, and guessing a
-- command number would put a purchase on the wire that no client sent. These
-- procedures are the database half; the server half waits for the decode.
-- =====================================================================
SET NOCOUNT ON;
GO

IF OBJECT_ID(N'dbo.SA_ITEM_OWNED', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.SA_ITEM_OWNED (
        -- Same collation as GM_RESULT.user_no (Korean_Wansung_CI_AS, from the
        -- 2009 dump). Without it the view below cannot join the two: SQL Server
        -- refuses a column-to-column comparison across collations (Msg 468).
        user_no     VARCHAR(20) COLLATE Korean_Wansung_CI_AS NOT NULL,
        -- The client's own WEAPONS.TXT section number, the same value the 588
        -- record carries at +8. Not an id of ours.
        item_index  INT          NOT NULL,
        -- A period is part of what was bought: 30 days of the AK is a different
        -- purchase from 7 days of it, and the shop sells them as separate rows.
        period_days INT          NOT NULL,
        buy_time    DATETIME     NOT NULL CONSTRAINT DF_SA_IO_buy    DEFAULT GETDATE(),
        expire_time DATETIME     NOT NULL,
        CONSTRAINT PK_SA_ITEM_OWNED PRIMARY KEY CLUSTERED (user_no ASC, item_index ASC, period_days ASC)
    );
END
GO

IF NOT EXISTS (SELECT 1 FROM sys.indexes WHERE name = 'IX_SA_ITEM_OWNED_expire')
    CREATE NONCLUSTERED INDEX IX_SA_ITEM_OWNED_expire
        ON dbo.SA_ITEM_OWNED (expire_time ASC);
GO

-- ---------------------------------------------------------------------------
--  Read: one row per owned item+period.
--  An expired row is still returned: the client decides what to draw with the
--  expiry it is given, and hiding it here would make an expired weapon look
--  like a bug rather than a lapse.
-- ---------------------------------------------------------------------------
IF OBJECT_ID(N'dbo.SP_GS_ITEM_OWNED_R', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SP_GS_ITEM_OWNED_R;
GO
CREATE PROCEDURE dbo.SP_GS_ITEM_OWNED_R
    @i_user_no    VARCHAR(20),
    @o_result_str NVARCHAR(4000) = N'' OUTPUT,
    @o_sp_rtn     INT = 0 OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @o_sp_rtn = 0;
    SET @o_result_str = N'';

    IF @i_user_no IS NULL OR LEN(@i_user_no) < 1
    BEGIN
        SET @o_sp_rtn = -1;
        RETURN -1;
    END

    DECLARE @v_item INT, @v_period INT, @v_expire DATETIME;

    DECLARE cursor_Owned CURSOR LOCAL FAST_FORWARD FOR
        SELECT item_index, period_days, expire_time
          FROM dbo.SA_ITEM_OWNED
         WHERE user_no = @i_user_no
      ORDER BY item_index, period_days;

    OPEN cursor_Owned;
    FETCH NEXT FROM cursor_Owned INTO @v_item, @v_period, @v_expire;
    WHILE @@FETCH_STATUS = 0
    BEGIN
        SET @o_result_str = @o_result_str +
              CAST( @v_item   AS NVARCHAR(12) ) + N'|' +
              CAST( @v_period AS NVARCHAR(12) ) + N'|' +
              CONVERT( NVARCHAR(19), @v_expire, 120 ) + NCHAR(13);

        FETCH NEXT FROM cursor_Owned INTO @v_item, @v_period, @v_expire;
    END
    CLOSE cursor_Owned;
    DEALLOCATE cursor_Owned;

    IF @o_result_str IS NULL
        SET @o_result_str = N'';

    RETURN 0;
END
GO

-- ---------------------------------------------------------------------------
--  Buy one catalogue row.
--
--  @o_result   0 = bought
--              1 = the player has no GM_RESULT row (not a real account)
--              2 = not enough money
--              3 = bad arguments (item <= 0, period not one the shop sells,
--                  price negative)
--  @o_money    the balance after the call, so the shop screen can show it
--              without a second query.
--
--  Buying the same item and period again extends it: the new expiry is the
--  later of "now" and the current expiry, plus the period. That is what a
--  player expects from a top-up, and it cannot silently shorten a longer
--  remaining time.
-- ---------------------------------------------------------------------------
IF OBJECT_ID(N'dbo.SP_GS_ITEM_BUY', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SP_GS_ITEM_BUY;
GO
CREATE PROCEDURE dbo.SP_GS_ITEM_BUY
    @i_user_no     VARCHAR(20),
    @i_item_index  INT,
    @i_period_days INT,
    @i_price       BIGINT,
    @o_result      INT      = 0 OUTPUT,
    @o_money       BIGINT   = 0 OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @o_result = 3;
    SET @o_money  = 0;

    IF @i_user_no IS NULL OR LEN(@i_user_no) < 1
        RETURN 3;
    IF @i_item_index IS NULL OR @i_item_index <= 0
        RETURN 3;
    IF @i_period_days IS NULL OR @i_period_days NOT IN (1, 7, 15, 30)
        RETURN 3;
    IF @i_price IS NULL OR @i_price < 0
        RETURN 3;

    SET XACT_ABORT ON;
    BEGIN TRANSACTION;

    BEGIN TRY
        DECLARE @v_money BIGINT;

        SELECT @v_money = user_money
          FROM dbo.GM_RESULT WITH (UPDLOCK, ROWLOCK)
         WHERE user_no = @i_user_no;

        IF @v_money IS NULL
        BEGIN
            ROLLBACK TRANSACTION;
            SET @o_result = 1;
            RETURN 1;
        END

        IF @v_money < @i_price
        BEGIN
            ROLLBACK TRANSACTION;
            SET @o_result = 2;
            SET @o_money  = @v_money;
            RETURN 2;
        END

        SET @v_money = @v_money - @i_price;

        UPDATE dbo.GM_RESULT
           SET user_money = @v_money,
               upt_time   = GETDATE()
         WHERE user_no = @i_user_no;

        DECLARE @v_expire DATETIME;

        SELECT @v_expire = expire_time
          FROM dbo.SA_ITEM_OWNED WITH (UPDLOCK, HOLDLOCK)
         WHERE user_no = @i_user_no
           AND item_index = @i_item_index
           AND period_days = @i_period_days;

        IF @v_expire IS NULL
            INSERT INTO dbo.SA_ITEM_OWNED (user_no, item_index, period_days, buy_time, expire_time)
            VALUES (@i_user_no, @i_item_index, @i_period_days, GETDATE(),
                    DATEADD(DAY, @i_period_days, GETDATE()));
        ELSE
        BEGIN
            IF @v_expire < GETDATE()
                SET @v_expire = GETDATE();

            UPDATE dbo.SA_ITEM_OWNED
               SET expire_time = DATEADD(DAY, @i_period_days, @v_expire),
                   buy_time    = GETDATE()
             WHERE user_no = @i_user_no
               AND item_index = @i_item_index
               AND period_days = @i_period_days;
        END

        COMMIT TRANSACTION;
        SET @o_result = 0;
        SET @o_money  = @v_money;
        RETURN 0;
    END TRY
    BEGIN CATCH
        IF @@TRANCOUNT > 0 ROLLBACK TRANSACTION;
        SET @o_result = -1;
        THROW;
    END CATCH
END
GO

-- ---------------------------------------------------------------------------
--  A look for the operator: who owns what, and what is still running.
-- ---------------------------------------------------------------------------
IF OBJECT_ID(N'dbo.vw_item_owned', N'V') IS NOT NULL DROP VIEW dbo.vw_item_owned;
GO
CREATE VIEW dbo.vw_item_owned
AS
SELECT  o.user_no,
        o.item_index,
        o.period_days,
        o.buy_time,
        o.expire_time,
        CASE WHEN o.expire_time > GETDATE() THEN 1 ELSE 0 END AS is_active,
        r.user_money
  FROM  dbo.SA_ITEM_OWNED o
  LEFT JOIN dbo.GM_RESULT r ON r.user_no = o.user_no;
GO

SELECT COUNT(*) AS SA_ITEM_OWNED_rows FROM dbo.SA_ITEM_OWNED;
GO
