<img width="1280" height="720" alt="2026122311292400" src="https://github.com/user-attachments/assets/73ad3696-045c-4ef8-ba11-f34cc902c6cf" />
<img width="1280" height="720" alt="2026122311291700" src="https://github.com/user-attachments/assets/babad35f-f763-4bc4-a36f-31fcaeb5d819" />
<img width="1280" height="720" alt="2026122311134500" src="https://github.com/user-attachments/assets/0ae1b2fa-bc9e-40b6-b23c-42b551ee4484" />
# Alien Shooter NX (Nintendo Switch Port)

Native Nintendo Switch port of **Alien Shooter (2003)** — including both official expansions (**Fight for Life / ADDON** and **The Experiment / ADDON2**) — built on [OpenGromada](https://github.com/siohaza/OpenGromada) (`portable` branch), [SDL3 for Switch](https://github.com/neomody77/sdl3-switch), `SDL3_mixer`, and `libnx` (`devkitA64`).

Ported & optimized for real Nintendo Switch hardware by **Bonano**.

> **Important Legal Notice:** This repository contains **only** the open-source engine port, Switch-specific fixes, and build scripts. **No copyrighted game assets, music, maps, or Nintendo keys are included.** You must supply the data files from your own legally owned PC/Steam copy of *Alien Shooter*.

---

## Features

- **Native 720p Gameplay (`1280×720`)**: Crisp 1:1 pixel-perfect rendering (`SDL_SCALEMODE_NEAREST`) during gameplay, with menus automatically scaled cleanly from `853×480` to full 720p height (`SDL_SCALEMODE_LINEAR`).
- **PC-Like Free-Aim & Dual Input**:
  - **Right Stick**: Smooth free-aim cursor behaving like a PC mouse, with camera-tracking compensation while moving.
  - **Touchscreen**: Full native `libnx` touchscreen support in menus, weapon shop, and gameplay.
  - **Original Animated Cursors**: Hardware-blended `arrow.ani` & `attack.ANI` rendered directly at native resolution.
- **Crystal-Clear, Zero-Stutter Audio**:
  - Upgraded Switch `audout` backend to a 4-buffer queue (`NUM_AUDIO_BUFFERS = 4`) for zero crackling.
  - Background-threaded predecoding of all OGG music tracks to raw S16 PCM in RAM (~144 MB) with a persistent `MIX_Track` for instant `< 0.1 ms` track transitions.
  - Clean looped SFX stop handling (no stuck footsteps when exiting levels).
- **Zero-Hitch Switch Optimizations**:
  - 256-entry LUT acceleration for full-screen software blend effects (`LightBar`, `ShadowBar`, and single-pass `EFF_NUKE` death flash — up to 30× faster on Cortex-A57).
  - Batched FAT32 SD card save flushing (`save.ini` & `portable.ini`) to eliminate level-transition and weapon-shop freezes.
- **Full Campaign & DLC Support**: Base Campaign, Survive Mode, *Fight for Life* (`ADDON`), and *The Experiment* (`ADDON2`).
- **Both NRO & Installable NSP Support**: Launches from Homebrew Menu (`AlienShooter.nro`) or Home Menu (`Title ID: 0100415331424f00`).

---

## Installation (Nintendo Switch — Atmosphère CFW)

### 1. Copy Your Steam Game Data to the SD Card
Copy the contents of your PC/Steam *Alien Shooter* installation folder (e.g., `Steam\steamapps\common\Alien Shooter\`) into:

```text
sdmc:/switch/alienshooter/data/
```

Your SD card directory should look like this:

```text
sdmc:/
└── switch/
    └── alienshooter/
        ├── AlienShooter.nro          <-- From GitHub Releases (for Homebrew Menu)
        ├── saves/                    <-- Created automatically
        └── data/
            ├── objects.res
            ├── Maps/                 <-- Including ADDON/ and ADDON2/
            ├── Music/
            ├── Sound/
            ├── Vid/
            ├── Cursores/
            └── ...
```

### 2. Launch the Game
- **Homebrew Menu (NRO):** Place `AlienShooter.nro` in `sdmc:/switch/alienshooter/` and launch via **Title Takeover** (hold **R** while opening any installed game to launch hbmenu in full-RAM mode; applet mode is not recommended).
- **Home Menu (NSP — Optional):** Install `AlienShooter_Bonano.nsp` with DBI / Tinfoil / Goldleaf. The NSP contains only the game executable and reads your Steam data from `sdmc:/switch/alienshooter/data/`.

---

## Controls

| Input | Action |
| :--- | :--- |
| **Left Stick / D-Pad** | Move character |
| **Right Stick** | Free-aim cursor (PC mouse style) |
| **ZR / A** | Fire weapon / Confirm |
| **ZL / B** | Secondary action / Cancel / Back |
| **L / R** | Switch weapons |
| **Touchscreen** | Tap menus, shop items, or aim directly |
| **+** | Pause / Options menu |

---

## Building from Source

### Prerequisites
- [devkitPro](https://devkitpro.org/) with `devkitA64`, `libnx`, and `switch-tools` (`elf2nro`, `elf2nso`, `nacptool`).
- Python 3.
- Prebuilt Switch static libraries in `deps-switch/` (`SDL3` with 4-buffer `SDL_switchaudio.c` patch, `SDL3_mixer`).

### Build NRO
```bash
python build_switch.py
```
Outputs `output/AlienShooter.nro` and `build-opengromada-switch/AlienShooter.elf`.

### Pack NSP (Optional, requires your own dumped `prod.keys`)
Place your console's `prod.keys` in the project root (never commit keys!) and run inside MSYS2:
```bash
bash build_nsp.sh
```

---

## Hướng dẫn nhanh (Tiếng Việt)

1. Tải `AlienShooter.nro` (hoặc `AlienShooter_Bonano.nsp`) trong mục **Releases**.
2. Chép toàn bộ dữ liệu game bản PC/Steam (*Alien Shooter*) vào thẻ nhớ theo đúng đường dẫn:
   `sdmc:/switch/alienshooter/data/`
3. Chép `AlienShooter.nro` vào `sdmc:/switch/alienshooter/` (nên mở Homebrew Menu bằng **Title Takeover** — giữ **R** khi mở một game bất kỳ để có đủ RAM), hoặc cài file `.nsp` bằng DBI.
4. Vào game và trải nghiệm 720p sắc nét, âm thanh trong, ngắm tâm tự do bằng cần phải hoặc cảm ứng màn hình!

---

## Credits & Acknowledgments

- **Nintendo Switch Port & Optimizations:** **Bonano**
- **Open-Source Engine:** [siohaza/OpenGromada](https://github.com/siohaza/OpenGromada) (`portable` branch)
- **SDL3 Switch Backend:** [neomody77/sdl3-switch](https://github.com/neomody77/sdl3-switch)
- **Toolchain & Packaging:** [devkitPro](https://devkitpro.org/) (`devkitA64`, `libnx`), [hacBrewPack](https://github.com/The-4n/hacBrewPack)
- **Original Game:** *Alien Shooter* © Sigma Team

---

## License

This port is a modified derivative of **OpenGromada**, distributed under the **Sustainable Use License Version 1.0** (see [`LICENSE.md`](LICENSE.md)):
- Free of charge for personal and non-commercial use only.
- Prominent notice of modifications: This repository modifies `OpenGromada` and `SDL3` (`SDL_switchaudio`) to add native Nintendo Switch support, display scaling, touchscreen/free-aim input, background PCM music predecoding, LUT-accelerated screen effects, and batched FAT32 save flushing.
