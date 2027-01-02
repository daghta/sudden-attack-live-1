/* ---------------------------------------------------------------------------
  10_level_seed.sql

  GM_LEVEL is the ladder: SP_GS_GM_LEVEL_R reads it into the server's grade
  table at startup, and SP_GS_GM_LEVEL_SYNC (sql/21_level_sync.sql) writes a
  player's level from it. An empty table there means a NULL buffer on the
  server, and a table too long for the output parameter cuts the result string
  mid-row, which makes OnLevel bail out before it releases the player builder.

  WHERE THESE NUMBERS COME FROM, AND WHY THEY CHANGED

  The twenty rows this file used to hold were recovered from the 2007 server's
  lowdb_Data3_Data.NDF. They are not the ladder the deployed client draws. The
  client computes the exp bar itself, inside CShell.dll, from a 60-entry table
  of signed 64-bit thresholds at 0x1025c6a0: grade n uses T[n] as the exp it
  begins at and T[n+1] as the exp the next one begins at, one entry per grade,
  straight indexing. The client also draws a per-grade icon rather than a name
  ("Sa_Interface\Menu\Textures\%s\Grade_%d.dtx"), so what a player sees is the
  icon for the grade byte we send in 106 SN_MyProperty, with the bar filled
  from this table.

  The two ladders disagreed from grade 1 upward - 2007 said grade 1 begins at
  3001 exp, the client says 1501, and the gap grew to 610000 by grade 11 - so a
  player whose rank came from the 2007 numbers saw a bar that was already full
  and no promotion. The client wins on screen, so the thresholds below are the
  client's, and the 2007 values are gone.

  seq_no is 0-based and must stay equal to the row number, in order, with no
  gaps: OnLevel checks `lIndex != nRow` and abandons the whole table if one row
  is out of place.

  to_exp is the next row's from_exp minus 1, because both ends are inclusive;
  the last row is open-ended and carries the largest value an INT can hold.

  top_ratio is not a threshold. OnLevel reads it only to test it against
  "0.000", which marks a grade that cannot be lost; nothing is absolute here,
  so the twenty recovered ratios are kept where they were and the rows above
  them carry 100.000. It must never be NULL - OnLevel abandons the table on a
  NULL column.

  NAMES. The client never shows a rank name, only the icon, so the name column
  is for us: logs, queries and the level read. The first twenty keep the 2007
  military names in order. Rows 21 to 60 have no name that anyone ever wrote,
  and inventing ranks above 원수 would be a lie in a column people read, so
  they are marked as placeholders - N'등급 NN'. If a grade has no icon in the
  client's asset, that grade draws a blank picture even though the numbers are
  right.
  --------------------------------------------------------------------------- */

DELETE FROM dbo.GM_LEVEL;

