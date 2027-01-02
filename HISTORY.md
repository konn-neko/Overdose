# Project history

This file records how the Overdose Bedrock Edition mod was made and what is known
about its state. It is written for whoever continues the work on the Windows VM.

## Where it came from

- The starting point was a chat log, "Claude-Minecraft hack client-20261231-2039.md".
  It described **Overdose**, a client mod for Minecraft Bedrock Edition, written in C++
  with LeviLamina for Windows.
- The log's final target: Minecraft **1.26.60**, LeviLamina **26.60.14**.
- The name **Overdose** was kept. **Overclock** was added as a suggested second name
  (see `README.md`).
- The log refused modules for online servers (Hive modules, NoDisconnect, ForceGlobalRP).
  They were not in the first release. The user later asked for the four BedrockTools
  modules to be added; see "Hive modules added" below.

## What was built (2026-12-31)

The workspace was empty, so the whole mod was built again from the log's final state:

1. Build setup: `xmake.lua` (target `Overdose`, client mod, LeviLamina 26.60.14 pinned)
   and `manifest.json` (template with `${modName}`, `${modFile}`, `${modVersion}`,
   `${modPlatform}`).
2. Entry point: `src/mod/Overdose.h/.cpp` registers the menu and the G test key, and the
   mod class with `LL_REGISTER_MOD`.
3. Menu: `src/mod/ClickGui.h/.cpp` (columns Player, Movement, Render, Combat; Insert key;
   custom pointer; mouse capture; search; module windows; slider, checkbox and bind rows;
   Container ESP block picker; Kill Aura entity picker; wheel scrolling; save and load to
   `mods/Overdose-settings.txt`).
4. Modules: `Freecam.cpp`, `AutoTool.cpp`, `AutoSprint.cpp`, `ContainerEsp.cpp` with
   `Highlight.inl`, `Fullbright.cpp`, `ElytraFly.cpp`, `KillAura.cpp`, and
   `PlayerUtils.h/.cpp` (hotbar swap and the G test key).

Some files named in the log could not be downloaded (ClickGui v2..v5 and others), so
`ClickGui.cpp`, `KillAura.cpp` and `PlayerUtils.cpp` were written fresh to the same
behaviour and API.

## API checks against LeviLamina 26.60.14

The Bedrock headers were checked from a sparse copy of the LeviLamina 26.60.14 source:

- `Player::mInventory` / `mGameMode`, `PlayerInventory::selectSlot`, `Player::getInventory`.
- `GameMode::$startDestroyBlock(pos, face, destroyed)` and `GameMode::$attack(actor, pos)`.
- `Player::$normalTick` and `LevelRendererPlayer::setupCamera` hooks.
- `LevelRendererCamera::mCameraPos` / `mCameraTargetPos` (public members in the base class).
- `MinecraftUIRenderContext::drawText` / `flushText` / `fillRectangle`, `TextMeasureData`
  and `CaretMeasureData` field order, and `mDebugTextFontHandle` (a `TypedStorage` of
  `FontHandle`, so it is read with `->`).
- Event names under `ll::event` (`AfterUIRenderEvent`, `KeyInputEvent`, `MouseInputEvent`,
  `ClientLevelTickEvent`), `EventBus::getInstance()`, `ll::service::getClientInstance()`,
  and `ll::memory::hook`.

BedrockTools (MIT) was checked for the Auto Sprint input approach and the Fullbright idea.
Meteor Client (GPL-3.0) is credited for the inventory helper style.

## Fixes made before the first push

- `ContainerEsp.cpp`: corrected the red shulker box colour.
- `ClickGui.cpp`: menu text now reads the font with
  `ctx.mDebugTextFontHandle->mDefaultFont.get()` (a `.` failed a clang syntax check).
- `PlayerUtils.h`: the swap helper now uses `::Player`; inside `namespace client::inv`,
  `class Player` had declared a different, empty type.
- `Freecam.cpp` and `ElytraFly.cpp`: movement key flags reset when the menu or another
  screen is open, so the camera or glide does not stay stuck.
- `Fullbright.cpp`: the hook is only marked done when the original function pointer is
  set, and the replacement checks it for null.
- `ClickGui.cpp`: saved column and search positions are clamped on screen when the menu
  opens; the entity picker rows use checkboxes; `onHudScreen()` was added and the G key
  now works only on the HUD screen.
- `ClickGui.h`: `lit_soul_campfire` maps to the campfire entry; `copper_chest` keeps its
  own key.
