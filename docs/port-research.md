# Port research: Alexandria, Genoa, Algiers and Seville

Research notes for populating more ports, using the original beta 1.21
client resources and comparing them with the server data that is actually
loaded. Athens is the reference port: it is fully configured and its client
marks match the server NPC positions (for example the Shipyard Boss mark is
at (26, −59) and server NPC 121 stands at (30, −59)).

## Sources

| Source | What it gives |
| --- | --- |
| `resource/ini/window/map/<scene>.ini` | Scene name key plus **named map marks**: service NPCs, exits and gathering areas, with `x`/`y` = world X/Z. |
| `resource/ini/scenes/<scene>.ini` | Render setup only (models, textures, weather, music) and a `Premodel` list of preloaded actor models (`320xxxx`). No NPC placement. |
| `resource/ini/window/MAPPED/mapped.ini` | `IDName` string table (GBK) for the names used in the marks. |
| `data/contracts/npcs.json`, `data/contracts/scene-links.json` | Server NPCs and scene links. **These are the files the server loads** (`src/game/data.cpp:105-109`). |
| `data/game/npcs.json`, `data/game/scenelinks.json` | Older copies that are **not loaded**; `game/npcs.json` lacks NPCs 91001–91004 and `game/scenelinks.json` differs from the contract file. Edit the `contracts` files. |
| `config/server.json` → `ZoneRouting` | Which zone process owns each scene. |

The marks were extracted with a small script that reads each map INI as GBK
and pairs every `markN.name` with its `//<[IDName…]->[…]` comment.

## Scene ids

Every port follows the same numbering: `xx001` city, `xx002` dock,
`xx003` offshore, `xx999` outskirts, and sometimes `xx004` (a "to city"
transition) or `xx006` (church).

| Port | City | Dock | Offshore | Outskirts | Other |
| --- | --- | --- | --- | --- | --- |
| Athens 雅典 | 1024001 | 1024002 | 1024003 | 1024999 | 1024004 (to city), 1024006 (church) |
| Alexandria 亚历山大 | 1032001 | 1032002 | 1032003 | 1032999 | 1032004 (to city) |
| Genoa 热那亚 | 1018001 | 1018002 | 1018003 | 1018999 | 1018004 (to city) |
| Algiers 阿尔及尔 | 1034001 | 1034002 | 1034003 | 1034999 | — |
| Seville 塞维利亚 | 1012001 | 1012002 | 1012003 | 1012999 | — |

## Client map marks

Role names are translated from the Chinese `IDName` text. The server's
English names for the Athens equivalents are given where they exist.

| Mark text | IDName | Role (server name in Athens) |
| --- | --- | --- |
| 银行职员 | 4945 | Bank Clerk |
| 仓库管理员 | 4946 | Warehouse Manager |
| 技能导师 | 4944 | Skill Tutor |
| 铁匠 | 4961 | Blacksmith |
| 裁缝 | 4962 | Tailor |
| 炼金术师 | 10199 | Alchemist |
| 交易所老板 | 4953 | Trader (exchange owner) |
| 官员 | 4947 | Official |
| 公会 | 10054 | Guild (Guild Manager) |
| 战盟负责人 | 5228 | Ares Warrior Alliance Master |
| 探盟负责人 | 5231 | Adventurer Alliance Master |
| 商会负责人 | 5229 | Merchant Guild Master |
| 工会负责人 | 5230 | Craft union leader (Master of Alliance) |
| 船厂老板 | 4952 | Shipyard Boss |
| 码头伙计 | 4936 | Docker |
| 教士 / 神甫 | 4949 / 4948 | Cleric / Priest |
| 酒馆 / 教堂 | 6829 / 6830 | Tavern / Church (building) |
| 去… / 上岸 | various / 10260 | Exit to another scene / Go ashore |
| 采矿 / 伐木 / 种植区域 | 10347 / 10264 / 10079 | Mining / logging / farming area |

### Alexandria

City `1032001` (13 marks):

| X | Z | Mark |
| ---: | ---: | --- |
| 33 | −21 | Exit to dock (去亚历山大码头) |
| 29 | −21 | Skill Tutor |
| 18 | −21 | Guild |
| 37 | 23 | Trader |
| −14 | 16 | Blacksmith |
| −10 | 46 | Tailor |
| 22 | 5 | Alchemist |
| −34 | 17 | Official |
| −9 | 38 | Tavern |
| 34 | 47 | Cleric (教士) |
| 44 | 49 | Craft union leader |
| 35 | 59 | Merchant Guild Master |
| 12 | 24 | Unnamed mark (`IDName00010421`, no text in the string table) |

**No Bank Clerk or Warehouse Manager mark.** Athens, Genoa, Algiers and
Seville all mark both services in their city maps; Alexandria marks neither.