INSERT INTO GM_LEVEL (seq_no, level_name, from_exp, to_exp, top_ratio) VALUES
(0,  N'고문관', 0,         1500,      0.003),
(1,  N'훈련병', 1501,      3000,      0.006),
(2,  N'이병',   3001,      6000,      0.009),
(3,  N'일병',   6001,      9000,      0.018),
(4,  N'상병',   9001,      15000,     0.030),
(5,  N'병장',   15001,     22500,     0.045),
(6,  N'하사',   22501,     32500,     0.075),
(7,  N'중사',   32501,     42500,     0.135),
(8,  N'상사',   42501,     105000,    0.255),
(9,  N'소위',   105001,    135000,    0.425),
(10, N'중위',   135001,    165000,    0.775),
(11, N'대위',   165001,    195000,    1.275),
(12, N'소령',   195001,    225000,    2.275),
(13, N'중령',   225001,    275000,    3.575),
(14, N'대령',   275001,    325000,    5.075),
(15, N'준장',   325001,    375000,    8.075),
(16, N'소장',   375001,    425000,    12.075),
(17, N'중장',   425001,    475000,    17.075),
(18, N'대장',   475001,    575000,    27.075),
(19, N'원수',   575001,    675000,    100.000),
(20, N'등급 21', 675001,   775000,    100.000),
(21, N'등급 22', 775001,   875000,    100.000),
(22, N'등급 23', 875001,   975000,    100.000),
(23, N'등급 24', 975001,   1075000,   100.000),
(24, N'등급 25', 1075001,  1225000,   100.000),
(25, N'등급 26', 1225001,  1375000,   100.000),
(26, N'등급 27', 1375001,  1487500,   100.000),
(27, N'등급 28', 1487501,  1587500,   100.000),
(28, N'등급 29', 1587501,  1737500,   100.000),
(29, N'등급 30', 1737501,  1887500,   100.000),
(30, N'등급 31', 1887501,  2037500,   100.000),
(31, N'등급 32', 2037501,  2187500,   100.000),
(32, N'등급 33', 2187501,  2337500,   100.000),
(33, N'등급 34', 2337501,  2487500,   100.000),
(34, N'등급 35', 2487501,  2687500,   100.000),
(35, N'등급 36', 2687501,  2887500,   100.000),
(36, N'등급 37', 2887501,  3087500,   100.000),
(37, N'등급 38', 3087501,  3287500,   100.000),
(38, N'등급 39', 3287501,  3487500,   100.000),
(39, N'등급 40', 3487501,  3687500,   100.000),
(40, N'등급 41', 3687501,  3937500,   100.000),
(41, N'등급 42', 3937501,  4187500,   100.000),
(42, N'등급 43', 4187501,  4437500,   100.000),
(43, N'등급 44', 4437501,  4687500,   100.000),
(44, N'등급 45', 4687501,  4937500,   100.000),
(45, N'등급 46', 4937501,  5187500,   100.000),
(46, N'등급 47', 5187501,  5687500,   100.000),
(47, N'등급 48', 5687501,  6687500,   100.000),
(48, N'등급 49', 6687501,  8187500,   100.000),
(49, N'등급 50', 8187501,  9187500,   100.000),
(50, N'등급 51', 9187501,  11687500,  100.000),
(51, N'등급 52', 11687501, 12687500,  100.000),
(52, N'등급 53', 12687501, 13687500,  100.000),
(53, N'등급 54', 13687501, 14687500,  100.000),
(54, N'등급 55', 14687501, 15687500,  100.000),
(55, N'등급 56', 15687501, 16687500,  100.000),
(56, N'등급 57', 16687501, 17687500,  100.000),
(57, N'등급 58', 17687501, 19999999,  100.000),
(58, N'등급 59', 20000000, 30000000,  100.000),
(59, N'등급 60', 30000001, 2147483647, 100.000);

DECLARE @n INT, @bad INT, @lo INT, @hi INT, @open INT;

SELECT  @n    = COUNT(*),
        @lo   = MIN(seq_no),
        @hi   = MAX(seq_no),
        @bad  = SUM(CASE WHEN from_exp > to_exp THEN 1 ELSE 0 END),
        @open = SUM(CASE WHEN level_name IS NULL OR from_exp IS NULL
                           OR to_exp IS NULL OR top_ratio IS NULL THEN 1 ELSE 0 END)
  FROM dbo.GM_LEVEL;

PRINT 'GM_LEVEL rows: ' + CONVERT(VARCHAR(10), @n) + ', seq_no ' + CONVERT(VARCHAR(10), @lo) + '..' + CONVERT(VARCHAR(10), @hi)
IF @bad > 0
    THROW 50011, 'GM_LEVEL has a row whose from_exp is greater than to_exp', 1;
IF @open > 0
    THROW 50013, 'GM_LEVEL has a NULL column: OnLevel abandons the whole table on one', 1;
IF @n = 0
    THROW 50012, 'GM_LEVEL is empty: the server would crash on OnLevel', 1;
IF @n <> 60 OR @lo <> 0 OR @hi <> 59
    THROW 50014, 'GM_LEVEL is not the client''s 60 grades, seq_no 0..59', 1;
IF EXISTS ( SELECT 1 FROM dbo.GM_LEVEL a
             JOIN dbo.GM_LEVEL b ON b.seq_no = a.seq_no + 1
            WHERE b.from_exp <> a.to_exp + 1 )
    THROW 50015, 'GM_LEVEL rows are not contiguous: a gap or an overlap between two grades', 1;

SELECT seq_no, level_name, from_exp, to_exp, top_ratio FROM dbo.GM_LEVEL ORDER BY seq_no;
GO
