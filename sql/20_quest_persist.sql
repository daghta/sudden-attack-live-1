/* ===========================================================================
   20_quest_persist.sql - the missions, in the database instead of only in RAM

   Until now a player's four mission slots lived in QuestMgr's static array:
   QuestMgr.h says so plainly ("the database copy is a later step, so a restart
   clears progress for now"), and Lobby::onQuestClose erases the entry when the
   player logs out. A player who got nine of ten headshots lost them by logging
   out, and a server restart cleared everyone's board.

   Three procedures:

     SP_GS_QUEST_R      one player's slots and his finished ids, as text rows
                        "day\r" then "S|slot|quest|slotid|category|current|
                        target|state|reward\r" then "D|quest_id\r".
     SP_GS_QUEST_W      replace one player's whole board in one transaction.
                        All four slots and the finished list are passed, so a
                        write can never leave half a board behind.
                        and, in the same transaction, pay a reward into
                        GM_RESULT and hand the new balance back. The board and
                        the money commit together or not at all, so a crash
                        between "mission done" and "money paid" cannot pay it
                        twice: there is no between.

   The state numbers are QuestState.h's E_STATE: 0 EMPTY, 1 ACTIVE, 2 DONE,
   3 CLAIMED. EMPTY slots are not stored - a slot with no row is empty - so the
   four slot_no values that are written are always 1..4 in the server's terms
   (slot_no 0..3).

   day_no is the server's own day index (QuestMgr::Today()), not a date: the
   server decides what a day is (RESET_HOUR in Quest.ini), and a daily mission
   rolls when the stored day differs from the current one. Storing a date here
   would make two clocks disagree.
   =========================================================================== */
SET NOCOUNT ON;
GO

