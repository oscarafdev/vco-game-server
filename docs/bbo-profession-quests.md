# BBO profession missions

This implementation targets the supplied English BBO installation. Its original
`RESOURCE/UI/lang/china/mapped/NewTask.idres` contains 27 profession missions
(group 1) and 207 story missions (group 100). The catalogue loads that file at
runtime; original assets are not distributed with the server.

The catalogue preserves group/ID identity, original descriptions, objective and
reward text, native NPC links and exact item-file references. Identical duplicate
headers are accepted; conflicting definitions fail explicitly. Legacy text bytes
are preserved through the protocol's Latin-1/UTF-8 boundary, including punctuation
and inline semicolons. Catalogue text is not treated as an executable script.

## Implemented code

- Initial profession selection through the original `SelectWork 1` through
  `SelectWork 5` commands, with persistent `WorkType` and native property updates.
- Replay and malformed-input guards. Profession changes remain an explicitly
  unfinished handler; there is no assumed retraining price or free reset.
- Profession/story group encoding in `Task_Accepted.State`, as consumed by this
  original client's journal decoder.
- Objective updates for already accepted, explicitly group-tagged missions:
  selecting a profession (740/1001) and successfully learning a new skill from
  the Athens Skill Tutor (741/1002). Initial character skills and failed purchases
  do not generate a tutor-learning event. The existing tutor service performs
  its normal price, prerequisite and proximity checks.
- SQLite persistence for the choice and objective progress. The BBO character
  HUD uses the total of learned skill levels and retains a higher saved career
  level when present. Mission objectives do not grant profession experience,
  combat bonuses or skill points.
- Native BBO records cannot execute beta quest rewards through an ID collision.
- `NewTaskOk 0 <id>` is recognized and records the missing contract requirements
  in protocol diagnostics. It does not accept or complete an unverified mission.

The current objective evaluator supports four initial missions. Loading the
remaining catalogue entries does not make their objectives executable.

## Original reward facts

| Group / ID | Original mission | Profession EXP | Silver | Original weapon choices |
| --- | --- | ---: | ---: | --- |
| 1 / 740 | The Birth of New Hero | 50 | 8000 | ZZB005085, ZZB005001, ZZB005169 |
| 1 / 741 | Skill Master | 400 | 1000 | — |
| 100 / 1001 | The Birth of New Hero | 200 | 8000 | ZZB005099, ZZB005015, ZZB005267, ZZB005183 |
| 100 / 1002 | Skill Master | 1100 | Not specified in this text | — |

These are recorded facts, not enabled reward grants. The two hero missions are
distinct variants. Item references are retained exactly; an unavailable variant
is not replaced by a similarly named weapon. The server's internal Athens
tutor ID 100 binds the existing actor to original key `IDName00004944`.

## Remaining execution requirements

Automatic acceptance, original prerequisites and exclusions, complete giver
bindings, mission-specific profession experience grants and complete reward-item
definitions still need authoritative data. File order does not establish a
prerequisite chain. Reference-emulator fields marked `GUESS` are not imported
as gameplay rules. No mission in this increment is enabled for acceptance or
reward delivery until its complete execution contract is established.

## Inspect the original catalogue

Run from the repository directory after building:

```powershell
./build/vco-content bbo-professions "../Bounty Bay Online(ENG)/voyage/RESOURCE"
```

The command writes JSON containing original text/links and the supported initial
facts with their pending requirements. It does not connect to running services
or modify characters. The executable is also included in newly built Docker
images and can be run with `--entrypoint vco-content`, mounting the original
RESOURCE directory read-only.

## Validation

```powershell
./scripts/Build.ps1 -WithBboResources
```

Automatic coverage checks original catalogue counts and reward variants, native
command/property/table bytes, replay guards, successful/failed tutor events,
reward isolation and SQLite close/reopen.

An isolated runtime test also verified the original five-choice profession
window and its first confirmation in the supplied BBO client. The saved choice
updated objectives 740/1001 without granting mission rewards. Deployed native
protocol checks verified tutor learning, all four supported objective counters
and two authenticated reconnects with exact state preservation. These tests
used dedicated characters with prepared accepted tasks and explicit test funds;
they do not validate normal mission acceptance or reward delivery. Original-client
journal/reconnect checks subsequently passed through a separate native test bridge
running on the original client thread, with the game minimized and unfocused.
Those checks compared all four prepared mission titles against this catalogue,
selected every mission and populated its original detail control, exercised all
three journal categories and confirmed unchanged accepted records after reconnect.
Read-only backend snapshots also matched the entire persisted character array.

The native bridge now also exercises the actual Athens tutor actor, received NPC
menu, original skill-icon callback and original Study button. A dedicated QA
character learned Timber-felling for the received offer of 5000 silver. The
normal server charged exactly that amount and granted its configured starter
tool/stunt. The client confirmed the learned skill; the native bridge rejected a
duplicate request. The original client restored the skill after reconnect and a
fresh launch. Complete
persisted character arrays matched before/after reconnect. Viewing and learning
did not alter the four already-satisfied prepared quest counters. This validates
the existing tutor service, not natural mission acceptance or new rewards.

The prepared records carry native type25, which this client's renderer places
under **Branch**. A journal opened with no category selected can show a count
without entries; selecting Branch and expanding the groups exposes their content.
This is a test-fixture/client-navigation observation, not evidence to change the
original category or acceptance rules of all profession/story variants. Complete
pixel validation, normal mission acceptance/rewards and deployment to the usual
BBO instance remain pending.

The original catalogue SHA-256 is
`d06ed60530c516b1576529159a17f6a7f21e2d47c522296083b9fb296907c29b`.
Command, property-binding and journal evidence was obtained from the original
`UILogic_Main.dll`, SHA-256
`ee176e940a867d060f396e59be4eb8cb4254304b88e052359f798daa9dae5641`.
