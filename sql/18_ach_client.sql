-- =====================================================================
-- 18_ach_client.sql — الإنجازات اللي الكلاينت بتاع ريفو بيعرضها فعلاً
--
-- ده مش نظام جديد. ده أصغر حاجة الكلاينت محتاجها، مبنيّة على اللي
-- الكلاينت نفسه بيقوله:
--
-- الكلاينت (CShell.dll، 3,973,120 بايت، md5
-- 5467eece716992ec2b609c45b88ea035) فيه جدول ثابت في .rdata من
-- 0x1026d390 لـ 0x1026d650: 22 بند، كل بند 32 بايت:
--   +0x00  رقم البند (client id)
--   +0x04  الترتيب (ordinal) — ده اللي بيحدد مكان القيمة
--   +0x08  الاسم
--   +0x0c / +0x10 / +0x14  ثلاث نصوص وصف
--   +0x18 / +0x1c  مصفوفتين عتبات، كل واحدة 7 أرقام
--
-- ودالة الرسم 0x100b8e44 بتقرا 0x4(%esi) (الترتيب) وتوزّعه:
--   ترتيب < 0        -> dword واحد في player+0xc0
--   0..5             -> player+0xc4[ترتيب]
--   6..9             -> player+0xdc[ترتيب-6]
--   10..15           -> player+0xec[ترتيب-10]
--   16..             -> player+0x104[ترتيب-16]
-- وبعدها 0x100b8eac بيقارن القيمة بعتبات +0x18 ويطلع المستوى.
--
-- يعني: الكلاينت بيحسب المستوى بنفسه. اللي ناقصه رقم واحد لكل بند،
-- وبييجي في أربع رسائل من السيرفر للكلاينت:
--   661  28 بايت   6 قيم من +4  -> player+0xc4[0..5]
--   662  20 بايت   4 قيم من +4  -> player+0xdc[0..3]
--   663  28 بايت   6 قيم من +4  -> player+0xec[0..5]
--   664  24 بايت   5 قيم من +4  -> player+0x104[0..4]
-- 6+4+6+5 = 21 = عدد البنود اللي ليها مكان في المصفوفات. البند 22
-- (Big Head، رقم 1) قيمته dword في player+0xc0 ومفيش رسالة بتكتبه
-- (شوف الملاحظة تحت)، فمش بنبعته.
--
-- عشان كده الجداول هنا صغيرة: جدول تعريف بالبنود زي ما الكلاينت
-- بيسميها، وجدول قيمة واحدة لكل (لاعب، بند). مفيش عتبات ومفيش
-- مستويات مخزّنة — الكلاينت هو اللي بيحسبها، وتخزينها هنا يخلي
-- الرقم اللي في الداتابيز يختلف عن اللي على الشاشة.
-- =====================================================================

SET NOCOUNT ON;
GO

