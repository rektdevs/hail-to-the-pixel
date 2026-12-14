# Hail to the Pixel

A fast, loud, retro 3D first-person shooter written in C++17, inspired by 90s
"build-engine" era shooters. You're the last line of defence when pixel-hungry
aliens invade downtown: blast through the streets, a nightclub and a warehouse,
take the fight into the Hive Reactor to face **the Pixel Warlord**, then strap on
a jetpack and fly into the crashed mothership's compound to destroy its **reactor core**.

![Title](docs/title.png)

| | |
|---|---|
| ![Street](docs/street.png) | ![Warehouse](docs/warehouse.png) |
| ![Secret](docs/secret.png) | ![Boss](docs/boss.png) |
| ![Jetpack](docs/jetpack.png) | ![Core](docs/core.png) |

## Features

- **Full 3D models**: every character, weapon, pickup and prop is a real 3D model
  built from meshes and animated in code (walk cycles, aiming, pain reactions,
  death falls). There are no sprites.
- **Gibs**: explosive deaths blow a body apart into its actual model pieces,
  captured at the exact pose it died in.
- **Pixel renderer**: the scene renders at low resolution with per-pixel point
  lights, colour quantisation and fog, then upscales with crisp pixels.
  Press **F2** to change the pixel size.
- **5 weapons**: Mighty Fist, Pixel Blaster, Scatter Cannon (pump shotgun), Buzz
  Minigun (spin-up) and the Mega-Byte Launcher (rockets with splash and self-damage).
- **4 enemy types**: Zorg troopers, hulking brutes (fireball volleys and punches),
  flying drones and the Pixel Warlord boss (rocket barrages, plasma fans, ground
  stomps and drone summoning).
- **Jetpack**: hold Space in the air to fly. Fuel recharges whenever you're standing
  on something, and you can land on wall tops and tall pillars.
- **3 levels**: *Downtown Meltdown*, *The Hive Reactor* (Warlord boss) and
  *Mothership Down* (jetpack level and reactor-core finale).
- Keycard doors, secret walls, exploding barrels (with chain reactions), toxic slime,
  crate climbing, armour, overcharge health, one-liners, and level stats.
- **Procedural everything**: all textures, sound effects and the rock soundtrack
  are generated at start-up, so the game ships no asset files except two
  text-file levels.

## Play in your browser

**https://rektdevs.github.io/hail-to-the-pixel/**: click to start, then click again
in-game to capture the mouse. Best on desktop Chrome, Firefox or Edge with a mouse
and keyboard. Press Esc to release the mouse (this pauses the game).

## Building

Requirements: a C++17 compiler, CMake 3.16+, and OpenGL 3.3. raylib 5.5 is
downloaded automatically by CMake (or vendored under `external/raylib`).

**Linux** (Debian/Ubuntu packages shown):

```bash
sudo apt install build-essential cmake libgl1-mesa-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libasound2-dev
```

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build -j
```

```bash
./build/hail_to_the_pixel
```

**Windows** (Visual Studio 2019+) and **macOS** (Xcode command-line tools) use the
same two CMake commands; the executable lands in `build/` (or `build/Release/`).
The `levels/` folder is copied next to the executable automatically.

### Browser (WebAssembly) build

With the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html) active:

```bash
./web/build_web.sh
```

This produces `build-web/index.html` plus `.js`, `.wasm` and `.data` files; serve
that folder over HTTP (for example `python3 -m http.server -d build-web 8000`).
The live site is the `gh-pages` branch. It is rebuilt and published automatically by
`.github/workflows/web.yml` whenever game files change on `main` (or run it by hand
from the Actions tab).

## Controls

| Action | Keys |
|---|---|
| Move | W A S D (arrows also work) |
| Look | Mouse (← → turn, PgUp/PgDn look) |
| Fire | Left mouse / Ctrl |
| Jump / jetpack | Space (hold in the air to fly) |
| Use (doors, switches, secrets) | E or F |
| Weapons | 1–5, mouse wheel |
| Walk | Left Shift |
| Pause / menu | Esc or P |
| Pixel size | F2 |

**Tip:** some walls aren't what they seem. Walk up to suspicious ones and press **E**.

## Making levels

Levels are plain text in `levels/levelN.txt` and are loaded in order. Each map
cell is 4 m square. Lines starting with `@` are settings:

```
@name DOWNTOWN MELTDOWN
@subtitle Episode 1 - ...
@fog r g b density
@ambient r g b
@sun r g b
@yaw 90          # player start facing (degrees, 0 = +Z / south)
@boss            # level ends when the boss (Warlord or core) dies
@maxheight 12    # jetpack flight ceiling outdoors (metres)
@place 3 12 11   # put item '3' at cell x=12, z=11 (e.g. on top of a crate)
```

| Char | Meaning | Char | Meaning |
|---|---|---|---|
| `#` | brick wall | `P` | player start |
| `M` | metal wall | `g` | trooper |
| `T` | skyscraper wall (tall) | `u` | brute |
| `K` | tech wall | `d` | drone |
| `V` | hive wall | `W` | Pixel Warlord (boss) |
| `.` | indoor tiled floor | `H` / `+` | stim pack / medkit |
| `:` | indoor metal grating | `O` | overcharge (health up to 200) |
| `,` | outdoor asphalt (open sky) | `A` | armour |
| `;` | outdoor sidewalk | `a` `e` `o` | bullets / shells / rockets |
| `~` | toxic slime | `3` `4` `5` | shotgun / minigun / launcher |
| `c` / `C` | crate (1.1 m / 2.2 m, climbable) | `r` `b` `y` | red / blue / yellow keycard |
| `D` | door | `x` | explosive barrel |
| `R` `B` `Y` | keycard doors | `l` | ceiling lamp |
| `S` | secret wall | `n` | neon street lamp |
| `E` | exit switch | `Q` | mothership core (boss) |
| `[` `]` `{` | metal pillars 3.3 / 5.5 / 8.8 m | `J` | jetpack |

Item and enemy tiles take the indoor or outdoor style of their neighbours. Walls
are 9 m tall (`T` is 16 m), and with the jetpack you can fly over and stand on them,
so ring jetpack levels with `T` and set `@maxheight` below 16. Ground enemies
placed on tall pillars (via `@place`) hold position as snipers.

## Command-line options (testing)

```
--level N            start on level N, skipping the title
--god --allweapons   invulnerable / every weapon with full ammo
--size 1920x1080     window size        --scale N   pixel size (1-6)
--frames N --shot out.png   run N fixed-step frames, then save a screenshot and quit
--pos X Z YAW --input "fire,move=0:1,turn=0.3,weapon=3"   scripted test input
```

## Code tour

| File | What it does |
|---|---|
| `src/main.cpp` | window, game states, low-res render target, menus, test flags |
| `src/Game.cpp` | player movement, weapons, hitscan, projectiles, explosions, pickups, effects |
| `src/AI.cpp` | enemy perception, BFS flow-field chasing, attacks, damage, gibbing |
| `src/Models.cpp` | articulated character models (trooper, brute, warlord, drone) |
| `src/Render.cpp` | world, pickup, projectile and first-person weapon rendering, light selection |
| `src/Level.cpp` | ASCII map loader, mesh generation, grid collision, DDA raycasts, doors |
| `src/Assets.cpp` | procedural pixel-art textures, primitive meshes, GLSL lighting shader |
| `src/Audio.cpp` | synthesised sound effects and the procedurally composed music loop |
| `src/Hud.cpp` | HUD, title logo and menus |

Built with [raylib](https://www.raylib.com/) (zlib licence).
