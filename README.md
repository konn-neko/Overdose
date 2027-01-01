# Overdose

A single-player utility client mod for **Minecraft Bedrock Edition** (Windows), built on
[LeviLamina](https://github.com/LiteLDev/LeviLamina) **26.60.14** for Minecraft **1.26.60**.

This project is the Bedrock Edition version of the Overdose client from the chat log:
the menu, Auto Sprint, Freecam, Auto Tool, Container ESP, Fullbright, Kill Aura and
Elytra Fly, rebuilt as one LeviLamina C++ client mod. How it was made, what was
checked and what comes next are in [HISTORY.md](HISTORY.md).

> **Name:** the mod stays **Overdose**. A suggested second name is **Overclock** -
> it keeps the "Over-" start, and fits a client that speeds up and automates your world.
> To use it, rename `target("Overdose")` in `xmake.lua` (and the `overdose` namespace if
> you like) and rebuild.

Use it only in your own worlds. Do not take it to multiplayer servers.

## Features

| Column   | Module        | What it does |
|----------|---------------|--------------|
| Player   | Auto Tool     | Picks the best hotbar tool when you start mining, using speed, Efficiency, Fortune on ores and Silk Touch on glass, ice, bookshelves and ender chests. |
| Movement | Auto Sprint   | Holds the game's sprint input while you walk forward, so Q drops only one item. |
| Movement | Elytra Fly    | While gliding: **W** flies where you look, **R** climbs, **Shift** descends, let go to hover. Speed slider. |
| Render   | Container ESP | Highlights storage blocks through walls, in their own colours, up to 150 blocks away. Whitelist picker, Fill Opacity and Line Strength sliders. |
| Render   | Freecam       | Camera flies free with **W A S D**, **Space** (up), **Shift** (down). Your character stays where it was, in third person. Speed slider. |
| Render   | Fullbright    | Raises the game's gamma value, so caves are bright with no potion icon or particles. |
| Combat   | Kill Aura     | Attacks mobs from your selected entity list within range. Max Targets, Range, Hit Delay, Auto Switch (sword), Ignore Babies / Named / Tamed. |

There is also a **G** test key: it switches to a pickaxe in your hotbar, and back again.

## Using the menu

- **Insert** opens and closes the menu over the live game (no pause screen). The mod
  draws its own white arrow pointer and takes the mouse movement, so the camera stays still.
- **Left-click** a module to toggle it. Enabled modules get a purple edge.
- **Right-click** a module to open its settings window; the columns are hidden behind it.
  **X** or **Escape** goes back. Escape again returns to the columns, and once more closes the menu.
- **Drag** a column by its purple header, or drag the **Search** box. **Right-click** a header folds the column.
- **Type** to search modules. **Backspace** erases.
- In a module window, right-click a module and click **Bind**, then press a key to bind
  that module. **Backspace** clears the bind. Binds do not fire while chat or another screen is open.
- **Select Storage Blocks** opens a searchable, scrolling whitelist with **All**, **None**,
  a green **+** (off) and a red **-** (on). Use the mouse wheel to scroll.
- **Select Entities** (Kill Aura) opens a searchable list grouped into Hostile, Neutral,
  Passive and Boss. Click a mob to tick it, or click a category to tick the whole group.
- **Both whitelists start empty**, so Container ESP and Kill Aura do nothing until you add
  blocks or entities in these pickers.

Settings (binds, whitelists, sliders, column positions, Kill Aura options) are saved to
`<your instance>/mods/Overdose-settings.txt`. Delete that file to reset everything.

## Building on the Windows VM

Install the tools first (you also need Visual Studio with the C++ tools):

```powershell
winget install Git.Git
winget install GitHub.cli
winget install xmake
winget install LLVM.LLVM
```

Close PowerShell and open a new one, so the new tools are on the PATH. Then sign in
to GitHub and clone the repository:

```powershell
gh auth login
gh repo clone konn-neko/Overdose
cd Overdose
```

Or use `git clone https://github.com/konn-neko/Overdose.git` with your Git sign-in.

In the repository folder (the one with `xmake.lua`), run:

```powershell
xmake repo -u
xmake f -c -y -p windows -a x64 -m release --target_type=client
xmake -y
```

The mod packer takes the mod version from Git. The repository has the tag `v1.0.0` on
the head of `main`. Tag new releases the same way (`git tag v1.0.1`). If you
got the code as a ZIP file with no `.git` folder, run `git init`, `git add .`,
`git commit -m "Initial commit"` and `git tag v1.0.0` first.

The build creates `bin\Overdose` with `Overdose.dll` and `manifest.json`.

To install: download `Overdose-1.0.0.zip` from
https://github.com/konn-neko/Overdose/releases, or build the mod yourself. Close
Minecraft, copy the whole `Overdose` folder (from the ZIP, or your `bin\Overdose`
folder) into your LeviLauncher instance's `mods` folder (for example
`mods\Overdose\Overdose.dll`), then launch that instance. The instance needs the
matching LeviLamina version (`26.60.14`).

If your game version differs, change `add_requires("levilamina 26.60.14", ...)` in
`xmake.lua` to the matching LeviLamina version.

## Project layout

```
xmake.lua                 build script (target "Overdose")
manifest.json             mod manifest template
src/mod/
  Overdose.h/.cpp         mod entry point
  ClickGui.h/.cpp         menu, module list, settings windows, pickers, save/load
  PlayerUtils.h/.cpp      hotbar swap helper and the G test key
  Freecam.cpp             camera hook and movement keys
  AutoTool.cpp            mining tool scoring and switching
  ContainerEsp.cpp        container scan, camera matrices and ESP listener
  Highlight.inl           3D block highlight drawing (included by ContainerEsp.cpp)
  Fullbright.cpp          gamma hook
  KillAura.cpp            target scan and attacks
  ElytraFly.cpp           glide movement hook
  AutoSprint.cpp          sprint input hook
```

## Status and limits

- Made for single-player worlds only. It has no server guard yet; remove the
  mod from any instance you use online.
- On Windows (2027-01-01) the mod builds with xmake and clang-cl (LLVM) against
  LeviLamina 26.60.14: `xmake -y` and a clean `xmake -r -y` both finish with no compile
  errors and write `bin\Overdose\Overdose.dll`. It has **not been run in Minecraft**
  yet, so the menu, text drawing (`ClickGui.cpp`) and the modules are untested in game.
  See `HISTORY.md` for the build details and the first steps in game.
- Freecam and Container ESP both hook `LevelRendererPlayer::setupCamera`; if a game
  update changes that function, check those two files first.

## Credits

- Inventory helpers based on Meteor Client's `InvUtils`, `SlotUtils` and `FindItemResult`
  (GPL-3.0) - https://github.com/MeteorDevelopment/meteor-client
- Auto Sprint's sprint-input approach and the Fullbright gamma idea are adapted from
  BedrockTools (MIT License, Copyright (c) 2026 RadiantByte) -
  https://github.com/QYCottage/BedrockTools

See `THIRD_PARTY_NOTICES.md` for the full notices.

## License

Overdose is licensed under the GNU General Public License v3.0 - see `LICENSE`.
Third-party credits and notices are in `THIRD_PARTY_NOTICES.md`.
