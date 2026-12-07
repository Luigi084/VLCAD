# Contributing to VLCAD

*[Version française](CONTRIBUTING.fr.md)*

VLCAD is a free (GPL-3.0-or-later) mechanical CAD program, built by two people so far. **Every bit of help moves
it forward**: a bug report with a file that shows the problem, a translation fix, a test on a Mac, a new feature.
You may also **fork** VLCAD and take it in your own direction (see [NOTICE.md](NOTICE.md) for the name and logo).

## Ways to help

- **Use it and report problems**: open an issue (“Bug report” template) with the steps, the expected and actual
  result, your system and VLCAD version (Help > About), and if possible the file (STEP, STL, `.vlcad`).
- **Suggest features**: “Feature request” template. Explain the use case (what you do today in SolidWorks, CATIA,
  FreeCAD…), not only the button you would like.
- **Translations**: English, French, German, Spanish and Italian are included. German, Spanish and Italian were
  not reviewed by native speakers yet: corrections are very welcome (“Translation” template, or directly a pull
  request on `src/resources/i18n/<language>.json`). A new language is welcome too.
- **Code**: fix a bug, improve a feature, add a test. The roadmap is in [README.md](README.md#planned-features); for
  anything big, open an issue first so we agree on the approach before you spend time on it.

## Building

- **Linux**: `./build_linux.sh` (it lists the packages to install). Ubuntu 24.04 or equivalent.
- **Windows**: Visual Studio 2022, CMake, vcpkg (`VCPKG_ROOT` set), then `build_windows.bat`.
- **macOS**: Xcode command line tools, CMake, Ninja, vcpkg, then `./build_macos.sh`.
- Tests: `ctest --test-dir <build folder> --output-on-failure` (all suites must pass).
- More details (in French): [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md).

## Code layout

| Folder | Content |
|---|---|
| `src/geom` | geometry (Open CASCADE): features, sketches, measurements, import / export — no Qt |
| `src/core` | small shared tools (expressions, languages, commands) |
| `src/ui` | Qt interface: main window, 3D view, sketch editor, dialogs |
| `src/project`, `src/quote`, `src/ai` | `.vlcad` files, quotes, AI assistants |
| `tests` | Qt Test suites, run by CTest |
| `src/resources/i18n` | translation catalogues |

## Rules

- **C++20**, Qt 6, Open CASCADE; follow the style of the surrounding code (4-space indentation, braces on the same
  line, `camelCase` names, comments explaining *why*).
- **Interface texts** are written in French in the source and marked `vt("…")` (`tr("…")` / `trf("…", {…})` in
  `src/geom`). Every new text needs its 4 translations: `python3 tools/i18n/i18n.py missing en` lists them,
  `python3 tools/i18n/i18n.py check` must be green (it also runs in CTest). If you cannot translate into a language,
  say so in the pull request: we will complete it.
- **Tests**: a new feature or a bug fix comes with a test when it can be tested without the interface.
- **One topic per pull request**, a clear description, screenshots for interface changes.
- **Dependencies**: no new library without discussing it first; it must be compatible with the GPL-3.0 and usable
  as a separate (dynamic) library. Qt modules that exist only under GPL or a commercial licence (Qt Charts…) are
  not used.
- **Contributor License Agreement**: your first pull request must contain the sentence
  “I have read and agree to the VLCAD Contributor License Agreement, version 1.0.” — read [docs/CLA.md](docs/CLA.md).
  You keep the copyright on your work; the agreement lets the copyright holders also offer VLCAD under other terms,
  and every contribution stays available under the GPL in the public version.

## Code of conduct

Be respectful and constructive; criticise code, not people. Discussions may be in English or French.

Thank you for helping VLCAD!
