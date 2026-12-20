# BOOT SECTOR

A programming & web-development learning adventure in C++ (SFML 3).
You are the last running process inside a corrupted computer. Four subsystems are broken, and each one teaches a technology:

| Subsystem | Teaches | Repairs |
|---|---|---|
| C++ Core | C++ | the **generator** |
| Java Core | Java | the **security robot** |
| JavaScript Core | JavaScript | the **control panel** |
| HTML Web Terminal | HTML (markup, with a live preview) | the **system interface** |

Each track has 5 missions: **LEARN -> LEARN -> PRACTICE -> DEBUG -> BUILD**. Early ones show the pattern; the last one only gives requirements.
Fixing all 20 restores the core and unlocks the door to Area 2 (not built yet - Milestone 1 stops here on purpose).

## Run

Requires MSYS2 UCRT64 with `mingw-w64-ucrt-x86_64-gcc`, `make`, and `sfml`.

```
run.cmd            # builds and launches
run.cmd --selftest # verifies all 20 challenges (starter fails, reference solution passes)
run.cmd --playtest # drives the real input path: menu -> walk -> terminal -> type -> RUN -> save
run.cmd --shots shots   # renders every screen to PNG
```

## Controls

- `WASD`/arrows move, `E` interact (terminals, central Boot Console, door), `Esc` back
- Terminal: type code, `F5` or `Ctrl+Enter` = RUN, `F1` = hint (-10% XP each, floor 50%), `Ctrl+Z` undo, `Ctrl+V` paste
- Copy your code: `Ctrl+C` (copies the selection, or the whole mission if nothing's selected) or the **COPY** button, always copies everything. `Ctrl+A` selects all; `Shift`+arrows select text.
- `Tab` / `Left` / `Right` in a mission list switches track; progress is saved per track in `bootsector.sav`

## How validation works

There is no JDK/Node dependency: every language is checked by a native rule checker (`src/challenges.cpp`).
Comments are stripped, then each requirement is a regex / structural check (balanced brackets and quotes, HTML tag nesting via the real parser, etc.).
This means the game checks that code has the required *shape*, not that it compiles or runs. Equivalent solutions are accepted where practical (e.g. `for...of`, `forEach`, or an indexed loop), but unusual valid solutions may be rejected.
To add real execution later, replace `Challenge::evaluate` for a track with a runner - nothing else depends on how checks are computed.

## Layout

| File | Role |
|---|---|
| `src/main.cpp` | menu, intro, path select, game loop, `--playtest`/`--shots` |
| `src/world.cpp` | the Boot Sector level, movement, interaction, station art / world reactions |
| `src/terminal.cpp` | mission list, split-screen editor, requirement checklist, hints, "repaired" modal |
| `src/challenges.cpp` | the curriculum: briefs, starters, hints, cross-language notes, validators |
| `src/html_preview.cpp` | forgiving HTML parser (with plain-language errors) + mini browser renderer |
| `src/editor.cpp` | code editor widget with syntax colours |
| `src/progress.hpp` | tracks, XP/levels, save/load |

## Extending

- New challenge: add a `Challenge` to the right `make*()` in `challenges.cpp` (give it a `reference` solution; `--selftest` will verify it).
- CSS track later: add a `Track` value + `Lang::Css`, and teach `html_preview.cpp` to apply a `<style>` block (the parser already skips `<style>` cleanly).
