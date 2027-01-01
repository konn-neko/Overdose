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
  They were not added here. This mod is for single-player worlds.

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

## Repository

- GitHub: https://github.com/konn-neko/Overdose (public).
- Branch `main`; tags `v0.1.0` (old head) and `v1.0.0` (current head). The mod packer
  reads the version from the newest tag.
- The first three commits stage the files by area; only the tagged commit is a
  complete source tree. Do not bisect or build the earlier commits.