-- ---------------------------------------------------------------------
-- 1) ach_client — تعريف البنود زي ما هي في الكلاينت بالحرف
--    packet_no و slot_index هما مكان القيمة في الرسالة، والاتنين
--    مقروءين من الكلاينت مش مخترعين.
--    item_code بيربط البند ببند في ach_item (بيانات 2012) لو موجود،
--    للتقارير ولإن طبقة ach_level موجودة أصلاً. القيمة نفسها بتتخزن
--    في player_ach_client مش في player_ach_progress.
--    counted_by: مين اللي بيحرّك الرقم. NULL = مش بنعدّه.
-- ---------------------------------------------------------------------
IF OBJECT_ID(N'dbo.ach_client', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.ach_client (
        client_id   INT           NOT NULL,
        ordinal     SMALLINT      NOT NULL,
        packet_no   SMALLINT      NULL,
        slot_index  SMALLINT      NULL,
        name_en     NVARCHAR(60)  NOT NULL,
        item_code   NVARCHAR(60)  NULL,
        counted_by  NVARCHAR(40)  NULL,
        note        NVARCHAR(300) NULL,
        CONSTRAINT PK_ach_client PRIMARY KEY (client_id),
        CONSTRAINT UQ_ach_client_ordinal UNIQUE (ordinal),
        CONSTRAINT UQ_ach_client_slot UNIQUE (packet_no, slot_index),
        CONSTRAINT CK_ach_client_packet CHECK (packet_no IS NULL OR packet_no IN (661, 662, 663, 664)),
        CONSTRAINT FK_ach_client_item FOREIGN KEY (item_code) REFERENCES dbo.ach_item(code)
    );
END
GO

-- البذرة بتتكتب بـMERGE مش DELETE+INSERT: player_ach_client فيها
-- مفتاح أجنبي للجدول ده، فحذف الصفوف على قاعدة فيها تقدّم لاعبين
-- هيفشل. الـMERGE بيحدّث التعريف ويسيبه لو هو هو.
MERGE dbo.ach_client AS t
USING (VALUES
--  id  ord  pkt  slot  name                   item_code                 counted_by              note
(   1,  -1, NULL, NULL, N'Big Head',            NULL,                     NULL,                   N'قيمته dword في player+0xc0؛ مفيش رسالة بتكتبه، والكلاينت بيصفّره عند إعادة الاتصال (0x10151f80). سيبناه مش مبعتوث عشان يقرا صفر زي أي إنجاز مش محقّق.'),
(   4,   0,  661,    0, N'Assault Rifle',        N'jeongong.assault',      N'kill_weapon',         N'قتل بالبندقية الهجومية'),
(   5,   1,  661,    1, N'Sniper Rifle',         N'jeongong.sniper',       N'kill_weapon',         N'قتل بالقناصة'),
(   6,   2,  661,    2, N'CQ Firearm',           N'jeongong.special',      N'kill_weapon',         N'قتل بـ SMG/MG/شوزن'),
(   7,   3,  661,    3, N'Side Arm',             N'jeongong.secondary',    N'kill_weapon',         N'قتل بالمسدس'),
(   8,   4,  661,    4, N'Melee',                N'jeongong.melee',        N'kill_weapon',         N'قتل بالسكين/الفأس'),
(   9,   5,  661,    5, N'Grenades',             N'jeongong.thrown',       N'kill_weapon',         N'قتل بقنبلة'),
(  11,   6,  662,    0, N'Combat Mission',       N'mugong.order_combat',   NULL,                   N'مهام قتالية من نافذة الأوامر — السيرفر مش بيشوفها في 2009، فبتفضل صفر'),
(  12,   7,  662,    1, N'Intel Mission',        N'mugong.order_intel',    NULL,                   N'مهام استخبارات — مش ملحوظة على السيرفر'),
(  13,   8,  662,    2, N'Field Mission',        N'mugong.order_battle',   NULL,                   N'مهام ميدانية — مش ملحوظة'),
(  14,   9,  662,    3, N'Special Mission',      N'mugong.order_special',  NULL,                   N'مهام خاصة — مش ملحوظة'),
(  16,  10,  663,    0, N'Team Deathmatch',      N'chamjeon.tdm',          N'win_mode',            N'فوز في TDM'),
(  17,  11,  663,    1, N'Demolition',           N'chamjeon.demo',         N'win_mode',            N'فوز في التفجير'),
(  18,  12,  663,    2, N'Occupation',           N'chamjeon.capture',      N'win_mode',            N'فوز في 점령전 (Occupation). الاسم الكوري في 2012 هو capture'),
(  19,  13,  663,    3, N'Submission',           N'chamjeon.submission',   N'win_mode',            N'فوز في 서브미션'),
(  20,  14,  663,    4, N'Capture',              N'chamjeon.retrieve',     N'win_mode',            N'فوز في 탈취미션 (سحب/أخذ الهدف). الاسم الكوري في 2012 هو retrieve'),
(  21,  15,  663,    5, N'Touchdown',            N'chamjeon.touchdown',    N'win_mode',            N'فوز في 터치다운'),
(  23,  16,  664,    0, N'Supporting a Comrade', N'jakjeon.supply',        N'gift_item',           N'إهداء عنصر — السيرفر بيشوف الإهداء (724/726)'),
(  24,  17,  664,    1, N'Clan War Count',       N'jakjeon.clan_count',    N'clan_war_complete',   N'حرب كلان — السيرفر مش بيلعب حروب كلان لسه، فبتفضل صفر'),
(  25,  18,  664,    2, N'Clan War Victory',     N'jakjeon.clan_win',      N'clan_war_win',        N'فوز حرب كلان — نفس السبب'),
(  26,  19,  664,    3, N'Playing Together',     N'jakjeon.together',      N'play_with_friend',    N'مباراة مع صديق/عضو كلان — محتاج معرفة الصداقة، مش موجودة في 2009'),
(  27,  20,  664,    4, N'Room Leader',          N'jakjeon.host',          N'host_room',           N'إنشاء غرفة — السيرفر بيشوفها (611)')
) AS s (client_id, ordinal, packet_no, slot_index, name_en, item_code, counted_by, note)
   ON t.client_id = s.client_id
WHEN MATCHED THEN UPDATE SET
     ordinal = s.ordinal, packet_no = s.packet_no, slot_index = s.slot_index,
     name_en = s.name_en, item_code = s.item_code, counted_by = s.counted_by, note = s.note
WHEN NOT MATCHED THEN INSERT (client_id, ordinal, packet_no, slot_index, name_en, item_code, counted_by, note)
     VALUES (s.client_id, s.ordinal, s.packet_no, s.slot_index, s.name_en, s.item_code, s.counted_by, s.note);
GO

-- ---------------------------------------------------------------------
-- 2) player_ach_client — الرقم الوحيد اللي بيتخزن
--    BIGINT في الداتابيز و INT في الرسالة: لما نبعته بنقصّه لـ INT
--    بـ clamp، مش بـ cast، عشان رقم كبير مايلفّش لصفر.
-- ---------------------------------------------------------------------
IF OBJECT_ID(N'dbo.player_ach_client', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.player_ach_client (
        user_no     VARCHAR(20)  NOT NULL,
        client_id   INT          NOT NULL,
        value       BIGINT       NOT NULL CONSTRAINT DF_pac_value DEFAULT (0),
        updated_at  DATETIME2(0) NOT NULL CONSTRAINT DF_pac_updated DEFAULT (SYSDATETIME()),
        CONSTRAINT PK_player_ach_client PRIMARY KEY (user_no, client_id),
        CONSTRAINT FK_pac_client FOREIGN KEY (client_id) REFERENCES dbo.ach_client(client_id),
        CONSTRAINT CK_pac_value CHECK (value >= 0)
    );
END
GO

-- ---------------------------------------------------------------------
-- 3) SP_GS_GM_ACH_CLIENT_R — القراءة
--    بترجّع صف لكل بند ليه مكان في الرسايل، مرتب بالرسالة والخانة،
--    والسيرفر بيعمّر المصفوفة من الصفوف دي. أي بند مش موجود في
--    player_ach_client بيرجع صفر (LEFT JOIN) — يعني "لسه" مش "مش
--    موجود"، والكلاينت بيعرضه مستوى 1 وبار فاضي.
-- ---------------------------------------------------------------------
IF OBJECT_ID(N'dbo.SP_GS_GM_ACH_CLIENT_R', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SP_GS_GM_ACH_CLIENT_R;
GO
CREATE PROCEDURE dbo.SP_GS_GM_ACH_CLIENT_R
    @i_user_no      VARCHAR(20),
    @o_result_str   NVARCHAR(4000) = N'' OUTPUT,
    @o_sp_rtn       INT = 0 OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @o_sp_rtn = 0;
    SET @o_result_str = N'';

    -- قيم الصف الواحد: رقم الرسالة، الخانة، القيمة
    DECLARE @v_packet SMALLINT, @v_slot SMALLINT, @v_value BIGINT;

    IF @i_user_no IS NULL OR LEN(@i_user_no) < 1
    BEGIN
        SET @o_sp_rtn = -1;
        RETURN -1;
    END

    -- صف لكل خانة: packet|slot|value، الصفوف مفصولة بـCR والخوانات
    -- بـ'|' — نفس الشكل اللي SP_GS_GM_LEVEL_R بيرجّعه، والسيرفر
    -- بيقراه بنفس الأداة (ITable::IFACTORY()->Create).
    -- بنلف على الصفوف بكيرسور ونلزق، زي SP_GS_GM_LEVEL_R بالظبط،
    -- بدل STRING_AGG اللي محتاج SQL Server 2017. الشكل واحد:
    -- packet|slot|value و CR في آخر كل صف.
    DECLARE cursor_Ach CURSOR LOCAL FAST_FORWARD FOR
        SELECT  c.packet_no, c.slot_index, ISNULL( v.value, 0 )
          FROM  dbo.ach_client c
     LEFT JOIN  dbo.player_ach_client v
            ON  v.client_id = c.client_id
            AND v.user_no   = @i_user_no
         WHERE  c.packet_no IS NOT NULL
      ORDER BY  c.packet_no, c.slot_index;

    OPEN cursor_Ach;
    FETCH NEXT FROM cursor_Ach INTO @v_packet, @v_slot, @v_value;
    WHILE @@FETCH_STATUS = 0
    BEGIN
        SET @o_result_str = @o_result_str +
              CAST( @v_packet AS NVARCHAR(8) ) + N'|' +
              CAST( @v_slot   AS NVARCHAR(8) ) + N'|' +
              CAST( CASE WHEN @v_value < 0 THEN 0
                         WHEN @v_value > 2147483647 THEN 2147483647
                         ELSE @v_value END AS NVARCHAR(20) ) + NCHAR(13);

        FETCH NEXT FROM cursor_Ach INTO @v_packet, @v_slot, @v_value;
    END
    CLOSE cursor_Ach;
    DEALLOCATE cursor_Ach;

    IF @o_result_str IS NULL
        SET @o_result_str = N'';

    RETURN 0;
END
GO

-- ---------------------------------------------------------------------
-- 4) SP_GS_GM_ACH_CLIENT_W — الكتابة
--    21 قيمة، بنفس ترتيب الرسايل، من غير ما السيرفر يحتاج يعرف
--    أرقام البنود. القيمة السالبة بتتحول لصفر (نفس اللي الكلاينت
--    بيعمله في setter بتاعه)، والقيمة اللي فوق INT_MAX بتتقص عند
--    INT_MAX بدل ما تلف.
-- ---------------------------------------------------------------------
IF OBJECT_ID(N'dbo.SP_GS_GM_ACH_CLIENT_W', N'P') IS NOT NULL
    DROP PROCEDURE dbo.SP_GS_GM_ACH_CLIENT_W;