Dock `1032002` (6 marks): exit to city (88, 94), exit to outskirts
(125, 106), **Shipyard Boss (133, 77)**, Docker (156, 36), Ares Warrior
Alliance Master (84, 66), Adventurer Alliance Master (130, 46).

Offshore `1032003`: go ashore (−87, 513). Outskirts `1032999`: exit to city
(−245, −324), farming (−115, −297), logging (−102, −220), mining (−283, −238).
`1032004`: exit to city (4, 1).

Dock `Premodel` actor models: 3201005, 3201013, 3201014, 3202010, 3202012,
3202021, 3202022 (plus `…15` variants). Athens' Shipyard Boss model 3201020
is not in that list.

### Genoa

City `1018001` (15 marks): church (54, 33), exits to outskirts (22, 63) and
dock (−4, 42), tavern (38, −16), Blacksmith (31, −22), Trader (29, 1),
Guild (57, 4), **Bank Clerk (23, 32)**, **Warehouse Manager (−3, 20)**,
Tailor (22, −32), Alchemist (15, −19), Skill Tutor (3, 39), Merchant Guild
Master (23, 10), craft union leader (−3, 6), Official (46, −9).

Dock `1018002` (5 marks): exit to city (143, −192), **Shipyard Boss
(60, −125)**, Docker (146, −10), Ares Warrior Alliance Master (99, −171),
Adventurer Alliance Master (80, −145).

Offshore: go ashore (−103, −35). Outskirts: exit to city (−156, −114).
`1018004`: exit to city (−6, −20).

### Algiers

City `1034001` (13 marks): Blacksmith (46, 25), Official (53, 32),
**Warehouse Manager (71, 42)**, tavern (95, 33), exits to dock (109, 20) and
(35, 35), Alchemist (47, 0), Guild (34, 10), Tailor (26, 5), Skill Tutor
(108, 15), **Bank Clerk (22, −6)**, craft union leader (53, 28), Merchant
Guild Master (76, 38).

Dock `1034002` (8 marks): exits to city (−34, −62) and (−116, −19), exit to
outskirts (−17, −49), **Shipyard Boss (−55, −171)**, Docker (−57, −191),
Trader (−47, −97), Ares Warrior Alliance Master (−40, −160), Adventurer
Alliance Master (−33, −173).

Offshore `1034003`: no marks. Outskirts: exit to dock (−356, 571).

### Seville

City `1012001` (13 marks): Alchemist (11, −73), Blacksmith (−4, −53),
Tailor (−14, −31), Official (11, 61), **Bank Clerk (24, 65)**, Skill Tutor
(130, 103), **Warehouse Manager (58, 94)**, tavern (105, −22), exit to dock
(132, 112), Guild (87, 53), Priest (47, 51), craft union leader (68, 15),
Merchant Guild Master (85, −3).

Dock `1012002` (7 marks): Docker (149, −21), **Shipyard Boss (100, −75)**,
exits to city (53, −96) and outskirts (−47, 23), Trader (9, −11), Ares
Warrior Alliance Master (28, −21), Adventurer Alliance Master (138, −47).

Offshore `1012003`: no marks. Outskirts: exit to dock (−41, 178).

## What the server has today

| Port | NPCs (`contracts/npcs.json`) | Scene links (`contracts/scene-links.json`) | Zone |
| --- | --- | --- | --- |
| Athens | 13 city NPCs, Docker and Shipyard Boss on the dock, Priest in the church | complete | `zone` |
| Alexandria | Docker 2000574 at (156, 4.14, 36) with Set sail / Buy provisions; "Mahmoud" 2000560 in the city at (46.05, 5.22, 37.19), greeting only | 740 dock→city, 741 city→dock, 742 dock→offshore (sail), 743 offshore→dock (go ashore), 91802 ocean→offshore, 91902 offshore→ocean | 1032001–1032003 → `zone-east` |
| Genoa, Algiers, Seville | none | none | default `zone` |

The protocol diagnostics catalog was empty (`0 observed issue signatures`)
after playing the prologue, the Athens dock and the shipyard rebuild window.

## What Alexandria needs to match Athens

Services are data-driven: the shipyard requires an NPC whose `Shop` has key
`"18"` (`Player::shipyard_service`, `src/game/ship_services.cpp`), and the
bank, warehouse and mail menus are `Options[].Action` values (`Bank`,
`Warehouse`, `Mail`, `Collect`), as on Athens NPCs 101 and 102.

