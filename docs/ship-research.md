# Voyage Century Online: sourced ship statistics

Research date: 2026-11-29. Every number below was read directly from a source listed in the Sources section. Anything that is *inferred* is marked as such.

## TL;DR

- **Primary source (English VCO, IGG/Skyunion official site, 2007-2008):** three "Detailed ... Ship Information" tables (Battle / Trading / Raiding), each giving the Beginner ship plus Level 1-10. They list cannons, hull, sail, sailors, load, both sail propulsions, turning, and the required character skills. There are also three rebuild pages that give timber, metal, skills, ship-skill level and city per level. **The Beginner row matches the emulator's tier-0 ship exactly:** 4 cannons, hull 400, sail 300, 30 sailors, load 300, propulsion 60/0, turning 5.
- **Secondary source (Chinese 航海世纪, Snail/woniu official site, about 2008, still online):** the same 30 ships plus the tier-10 "95" variants, with Chinese names, per-ship rebuild city and materials. Its numbers are consistently **English value + 50 hull, +30 sail, +5 load**. *Inferred:* that offset is the level-1 bonus from the ship skills (Structure +40 hull / +5 load, Military +10 hull / +10 sail, Maneuverability +20 sail; the ship-skill rule is stated on the fandom wiki).
- **Tertiary source (voyagecentury.fandom.com, a later international version):** gives English ship names, the "ship model" tooltip values (= English value minus Beginner base) and silver costs.
- **Coverage:** sourced stats for **30 tiered ships**: Beginner + 10 battle + 10 trading + 10 raiding (the Beginner ship is already in the emulator). That covers every client IDName from 4715 to 4745 except **4733 快速武装突击舰**. **4746 小型冒险船 and 4747 大型冒险船** were not found in any source.
- **One ship per line per tier** for tiers 1-9 in all sources. Tier 10 had a second, higher variant in the Chinese/later versions ("95-level", rebuilt at Tortuga). The English 2007-08 site lists only one per tier.

## Status in this server

- The eight ships in `data/contracts/ships.json` match the EN official rows
  exactly (cannons, hull, sail, sailors, load, both propulsions, turning,
  skill levels). The server stores the EN pages' **first** propulsion column
  as `Triangular` and the second as `Square`, which is the order the EN
  header gives. Keep that convention when importing more rows, or swap both
  fields for every ship together after checking the client.
- Tier 1 already has the only original ship of each line (Light Armed Ship,
  Light Freighter, Light Raiding Ship), so the Athens and Alexandria rebuild
  window shows what the 2007 game offered there.
- Tiers 2–10 are rebuilt only in Genoa, Algiers, Seville, Hamburg, Muscat,
  Seoul and Beijing, none of which exist on the server yet
  (`Rules.RebuildTiers` is `[1]`). Import those rows together with the ports.
- **Model ids are the blocker for the 23 ships not yet in the data.** The
  sources give stats but not the client `Model` (`2011NNN`), `Photo`
  (`2001NN`) or mast ids (`22111NN` / `22114NN` / `22117NN`), and the client's
  ship model INIs carry no names. A wrong model id can crash the client (see
  `docs/windows-client-notes.md`). The known pairs are 4695→2011001,
  4715→2011006, 4716→2011002, 4717→2011014, 4719→2011013, 4725→2011008,
  4736→2011017 and 4737→2011019; the rest need identifying, for example by
  matching the `Photo` icons against screenshots of each ship.

## Column legend

- `Can` = max cannon slots
- `Hull` = durability
- `Sail` = sail durability
- `Crew` = max sailors
- `Load` = max loading capacity
- `SqP` = square-sail propulsion (横帆动力)
- `TriP` = triangular/fore-sail propulsion (纵帆动力)
- `Oar` = oar propulsion (桨动力)
- `Turn` = turning speed
- `Req` = character skills needed to sail/rebuild. Battle and raiding ships need Voyage/Sea Battle; trading ships need Voyage/Eloquence.
- `ShipSkill` = the ship's own skill level needed to rebuild: Military Equipment (武装) for battle, Structure (构造) for trading, Maneuverability (机动) for raiding.

