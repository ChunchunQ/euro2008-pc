# UEFA Euro 2008 for PC

UEFA Euro 2008, the Xbox 360 game, running natively on Windows. The game's own code is statically recompiled with
[ReXGlue](https://github.com/rexglue/rexglue-sdk) and drawn by [ReGPU](third_party/ReGPU) on Direct3D 12.

![A match in UEFA Euro 2008 on PC](docs/img/stadium.jpg)

## Play it

**[Download the ready build and see how to play](https://nobkonline.com/euro2008/how-to-play/)** (Windows 10 / 11).
The same file is under [Releases](https://github.com/ChunchunQ/euro2008-pc/releases).

**You need your own UEFA Euro 2008 disc for Xbox 360** (Europe; tested: English / Spanish / Dutch / Swedish and French / German / Italian)
and a legal copy made from it. This project contains no game files. Please do not ask for them here.

The ready build is the whole port: online play, the settings panel (F1), Turkish texts and automatic updates. **This repository is the
port without those parts**, so what you build from it runs offline: Kick-Off, Be a Pro, penalty shootouts, the tournament, Captain Your
Country and Story of Qualifying.

## What it does

- **Online again** (in the ready build), through [NOBK Online](https://nobkonline.com/euro2008/): ranked and unranked quick matches, the
  Euro Online Knockout Cup from the round of 16 to the final, and the Battle of the Nations, where every match you play while signed in
  scores for your nation. The two PCs connect directly when they can. An account is free.
- Up to 4K and 240 FPS. Game speed stays the same at every frame rate; cutscenes and set pieces are no longer held at 30 / 40 FPS.
- 21:9 and 32:9 screens show more of the pitch at both sides. Menus, score and radar keep their shape.
- NVIDIA DLSS, DLAA and DLSS 5 neural rendering, AMD FSR, MSAA and anisotropic filtering.
- PlayStation buttons or your keyboard keys in the game's own menus (in the ready build).
- The first start prepares the shaders for your graphics card behind a progress screen, so the matches do not stop for them.

In a match, straight from the game:

| | |
|---|---|
| ![In a match](docs/img/play_1.jpg) | ![In a match](docs/img/play_2.jpg) |
| ![A goal](docs/img/goal.jpg) | ![Instant replay](docs/img/replay.jpg) |

DLSS 5 off and on, the same frame:

![DLSS 5 off and on](docs/img/dlss5_1.jpg)
![DLSS 5 off and on](docs/img/dlss5_2.jpg)

A 21:9 screen:

![21:9](docs/img/wide.jpg)

| | |
|---|---|
| ![Title](docs/img/title.jpg) | ![Main menu in the ready build](docs/img/main_menu.jpg) |

## Build it

See [BUILDING.md](BUILDING.md).

| Path | What |
|---|---|
| `src/` | the app and the game fixes (frame rate, wide screens, goal nets, sound, two crashes); `src/offline/` paths and settings |
| `config/`, `euro2008_manifest.toml` | ReXGlue codegen configuration |
| `regpu/` | the renderer plugin for this game: first-start screen, shader finder, shader fixes |
| `third_party/ReGPU/` | ReGPU (Direct3D 12) with the changes the port needs |
| `tools/` | build scripts and a disc image extractor |

Settings are in `euro2008.toml` beside `euro2008.exe`, for example:

```toml
euro2008_render = "auto"         # auto, 720p, 1080p, 1440p, 4k
euro2008_frame_rate = 60         # 30, 60, 120, 144, 165, 180, 240
euro2008_vsync = true
euro2008_wide = "full"           # full, 16:9
euro2008_msaa = 1                # 1, 2, 4, 8
euro2008_upscaler = "off"        # off, dlaa, dlss_quality, dlss_balanced, dlss_performance, fsr_native, fsr_quality, ...
euro2008_neural = "off"          # DLSS 5: off, on (fast), full; needs NVIDIA's nvngx_dlssnr.dll beside the exe and an RTX card
```

Keyboard: WASD or the arrows move, J passes, K shoots, L is the through ball, I the lob, Space sprints, Enter is Start. Change a key with
`keybind_a = "J"` and so on. A controller works beside it.

## Credits and licences

- This port: MIT ([LICENSE](LICENSE)).
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), BSD. ReGPU, MIT. The glue in `regpu/` builds on Glue2GPU, MIT.
- Licence texts: [docs/licenses](docs/licenses).

UEFA Euro 2008 is a trademark and copyright of UEFA, Electronic Arts and their licensors. This project is not affiliated with or endorsed
by them.