- `ContainerEsp.cpp`: removed old slice scaffolding; one list of found containers.
- `PlayerUtils`: removed the unused `swapBack` argument.
- `README.md`: added the empty-whitelist warning and the clone/build steps for the VM.

## What was checked, and what was not

Checked on Linux (2027-01-01):

- Bracket/paren balance and ASCII check on all source files.
- `clang++ -std=c++20 -fsyntax-only -Wall -Wextra` with small hand-written stub headers
  for all `mc/...` and `ll/...` includes: all 9 `.cpp` files pass. The stubs match the
  real signatures found in the LeviLamina headers where checked. (This is not a real
  build; the Windows headers, fmt, entt, gsl and other libraries were not present.)
- A separate review audit of source, README, build script and headers; its useful
  findings were fixed before this push.

Not checked:

- **No real compile**: done on 2027-01-01; it compiles cleanly on Windows with
  clang-cl and LeviLamina 26.60.14 (see "Windows build" below).
- **No run in Minecraft**; no screen or key was tested in game.
- Fullbright's gamma slot probe, Kill Aura and Elytra Fly were never proven working in
  the original log either.

## First steps on the Windows VM

1. Clone the repo and build (see `README.md`).
2. Fix any compile errors (done 2027-01-01: none were needed; see "Windows build"
   below). The riskiest files are `ClickGui.cpp` (text and mouse) and
   `Fullbright.cpp` (vtable probe).
3. Launch Bedrock 1.26.60 with LeviLamina 26.60.14 and the built mod, press Insert,
   check the menu, then toggle each module.
4. Add blocks to the Container ESP whitelist and mobs to the Kill Aura list; both start
   empty.
5. Check Freecam together with Container ESP: both hook `setupCamera`; ESP is on `High`
   priority and Freecam on `Normal`, so boxes may drift while Freecam moves.

## Added after the first push (2027-01-01)

- `README.md`: the VM setup now installs Git, GitHub CLI, xmake and LLVM first, then
  signs in and clones. `winget install GitHub.cli` was missing before.
- `LICENSE` (GNU GPL v3.0) and `THIRD_PARTY_NOTICES.md` (Meteor Client GPL-3.0 credit,
  BedrockTools MIT notice) were added.

## Windows build (2027-01-01)

- Tools on the Windows machine: xmake 3.1.3 (`C:\Program Files\xmake`, on the machine
  PATH), LLVM 23.1.7 (installed with `winget install LLVM.LLVM`; clang-cl is in
  `C:\Program Files\LLVM\bin`), and Visual Studio 2022 Build Tools with MSVC 14.44 and
  Windows SDK 10.0.26100.
- `xmake f -c -y -p windows -a x64 -m release --target_type=client` took about ten minutes
  the first time because xmake installed LeviLamina 26.60.14 and its packages. It
  finished with exit code 0.
- `xmake -y` succeeded on the first try with **no compile errors**. A clean rebuild with
  `xmake -r -y` also succeeded (`build ok`). No source file needed changes for the
  build.
- Output in `bin\Overdose`: `Overdose.dll` (304,640 bytes, exports `ll_mod_load`),
  `Overdose.pdb`, and `manifest.json` (name `Overdose`, entry `Overdose.dll`, version
  `0.1.0`, type `native`, platform `client`).
- The build prints 5 warnings, one per `LL_TYPE_INSTANCE_HOOK` in `AutoSprint.cpp`,
  `ElytraFly.cpp`, `Freecam.cpp`, `AutoTool.cpp` and `ContainerEsp.cpp`:
  `unused variable '_AutoHookCount' [-Wunused-variable]`. It comes from LeviLamina's
  `ll/api/memory/Hook.h` (the field is not marked `[[maybe_unused]]`); the mod registers
  its hooks by hand with `::hook()`, so the warnings are harmless.
- Still not run in Minecraft. The next step is step 3 of "First steps on the Windows VM"
  above: launch Bedrock 1.26.60 with LeviLamina 26.60.14 and the built mod, then test
  the menu and each module.

## Release 1.0.0 (2027-01-01)

- The head of `main` is tagged `v1.0.0` and pushed to GitHub.
- GitHub release: https://github.com/konn-neko/Overdose/releases/tag/v1.0.0 with the
  asset `Overdose-1.0.0.zip` (the `Overdose` folder: `Overdose.dll` and
  `manifest.json`).