**Propulsion column order caveat:** the English page's header reads "Triangular Sail Propulsion | Square Sail Propulsion". The values only make sense with the first number as square and the second as triangular. Merchant ships show `66 0`, and the Chinese page gives 横帆(square)=66, 纵帆(fore/triangular)=0. The level-9/10 raiders show `119 0`, which matches CN 横帆119 纵帆0 桨25. The tables below therefore put **SqP first**, matching the CN labels. Check which emulator field the client treats as "triangular" before importing.

`EN` values come from the English official list pages and are the ones to use for the emulator, because its tier-0 ship matches them. `CN` values come from vc.woniu.com. Any CN value that differs from EN by something other than the +50/+30/+5 skill offset is shown in **bold** and listed in the Confidence section.

---

## Beginner ship (tier 0) - IDName00004695 小型双桅三角帆船 "Light Double Mast Lateen Sail Ship"

| Source | Can | Hull | Sail | Crew | Load | SqP | TriP | Turn |
|---|---|---|---|---|---|---|---|---|
| EN official (battle/trading/raiding list pages, identical row on all three) | 4 | 400 | 300 | 30 | 300 | 60 | 0 | 5 |

This matches the emulator's current values. Shipyard price (emulator: 800) was **not found** in any source.

---

## Battle ships (kind 0, 战船, ship skill = Military Equipment / 武装)

Rebuild silver comes from the fandom wiki and the cyberly guide, and agrees with the emulator rules. Timber and metal are identical on the EN rebuild page, the CN page and the fandom wiki. Rebuild city is from the **EN official** page (2007-02).

| Tier | IDName | CN name | English name | Can | Hull | Sail | Crew | Load | SqP | TriP | Turn | Req (Voyage / Sea Battle) | ShipSkill | EN rebuild city | CN rebuild city |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 4715 | 小型武装船 | Light Armed Ship | 18 | 1660 | 650 | 40 | 330 | 66 | 7 | 6 | 1 / - (CN: 1 / 1) | 1 | Athens, Beirut, Alexandria, Istanbul | 雅典, 热那亚 (Athens, Genoa) |
| 2 | 4716 | 武装巡逻船 | Armed Patrol Ship | 32 | 3060 | 1020 | 55 | 360 | 72 | 8 | 6 | 11 / 5 | 10 | Genoa | 热那亚 Genoa |
| 3 | 4717 | 小型护卫舰 | Light Frigate Ship | 46 | 4500 | 1500 | 70 | 400 | 78 | 8 | 6 | 21 / 10 | 20 | Algiers | 阿尔及尔 Algiers |
| 4 | 4718 | 轻型护航舰 (CN site spells it 轻型护卫舰) | Light Escort Ship | 60 | 6100 | 2200 | 95 | 440 | 84 | 9 | 7 | 31 / 15 | 30 | Algiers | Algiers |
| 5 | 4719 | 中型武装战舰 | Medium Armed Battleship | 74 | 7660 | 2870 | 115 | 510 | 90 | 10 | 7 | 41 / 20 | 40 | Seville | 塞维利亚 Seville |
| 6 | 4720 | 重型护航舰 | Heavy Escort Ship | 90 (**CN 88**) | 9530 (**CN 9480**) | 4100 | 145 | 620 | 96 | 10 | 7 | 51 / 25 | 50 | Seville | Seville |
| 7 | 4721 | 驱逐舰 | Destroyer | 102 | 11930 | 6300 | 170 | 800 | 102 | 11 | 8 | 61 / 30 | 60 | Hamburg | 汉堡 Hamburg |
| 8 | 4722 | 巡洋舰 | Cruiser | 114 | 14700 | 9200 | 200 | 1000 | 108 | 11 | 8 | 71 / 35 | 70 | Hamburg | Hamburg |
| 9 | 4723 | 郑和官船 | Zheng He Official Ship | 130 | 18000 | 13300 | 240 | 1130 | 114 | 12 | 8 | 81 / 40 (2007 copy said 71) | 80 | Muscat | 马斯喀特 Muscat |
| 10 | 4724 | 装甲战列舰 | Armoured Battleship | 144 | 22200 | 18500 | 330 | 1380 | 120 | 13 | 10 (**CN 9**) | 91 / 45 | 90 | Beijing | 直沽 (Zhigu) |
| 10+ | (not in client list) | 强化装甲战列舰 | Intensified Armed Warship | CN only: 204 | 26850 | 20530 | 410 | 1585 | 125 | 14 | 11 | 95 / 50 | 95 | - | 托尔蒂城 Tortuga |