GO
CREATE PROCEDURE dbo.SP_GS_GM_ACH_CLIENT_W
    @i_user_no  VARCHAR(20),
    -- 661
    @i_p661_1   BIGINT = 0, @i_p661_2 BIGINT = 0, @i_p661_3 BIGINT = 0,
    @i_p661_4   BIGINT = 0, @i_p661_5 BIGINT = 0, @i_p661_6 BIGINT = 0,
    -- 662
    @i_p662_1   BIGINT = 0, @i_p662_2 BIGINT = 0, @i_p662_3 BIGINT = 0,
    @i_p662_4   BIGINT = 0,
    -- 663
    @i_p663_1   BIGINT = 0, @i_p663_2 BIGINT = 0, @i_p663_3 BIGINT = 0,
    @i_p663_4   BIGINT = 0, @i_p663_5 BIGINT = 0, @i_p663_6 BIGINT = 0,
    -- 664
    @i_p664_1   BIGINT = 0, @i_p664_2 BIGINT = 0, @i_p664_3 BIGINT = 0,
    @i_p664_4   BIGINT = 0, @i_p664_5 BIGINT = 0,
    @o_sp_rtn   INT = 0 OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @o_sp_rtn = 0;

    IF @i_user_no IS NULL OR LEN(@i_user_no) < 1
    BEGIN
        SET @o_sp_rtn = -1;
        RETURN -1;
    END

    DECLARE @rows TABLE (packet_no SMALLINT, slot_index SMALLINT, value BIGINT);

    INSERT INTO @rows (packet_no, slot_index, value) VALUES
        (661, 0, @i_p661_1), (661, 1, @i_p661_2), (661, 2, @i_p661_3),
        (661, 3, @i_p661_4), (661, 4, @i_p661_5), (661, 5, @i_p661_6),
        (662, 0, @i_p662_1), (662, 1, @i_p662_2), (662, 2, @i_p662_3),
        (662, 3, @i_p662_4),
        (663, 0, @i_p663_1), (663, 1, @i_p663_2), (663, 2, @i_p663_3),
        (663, 3, @i_p663_4), (663, 4, @i_p663_5), (663, 5, @i_p663_6),
        (664, 0, @i_p664_1), (664, 1, @i_p664_2), (664, 2, @i_p664_3),
        (664, 3, @i_p664_4), (664, 4, @i_p664_5);

    SET XACT_ABORT ON;
    BEGIN TRANSACTION;
    BEGIN TRY
        MERGE dbo.player_ach_client WITH (HOLDLOCK) AS t
        USING ( SELECT c.client_id,
                       CASE WHEN r.value < 0 THEN 0
                            WHEN r.value > 2147483647 THEN 2147483647
                            ELSE r.value END AS value
                  FROM @rows r
                  JOIN dbo.ach_client c
                    ON c.packet_no = r.packet_no AND c.slot_index = r.slot_index
               ) AS s
           ON t.user_no = @i_user_no AND t.client_id = s.client_id
        WHEN MATCHED THEN
            UPDATE SET value = s.value, updated_at = SYSDATETIME()
        WHEN NOT MATCHED THEN
            INSERT (user_no, client_id, value, updated_at)
            VALUES (@i_user_no, s.client_id, s.value, SYSDATETIME());
        COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @@TRANCOUNT > 0 ROLLBACK TRANSACTION;
        SET @o_sp_rtn = -2;
        THROW;
    END CATCH

    RETURN 0;
