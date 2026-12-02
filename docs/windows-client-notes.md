# Original beta client on Windows 11

Field notes from installing and running the Voyage Century Online beta 1.21
client against this server with Docker Desktop. Everything listed under
"Works" was observed on the machine described at the end; items under
"Known issues" are open.

## Install

- Installer: `voyagecenturyonline1.21.exe`, 1,227,797,048 bytes, MD5
  `f7a4a68811a62b315ea43f1f9eda8fb9` (matches the README). It is an Inno Setup
  package published by Skyunion and is not Authenticode-signed.
- Inno Setup accepts a target folder: `voyagecenturyonline1.21.exe /DIR="C:\VCO\Client"`.
  The installer creates `voyage\` inside that folder, giving the layout the
  README expects (`Client\voyage\Core.exe`, `login.ini`, `resource\`) with the
  repository cloned next to it as `C:\VCO\vco-game-server`. With that layout the
  default Compose mount `../Client/voyage/resource` works and no `.env` is needed.
- Avoid installing under OneDrive or another synced folder: `resource\` is about
  2.9 GB in 34,000 files, and files kept online-only by Files On-Demand can
  break the Docker bind mount.

## Connect

`login.ini` is plain ASCII with CRLF line endings and no BOM. Keep that
encoding when editing it. A working local entry:

```ini
[0]
ip=127.0.0.1
ip0=127.0.0.1
port=17300
desc=VCOnline
help=VCOnline
helpcolor=255,0,255,255
backcolor=175,25,25,25
```

The shipped file points at the retired official server (`74.52.168.194:3000`);
keep a copy (`login.ini.bak`) before replacing it. `scripts/Play.ps1` is an
alternative that applies the local entry only while the client runs.

## Launch

- Start `Core.exe` from the `voyage` folder with the literal argument `$`:

  ```powershell
  cd C:\VCO\Client\voyage
  .\Core.exe '$'
  ```

- Double-clicking `Core.exe` (no argument) shows
  "Please update the program to start the game" and exits. A shortcut with
  target `C:\VCO\Client\voyage\Core.exe $` and "Start in" set to the `voyage`
  folder starts the game with a double click.
- The identification code on the login screen is the development value `0000`.

## Display and windowed mode

- `Core.INI` already ships with `full_screen = 0` and `screen_x = 1024`,
  `screen_y = 768`, so the client runs in a 1024×768 window.
- On a desktop with a different resolution the client asks
  "Current resolution is different from default setting, do you want to change
  resolution to default setting?" on every start. **Answer No**, or remove the
  prompt with `python scripts/client_compat.py apply` (patch
  `dx8-no-resolution-prompt`; `status` and `restore` are also available). The
  prompt comes from two `MessageBoxA` calls in `DLL/DX8Render.dll` that read
  `Core.INI` `[DX8RENDER]` key 5; the patch skips both calls and continues on
  the No path. Ten bytes change (file offsets `0xB4B2` and `0xB603`), the
  original is kept as `DX8Render.dll.orig`. Close the client before applying
  or restoring. `apply` verifies the backup before replacing the DLL.
  `restore` requires the exact patched build and a backup with the original
  SHA-256. Setting `screen_x`/`screen_y` to the scaled desktop size does
  not silence the prompt: the client compares against the physical mode.
- Answering Yes switches the whole desktop to 1024×768. If the client is then
  terminated (Task Manager, `Stop-Process`) instead of closed normally, Windows
  does not restore the previous mode. Close the client with Alt+F4 or its own
  Exit button. To recover, pick the "(recommended)" resolution under
  Settings > System > Display, or re-apply the registry-saved mode
  (`EnumDisplaySettings(device, ENUM_REGISTRY_SETTINGS)` followed by
  `ChangeDisplaySettingsEx` with that mode). Calling
  `ChangeDisplaySettingsEx(NULL, NULL, …)` returned `DISP_CHANGE_BADPARAM` (-5)
  on the test machine.
- On hybrid-GPU laptops check which adapter drives the active display
  (`[System.Windows.Forms.Screen]::AllScreens`) before restoring a mode: the
  test machine's active display was the one attached to the discrete GPU, whose
  saved mode differed from the internal panel's native resolution.
- High-DPI screens: `Core.exe` is DPI-unaware, so Windows scales its window.
  On a 3840×2400 panel at 250 % the 1024×768 window is shown as a 2560×1920
  borderless window centred on the screen, readable without any change. Do not
  set screen_x/screen_y to the logical desktop size: at 1536×960 the scaled
  window covers the whole 3840×2400 panel.
- No compatibility-mode flags, DirectX runtime installs or wrappers were
  needed: the DirectX 8 renderer started on Windows 11 as installed.

## Diagnostics

- The client writes `voyage\system.log`. It is GBK (code page 936) encoded and
  is **overwritten on every launch**, so copy it right after a crash. Decode it
  with `[IO.File]::ReadAllLines($path, [Text.Encoding]::GetEncoding(936))`.
- `geos warning: 模型'…'没有预读` lines ("model not preloaded") are normal.
  A line of the form `drawable error：打开配置文件 resource\ini\objects\<id>.ini 时出错`
  ("error opening configuration file") means the client was asked to draw a
  model id that does not exist in the client, and precedes a client crash.
- `python scripts/protocol_report.py --docker` reports server-side gaps only;
  a crash caused by data the client misreads leaves no entry there.

## Known issues

- Ship rebuild preview: selecting a hull in the shipyard's *Rebuild my ship*
  window (`DLG_SHIPREBUILD`) crashed the client with
  `drawable error … objects\403602524.ini`. `UILogic_Main.dll` reads `Model`,
  `ShipModel`, `S/SailTex` and `S/Flag` from the selected entry to render the
  3D preview, and the server did not send them for rebuild offers. A server
  fix adds those properties; pending confirmation in the original client.
- Birthplace names on the character-creation map are cut off ("GENO",
  "ONA BARC", "LE SEVIL", …). See `docs/character-appearance.md`: the local
  `beta-creation-city-sprites` patch that corrects the `draw.ini` rectangles is
  not distributed with this repository.
- Client-side texts (for example the *Novice Guide* window) stay in English
  even with `Language: "es"`; only server-generated messages are localized.

## Test machine

Windows 11 Home 10.0.26300, laptop with AMD Radeon 890M and NVIDIA GeForce RTX
4060 Laptop GPU, Docker Desktop 4.94.0 (Engine 29.8.2, Compose v5.5.1, WSL 2
backend). Tested on an external 1920×1080 display and on the internal
3840×2400 panel at 250 % scaling.