The tier-10+ row is CN-only and includes the CN +50/+30/+5 offset.

Oar propulsion is 0 for all battle ships (CN).

The CN "full" values for tiers 1-10 are the EN value + 50 hull / +30 sail / +5 load. Examples: T1 1710/680/335; T5 7710/2900/515; T10 22250/18530/1385.

**Fandom "ship model" tooltip values** are EN minus Beginner base. Examples: T1 1260 hull / 350 sail / 30 load / 6 SqP / 7 TriP / 10 crew / 14 cannons / 1 turn; T5 7260/2570/210/30/10/85/70/2; T6 9130/3800/320/36/10/115/84/2; T10 21800/18200/1080/60/13/300/140/4.

---

## Trading ships (kind 1, 商船, ship skill = Structure / 构造)

| Tier | IDName | CN name | English name | Can | Hull | Sail | Crew | Load | SqP | TriP | Turn | Req (Voyage / Eloquence) | ShipSkill | EN rebuild city | CN rebuild city |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 4736 | 小型宽身船 | Light Freighter | 4 | 820 | 450 | 30 | 500 | 66 | 0 | 6 | 1 / - (CN 1 / 1) | 1 | Athens, Beirut, Alexandria, Istanbul | 雅典, 热那亚 |
| 2 | 4737 | 小型商用船 | Light Merchant Ship | 6 | 1320 | 700 | 35 | 740 | 72 | 0 | 6 | 11 / 5 | 10 | Genoa | Genoa |
| 3 | 4738 | 小型武装商船 (CN site: 小武装商船) | Light Armed Galleon | 8 | 1880 | 1100 (**CN 1050**) | 45 | 940 | 78 | 0 | 6 | 21 / 10 | 20 | Algiers | Algiers |
| 4 | 4739 | 中型宽身船 | Medium Freighter | 10 | 2670 | 1480 | 60 | 1140 | 84 | 0 | 6 | 31 / 15 | 30 | Algiers | Algiers |
| 5 | 4740 | 中型贸易船 | Medium Trading Ship | 12 | 3400 | 1930 | 70 | 1300 | 90 | 0 | 6 | 41 / 20 | 40 | Seville | Seville |
| 6 | 4741 | 中型武装商船 | Medium Armed Merchant Ship | 14 | 4620 | 2760 | 90 | 1450 | 96 | 0 | 6 | 51 / 25 | 50 | Seville | Seville |
| 7 | 4742 | 大型宽身船 | Heavy Freighter | 16 | 6620 | 4300 | 120 | 1600 | 102 | 0 | 6 | 61 / 30 | 60 | Hamburg | Hamburg |
| 8 | 4743 | 大型贸易船 | Heavy Trading Ship | 18 | 9000 | 6100 | 150 | 1700 | 108 | 0 | 6 | 71 / 35 | 70 | Hamburg | Hamburg |
| 9 | 4744 | 武装贸易船 | Armed Trading Ship | 20 | 12600 | 8800 | 190 | 1800 | 114 | 0 | 6 | 81 / 40 (list page says "Voyage71", rebuild page and CN say 81) | 80 | **Seoul** | **马斯喀特 Muscat** |
| 10 | 4745 | 郑和宝船 | Zheng He Treasure Ship | 24 | 17100 | 12400 | 205 | 1950 | 120 | 0 | 6 | 91 / 45 | 90 | Beijing | 直沽 Zhigu |
| 10+ | (not in client list) | 远洋武装贸易船 | Ocean Armed Trade Ship | CN only: 24 | 20450 | 14330 | 205 | 2605 | 120 | 10 | 7 | 95 / 50 | 95 | - | Tortuga |

English names for tiers 5-9 come from the fandom "Ship" overview table and the cyberly guide. Neither has stat pages for those ships, so the stats come only from the EN and CN official tables.

---

## Raiding / adventure ships (kind 2, 突击船, ship skill = Maneuverability / 机动)