- The mod packer reads the version from the newest tag, so the rebuild at `v1.0.0`
  writes `"version": "1.0.0"` into `manifest.json`. No source file changed since the
  v0.1.0 build; the DLL still has the same size.
- The mod has still not been run in Minecraft.

## Hive modules added (2027-01-01)

The user asked for four modules from the BedrockTools source (MIT License,
Copyright (c) 2026 RadiantByte, cloned for reference only to `build/ref-bedrocktools` and
deleted afterwards): **Hive Utils**, **Hive Maps**, **No Disconnect** and **Force Global
Resource Pack**.

- `src/mod/HiveMaps.h/.cpp`: port of BedrockTools' Hive map data module. Fetches map
  lists from `https://api.playhive.com/v0/game/map/<game>` with WinHTTP (6 second
  timeout), keeps a one hour cache in `mods/Overdose-hive-maps-cache.json`, records the
  `Retry-After` header in the error text on HTTP 429, and includes the bundled BedWars seed list for when the API cannot
  be reached. Refreshes run on a detached thread.
- `src/mod/HiveUtils.cpp`: port of BedrockTools' Hive Utils. Auto requeue (cooldown 3 s,
  optional delay, requeue on death/finish, team eliminated, game over, Murder Mystery /
  Hide and Seek / DeathRun roles, DeathRun death limit), `/connection` game probe after a
  dimension change or world join, chat filters, auto accept friend/party invites, custom
  server join code to clipboard, auto map vote from modal form 10457, vote announce,
  map avoider, requeue keybind and chat capture.
- `src/mod/NoDisconnect.cpp`: Windows adaptation of BedrockTools' Android lifecycle hooks.
  It holds `AppPlatform::_fireAppSuspended` / `_fireAppPaused` while a local player is in
  a world, and holds the matching resumed/unpaused callback, so the lifecycle state stays
  balanced. The calls are skipped, not passed to the game, until resume.
- `src/mod/ForceGlobalRp.cpp`: Force Global Resource Pack. Hooks the exported
  `ClientNetworkHandler::$handle(ResourcePacksInfoPacket)` and
  `$handle(ResourcePackStackPacket)` (the same exported functions BedrockTools uses on
  Windows), clears `mResourcePackRequired`, `mForceDisableVibrantVisuals` and
  `mTexturePackRequired`, and also stores the `ClientNetworkHandler*` for Hive Utils.
- `ClickGui.h/.cpp`: new **Misc** column (default position below the Player column to fit
  small screens), settings rows for Hive Utils and Hive Maps, map pickers (pick 3 = vote,
  4 = avoid), variant cycling, searchable pickers with All/None, module window scrolling,
  requeue keybind capture, and save/load of Hive settings as one `hivecfg <json>` line in
  `mods/Overdose-settings.txt`.
- `xmake.lua`: added `winhttp` and `user32` system links for Windows.
- `README.md`, `THIRD_PARTY_NOTICES.md`, `HISTORY.md`: updated for the four modules.

### Build and link checks (2027-01-01)

- First link of the new modules failed with unresolved MCNAPI symbols:
  `ClientNetworkHandler::$handle(TextPacket)`, `$handle(SetTitlePacket)`,
  `$handle(ModalFormRequestPacket)`, `LocalPlayer::$changeDimension` and
  `AppPlatform::$_fireAppSuspended/Resumed/Paused/Unpaused` are not exported by the
  LeviLamina 26.60.14 import library (MCNAPI is deprecated).
- Fix: those hooks are now installed at runtime from the live object's vtable, like
  Fullbright. `HiveUtils.cpp` uses `ll::memory::getVtableIndex` plus `ll::memory::hook`
  on the vtable target; the handler pointer is captured by the exported resource-pack
  hook. `NoDisconnect.cpp` finds the
  `AppPlatform` slots with a 1024-entry probe table and hooks the slot targets.
- `xmake -r -y` then finished with `build ok` (exit code 0). Compile warnings: one per
  `LL_TYPE_INSTANCE_HOOK` (`_AutoHookCount`, now including the two Force Global RP hooks),
  and none for the new runtime hooks after an unused helper was removed.
- Still not run in Minecraft: no Minecraft install, Microsoft account or hardware GPU is
  available on this VM. The runtime hooks, the menu layout and all four modules are
  untested in game.
