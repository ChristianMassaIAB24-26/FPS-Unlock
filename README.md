# FPS Unlock

An [Aroma](https://aroma.foryour.cafe) plugin for the Wii U that lifts a game's frame rate limit and shows the
real frame rate on screen.

*Español: [LEEME.md](LEEME.md)*

## What it does

Open it in a game with **L + D-pad Down + Minus** → *FPS Unlock*. The mode is remembered per game.

| Mode | Effect |
|---|---|
| Original | The game is left alone (default) |
| 60 fps cap | VSync off, never above 59.94. A game that can only do 25 shows 25 |
| No limit | VSync off, no cap: shows what the console can really do |

The TV still refreshes at 60 Hz, so above that you see no extra frames, only tearing. Games whose logic is tied
to the frame rate will run fast. **Do not use it online.** *Breath of the Wild* is not supported: the plugin
only shows its frame rate.

## Install

Copy `FpsUnlock.wps` from the [releases](../../releases) to `sd:/wiiu/environments/aroma/plugins/` and restart
the console. It is built with WUPS 0.9.1; if it does not show up, update Aroma. The plugin's menu is in Spanish.

## Measured on a real console

*Minecraft: Wii U Edition*, from the log the plugin writes (`sd:/wiiu/fpsunlock.log`), with a 0.2 test build that
has the same frame rate code. Minimum and maximum are of one-second windows; averages include menus and loading.

| Mode | Time | Average | Min | Max |
|---|---|---|---|---|
| Original | 31 s | 57.9 | 14.8 | 62.0 |
| 60 fps cap | 9 s | 58.7 | 55.9 | 59.9 |
| No limit | 7 min | **111.5** | 61.7 | 328.5 |

## How it was figured out

The research and the code were done with [Claude](https://claude.com/claude-code) (an AI model by Anthropic);
the console testing was done by the repository owner.

1. **How emulators do it.** Cemu has no general FPS unlock: its
   [community graphic packs](https://github.com/cemu-project/cemu_graphic_packs) rewrite PowerPC instructions
   of each game. [CodePatchPlugin](https://github.com/theawesomecoder61/CodePatchPlugin) showed that such
   patches can be applied on a real console.
2. **A generic way.** Instead of looking for addresses in every game, the plugin hooks two GX2 functions with
   the [Wii U Plugin System](https://github.com/wiiu-env/WiiUPluginSystem): `GX2SetSwapInterval` (how many TV
   refreshes each frame stays up, declared in [wut](https://github.com/devkitPro/wut)) and
   `GX2SwapScanBuffers` (called once per frame, used to count).
3. **Testing without a console.** The plugin runs in [Cemu](https://cemu.info) with a simulated Aroma
   (`tests/cemu`).
4. **What the console showed.** The first 60 fps mode kept VSync and often fell to 20 fps: a frame just over
   33 ms waits until 50 ms. The log confirmed it, and it was replaced by a timer-based cap with VSync off.
5. **HOME menu.** With VSync off, the picture sometimes stopped updating after returning from the HOME menu.
   Switching to Original and back fixed it by hand, so the plugin now does that for 60 frames. The cause is
   unknown, and this fix is **not yet confirmed on a console**.

A speed correction for *Breath of the Wild*, based on the FPS++ graphic pack, was also tried privately. It is
**not included**: the FPS++ authors do not allow redistributing it or parts of it without permission.

## Build

With devkitPro installed, from its MSYS2 shell: `./compilar.sh`. It downloads and builds the pinned versions of
the plugin libraries inside the project. Tests: `make` in `tests/cemu`, then `verificar.ps1 -Cemu <Cemu folder>`.

## Sources and credits

- [cemu_graphic_packs](https://github.com/cemu-project/cemu_graphic_packs): how Cemu unlocks frame rates.
- [CodePatchPlugin](https://github.com/theawesomecoder61/CodePatchPlugin) by theawesomecoder61, inspired by
  [CafeLoader](https://github.com/aboood40091/CafeLoader): code patching on console.
- [Aroma](https://github.com/wiiu-env/Aroma), [Wii U Plugin System](https://github.com/wiiu-env/WiiUPluginSystem)
  and [libnotifications](https://github.com/wiiu-env/libnotifications) by Maschell and contributors.
- [wut](https://github.com/devkitPro/wut) and [devkitPPC](https://devkitpro.org).

GPL-3.0-or-later ([LICENSE](LICENSE)); see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