| Tier | IDName | CN name | English name | Can | Hull | Sail | Crew | Load | SqP | TriP | Oar (CN) | Turn | Req (Voyage / Sea Battle) | ShipSkill | EN rebuild city | CN rebuild city |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 4725 | 轻型突击船 | Light Raiding Ship | 18 | 410 | 710 | 50 | 315 (**CN 505**, almost certainly a CN typo; fandom 320) | 71 | 15 | 0 | 7 | 1 / - (CN 1 / 1) | 1 | Athens, Beirut, Alexandria, Istanbul | 雅典, 热那亚 |
| 2 | 4726 | 多桅帆突击船 | Multi Mast Raiding Ship | 20 | 570 | 1120 | 70 | 335 | 77 | 16 | 0 | 8 | 11 / 5 | 10 | Genoa | Genoa |
| 3 | 4727 | 快速突击船 | Fast Raiding Ship | 22 | 770 | 1630 | 90 | 360 | 83 | 17 | 0 | 9 | 21 / 10 | 20 | Algiers | Algiers |
| 4 | 4728 | 三角帆突击船 | Lateen Raiding Ship | 24 | 1100 | 2430 | 120 | 385 | 89 | 19 | 0 | 10 | 31 / 15 | 30 | Algiers | Algiers |
| 5 | 4729 | 中型突击舰 | Medium Raiding Ship | 26 | 1400 | 3280 (**CN 3210**) | 150 | 450 | 95 | 20 | 0 | 11 | 41 / 20 | 40 | Seville | Seville |
| 6 | 4730 | 中型快速突击舰 | Medium Fast Raiding Ship | 28 | 1960 | 4550 | 190 | 550 | 101 | 21 | 0 | 12 | 51 / 25 | 50 | Seville | Seville |
| 7 | 4731 | 武装突击舰 | Armed Raiding Ship | 34 | 2960 | 7000 | 240 | 720 | 107 | 22 | 0 | 13 | 61 / 30 | 60 | Hamburg | Hamburg |
| 8 | 4732 | 武装快速突击舰 | Armed Fast Raiding Ship | 38 | 4270 | 11200 (**CN 10230**) | 300 | 900 | 113 | 23 | 0 | 14 | 71 / 35 (EN rebuild page says 81) | 70 | Hamburg | Hamburg |
| 9 | 4734 | 巨型地中海桨帆船 | Colossal Mediterranean Oar Sail Ship / Oar Sailboat | 44 (**CN 46**) | 6080 | 14690 | 390 | 1120 | 119 | 0 | 25 | 15 | 81 / 40 (EN rebuild page says 91) | 80 | Muscat | Muscat |
| 10 | 4735 | 巨型朝鲜龟型船 | Colossal Korean Turtle Shaped Ship | 58 | 8500 | 20630 | 490 | 1220 | 125 | 0 | 26 | 17 | 91 / 45 (EN rebuild page garbled "11") | 90 | Seoul | 汉城, 济洲, 郁陵 (Seoul, Jeju, Ulleung) |
| 10+ | (not in client list) | 巨型武装桨帆船 | Giant Armed Oared Sailboat | CN only: 58 | 13250 | 24730 | 630 | 1405 | 130 | 0 | 27 | 17 | 95 / 50 | 95 | - | Tortuga |

**4733 快速武装突击舰** ("Fast Armed Raiding Ship"): no source lists it. It is not on the CN official raider page, which jumps straight from 武装快速突击舰 (T8) to 巨型地中海桨帆船 (T9), and not on the EN list. *Inferred:* it is probably an unused or renamed string. No stats are available.

---

## Rebuild requirements per tier (identical for all three lines)

This table is sourced from the EN official rebuild pages (battleship.php / tradingship.php / raidingship.php), the CN woniu pages and the fandom wiki; all of them agree. Silver is from fandom and cyberly only. The EN rebuild pages do not show silver.

