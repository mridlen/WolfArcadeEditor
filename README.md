WolfArcade Editor
=================

A cross-platform map editor for [WolfArcade](https://github.com/mridlen/WolfArcade) (and ECWolf)
UWMF maps, written in C++20 with Qt 6.

> **AI use disclaimer:** This project was written largely with the help of an AI coding assistant
> (Anthropic's Claude), under human direction and review. The code has been built and tested,
> including loading generated maps in the real WolfArcade engine, but it may still contain
> mistakes. Back up your maps before editing them, and please report any problems you find.

Features
--------

- Opens and saves UWMF maps in `.wad` files or as plain `TEXTMAP` text.
- Six edit modes: **Walls**, **Sectors**, **Zones**, **Tags**, **Things** and **Triggers**.
- Pencil, rectangle (room outline or solid block) and flood fill tools.
- Wall textures and sprites drawn from your own `VSWAP` file. Without one, colors stand in.
- Door tiles turn to fit their corridor and get a `Door_Open` trigger automatically.
- Trigger presets: pushwall, exit, secret exit, victory and victory spin.
- Thing placement with facing, multi-select, box select and off-grid moves.
- Auto-assign zones, and clean up unused palette entries.
- A problems panel that checks for issues that would stop the map loading or playing,
  such as a missing player start.
- Full undo/redo.
- **Test Map in WolfArcade** (F5) launches the game straight into the map you're editing.
- Writes UWMF the engine actually accepts. The older eced editor wrote maps the engine rejects.

Building
--------

Requirements:

- CMake 3.21 or newer
- A C++20 compiler (GCC, Clang or MSVC)
- Qt 6.2 or newer (Widgets; Qt Test as well if you want the UI tests)

```sh
cmake -S . -B build/rel -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/rel -j2
./build/rel/wolfarcade-editor
```

On Fedora the dependencies are `cmake ninja-build gcc-c++ qt6-qtbase-devel`.
On Debian/Ubuntu they are `cmake ninja-build g++ qt6-base-dev`.

Qt builds use a lot of memory. On machines with little RAM, keep `-j` low.

CMake options:

| Option              | Default | Meaning                                   |
|---------------------|---------|-------------------------------------------|
| `WAE_BUILD_EDITOR`  | `ON`    | Build the Qt editor                       |
| `WAE_BUILD_TESTS`   | `ON`    | Build the format and UI tests             |

The format core (`src/core`) has no Qt dependency. You can build it on its own with
`-DWAE_BUILD_EDITOR=OFF`.

Setup
-----

Open **Edit → Settings** and set:

- **VSWAP file:** your Wolfenstein 3D or Spear of Destiny data (`VSWAP.WL6`, `VSWAP.SOD`, ...),
  used to draw wall textures and sprites. Game data isn't included; you need your own copy.
- **Definitions folder:** optional. The editor bundles WolfArcade's actor, map-info and
  translation definitions. Point this at WolfArcade's `wadsrc/static` folder only if you
  want to use a different set.
- **Game executable** and **extra game arguments:** used by **Map → Test Map in WolfArcade**
  (for example `--data wl6 --normal`).

Controls
--------

| Action | Input |
|---|---|
| Zoom / pan | Mouse wheel · middle-drag or Space+drag · arrow keys · Ctrl+0 to fit |
| Modes | 1 Walls · 2 Sectors · 3 Zones · 4 Tags · 5 Things · 6 Triggers |
| Paint (modes 1–4) | Left: paint · Right: erase · Alt+click: pick from map |
| Tools | B pencil · R rectangle (walls: room outline, Ctrl: solid) · F flood fill |
| Things | Click empty space: place · Click: select · Ctrl+click: add · Drag: move (Shift: off-grid) · Drag on empty space: box select · Q/E: rotate · Del: delete |
| Triggers | Click a cell: select its triggers · Click an empty cell: add from preset · Drag: move · Del: delete |
| Map | Ctrl+Shift+Z: auto-assign zones · F7: check problems · F5: test in WolfArcade |

The same list is under **Help → Controls**.

Command line
------------

```sh
wolfarcade-editor [file] [--map MAP01]    # open a .wad (optionally a given map lump) or a TEXTMAP
wolfarcade-editor --check maps.wad:MAP01  # validate a map and exit (exit code 1 if it has errors)
```

Testing
-------

```sh
cd build/rel && ctest --output-on-failure
```

- `uwmf_tests` covers parsing, writing, round-tripping and validation.
- `ui_tests` drives the map view with real mouse and keyboard events (painting, doors,
  things, triggers, undo) on Qt's offscreen platform.

Format notes
------------

The editor follows the UWMF format as the WolfArcade engine actually implements it. Where the
engine and older documentation disagree, the engine wins. For example, the engine accepts an
integer anywhere a float is expected, but not a float where an integer is expected.

License
-------

GNU General Public License v2.0, the same license as WolfArcade. See [LICENSE](LICENSE).

Wolfenstein 3D game data is not included and is not covered by this license.
