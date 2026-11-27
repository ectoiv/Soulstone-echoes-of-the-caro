# Caro Craft (Minecraft-Themed Caro Game)

A standalone, **100% English**, Minecraft-styled **Caro (Gomoku)** desktop game supporting both **Normal (12x12)** and **Large (20x20)** boards, written in **C++17** (Win32 + GDI+ PNG decoding + pixel-exact 32-bit DIB software renderer + WinMM procedural audio).

## Project Structure

```text
Do an caro/
├── build.bat                      # One-click MinGW-w64 C++17 build script
├── README.md                      # Project documentation
├── bin/
│   └── CaroCraft.exe              # Compiled standalone Windows game executable
├── assets/                        # Runtime game assets
│   ├── fonts/
│   │   ├── ascii.png              # Mojangles bitmap font sheet (used in-game)
│   │   └── accented.png           # Extra Minecraft glyph sheet
│   ├── ui/
│   │   ├── background.png         # Full-window Minecraft scenery backdrop
│   │   ├── book.png               # Written book frame for How to Play & About
│   │   ├── button.png             # Minecraft button (default state)
│   │   ├── button_highlighted.png # Minecraft button (hovered / focused state)
│   │   ├── inventory12.png        # Normal 12x12 Minecraft inventory Caro board
│   │   └── inventory20.png        # Large 20x20 Minecraft inventory Caro board
│   └── items/                     # 792 selectable Minecraft item marker PNGs
├── src/                           # Modular C++17 source code
│   ├── main.cpp                   # WinMain entrypoint, asset resolver & self-tests
│   ├── core/                      # Low-level rendering, bitmap font, procedural audio
│   │   ├── Renderer.h / .cpp
│   │   ├── BitmapFont.h / .cpp
│   │   └── Sound.h / .cpp
│   ├── game/                      # Caro board rules, Alpha-Beta AI, item catalog & saves
│   │   ├── CaroLogic.h / .cpp
│   │   ├── ItemCatalog.h / .cpp
│   │   └── SaveManager.h / .cpp
│   └── ui/                        # Game screens, HUD, item picker & book manual
│       └── GameApp.h / .cpp
├── data/                          # Runtime user persistence
│   ├── saves/                     # Saved matches (*.caro)
│   └── settings.cfg               # Saved user preferences
└── docs/                          # Course guidelines, reports & design references
    ├── DoAnCaro.pdf               # Course project specification
    ├── Báo-cáo-đồ-án-Cơ-Sở-Lập-Trình.pdf
    └── design/                    # UI flow diagram & design mockups
```

## Features

- **Choose Any of 792 Minecraft Items as Your Marker**: Full Creative-style **Item Picker** with live search, category tabs (`All`, `Tools`, `Food`, `Gems`, `Eggs`, `Misc`), pagination, mouse-wheel scrolling, hover tooltips, and a Random picker.
- **Authentic Pixel-Art UI**:
  - `assets/ui/background.png` - Cover-scaled backdrop across all screens.
  - `assets/ui/inventory12.png` & `assets/ui/inventory20.png` - Pixel-exact Normal (12x12) and Large (20x20) Caro boards with interactive portrait turn display, offhand next-turn preview, 4 clickable armor quick-slots, and crafting matchup indicator.
  - `assets/ui/button.png` & `assets/ui/button_highlighted.png` - 9-slice crisp Minecraft buttons across all menus, HUD panels, and dialogs.
  - `assets/fonts/ascii.png` - Proportional Mojangles bitmap font renderer with authentic drop shadows (and flat dark ink inside books).
  - `assets/ui/book.png` - Multi-page **How to Play** and **About** written books rendered over `background.png` for a true in-book reading experience.
- **Player vs Player (PvP) & Player vs AI (PvE)**:
  - Pure C++ **Minimax + Alpha-Beta Pruning** AI engine with threat heuristics and 3 difficulty levels (`Easy`, `Normal`, `Hard`).
  - Optional **Rush Mode** (30 seconds per turn countdown) and **Strict Caro Rule** (5-in-a-row blocked on both ends does not win).
- **Save & Load Matches**:
  - Press `L` during gameplay to save full match state (board, move history, chosen items, names, clocks, and series score) into `data/saves/*.caro`.
  - Press `T` or open **Load Game** to filter, sort, resume, rename, or delete saved games.
- **2K / High-DPI Ready UI Scaling & Spoiler-Free Play**:
  - Configurable **UI Scale** in Settings (`Auto`, `100%`, `125%`, `150%`, `175%`, `200%`) with automatic 2K/4K resolution scaling and exact pixel-doubling at 200%.
  - Configurable **Live Analysis** toggle (`ON` / `OFF`) to hide the momentum bar and live crafting-slot leader hint during matches, preserving the element of surprise.
- **Zero External Runtime DLLs**: Statically links C/C++ standard libraries; runs directly on Windows 10/11.

## Controls

| Input | Action |
|---|---|
| Mouse Hover / Click | Select and place item marker on the 12x12 inventory grid |
| `W` `A` `S` `D` or Arrow Keys | Move board cursor / navigate menus & book pages |
| `Enter` / `Space` | Place marker at cursor |
| `U` | Undo last move |
| `L` | Save current match |
| `T` | Load a saved match |
| `H` | Open the **How to Play** Book |
| `ESC` | Pause Menu / Back |
| `F11` | Toggle Fullscreen |

## Build & Run

Run `build.bat` from the project root (requires MSYS2 MinGW-w64 `g++` on `PATH`):

```bat
build.bat
```

Then double-click `bin\CaroCraft.exe`.
