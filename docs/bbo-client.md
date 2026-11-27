# Bounty Bay Online ENG client

Use the `bbo` branch with the original English Bounty Bay Online client. The
server setting `ClientProtocol: "bbo"` selects its authentication, character
selection and world protocol. The default profile is `vco-beta`.

## Character level

The original BBO HUD displays the total of learned skill levels and aggregates
experience from skills that can still advance. For characters with a selected
profession, a higher saved career level is retained. The server sends the
original level-up notification when the skill total rises and restores the
level and experience on reconnect. Experience uses the existing skill rules.

An original-client QA run confirmed level 8 beside the portrait after a skill
level-up and reconnect. The remaining 1 XP persisted and the HUD decoded it.

## Merchant and bank

The original merchant panels support buying, selling and repurchasing sold
items. The buyback list lasts for the current character session and uses the
sale price. Inventory and silver persisted after reconnecting. The original
bank window supports deposits, withdrawals and transfers between characters.
[Bank validation](native-bank.md#validation)

## Docker

Clone the `bbo` branch and place the installed English client beside the
repository. The default resource directory is
`../Bounty Bay Online(ENG)/voyage/RESOURCE`. For another installation, set
`BBO_RESOURCE_PATH` and adjust the client paths below. Use Docker Compose with
`!override` support and Python 3 on the Windows host for client configuration.

```powershell
git clone --branch bbo https://github.com/oscarafdev/vco-game-server.git
Set-Location vco-game-server
Copy-Item config/server.example.json config/server.json
docker compose -f compose.yaml -f compose.bbo.yaml up -d --build --wait
docker compose -f compose.yaml -f compose.bbo.yaml exec storage vco-account create your_account
python scripts/bbo_client.py configure "../Bounty Bay Online(ENG)"
Start-Process "../Bounty Bay Online(ENG)/voyage/Core.exe" -ArgumentList '$' -WorkingDirectory "../Bounty Bay Online(ENG)/voyage"
```

The BBO Compose project has its own image (`vconline-cpp:bbo`), networks,
diagnostics and database volume. Client ports are loopback `18300` (list) and
`18301` (game). The original VCO project and its state remain independent.
Account creation prompts for a password; it does not copy or reset VCO accounts.

## Without Docker

Build the `bbo` branch using the [native build instructions](../README.md#run-without-docker).
In `config/server.local.json`, set `ClientProtocol` to `bbo`, `ResourcePath` to
the installed BBO `RESOURCE` directory and `DatabasePath` to a separate SQLite
file such as `runtime/bbo.sqlite`. Use `"GatewayListen": {"List": 18300, "Game": 18301}`
and `"GamePort": 18301` to match the client setup above. Run the six service
roles from the main README. If another native server is running on the same
host, give its gateway and internal services distinct listening ports.

## Client configuration

`scripts/bbo_client.py` writes the original DES-based encrypted server-list
format to both `login.ini` and `voyage/login.ini`. It preserves byte-exact
originals, verifies encryption round trips, and checks backup/current hashes
before restoring. Backups live in ignored `.itconfig/bbo-clients`.

```powershell
python scripts/bbo_client.py restore "../Bounty Bay Online(ENG)"
```

Close the client before changing its connection. Launch `voyage/Core.exe`
directly for local testing; the official updater may replace local connection
settings. No executable patch is required for this connection profile.

The supplied ENG installation has `[ui] codepage=936`, although the server's
current text protocol uses Western single-byte strings. For example, the
Spanish `Adiós` was decoded as `Adi髎` by the original NPC menu. The optional
`bbo_ui_encoding.py` command sets the original supported INI option to `1252`.
It preserves all other bytes, checks the verified UI module and ENG language
selection, and keeps a separate hash-checked backup in `.itconfig/bbo-clients`.
Close and restart BBO to load this cached setting. It changes neither the
encrypted connection files nor the language selection or original binaries.
This aligns Western accents with the current server; it is not Unicode support
for every language or a complete client translation.

```powershell
python scripts/bbo_ui_encoding.py configure "../Bounty Bay Online(ENG)"
# Restore the original code page when needed
python scripts/bbo_ui_encoding.py restore "../Bounty Bay Online(ENG)"
python -m unittest discover -s tests -p test_bbo_ui_encoding.py -v
```

Configuration and restoration reject conflicting user edits instead of
overwriting them. The setting was checked in the original NPC control after a
fresh client launch: its decoded text contains `Adiós` exactly.

## Protocol boundary

- The ENG client sends password login `0x16` with 389 bytes. Its first encrypted
  identity/digest fields match the original beta algorithms. The profile routes
  those fields through the existing password verifier and exclusive leases.
- Version report `0x17` is a silent control message. Web/token login `0x15`
  remains unsupported and is not treated as a password login.
- Native `csNetPing` counters receive `scNetPingAck` through the normal world
  connection. This service reply does not alter character state.
- Character list: 699 bytes, four slots at `0x13b`, stride `0x60`, original
  appearance at slot `+0x34`. Unknown profile values fail explicitly.
- Detailed character statistics are not synthesized from skill totals.
- Existing VCO beta packet fixtures remain the regression baseline.
- Scene entry uses the BBO dynamic key and self-object identifier. Its native
  action bar also requires the initial `ConsName` string before asynchronous
  social updates; this profile initializes the empty guild display immediately.
- The shared native INI reader supports both text and BBO's compiled section,
  key and string-pool format, with bounds checks. Scene metadata, navigation,
  PATH exclusions and NPC dialogue validation reuse it. Original client files
  remain unchanged.

The encrypted INI codec and BBO wire reference were adapted from
`Mikael/vco-server-emulator`, branch `bounty-bay-online`, commit
`a40d36d909319f40c0b516837b66df2e6e0cf2b7`. Runtime observations from the
supplied ENG client corroborate the credential boundary. They do not establish
compatibility with every BBO release or all later game content.

Tested installation identifies `Core.exe` as `2012, 5, 29, 3878`. Its original
`Login.dll` SHA-256 is
`38faee01ce423dc60b1914cb76e264b7fe30f50d147439deca1f00faf1410617`;
`GameProj.dll` is
`ac7ac036ee3fa76099265307e1e77f6ba51922271d0663c6355bde260a927e8c`.

## Remaining BBO work

Validated with the supplied original client: password login, character creation,
entry into the initial deck scene, right-click movement and the captain's
native English dialogue. After restarting both the client and BBO services,
the complete test character, including its walked position, was preserved.
Native ping counters and matching acknowledgements were observed on the live
connection. The original VCO deployment and its 15 account records were kept
unchanged.

The retained native Novice Guide uses `NewTask <page>` and the client's original
`ini/window/newplayertask.ini`. Its page is reconstructed from the persistent
captain/crew/shipyard progress on entry and after the corresponding gameplay
actions. Showing an instruction cannot complete tasks or grant another reward.
The native **Go to birthplace** button (`NoviceToNext All`) reuses the existing
abandon/return path, marks practice as skipped and removes its pending delivery
task without a completion reward. The separate **Skip** button's per-chapter
gameplay effects remain unimplemented and are recorded by protocol diagnostics;
the current objective is displayed again. BBO does not receive the server-authored
VCO chat tutorial as a fallback.

The saved logical practice battlefield `1900007` resolves to BBO resource and
wire scene `1900001`. Both installations' scene definitions reference the same
terrain and walk-mesh paths and match after INI key case normalization. The
installed BBO walk mesh is loaded directly; its bytes differ from the VCO mesh.
Logical zone and persistence identifiers remain stable, so existing practice
characters do not need a reset. Navigation and scene packets share the mapping.

**The complete tutorial is still pending.** This ENG installation omits the
dedicated legacy high-seas practice scene `1000002` and its model directory.
Until an original compatible route or resource is established, leaving the
practice battle reports the unavailable resource and retains the current stage
and location. Sinking uses the existing port-rescue path when the dedicated
practice rescue map is absent, leaving tutorial completion pending. It does
not send the client into a missing scene or substitute a guessed ocean map. Profession missions and later BBO content also require their
own original-data implementation. Reference-branch records marked `GUESS` are
not authoritative game rules.

Initial-world and guide compatibility do not establish that every BBO NPC
service, map or later system works. Commands not yet handled remain recorded by
the protocol diagnostics. Do not substitute guessed missions or statistics.

This installation's existing `[con] move=2` setting uses right-click movement.
The connection setup does not change user control preferences.

## Tutorial validation status

Automated coverage includes the actual captain dialogue, immediate guide-page
updates, replayed choices without duplicate allowances, original BBO scene/INI
resources, the birthplace command and SQLite close/reopen. Tests use isolated
fixtures, not operator or player accounts.
Set `VCO_BBO_RESOURCE_PATH` to the installed BBO `RESOURCE` directory when
running `vco-tests` to enable original BBO resource checks. Keep
`VCO_RESOURCE_PATH` pointed at the beta resources for the existing regression
fixtures. Without those optional resource paths, only fixture-based checks run.

On Windows, the isolated build can mount both installed clients read-only and
run the complete automatic suite without starting the game:

```powershell
./scripts/Build.ps1 -WithBboResources
```

Set `VCO_BBO_RESOURCE_PATH` when the BBO installation differs from the sibling
directory above. This build does not deploy or restart the running services.

The initial and naval guide texts have been observed in the supplied client.
End-to-end client checks for the final immediate-update/birthplace changes and
their reconnection behavior remain pending. Code implementation and automated
persistence coverage do not establish complete in-game tutorial acceptance.

## Navigation resources

Land obstacle grids support the original signed-run-length PATH format through
4096 by 4096 cells. Local interaction searches query the relevant spatial
rectangle instead of scanning the entire map. A* retains the existing neighbour,
corner, cost and walk-mesh checks; its edge cache has a fixed memory bound.

The supplied ENG installation contains 265 grids in this format, including
Athens city (1024 by 1024) and port (256 by 256). The high-seas files `1000001.path`
and `1000003.path` have a different representation and are not treated as obstacle
grids. Supporting larger land grids does not implement that ocean format.

## Manual task tracking

The BBO profile declares `Task_Attached` separately from the beta table catalog.
The original ENG interface sends `csAttachTask <id>` and `csUnAttachTask <id>`;
the server tracks accepted tasks only. Tracking preferences persist in the
character document and are restored on reconnect and scene entry. Finished or
removed tasks disappear from the tracked set, and repeated commands cannot
duplicate rows. Tracking does not accept, abandon, complete or reward tasks.

The command formats and table consumption were established by static analysis
of the supplied original `UILogic_Main.dll` (SHA-256
`ee176e940a867d060f396e59be4eb8cb4254304b88e052359f798daa9dae5641`).
The declaration layout follows the reference branch above. The original
maximum tracked-task count still needs verification. Automatic tracking
(`csAutoAttachTask`) remains an explicit unfinished handler in protocol
diagnostics; its default and transition rules still need evidence. The later
BBO mission catalog and profession rewards remain pending.

The [profession mission implementation](bbo-profession-quests.md) loads the
original profession/story catalogue and supports persistent initial profession
choice plus four initial objective evaluators. Mission acceptance and reward
delivery remain blocked while their original execution requirements are missing.

Automatic checks cover packet/table replay, invalid identifiers, scene changes,
native movement on the original Athens city/port meshes and SQLite close/reopen.
In-game acceptance of these navigation and tracking
changes remains pending.