| Tier | Silver | Timber | Metal | Ship skill lvl | Voyage | Sea Battle / Eloquence |
|---|---|---|---|---|---|---|
| 1 | 500 | 2x L1 timber | 2x Pig Iron | 1 | 1 | 1 (CN) |
| 2 | 10,000 | 10x L1, 10x L2 | 10x Pig Iron, 10x Pure Iron | 10 | 11 | 5 |
| 3 | 45,000 | 25x L1, L2, L3 | 25x Pig Iron, Pure Iron, Bronze | 20 | 21 | 10 |
| 4 | 150,000 | 40x L2, L3, L4 | 40x Pure Iron, Bronze, Brass | 30 | 31 | 15 |
| 5 | 350,000 | 60x L3, L4, L5 | 60x Bronze, Brass, Copper (红铜) | 40 | 41 | 20 |
| 6 | 720,000 | 80x L4, L5, L6 | 80x Brass, Copper, Green Silver | 50 | 51 | 25 |
| 7 | 1,250,000 | 110x L5, L6, L7 | 110x Copper, Green Silver, Pure Silver | 60 | 61 | 30 |
| 8 | 2,000,000 | 150x L6, L7, L8 | 150x Green Silver, Pure Silver, Gold | 70 | 71 | 35 |
| 9 | 3,000,000 | 170x L7, L8, L9 | 170x Pure Silver, Gold, Purple Gold (紫金) | 80 | 81 | 40 |
| 10 | 45,000,000 | 200x L8, L9, L10 | 200x Gold, Purple Gold, Black Gold (乌金) | 90 | 91 | 45 |
| 10+ (CN/later only) | 50,000,000 | 300x L10 timber, 100x Eaglewood (沉香木) | 300x Black Gold, 100x Cold Iron of Deep Sea (深海寒铁), plus 25x Sapphire (海蓝宝石) and 25x Obsidian (黑瞿石), Olivine (橄榄石) or both, depending on line | 95 | 95 | 50 |

Rebuild cities (EN official, 2007-2008):

| Tier | Battle | Trading | Raiding |
|---|---|---|---|
| 1 | Athens, Beirut, Alexandria, Istanbul | Athens, Beirut, Alexandria, Istanbul | Athens, Beirut, Alexandria, Istanbul |
| 2 | Genoa | Genoa | Genoa |
| 3-4 | Algiers | Algiers | Algiers |
| 5-6 | Seville | Seville | Seville |
| 7-8 | Hamburg | Hamburg | Hamburg |
| 9 | Muscat | Seoul | Muscat |
| 10 | Beijing | Beijing | Seoul |

This matches the emulator's existing rules. The CN site differs: T1 is Athens/Genoa, T9 is Muscat for every line, and T10 is Zhigu (直沽) for battle and trading. The later fandom version lists many more cities.

## Ships per tier