1. **Shipyard** – add a Shipyard Boss to `1032002` at the client mark
   (133, 77), modelled on Athens NPC 121 (`Options`: Trade / Sail / Bye,
   `Shop: {"18": [...]}`). Tier-1 rebuilds already list Alexandria in
   `ships.json` → `Rebuilds[0].Cities`, so rebuild, ship market, dock and dye
   work once the NPC exists. Open point: which model to use (3201020 as in
   Athens, or one of the dock's preloaded actor models).
2. **Shops** – Trader at (37, 23) with an Alexandria `Shop["21"]` goods list,
   Blacksmith (−14, 16), Tailor (−10, 46) and Alchemist (22, 5). The goods
   each sells need a source; Athens' Trader greeting lists Athens'
   specialities, Alexandria's are not documented in the client marks.
3. **Bank and warehouse** – the original Alexandria city map marks neither.
   Adding them follows the request to match Athens but departs from the
   client evidence; if added, place them at unmarked spots and say so in
   the data.
4. **Other city NPCs** – Skill Tutor (29, −21), Official (−34, 17), Guild
   (18, −21), Merchant Guild Master (35, 59), craft union leader (44, 49),
   Cleric (34, 47), and the two alliance masters on the dock. Decide whether
   "Mahmoud" stays or becomes one of these roles.
5. **Outskirts** – link `1032002` (125, 106) ↔ `1032999` (−245, −324), and
   add `1032999` (and `1032004` if used) to `ZoneRouting` → `zone-east`.
   Otherwise the outskirts would load in the default `zone` process.
6. **Heights** – marks only give X/Z. Take Y from the server's surface data
   (`Surface::height`, `src/game/surface.cpp`) or from an in-game position
   readout; city ground is near Y ≈ 5 (Mahmoud 5.22, link 741 at 5.15).

### Implemented

Added to `data/contracts/npcs.json` (ids 140–162), copying the Athens NPC of
the same role for model, options and shop, at the client mark position with
the height returned by `Surface::height`:

| Id | Scene | Role | X, Y, Z | Note |
| --- | --- | --- | --- | --- |
| 140 | 1032001 | Skill Tutor | 29, 4.75, −21 | |
| 141 | 1032001 | Bank Clerk | 12, 3.49, 24 | **Not in the original map**; placed at the unnamed mark |
| 142 | 1032001 | Warehouse Manager | 16, 3.24, 24 | **Not in the original map**; next to the bank |
| 143 | 1032001 | Guild Manager | 18, 5.46, −21 | |
| 144 | 1032001 | Blacksmith | −14, 3.25, 16 | Athens stock |
| 145 | 1032001 | Alchemist | 22, 3.55, 5 | Athens stock |
| 146 | 1032001 | Tailor | −10, 3.72, 46 | Athens stock |
| 147 | 1032001 | Official | −34, 3.86, 17 | Nobility is a global rank, not per country |
| 148 | 1032001 | Master of Alliance | 44, 5.49, 49 | |
| 149 | 1032001 | Merchant Guild Master | 35, 5.50, 59 | |
| 150 | 1032001 | Cleric | 34, 5.50, 47 | Greeting only, like the Athens Priest |
| 160 | 1032002 | Shipyard Boss | 133, 5.01, 77 | Athens model 3201020 and `Shop["18"]` |
| 161 | 1032002 | Ares Warrior Alliance Master | 84, 8.96, 66 | |
| 162 | 1032002 | Adventurer Alliance Master | 130, 5.42, 46 | |

Scene links 744 (dock (125, 106) → outskirts) and 745 (outskirts
(−245, −324) → dock) arrive four steps inside the opposite exit, as the
Athens links do, and `1032999` is routed to `zone-east` in all three config
templates. Spanish greetings are in `data/localization/es.json`. The Trader is
left out until Alexandria's trade goods have a source. `tests/npc_service_tests.cpp`
covers the bank, warehouse, shipyard, tier-1 rebuild and outskirts routing.

Heights were computed by linking a small probe against `libvco_core.a` in the
Docker build stage and calling `Data::navigation(scene)->height({x, z})`; it
reproduces the stored heights of existing NPCs exactly (Athens Bank Clerk
24.42359, Alexandria Docker 4.13785).

## Genoa, Algiers and Seville

None of them exists on the server yet. They matter beyond exploration:
`ships.json` restricts rebuilds above tier 1 to Genoa (tier 2), Algiers
(tiers 3–4) and Seville (tiers 5–6), and `Rules.RebuildTiers` is `[1]`.
Each port needs its city/dock/offshore/outskirts links, ocean dock and exit
links, the NPCs listed above, a `ZoneRouting` decision and the matching
`RebuildTiers` entry once its shipyard exists.

## Open questions

- Ship statistics for tiers 2–10 are sourced in `docs/ship-research.md`, but
  their client model ids are still unknown.
- What the unnamed Alexandria city mark (`IDName00010421`, at (12, 24)) was.
- Trade-goods lists per port.
- Link 91902 is named with hardcoded Spanish text ("Salir a alta mar")
  instead of a string key.