- Review fixes after the build: clicks below the module window no longer reach hidden
  rows; the Hive Maps game choice is saved and loaded; unused callback plumbing was
  removed from `HiveMaps`; the network handler now comes only from the captured
  `ResourcePacksInfo` / `ResourcePackStack` hook (the unchecked packet-queue scan was
  removed); hook installation logs an info line on success and one warning on failure
  (no log spam from retries).

## Hive hook timing, vote form gap, Fly and Speed (2027-01-01)

- `ForceGlobalRp.cpp`: both resource-pack packet detours now call
  `client::hiveutils::onNetworkHandlerCaptured()` immediately after storing the
  `ClientNetworkHandler*`. Hive Utils installs its text, title and modal packet hooks at
  login instead of waiting for the next level tick.
- `HiveUtils.cpp`: hook installation is guarded by a mutex. A warning is logged once if
  a hook attempt fails, and a 5 second watchdog logs one clear warning after a player
  joins a world if the hooks still have not installed. The warning says whether the
  network handler was never captured, the packet hooks failed on it, or only the
  change-dimension hook is missing. The watchdog timer resets when leaving a world.
- `HiveUtils.cpp`: fixed map vote forms arriving before the `/connection` reply after a
  dimension change. While the current game is unknown or refreshing, the form is held
  as a pending vote. When the `/connection` reply names the game, the preferred map is
  chosen with that game's rules and answered; if no preference matches or the reply
  does not arrive within 3 seconds, the original form is replayed so the player can
  still vote.
- `ClickGui.h/.cpp`: added mutex-protected snapshots of the vote and avoid map
  preferences for the network-thread handlers.
- Added **Fly** and **Speed** modules to the Movement column:
  - `src/mod/Fly.cpp`: **W A S D** moves in the look direction, **Space** goes up,
    **Shift** goes down, and no keys hovers. Speed slider (`flySpeed`).
  - `src/mod/Speed.cpp`: multiplies horizontal movement delta by a factor
    (`walkSpeed`).
  - Both hook `Player::$normalTick` on the local player, skip while Freecam or the menu
    is open, and respect Elytra Fly while gliding.
- `ClickGui.h/.cpp`: Movement column now lists Auto Sprint, Fly, Speed and Elytra Fly;
  settings save and load `fly` and `walk`.
- `README.md`: updated features, layout, version tag instructions and notes.
- `xmake -r -y` finished with `build ok` (exit code 0); only the existing
  `_AutoHookCount` hook warnings remain (now one per `LL_TYPE_INSTANCE_HOOK`, including
  Fly and Speed). Still not run in Minecraft.

## Release 1.1.0 (2027-01-01)

- The head of `main` is tagged `v1.1.0` and pushed to GitHub.
- GitHub release: https://github.com/konn-neko/Overdose/releases/tag/v1.1.0 with the
  asset `Overdose-1.1.0.zip` (the `Overdose` folder: `Overdose.dll` and
  `manifest.json` version `1.1.0`), plus `LICENSE` and `THIRD_PARTY_NOTICES.md`.
- Version 1.1.0 is a minor bump from 1.0.0: it adds new features (Hive Utils, Hive
  Maps, No Disconnect, Force Global Resource Pack, Fly and Speed).
- The mod has still not been run in Minecraft.

## Release 1.1.1 (2027-01-01)

- `src/mod/HiveUtils.cpp`: all Hive Utils session state now sits behind one mutex
  (`sSessionMutex`): the current game, the refresh flag, the pending map vote, the team
  color, the copied join code, the death count and the connection tracking. The old
  `sConnectionMutex`, `sPendingVoteMutex` and atomic refresh flag were removed. This
  stops the network packet hooks and the client tick listener from racing on those
  fields.
- A `/connection` reply now re-checks the refresh flag and the reply window in the same
  locked step that changes the current game and takes the pending map vote. The map vote
  handler now checks whether the game is ready and stores a pending vote in one locked
  step.
- Version 1.1.1 is a patch bump from 1.1.0: it fixes a concurrency bug in Hive Utils and
  adds no new modules.
- The head of `main` is tagged `v1.1.1` and pushed to GitHub.
- GitHub release: https://github.com/konn-neko/Overdose/releases/tag/v1.1.1 with the
  asset `Overdose-1.1.1.zip` (the `Overdose` folder: `Overdose.dll` and
  `manifest.json` version `1.1.1`), plus `LICENSE` and `THIRD_PARTY_NOTICES.md`.
- The rebuild at `v1.1.1` writes `"version": "1.1.1"` into `manifest.json`.
- The mod has still not been run in Minecraft.