IF OBJECT_ID(N'dbo.SA_QUEST', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.SA_QUEST (
        user_no     VARCHAR(20) COLLATE Korean_Wansung_CI_AS NOT NULL,
        slot_no     TINYINT     NOT NULL,   -- 0..3, the client's own slot index
        quest_id    INT         NOT NULL,   -- the catalogue id from Quest.ini
        slot_id     INT         NOT NULL,   -- the 2501xx id the panel was given
        category    INT         NOT NULL,   -- 1 Combat 2 Intelligence 3 Recon 4 Black Ops
        [current]   INT         NOT NULL,
        target      INT         NOT NULL,
        state       TINYINT     NOT NULL,   -- 1 ACTIVE 2 DONE 3 CLAIMED
        reward      INT         NOT NULL,   -- copied when the mission was handed out
        day_no      INT         NOT NULL,   -- QuestMgr::Today() at the last write
        upt_time    DATETIME    NOT NULL CONSTRAINT DF_SA_QUEST_upt DEFAULT GETDATE(),
        CONSTRAINT PK_SA_QUEST PRIMARY KEY CLUSTERED (user_no, slot_no),
        CONSTRAINT CK_SA_QUEST_slot  CHECK (slot_no BETWEEN 0 AND 3),
        CONSTRAINT CK_SA_QUEST_state CHECK (state BETWEEN 1 AND 3)
    )
END
GO

IF OBJECT_ID(N'dbo.SA_QUEST_DONE', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.SA_QUEST_DONE (
        user_no     VARCHAR(20) COLLATE Korean_Wansung_CI_AS NOT NULL,
        quest_id    INT         NOT NULL,
        day_no      INT         NOT NULL,
        done_time   DATETIME    NOT NULL CONSTRAINT DF_SA_QUEST_DONE_time DEFAULT GETDATE(),
        CONSTRAINT PK_SA_QUEST_DONE PRIMARY KEY CLUSTERED (user_no, quest_id, day_no)
    )
END
GO

/* ===========================================================================
   SP_GS_QUEST_R - what a login loads.
     0  rows are in @o_result_str (which may be just the day line)
    -1  no player number
   =========================================================================== */
IF OBJECT_ID(N'dbo.SP_GS_QUEST_R', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_QUEST_R
GO
CREATE PROCEDURE dbo.SP_GS_QUEST_R
    @i_user_no      VARCHAR(20),
    @o_result_str   NVARCHAR(2000) OUT,
    @o_sp_rtn       INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SET @o_result_str = ''
    SET @o_sp_rtn = -1

    IF @i_user_no IS NULL OR LEN(@i_user_no) < 1
        RETURN

    DECLARE @v_day INT
    SELECT @v_day = ISNULL(MAX(day_no), 0) FROM dbo.SA_QUEST WHERE user_no = @i_user_no

    SET @o_result_str = CAST(@v_day AS VARCHAR(12)) + CHAR(13)

    SELECT @o_result_str = @o_result_str +
            'S|' + CAST(slot_no AS VARCHAR) + '|' +
            CAST(quest_id AS VARCHAR) + '|' +
            CAST(slot_id AS VARCHAR) + '|' +
            CAST(category AS VARCHAR) + '|' +
            CAST([current] AS VARCHAR) + '|' +
            CAST(target AS VARCHAR) + '|' +
            CAST(state AS VARCHAR) + '|' +
            CAST(reward AS VARCHAR) + CHAR(13)
    FROM dbo.SA_QUEST
    WHERE user_no = @i_user_no
    ORDER BY slot_no

    SELECT @o_result_str = @o_result_str + 'D|' + CAST(quest_id AS VARCHAR) + CHAR(13)
    FROM dbo.SA_QUEST_DONE
    WHERE user_no = @i_user_no
    ORDER BY quest_id

    SET @o_sp_rtn = 0
END
GO

/* ===========================================================================
   SP_GS_QUEST_W - replace one player's board, and pay a reward with it.
   The four slots are passed whole rather than row by row: a partial write
   would leave a player with a mission the server no longer has, or the other
   way round. An empty slot is passed with quest_id 0 and is not stored.
   @i_done is the finished list as "401100,401108," - the same order the server
   holds it in, and an empty string when nothing is finished.
   @i_pay is the reward this write pays, and @o_user_money is the balance after
   it. Both happen inside the one transaction: see the note in the body.
     0  written
    -1  no player number
   =========================================================================== */
IF OBJECT_ID(N'dbo.SP_GS_QUEST_W', N'P') IS NOT NULL DROP PROCEDURE dbo.SP_GS_QUEST_W
GO
CREATE PROCEDURE dbo.SP_GS_QUEST_W
    @i_user_no  VARCHAR(20),
    @i_day      INT,
    -- The reward this write pays, in the same transaction as the board. Zero
    -- for every write that is not a settle or a claim.
    @i_pay      BIGINT = 0,
    -- slot 0
    @i_q0   INT = 0, @i_sid0 INT = 0, @i_cat0 INT = 0, @i_cur0 INT = 0,
    @i_tgt0 INT = 0, @i_st0  INT = 0, @i_rew0 INT = 0,
    -- slot 1
    @i_q1   INT = 0, @i_sid1 INT = 0, @i_cat1 INT = 0, @i_cur1 INT = 0,
    @i_tgt1 INT = 0, @i_st1  INT = 0, @i_rew1 INT = 0,
    -- slot 2
    @i_q2   INT = 0, @i_sid2 INT = 0, @i_cat2 INT = 0, @i_cur2 INT = 0,
    @i_tgt2 INT = 0, @i_st2  INT = 0, @i_rew2 INT = 0,
    -- slot 3
    @i_q3   INT = 0, @i_sid3 INT = 0, @i_cat3 INT = 0, @i_cur3 INT = 0,
    @i_tgt3 INT = 0, @i_st3  INT = 0, @i_rew3 INT = 0,
    @i_done VARCHAR(1000) = '',
    @o_user_money BIGINT = 0 OUT,
    @o_sp_rtn INT OUT
AS
BEGIN
    SET NOCOUNT ON
    SET XACT_ABORT ON
    SET @o_sp_rtn = -1
    SET @o_user_money = 0

    IF @i_user_no IS NULL OR LEN(@i_user_no) < 1
        RETURN

    SET @i_pay = ISNULL(@i_pay, 0)

    BEGIN TRY
        BEGIN TRANSACTION

        DELETE FROM dbo.SA_QUEST WHERE user_no = @i_user_no

        INSERT INTO dbo.SA_QUEST (user_no, slot_no, quest_id, slot_id, category,
                                  [current], target, state, reward, day_no)
        SELECT @i_user_no, v.slot_no, v.quest_id, v.slot_id, v.category,
               v.[current], v.target, v.state, v.reward, @i_day
          FROM ( VALUES
                 (0, @i_q0, @i_sid0, @i_cat0, @i_cur0, @i_tgt0, @i_st0, @i_rew0),
                 (1, @i_q1, @i_sid1, @i_cat1, @i_cur1, @i_tgt1, @i_st1, @i_rew1),
                 (2, @i_q2, @i_sid2, @i_cat2, @i_cur2, @i_tgt2, @i_st2, @i_rew2),
                 (3, @i_q3, @i_sid3, @i_cat3, @i_cur3, @i_tgt3, @i_st3, @i_rew3)
               ) AS v (slot_no, quest_id, slot_id, category, [current], target, state, reward)
         WHERE v.quest_id > 0 AND v.state BETWEEN 1 AND 3

        DELETE FROM dbo.SA_QUEST_DONE WHERE user_no = @i_user_no

        IF LEN(ISNULL(@i_done, '')) > 0
        BEGIN
            INSERT INTO dbo.SA_QUEST_DONE (user_no, quest_id, day_no)
            SELECT DISTINCT @i_user_no, TRY_CAST(value AS INT), @i_day
              FROM STRING_SPLIT(@i_done, ',')
             WHERE LEN(value) > 0
               AND TRY_CAST(value AS INT) IS NOT NULL
        END

        /* The reward, in the transaction that marks the mission done. This is
           the whole reason it lives here and not in a second procedure: a crash
           between the two would leave the mission ACTIVE with the money already
           paid, and the next settle would pay it again. Written this way there
           is nothing between them to crash in. */
        IF @i_pay <> 0
        BEGIN
            UPDATE dbo.GM_RESULT
               SET user_money = CASE SIGN(user_money + @i_pay)
                                  WHEN -1 THEN 0
                                  ELSE (user_money + @i_pay)
                                END,
                   upt_time   = GETDATE()
             WHERE user_no = @i_user_no
        END

        SELECT @o_user_money = ISNULL(user_money, 0) FROM dbo.GM_RESULT WHERE user_no = @i_user_no

        /* The level follows the exp, by the one procedure that owns that rule
           (sql/21_level_sync.sql). A mission reward is money, not exp, so this
           is a no-op today - but a mission is the other place a player's
           numbers change, and the day a mission pays exp the rank must move
           with it without anyone remembering to come back here. */
        DECLARE	@v_lvl_no	INT,
                @v_lvl_name	NVARCHAR(20),
                @v_lvl_rtn	INT
        EXEC	dbo.SP_GS_GM_LEVEL_SYNC	@i_user_no,
                                        @v_lvl_no	OUTPUT,
                                        @v_lvl_name	OUTPUT,
                                        @v_lvl_rtn	OUTPUT

        COMMIT TRANSACTION
        SET @o_sp_rtn = 0
    END TRY
    BEGIN CATCH
        IF @@TRANCOUNT > 0 ROLLBACK TRANSACTION
        SET @o_sp_rtn = -1
        SET @o_user_money = 0
    END CATCH
END
GO

PRINT 'SA_QUEST, SA_QUEST_DONE, SP_GS_QUEST_R, SP_GS_QUEST_W ready'
GO
