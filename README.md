# VCOnline Game Server

[Español](README.ES.md)

C++20 server emulator for **Voyage Century Online beta 1.21** and the **Bounty Bay Online English client**. Six processes provide the gateway, authentication, two world zones, social services, and persistent storage. No .NET runtime is required.

**Status:** playable development server with persistent progression and distributed zone ownership. Designed to scale toward thousands of concurrent users; a local test verified **1,000 simultaneous connections**, movement, and persistence after simultaneous disconnection. It is not yet a complete recreation of the commercial game or a production-ready public service.

## Client requirements

- Windows client: [Voyage Century Online — Game Client (beta)](https://www.moddb.com/games/voyage-century-online/downloads/game-client-beta).
- Installer: `voyagecenturyonline1.21.exe`, published April 9, 2007; 1,227,797,048 bytes. The download page lists MD5 `f7a4a68811a62b315ea43f1f9eda8fb9`.
- The server requires the installed client's complete `resource` directory: scene geometry, PATH navigation, and INI definitions. Client binaries and original assets are **not included**.
- The `bbo` branch supports the Bounty Bay Online English installation with `Core.exe` version `2012, 5, 29, 3878`. It uses its own `voyage/RESOURCE` directory and connection profile. [BBO client setup and compatibility](docs/bbo-client.md)
- Quest markers, journal text, and other UI features also depend on client INI definitions. This repository does not install client patches, translations, resolution fixes, or graphics wrappers.

Recommended layout:

```text
workspace/
├── vco-game-server/          # This repository
└── Client/
    └── voyage/
        ├── Core.exe
        ├── login.ini
        └── resource/
```

Configure the client's `login.ini` for the local server list:

```ini
[0]
ip=127.0.0.1
ip0=127.0.0.1
port=17300
desc=VCOnline
```

On Windows, `./scripts/Play.ps1` starts the client from the layout above, temporarily sets this address, and restores `login.ini` when it exits. Start the server first. Alternatively, launch `Core.exe` with the literal argument `$` from its installation directory.

Password verification is enabled by default (`Authentication.Mode: "password"`). Register accounts with the local operator tool before connecting; failed logins never register accounts or reveal characters. The identification picture/code remains a development placeholder (`0000`). The unchanged beta wire protocol uses legacy fixed-key encryption and a client MD5 credential; it does not provide modern transport security.

Development commands are denied by default. Configure zone access in `CommandPermissions` in the active server JSON, then restart the zones:

```json
"CommandPermissions": {
  "DevelopmentMode": false,
  "Administrators": ["your_admin_account"]
}
```

`Administrators` contains account login names, not character names. `DevelopmentMode: true` explicitly enables the tools for every account and should be limited to private test environments. This policy controls commands separately from password authentication.

## Run with Docker

Requires Git, Docker Engine/Desktop with Linux containers, and Compose v2. Install/extract the client separately before starting the zones.

For BBO ENG, check out `bbo` and use the [BBO Compose setup](docs/bbo-client.md#docker). The commands below start the VCO beta deployment.

```sh
git clone --branch master https://github.com/oscarafdev/vco-game-server.git
cd vco-game-server
cp config/server.example.json config/server.json
docker compose up -d --build --wait
docker compose ps
docker compose exec storage vco-account create your_account
docker compose logs --tail 50 zone zone-east
```

Protocol diagnostics are enabled by default. Unknown packets, commands, NPC options, explicit unfinished handlers, processing errors, and gateway RPC failures are collected automatically. To inspect them from the host (Python 3, no packages required):

```shell
python scripts/protocol_report.py --docker
python scripts/protocol_report.py --docker --reason unhandled --reason unimplemented --json
```

Docker keeps per-service `*.catalog.json` and rotating `*.events.jsonl` files in the persistent `diagnostics` volume, mounted at `/diagnostics`. Catalogs retain counts across restarts, first/last timestamps, session/scene/NPC context, arguments, and bounded binary samples. Writes are asynchronous; allow about two seconds for updates. Event rows are sampled at counts 1, 2, 4, 8, etc.; the catalog counts every admitted occurrence. Queue/cardinality overflow and file errors are reported explicitly. This is an observed investigation list, not a complete inventory of missing game features. Normal silent/asynchronous actions are not classified as missing replies. Text absent from the beta command registry is recorded separately as `routed_as_chat`, because packet `0x0B` also carries normal chat.

Without Docker, use `python scripts/protocol_report.py --directory logs/protocol`. Configure `ProtocolDiagnostics.Enabled`, `Directory`, `SampleBytes` (default 512, max 4096), `CaptureAmbiguousText` (default true), `QueueLimit`, `MaxIssues`, and `MaxLogBytes` in the active server configuration. `VCO_PROTOCOL_DIAGNOSTICS_PATH` overrides the directory. Captured samples may contain test input; exclude diagnostics from Git and remove the diagnostics volume only when its evidence is no longer needed.

In PowerShell, use `Copy-Item` in place of `cp` if needed. The image builds the executable and runs the resource-independent tests. Run the additional tests against the original client geometry with:

```powershell
./scripts/Build.ps1
```

Use `./scripts/Build.ps1 -WithBboResources` to include the original BBO resource
checks as well. Set `VCO_BBO_RESOURCE_PATH` for a different BBO installation.
These isolated builds run automatic tests without opening the game or deploying
the services.

The default resource mount is `../Client/voyage/resource`. For another installation, create an ignored `.env` before starting Compose:

```dotenv
VCO_RESOURCE_PATH=D:/Games/VoyageCentury/resource
VCO_LIST_PORT=17300
VCO_GAME_PORT=17301
VCO_PUBLIC_ADDRESS=127.0.0.1
```

Use a resource path accessible to the Docker host. For `Build.ps1`, set the same resource path in the shell environment if it differs from the default. Keep the container configuration's `ResourcePath` set to `/client/resource`.

| Endpoint | Default |
| --- | --- |
| Server list | `127.0.0.1:17300` |
| Game connection | `127.0.0.1:17301` |
| Internal services | Private Compose network; no published ports |
| Database | `/state/vconline.sqlite` in volume `vconline-cpp_state` |

Public ports bind to loopback by default. `VCO_PUBLIC_ADDRESS` changes the advertised IPv4 address, not the host bind address. Public deployment requires explicit networking and the security work below.

For updates on Windows, build and drain all zones before replacing storage:

```powershell
./scripts/Deploy.ps1
# Optional automatic redeployment on source changes
./scripts/Deploy.ps1 -Watch
```

Equivalent manual update:

```sh
docker compose build
docker compose stop gateway
docker compose stop zone zone-east
docker compose stop auth social
docker compose up -d --no-build --wait
```

Shutdown while retaining accounts:

```sh
docker compose stop gateway
docker compose stop zone zone-east
docker compose stop auth social
docker compose down
```

Do not add `--volumes` to `down` unless you intend to delete the database. Back up the persistent volume before upgrades.

## Run without Docker

Build on Linux/WSL2, using Debian 12 or a compatible Ubuntu toolchain with C++20 support. A native MSVC build is not currently verified. The Windows client can connect to the Linux/WSL server.

After building, use the [BBO settings](docs/bbo-client.md#without-docker) to run with the English BBO client.

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build libasio-dev \
  nlohmann-json3-dev libssl-dev libsqlite3-dev
```

Requires CMake 3.25+, nlohmann-json 3.11+, standalone Asio, OpenSSL 3 with its legacy provider available, and SQLite3. From the repository root:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
# Replace the path with your installed client's resources
VCO_RESOURCE_PATH="$(realpath ../Client/voyage/resource)" \
  ctest --test-dir build --output-on-failure
cp config/server.local.example.json config/server.local.json
mkdir -p runtime
# Configure ResourcePath in server.local.json, then register an account
./build/vco-account --config config/server.local.json create your_account
```

Edit `config/server.local.json`: set `ResourcePath` to the client resources, `DatabasePath` to a writable location, and `PublicAddress` to the server's client-reachable IPv4 address. The local template assigns distinct ports to both zones on one machine. The environment variable above configures tests; services read `ResourcePath` from JSON.

Run the following in **six separate terminals**, in order, from the repository root. Wait for each service's `ready` log before starting its dependents:

```sh
# 1. Storage
./build/vco-service --role storage --config config/server.local.json
# 2. Authentication
./build/vco-service --role auth --config config/server.local.json
# 3. Social
./build/vco-service --role social --config config/server.local.json
# 4. Default zone
./build/vco-service --role zone --config config/server.local.json
# 5. Alexandria zone
./build/vco-service --role zone --zone zone-east --config config/server.local.json
# 6. Gateway
./build/vco-service --role gateway --config config/server.local.json
```

Client ports remain `17300` and `17301`; internal services use `7401`–`7405`. Keep internal ports private. Endpoint addresses configure service destinations, not firewall rules or RPC authentication. For multiple hosts, configure reachable service addresses and scene ownership in `ZoneRouting`.

Stop with Ctrl+C/SIGTERM in this order: gateway, both zones, authentication/social, storage last. Wait for each process to drain. Native accounts are stored in `runtime/vconline.sqlite`, separately from Docker's volume.

## Accounts and authentication modes

`vco-account create` prompts for a password with terminal echo disabled. Use 1–31 printable ASCII characters for this beta. Passwords are read from stdin, never command-line arguments. The tool must run on the storage host with the active database configuration.

```sh
# Docker: local operator access, never a public registration endpoint
docker compose exec storage vco-account create your_account
docker compose exec storage vco-account reset your_account
# Native Linux/WSL
./build/vco-account --config config/server.local.json create your_account
./build/vco-account --config config/server.local.json reset your_account
```

`create` refuses to overwrite credentials; it can enroll an existing development account without changing characters, items, balances, or account revisions. `reset` requires an enrolled account, changes its credential revision, and blocks stale in-flight logins. Already connected game sessions must be ended separately. Account names are case-insensitive; passwords are case-sensitive.

Stored verifiers use PBKDF2-HMAC-SHA256 with 600,000 iterations and an independent random salt, following the [OWASP password storage guidance](https://cheatsheetseries.owasp.org/cheatsheets/Password_Storage_Cheat_Sheet.html). The database stores neither plaintext passwords nor the beta's reusable client digest. Verification runs outside the network loop with two workers and at most 32 admitted checks.

For a private test deployment only, `"Authentication": {"Mode": "development"}` permits unregistered accounts without password verification. **Enrolled accounts still require their correct password in development mode.** Normal/password mode never enrolls an account on first login. There is no default production account or password.

The recorded 1,000-connection load test used development authentication; it is not a password-login throughput benchmark. Self-service registration/recovery, stronger abuse controls, and modern transport security remain pending.

Successful password login, wrong-password rejection, editing the login fields, and correcting/retrying a rejected login without restarting the game have been verified in the original client. The server does not install client compatibility patches.

## Implemented checklist

Checked items describe the implemented scope and supplied content, not the commercial game's entire catalog.

### Runtime, persistence, and scalability

- [x] C++20 gateway, authentication, zone, social, and storage services.
- [x] Six-service Docker deployment, health checks, persistent volume, and graceful draining.
- [x] Asynchronous TCP, beta framing/identity encoding, fragmented packets, bounded queues, and batched writes.
- [x] Actor-owned player/account state, command mailboxes, and authoritative 50 ms world ticks (20 Hz).
- [x] Closed-by-default development/GM command permissions, account allowlist, explicit private development mode, and enforcement across zone transfers.
- [x] Configurable scene-based zone ownership; Alexandria runs separately from Athens, ocean, and prologue.
- [x] Cross-zone transfers over the same client connection, retaining health, cooldowns, queued inputs, social state, and saved destination.
- [x] Exclusive account ownership, fencing tokens, revision checks, and interrupted-handoff recovery.
- [x] SQLite WAL, asynchronous persistence worker, grouped durable writes, atomic multi-account transfers, and durable command deduplication.
- [x] Safe retries for storage requests explicitly rejected before application; ambiguous mutations are not blindly replayed.
- [x] Scene index and spatial candidate lookup for land AI, preserving existing visibility and range rules.
- [x] Tick, queue, and storage metrics.
- [x] Local load test: 1,000 connections, two zones, four scenes, 60 seconds, 250 confirmed moving characters, zero unexpected disconnects, 1,000 saved accounts, and zero retained session leases after simultaneous close.
- [x] Automated protocol, gameplay, concurrency, persistence, and recovery tests. Original-resource cases require the client assets.

Zone separation supports scaling toward thousands of users. The local test is not a guarantee for several thousand combat-active players. Player visibility is currently scene-wide; spatial replication filtering, dynamic server meshing, replicated storage, and automatic failover remain unimplemented.

### Characters, world, and progression

- [x] Beta password login, character selection/creation, starter state, and reconnect.
- [x] Original bank window with selected deposit/withdrawal amounts, synchronized balances, NPC/range authorization, and persisted bank funds. See [native bank](docs/native-bank.md) for validation scope.
- [x] Separate BBO ENG login/world-entry profile, four character slots, native ping replies, compiled original INI support and isolated Docker deployment. See [BBO compatibility scope](docs/bbo-client.md).
- [x] Native face/rig/body compatibility, sex-specific equipment models, and persisted repair of incompatible saved appearances. Local client compatibility fixes creation head clipping, shows original model biographies during creation, and restores the selected character's name in the information control. Detailed profile statistics remain under investigation. See [client appearance](docs/character-appearance.md).
- [x] Original birthplace descriptions during creation, with the selected numeric city retained after reconnect. Local original-client compatibility keeps all seven creation skills inside their scrollable frame and fixes the ten city names' atlas rectangles.
- [x] Local account enrollment/reset, salted PBKDF2 verifiers, bounded asynchronous verification, credential revision fencing, and explicit development authentication.
- [x] Starter skills, default hotbar, equipment, properties, and native state packets.
- [x] Original GM walk surfaces, PATH obstacles, slopes, overlapping floors, and restricted areas.
- [x] Authoritative movement/stops, approach-to-interact, cancellation, and saved coordinates.
- [x] Athens/Alexandria city, port, coast, and ocean transitions; native exit markers and gates.
- [x] NPC dialogue/services, readable server notifications, and skill-tutor panel ordering. Learning commands require a nearby configured instructor and use that instructor's teaching cap; paid lessons persist after reconnecting.
- [x] Configured NPC service authorization for bank transfers, warehouse operations, pet acquisition, nobility, guild creation, merchant and postal dialogue options, and shipyard/fleet panels. Transactions recheck interaction range; existing personal pet and mail controls remain available.
- [x] Paid skill learning, experience/levels, active skills, cooldowns, effects, and weapon animation packets.
- [x] BBO character level and experience in the original HUD, native level-up notification, and persistence on reconnect. [BBO character level](docs/bbo-client.md#character-level)
- [x] Supplied quests: prerequisites, offers, journal updates, markers, progress, item hand-in, and one-time rewards.
- [x] Persistent introductory land/naval guides and the implemented native-dialogue prologue, including skipping.
- [x] BBO native Novice Guide with original client text and saved tutorial progress. Compatible practice battlefield loading preserves existing characters.
- [x] BBO signed-RLE land obstacle grids through 4096×4096, spatial interaction searches, and bounded route caching, with original Athens city/port resource coverage.
- [x] BBO manual tracking of accepted tasks with native commands and restoration after reconnect and scene changes.
- [x] Original BBO profession/story catalogue, persistent initial profession choice, and objective updates for the first profession/tutor tasks. [Profession mission scope](docs/bbo-profession-quests.md)
- [x] Basic pet display, naming, follow/stay commands, and persistence.
- [x] Server text localization support and partial Spanish messages.
- [x] Automatic protocol investigation catalogs: unknown client packets/commands/NPC options, explicit unfinished handlers, processing errors, unhandled service events/RPCs, and gateway RPC failures, with asynchronous bounded logging and a report command.

### Combat, resources, inventory, and economy

- [x] Land targeting, approach/range checks, continuous attacks, damage/health, and combat animations.
- [x] Monster aggro, pursuit, routed flee/return, death, respawn, loot, and skill rewards.
- [x] Equipment instance identity, wear, stat/model updates, swaps, and selected-item paid repair.
- [x] Bags, ship cargo, warehouses, directed item use, and capacity validation.
- [x] Resource nodes, skill/tool requirements, timed gathering, depletion, shared visibility, cancellation, and respawn.
- [x] Harvesting, mining/smelting, logging/processing, forging, crafting, and use/equipment of supplied recipe results.
- [x] Material/loot recovery and resource-to-crafting progression across reconnects.
- [x] NPC shops, buying/selling, bank operations, silver limits, and nobility requirements/costs.
- [x] BBO native merchant buy, sell, and buyback confirmations, with inventory and silver verified after reconnect. The buyback list lasts for the current character session. [BBO economy](docs/bbo-client.md#merchant-and-bank)
- [x] BBO deposits, withdrawals, and transfers between characters from the original bank window, with balances verified after reconnect. [Native bank](docs/native-bank.md#validation)
- [x] Consensual player trade with atomic item/money transfer, capacity checks, and cancellation.
- [x] Player sale/repair stalls preserving equipment identity and wear.
- [x] Letters/parcels, online/offline recipients, alternate characters, warehouse claims, and atomic cross-zone transfers.

### Ships and social services

- [x] Starter ship, purchase/change, reconstruction, painting, repair, and crew services.
- [x] Provision purchases into ship cargo, departure checks, supply display, and voyage consumption.
- [x] Sailing, port/coast/ocean travel, landing, and saved ship progression.
- [x] Battery arcs/ranges, ammunition, delayed projectiles, damage, unique rewards, and ship recovery state.
- [x] Normal high-seas map, ship position, zoom, fog/exploration, and saved discovery state.
- [x] Presence, local/private/channel chat, friends, blocks, parties, and cross-zone social handoff.
- [x] Server-side guild creation, applications, ranks, contributions, departments, diplomacy, and chat permissions.
- [x] Atomic guild fee/membership updates with interrupted-operation recovery.

## Remaining checklist for a complete server

### Content and original-client compatibility

- [ ] Verify general BBO manual task tracking in the original client and implement automatic tracking once its rules are confirmed.
- [ ] Enable BBO profession mission acceptance and rewards after verifying original eligibility, giver bindings, item definitions, and mission-specific profession XP grants. [Remaining mission requirements](docs/bbo-profession-quests.md#remaining-execution-requirements)
- [ ] Validate the final BBO guide updates and birthplace action end to end with the original client, including reconnect. Automated SQLite coverage is implemented.
- [ ] Complete BBO tutorial transitions: the supplied client lacks legacy high-seas practice scene `1000002`; profession missions and later content need original-data mapping. See [BBO limitations](docs/bbo-client.md).

- [ ] Populate/validate every port, interior, instance, travel link, NPC, monster, resource, loot table, and service.
- [ ] Complete original mission-based onboarding/tutorials. The additional introductory guides are not a full historical tutorial reconstruction.
- [ ] Complete quest lines, professions, skill trees, recipes, equipment tiers, ships, and progression balance. Current contracts contain 8 quests, 10 recipes, and 2 resource definitions.
- [ ] Autonomous naval NPC AI and verified ship separation/collision behavior based on original evidence.
- [ ] Naval systems beyond the supported cannon workflow, including missing ram/hook equipment and actions.
- [ ] Pet skills, combat, and progression beyond basic commands.
- [ ] Complete original profession selection and audit missing UI indicators/target displays against the intended client version.
- [ ] Resolve the beta guild-administration panel limitations; verify all administrative actions through the UI.
- [ ] Fix the prologue high-seas map's black background; the normal ocean map is supported.
- [ ] Complete visual validation of sinking/recovery and remaining migrated UI flows.
- [ ] Complete client/server localization of quests, items, NPCs, skills, and interface text.
- [ ] Implement/validate missing commercial systems: exploration rewards beyond map fog, trade-route economy, full PvP/PK rules, sieges, events, auctions, and endgame content.
- [ ] Provide a reproducible client configuration/patch package for required beta UI definitions and modern Windows compatibility.

### Public deployment and large-scale operation

- [ ] Self-service registration/account recovery and broader authentication abuse/rate protection.
- [ ] Authenticated/encrypted internal connections, production access controls, and network hardening.
- [ ] Broader anti-cheat checks, abuse/rate controls, and malformed-input/security review.
- [ ] Long-duration, multi-host tests with several thousand users, dense scenes, mass land/naval combat, trading, and storage disruption.
- [ ] Player replication interest filtering with verified beta-client behavior; balancing/instancing according to measured load.
- [ ] Storage scaling beyond the single SQLite writer, replication/high availability, and tested backup/restore and disaster recovery.
- [ ] Production monitoring/alerts, dashboards, upgrade/rollback procedures, and repeatable release automation.

Related emulator reference: [Mikael/vco-server-emulator](https://github.com/Mikael/vco-server-emulator). This repository contains server source and data definitions, not the proprietary game installation.
