# Third-party notices

Overdose is licensed under the GNU General Public License v3.0 (see `LICENSE`).
This file lists the projects whose code or ideas were used.

## Meteor Client

- Project: Meteor Client — https://github.com/MeteorDevelopment/meteor-client
- License: GNU General Public License v3.0
- Copyright: Meteor Development
- Use here: the inventory helpers in `src/mod/PlayerUtils.h/.cpp` (hotbar swap and the
  pickaxe test key) are based on Meteor Client's player utilities (InvUtils, SlotUtils,
  FindItemResult).

Because Overdose includes code derived from Meteor Client (GPL-3.0), the whole project
is distributed under GPL-3.0. The full license text is in `LICENSE`.

## BedrockTools

- Project: BedrockTools — https://github.com/QYCottage/BedrockTools
- License: MIT License
- Copyright (c) 2026 RadiantByte
- Use here: the Auto Sprint input approach in `src/mod/AutoSprint.cpp`, the Fullbright
  gamma idea in `src/mod/Fullbright.cpp`, and the Hive Utils, Hive Maps, No Disconnect and
  Force Global Resource Pack modules (`src/mod/HiveUtils.cpp`, `src/mod/HiveMaps.h/.cpp`,
  `src/mod/NoDisconnect.cpp`, `src/mod/ForceGlobalRp.cpp`) are adapted from BedrockTools'
  `src/modules/misc/` modules. Hive map data comes from the public Hive API
  (`api.playhive.com`), with BedrockTools' bundled BedWars seed list.

MIT License text:

```
MIT License

Copyright (c) 2026 RadiantByte

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
