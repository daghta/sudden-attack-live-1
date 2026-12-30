/* ---------------------------------------------------------------------------
  10_level_seed.sql

  GM_LEVEL is what SP_GS_GM_LEVEL_R reads and OnLevel builds a table straight
  from its result. An empty table there means a NULL buffer on the server, and
  a table too long for the 2000-byte output parameter cuts the result string
  mid-row, which makes OnLevel bail out before it releases the player builder.

  These are the twenty rows that were in the 2007 LOW_DB, recovered from the
  database files, not reconstructed:

  source : lowdb_Data3_Data.NDF, page at byte offset 65536, a type-1 data page
           with 20 slots. Every slot holds one GM_LEVEL row; each row's fixed
           part decodes as seq_no (int32), from_exp (int32), to_exp (int32),
           top_ratio (numeric(8,3), sign byte plus a 4-byte mantissa scaled by
           1000).
  method : the 20 slot offsets were read from the page's slot array, each
           record decoded at its slot offset, and the rows checked against each
           other: seq_no 0..19 with no gaps, every from_exp equal to the
           previous to_exp + 1, and the last row ending at 99999999. All 20
           records agreed, so no vote was needed across copies; the page holds
           a single copy of the table.

  level_name is the one column the data page does not give cleanly (its text
  bytes decode as a localized label with a leading quote character), so the
  names here are the twenty rank names the same database lists, in order, in
  the VW_LEVEL view that dbo.SP_MB_USR_R2 pivots on. That view text sits in
  lowdb_Data0.MDF and lists them as: 고문관, 훈련병, 이병, 일병, 상병, 병장,
  하사, 중사, 상사, 소위, 중위, 대위, 소령, 중령, 대령, 준장, 소장, 중장,
  대장, 원수 - twenty names for twenty rows.
  --------------------------------------------------------------------------- */

DELETE FROM dbo.GM_LEVEL;

INSERT INTO GM_LEVEL (seq_no, level_name, from_exp, to_exp, top_ratio) VALUES
(0,  N'고문관', 0,        3000,      0.003),
(1,  N'훈련병', 3001,     6000,      0.006),
(2,  N'이병',   6001,     9000,      0.009),
(3,  N'일병',   9001,     18000,     0.018),
(4,  N'상병',   18001,    30000,     0.030),
(5,  N'병장',   30001,    45000,     0.045),
(6,  N'하사',   45001,    75000,     0.075),
(7,  N'중사',   75001,    135000,    0.135),
(8,  N'상사',   135001,   255000,    0.255),
(9,  N'소위',   255001,   425000,    0.425),
(10, N'중위',   425001,   775000,    0.775),
(11, N'대위',   775001,   1275000,   1.275),
(12, N'소령',   1275001,  2275000,   2.275),
(13, N'중령',   2275001,  3575000,   3.575),
(14, N'대령',   3575001,  5075000,   5.075),
(15, N'준장',   5075001,  8075000,   8.075),
(16, N'소장',   8075001,  12075000,  12.075),
(17, N'중장',   12075001, 17075000,  17.075),
(18, N'대장',   17075001, 27075000,  27.075),
(19, N'원수',   27075001, 99999999,  100.000);

DECLARE @n INT, @bad INT, @lo INT, @hi INT;

SELECT  @n   = COUNT(*),
        @lo  = MIN(seq_no),
        @hi  = MAX(seq_no),
        @bad = SUM(CASE WHEN from_exp > to_exp THEN 1 ELSE 0 END)
  FROM dbo.GM_LEVEL;

PRINT 'GM_LEVEL rows: ' + CONVERT(VARCHAR(10), @n) + ', seq_no ' + CONVERT(VARCHAR(10), @lo) + '..' + CONVERT(VARCHAR(10), @hi)
IF @bad > 0
    THROW 50011, 'GM_LEVEL has a row whose from_exp is greater than to_exp', 1;
IF @n = 0
    THROW 50012, 'GM_LEVEL is empty: the server would crash on OnLevel', 1;
IF (@hi - @lo + 1) <> @n
    PRINT 'WARNING: GM_LEVEL seq_no is not contiguous'
ELSE
    PRINT 'GM_LEVEL seq_no is contiguous'

SELECT seq_no, level_name, from_exp, to_exp, top_ratio FROM dbo.GM_LEVEL ORDER BY seq_no;
GO