## Fly and Freecam kept apart (2027-01-01)

- `src/mod/Fly.cpp`: Fly moves the player's body; Freecam moves only the camera and
  owns the movement keys while it is on. The movement hook and the key listener now
  share `flyActive()`, which checks Fly, Freecam and the menu. Fly key flags are
  cleared while Freecam is on, so no Fly key stays stuck.
- `src/mod/Freecam.cpp`: a comment records the split: Freecam is camera-only, and Fly,
  Speed and Elytra Fly pause while it is on.
- `README.md`: the Fly row now says that Fly moves your character, not the camera.
- `xmake -r -y` finished with `build ok` (exit code 0). The mod has still not been run
  in Minecraft.

## Release 1.1.2 (2027-01-01)

- Version 1.1.2 is a patch bump from 1.1.1: it keeps Fly and Freecam separate and adds
  no new modules.
- The head of `main` is tagged `v1.1.2` and pushed to GitHub.
- GitHub release: https://github.com/konn-neko/Overdose/releases/tag/v1.1.2 with the
  asset `Overdose-1.1.2.zip` (the `Overdose` folder: `Overdose.dll` and
  `manifest.json` version `1.1.2`), plus `LICENSE` and `THIRD_PARTY_NOTICES.md`.
- The rebuild at `v1.1.2` writes `"version": "1.1.2"` into `manifest.json`.
- The mod has still not been run in Minecraft.

## Hook logs and clean build (2027-01-02)

- The hooks of Auto Tool, Auto Sprint, Container ESP, Elytra Fly, Fly, Speed, Freecam
  and Force Global RP now log their result in `latest.log`: an info line when the
  hook installs, or a warning with the module name when it fails. Fullbright logs its
  first failed retry and its success once. Hive Utils and No Disconnect already
  logged their hook results and did not change. Module behavior did not change.
- The `unused variable '_AutoHookCount'` build warnings from LeviLamina's
  `LL_TYPE_INSTANCE_HOOK` macro are gone: all 9 manual hooks in 8 files now sit
  between `#pragma clang diagnostic push` and `pop`, with only `-Wunused-variable`
  ignored there, so no behavior changed.
- `xmake -r -y` finishes with `build ok` and 0 warnings (exit code 0).
- Commits: `f47387d` (hook logs), `fdcb88b` (warnings).

## Insert menu fix (2027-01-02)

- First game report: **Insert does not open the menu**.
- Cause: `ClickGui.cpp` saved the name of the last `AfterUIRenderEvent` view in
  `currentScreen` and accepted Insert only when it was `"hud_screen"`. During play
  Minecraft draws four screens each frame (crosshair, HUD, debug, toast), so the last
  one overwrote the value and Insert did nothing. `onHudScreen()` had the same fault,
  which also blocked the module key listeners and the G test key.
- Fix: the HUD check now asks the client for its top screen name
  (`IClientInstance::getScreenName()`), and the menu draws only on the HUD screen,
  found by its `*.hud_screen` visual tree root. `currentScreen` was removed.
- New log lines: `Overdose: menu opened`, `Overdose: Insert ignored; current screen
  is '...'`, and a one-time warning if the menu font is missing.
- `xmake -r -y` finished with `build ok` and 0 warnings. The fix has not been checked
  in game yet. Commit: `e65b30c`.

## Release 1.1.3 (2027-01-02)

- Version 1.1.3 is a patch bump from 1.1.2: it fixes the Insert menu check, logs the
  result of each module hook, and removes the build warnings. It adds no new modules.
- The head of `main` is tagged `v1.1.3` and pushed to GitHub.
- GitHub release: https://github.com/konn-neko/Overdose/releases/tag/v1.1.3 with the
  asset `Overdose-1.1.3.zip` (the `Overdose` folder: `Overdose.dll` and
  `manifest.json` version `1.1.3`), plus `LICENSE` and `THIRD_PARTY_NOTICES.md`.
- The rebuild at `v1.1.3` writes `"version": "1.1.3"` into `manifest.json`.
- The menu fix has not been checked in game yet.

## Repository

- GitHub: https://github.com/konn-neko/Overdose (public).
- Branch `main`; tags `v0.1.0` (old head), `v1.0.0`, `v1.1.0`, `v1.1.1`, `v1.1.2` and `v1.1.3`
  (current head). The mod packer reads the version from the newest tag.
- The first three commits stage the files by area; only the tagged commit is a
  complete source tree. Do not bisect or build the earlier commits.