END
GO

-- ---------------------------------------------------------------------
-- 5) عرض للمراجعة: البند، قيمته، ومستواه حسب عتبات 2012 (لو مربوطة)
--    المستوى هنا للمراجعة بس؛ اللي الكلاينت بيرسمه بيتحسب من عتباته
--    هو، ولو العتبتين اختلفوا الكلاينت هو الصح.
-- ---------------------------------------------------------------------
IF OBJECT_ID(N'dbo.vw_ach_client', N'V') IS NOT NULL DROP VIEW dbo.vw_ach_client;
GO
CREATE VIEW dbo.vw_ach_client
AS
SELECT  c.client_id,
        c.packet_no,
        c.slot_index,
        c.name_en,
        c.item_code,
        c.counted_by,
        CAST( ISNULL( v.value, 0 ) AS INT ) AS value
  FROM  dbo.ach_client c
 LEFT JOIN dbo.player_ach_client v ON v.client_id = c.client_id;
GO

-- ---------------------------------------------------------------------
-- 6) تحقّق
-- ---------------------------------------------------------------------
SELECT COUNT(*) AS ach_client_rows FROM dbo.ach_client;               -- 22
SELECT COUNT(*) AS slots FROM dbo.ach_client WHERE packet_no IS NOT NULL; -- 21
SELECT packet_no, COUNT(*) AS slots FROM dbo.ach_client
 WHERE packet_no IS NOT NULL GROUP BY packet_no ORDER BY packet_no;    -- 661:6 662:4 663:6 664:5
SELECT c.client_id, c.name_en, c.item_code
  FROM dbo.ach_client c
 WHERE c.item_code IS NOT NULL
   AND NOT EXISTS (SELECT 1 FROM dbo.ach_item i WHERE i.code = c.item_code); -- صفر صفوف
GO
