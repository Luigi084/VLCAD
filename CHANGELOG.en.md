# VLCAD — What's new (English)

The complete history, since the first version, is in French in [CHANGELOG.md](CHANGELOG.md). This file holds the
English release notes from alpha 0.33 onwards.

## alpha 0.33 — 7 December 2026

### VLCAD becomes free software
- Licence **GNU GPL version 3 or later** (official text in `LICENSE`), instead of “all rights reserved”: anyone may
  use, study, modify and share VLCAD, including forking it, as long as derived versions stay free software.
- **Luigi Laplace and Vincent Belloy** joint copyright holders (`NOTICE.md`, `AUTHORS.md`, About window).
- The name and logo “VLCAD” are reserved: a fork uses another name.
- Contributions under a **contributor licence agreement** (`docs/CLA.md`, French and English): contributors keep
  their copyright, the holders may also offer VLCAD under other terms, every contribution stays available under
  the GPL.
- Call to contribute and fork in the READMEs, `CONTRIBUTING.md` / `CONTRIBUTING.fr.md` guide (building,
  translations, rules), GitHub issue templates (bug, feature, translation) and pull request template.
- `THIRD_PARTY.md`: OpenSSL added (https connections on macOS and Linux).

### VLCAD in 5 languages
- Interface in **English, French, German, Spanish and Italian**: menus, ribbon, dialogs, messages, tooltips,
  geometry error messages, quotes (PDF and CSV), material names, standard buttons (OK, Cancel…).
- **Windows**: the language is chosen at the start of the first installation (the Windows language is
  suggested); the installer itself is translated. Updates keep the language without asking.
- **Linux and macOS**: system language (English if it is not offered).
- **Help > Language**: change the language at any time; VLCAD offers to restart (the open project is reopened,
  and you are asked to save it if it was modified).
- The release notes shown by the automatic update are in English or French depending on the language.
- Names saved in projects do not change: a project made in French opens in every language (materials are shown
  translated).

### Also in this version (from alpha 0.32)
- **Distance between 2 points** (Shift+M): snapping to vertices, result in mm and cm, ΔX ΔY ΔZ.
- **Calculations in every value box**: “200 mm - 50 mm” then Enter gives 150 mm (mm, cm, m, °).
- **Fillet / chamfer on several edges**: Ctrl+click the edges, then one fillet for all; the last value is offered
  again.
- **Move a part by values**: ΔX, ΔY, ΔZ panel while moving with the mouse; “Move by a distance…” in the toolbar on
  click.
- More reliable toolbar on click on high-resolution screens; https module fixed on Mac (AI assistants).

### GitHub in English and French
- `README.md` in English, `README.fr.md` in French, linked to each other at the top of the page.

### Fixes
- Custom AI: a close requested by the server (revoked token, incompatible protocol version, normal shutdown) is
  recognised even when the connection drops right after it: the close code takes precedence over the network error,
  and data already received is read before concluding that the connection dropped.
- Custom AI: lost-connection detection uses a monotonic clock (changing the system time no longer drops the
  connection by mistake).
- Windows build (GitHub): the full trace of a failing test is saved and shown in the log. The fake server of the
  custom AI test now closes like a real server (it waits for VLCAD's reply): it used to close too early, which made
  the test fail on Windows and macOS; wider time margins for slow machines.