- EN official (2007-2008): exactly one ship per line per tier, levels 1-10.
- CN official (about 2008): one per line per tier for 1-10, plus a "95" variant per line rebuilt at Tortuga. The CN battle page also lists two special battle ships that are not rebuild-line ships: 龙头炮舰 (Dragon Head Gunboat: 64 cannons, SqP 95, TriP 20, load 555, turn 10, crew 100; needs Voyage, Sea Battle and Eloquence 1) and 明轮双桅炮舰 (Minglun Double Mast Gunboat: 154 cannons, SqP 110, oar 15, load 1805, turn 10, crew 530; needs 105/105/105). The CN page gives no hull or sail values for either.
- Fandom (later version, up to v0.9x): tiers 11-15 add 1-5 ships per tier (Royal Multi Mast Armor Ship, Apollo Escort Ship, Ares' Battle Ship, Poseidon Interceptor, etc.). That is the only evidence for more than one ship per line per tier, and it comes from a much later game version.
- *Inferred:* the 6 slots per line in the rebuild window exist for those later expansions. For a 2007-era server, one ship per tier per line is what the sources support.

---

## Confidence / gaps

**High confidence:** for all 30 tiered ships, cannons, crew, square/triangular/oar propulsion, turning, skill requirements, ship-skill level and materials. The EN and CN official sites agree, apart from the known skill offset.

**Discrepancies between EN official and CN official** (outside the +50/+30/+5 offset). Values recomputed from fandom tooltips (= model + Beginner base) are shown where they exist:

| Ship | Field | EN | CN | Fandom-derived | Likely correct |
|---|---|---|---|---|---|
| Battle T6 Heavy Escort Ship | cannons | 90 | 88 | 88 (84+4) | 88? (EN may be a typo) |
| Battle T6 Heavy Escort Ship | hull | 9530 | 9480 | 9530 (9130+400) | 9530 (CN typo) |
| Battle T10 Armoured Battleship | turning | 10 | 9 | 9 (4+5) | 9? |
| Trading T3 Light Armed Galleon | sail | 1100 | 1050 | 1000 (700+300) | unclear |
| Raiding T1 Light Raiding Ship | load | 315 | 505 | 315 (15+300) | 315 (CN typo) |
| Raiding T4 Lateen Raiding Ship | sail | 2430 | 2460 | 2760 (tooltip 2460+300; the fandom "stats" box wrongly copies T3's 1660) | EN/CN agree on 2430 (+30 offset) |
| Raiding T5 Medium Raiding Ship | sail | 3280 | 3210 | n/a | unclear |
| Raiding T8 Armed Fast Raiding Ship | sail | 11200 | 10230 | n/a | unclear (one is a digit typo) |
| Raiding T9 Colossal Mediterranean | cannons | 44 | 46 | n/a | unclear |

**Version notes:**
- The EN official tables are English VCO by IGG/Skyunion: battle list captured 2007-07-16 and 2008-03-06 (identical except a typo fix), trading and raiding lists 2008-03. The rebuild pages exist from 2007-02. This is the version the emulator's tier-0 ship matches.
- The CN woniu pages are 航海世纪 (Chinese) with a ©2008 footer. They include the 95-level ships and the Dragon Head and Minglun gunboats, so they are a later content version than the 2007 EN site.
- Fandom covers a much later international build (patch 0.68 made T10 ships free for new characters; 0.91 removed Genoa as a rebuild city). Its "stats" boxes are mostly copies of the CN values, and its tooltips are "ship model" item stats.
- The 2004 Chinese beta site (snailgame.net/111) lists different early ship names (小型三角帆船, 多桅三角帆船, 小型轻快船, 远洋帆船, ...) without readable stats. Do not use it.
- No Bounty Bay Online data was needed or used.

**Gaps (no source found):**
- Shipyard purchase prices for any ship, including the tier-0 price of 800 in the emulator.
- Stats or any mention of **4733 快速武装突击舰**, **4746 小型冒险船** and **4747 大型冒险船**.
- English per-ship names for merchant tiers 5-9 and raider tiers 5-9 come only from the fandom overview table and the cyberly guide; the EN official lists call them "Level N Trading/Raiding Ship".
- *Inferred, not sourced:* the IDName-to-tier mapping. It is based on the Chinese name matches, which are exact except for 4718 and 4738, where the spelling differs by one character, and on the sequential ID order.
- The meaning of the EN column order "Triangular | Square" (see the caveat above).

---

## Sources

1. EN official, Battle Ship List (stats, Beginner + L1-10): https://web.archive.org/web/20080306050710/http://www.voyagecenturyonline.com/battleshiplist.php. Earlier identical copy: https://web.archive.org/web/20070716153846/http://vc.igg.com/battleshiplist.php
2. EN official, Trading Ship List: https://web.archive.org/web/20080308193646/http://www.voyagecenturyonline.com/tradingshiplist.php
3. EN official, Raiding Ship List: https://web.archive.org/web/20080312165128/http://www.voyagecenturyonline.com/raidingshiplist.php
4. EN official, Battle Ship rebuild (materials, skills, city): https://web.archive.org/web/20070203062200/http://www.voyagecenturyonline.com/battleship.php
5. EN official, Trading Ship rebuild: https://web.archive.org/web/20080306053656/http://www.voyagecenturyonline.com/tradingship.php
6. EN official, Raiding Ship rebuild: https://web.archive.org/web/20070206212651/http://www.voyagecenturyonline.com/raidingship.php (also 20080308193626)
7. CN official 航海世纪, merchant ships 商船: http://vc.woniu.com/2j/czzb_1.htm (live as of 2026-11-29)
8. CN official, warships 战船: http://vc.woniu.com/2j/czzb_1_1.htm
9. CN official, raiding ships 突击船: http://vc.woniu.com/2j/czzb_1_2.htm
10. CN official, ship attribute definitions (船只属性): http://vc.woniu.com/2j/hhcs_1.htm
11. Fandom wiki (later international version), ship pages with stats, tooltips and silver costs, e.g. https://voyagecentury.fandom.com/wiki/Light_Armed_Ship, plus the overview table and ship-skill bonuses at https://voyagecentury.fandom.com/wiki/Ship. Raw wikitext was pulled via api.php.
12. Cyberly walkthrough (English names per tier, silver, materials): https://www.cyberly.org/game-cheats/pc-walkthroughs/voyage-century.html
13. 17173 guide (CN, rebuild-city summary: 1 Athens, 2 Genoa, 3-4 Algiers, 5-6 Seville, 7-8 Hamburg, 9 Muscat, 10 Zhigu/Seoul): http://hhsj.17173.com/guide/14.htm
