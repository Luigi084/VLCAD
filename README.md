<p align="center"><b>English</b> · <a href="README.fr.md">Français</a></p>

<p align="center">
  <img src="docs/images/logo.png" alt="VLCAD" width="640">
</p>

<p align="center">
  <b>Mechanical CAD / drafting software — Windows, Linux and macOS</b><br>
  Design · Model · Make<br>
  Software by <b>Luigi Laplace</b> and <b>Vincent Belloy</b>
</p>

<p align="center">
  <a href="https://vlcad.crea-dictive.fr"><b>⬇ Download VLCAD</b></a> ·
  <a href="https://github.com/Luigi084/VLCAD/releases/latest">Latest release</a> ·
  <a href="CHANGELOG.en.md">What's new</a> ·
  <a href="docs/notice/VLCAD-Manual-en.pdf">User manual (PDF)</a> ·
  <a href="CONTRIBUTING.md">Contribute</a>
</p>

---

VLCAD opens your STEP and STL files, lets you measure them, edit them directly, derive 2D drawings and manufacturing
quotes from them, and create parts from sketches (drawing, DXF or SVG import).

> **Beta version** (since beta 0.1, December 2026): VLCAD is usable for real work and still under active development.
> Always check the dimensions, drawings and quotes it produces.

**Languages**: English, French, German, Spanish and Italian. On Windows, the language is chosen during installation;
on Linux and macOS, VLCAD follows the system language. You can change it at any time: **Help > Language** menu.

## Download and installation

Releases are available at **[vlcad.crea-dictive.fr](https://vlcad.crea-dictive.fr)** and in the
[GitHub releases](https://github.com/Luigi084/VLCAD/releases/latest).

- **Windows 10 / 11 (64-bit)**: `VLCAD-Setup-….exe`. Double-click, choose your language and the folder (Program
  Files by default), that's all. To update, just run the new installer: settings, rates and quotes are kept.
- **Linux (64-bit)**: `VLCAD-…-x86_64.AppImage`. Make the file executable (right-click > Properties >
  “Executable”, or `chmod +x`), then double-click. Nothing to install.
- **macOS 14.4 (Sonoma) or later, Intel and Apple Silicon Macs**: `VLCAD-…-macos-universal.dmg`
  (universal application, one for all Macs). Open the disk image and drag VLCAD onto the Applications folder. If a
  release only has `VLCAD-…-macos-x86_64.dmg` (GitHub's Apple Silicon Macs unavailable at build time), it also runs
  on Apple Silicon through Rosetta 2.
- **Automatic updates**: at each start, if a new version has been published, a window shows what's new and offers
  to install it in one click, or to skip that version (Help menu to check manually or turn this off).

The installer is not signed: Windows may show “Windows protected your PC”; click “More info”, then “Run anyway”.

On Mac, the application is not yet signed with an Apple developer account: the first time, macOS refuses to open
it. Open **System Settings > Privacy & Security**, scroll down to the message about VLCAD and click
**“Open Anyway”** (only once). Or, in the Terminal: `xattr -dr com.apple.quarantine /Applications/VLCAD.app`

## User manual

A complete **user manual in PDF**, illustrated with screenshots, takes you from installation to drawings, assemblies,
sheet metal and quotes: [English (VLCAD-Manual-en.pdf)](docs/notice/VLCAD-Manual-en.pdf) ·
[French (VLCAD-Notice-fr.pdf)](docs/notice/VLCAD-Notice-fr.pdf). It is rebuilt with every release (screenshots taken
automatically in the software) and attached to each [GitHub release](https://github.com/Luigi084/VLCAD/releases/latest).

## Overview

The screenshots show the French interface; every label also exists in English, German, Spanish and Italian.

| | |
|---|---|
| ![3D view of a STEP assembly](docs/images/vue-3d.png) | ![Exploded view](docs/images/vue-eclatee.png) |
| **STEP assembly** opened in seconds, one part per item, properties and mass. | Animated **exploded view**, available at any time to discover an unknown assembly. |
| ![3-view drawing](docs/images/mise-en-plan.png) | ![Direct editing](docs/images/edition-directe.png) |
| Automatic **drawings** (1, 3 or 6 views, first-angle projection, hidden edges) to an editable sketch, a DXF or a PDF to scale with title block. | **Right-click a face**: measurements, normal view, sketch, direct editing (length, bore, radius…), part. |
| ![Quote](docs/images/devis.png) | ![Extruded SVG logo](docs/images/import-svg.png) |
| **Quote** computed from the geometry (material, process, quantities), PDF and CSV export. | **SVG import** of a logo into the sketch, then extrusion into a solid. |
| ![Sketch relations](docs/images/contraintes.png) | ![Light theme](docs/images/theme-clair.png) |
| **Relations and driving dimensions**: horizontal, vertical, tangent… and dimensions that redraw the sketch. | **Light** or dark **theme** (`theme clair` command), matching icons. |
| ![Feature tree](docs/images/historique.png) | ![Move with the mouse up to contact](docs/images/deplacer.png) |
| **Feature tree**: double-click a feature or a sketch to edit it, the part is recomputed. | **Move with the mouse**: drag an arrow, the part snaps to contact, to the faces and axes of other parts (STEP or STL). |
| ![Automatic colours of a 3MF](docs/images/couleurs.png) | ![Changing the colour of a part](docs/images/couleur-dialogue.png) |
| **One colour per object** when opening (STEP, OBJ, 3MF, STL): identical objects get the same colour. | **Right-click > Colour…**: the colour of a part, and at once that of all identical objects. |
| ![Choosing the edges of a fillet](docs/images/conge-aretes.png) | ![Fillet followed after a change](docs/images/conge.png) |
| **Fillets and chamfers**: click the edges or a face (all its edges), highlighted in orange. | The fillet is a **feature of the tree**: editable radius, kept when the part changes (here a box going from 50 to 80 mm). |
| ![Section view](docs/images/coupe.png) | ![Hidden lines removed](docs/images/lignes-cachees.png) |
| **Section view**: a plane (Front, Back, Top, Bottom, Left, Right or a planar face) moved with a slider, section filled in blue; **section properties** (area in mm², centre of gravity, second moments of area) per part and in total. | **Display styles** like SolidWorks: shaded with or without edges, hidden lines removed (here) or dashed, wireframe; perspective, adjustable background. |
| ![Choosing the material](docs/images/materiau.png) | ![Copy and paste of an assembly](docs/images/copier-coller.png) |
| **Industry materials** (72, EN / AISI designations): search, part mass, metal or plastic look; total mass and centre of gravity of the assembly. | **Ctrl+C / Ctrl+V**: the copy lands offset next to the original (here the full M200 pasted twice), history and material kept; also in the sketch, with the relations. |
| ![Toolbar on click](docs/images/barre-contextuelle.png) | ![Measure on hover](docs/images/mesure-survol.png) |
| **Toolbar on click** on a face or an edge (like SolidWorks): sketch, length, fillet, chamfer, section, measure…; it fades when the mouse moves away. | **Measure on hover** in Measure mode: diameter, radius, area, length, curvature of the item under the cursor. |
| ![Reference planes](docs/images/plans-reference.png) | ![Extrusion up to a plane](docs/images/extrusion-jusqua.png) |
| **Reference planes**: offset, through 3 points, midplane, perpendicular to an edge, inclined; sketch and section on a plane. Here a cylinder added from “Plane 1” up to the top face. | **Extrusion end conditions**: blind, through all, midplane, up to a plane or a planar face (with offset), 2nd direction. |
| ![AI assistant](docs/images/assistant-ia.png) | ![Reference axes and points](docs/images/axes-points.png) |
| **AI assistant** (Claude, ChatGPT or an Ollama server): ask in your own words, the AI reads the parts (faces, edges, history) and builds in VLCAD; one Ctrl+Z undoes the whole request. | **Reference axes and points**: axis of a cylinder, an edge, 2 points or 2 planes; points on a vertex, a centre, coordinates; here a plane perpendicular to the tube axis. |
| ![Extrusion up to a curved face](docs/images/extrusion-face-courbe.png) | ![Custom AI](docs/images/ia-personnalisee.png) |
| **Extrusion up to a curved face** (cylinder, cone, sphere…): here a leg rising from the Top plane up to the tube, the face is extended if needed. | **Custom AI**: your own AI server, reachable from the Internet (https), with user name and password; it builds in VLCAD with its tools (see `docs/IA_PERSONNALISEE.md`, in French). |

## Available features

**Interface**
- Icon ribbon by trade (Home, Sketch, Features, Direct editing, Evaluate, Drawing, Quote), complete menus,
  keyboard shortcuts, command line, dark and light themes.
- Interface in English, French, German, Spanish or Italian (Help > Language).
- Right-click a face (even in part selection): measure, look at the face, sketch on the face, DXF outline, direct
  editing; on the part: properties and mass, hide, isolate, explode, delete.
- Automatic updates: each newly published version is offered at startup (version can be skipped).

**Feature tree**
- Features of each part in the tree (box, cylinder, extrusion, cut, revolve, sweep, fillet, chamfer, shell, linear
  and circular patterns, mirror, move) with their sketch; double-click to edit, the part is recomputed; a feature can be
  deleted.
- Fillets and chamfers on edges: click the edges or a face; the edges are found again when the part changes
  upstream (lengthened, hole enlarged…). On a STEP part, direct editing. Ctrl+click to pick several edges, then one
  fillet; the last value is offered again.
- Shell: click the faces to remove (openings), wall thickness inward or outward; without a face, a closed hollow
  part.
- Linear patterns (one or two directions) and circular patterns of features: holes, cuts, bosses, revolves… Changing
  the original updates the copies; live preview, with a warning when copies fall outside the part.
- Mirror of features, or of the whole part (draw one half, mirror it), about a base plane, a reference plane or a
  flat face.
- Sketch symmetry: "Symmetric" relation (two lines, circles or arcs about an axis line) and linked mirror copy of
  entities (draw one half, mirror it); construction geometry (dash-dot axes and references, outside profiles); a half
  profile drawn against the axis is closed for a revolve.
- Sweep: a closed profile follows a path drawn in a first sketch (lines and arcs end to end, or a circle); the
  profile sketch opens perpendicular to the start of the path. Bent tubes, handrails, circular grooves; profile and
  path editable from the tree.
- Named dimensions (Tools > Named dimensions): "thickness = 3", "width = thickness * 12"; type a name in any value
  box (extrusion, box, fillet, shell, pattern…) or link sketch dimensions (right-click a feature); changing a
  dimension updates every linked part at once.
- Imported parts: the base body and the direct edits appear as frozen shapes.

**Assembly**
- One colour per object when opening a multi-object file (STEP, OBJ, 3MF…); identical objects (screws, bearings,
  copies) share the same colour; a frame clearly larger than the rest stays neutral grey.
- Right-click > Colour…: change the colour of a part, with an “apply to identical objects” option; colours saved
  in the project.
- Move a part with the mouse (G key, X, Y, Z arrows) with snaps: contact, face-to-face, aligned faces, aligned
  axes, centres; zoom-dependent rounding, Shift for free movement; or ΔX, ΔY, ΔZ typed in the move panel.
- Move by a distance along X, Y, Z or a face normal, stopping on contact with the part met (adjustable clearance).

**Files**
- Native `.vlcad` project (parts, positions, materials, history, sketch and relations): instant saving and
  reopening. Open, documented format: [docs/FORMAT_VLCAD.md](docs/FORMAT_VLCAD.md) (in French).
- File assembly, as in SolidWorks: one `.vlpart` per part (with its `.step`), one `.vlasm` per subassembly, relative
  and absolute paths, files not found kept and looked for, only changed files rewritten; a subassembly used several
  times stays one file; File > Pack and Go copies the assembly and all its files into a folder. Subassemblies
  rearranged by drag and drop in the tree.
- STEP import (assemblies split into parts, subassembly tree, names and positions kept), STL, OBJ (one part per
  object) and 3MF (one part per plate object, Bambu Studio / Orca / PrusaSlicer files included); STEP export with
  the subassembly tree and instances of identical parts, STL export.
- Optional plugins for more file formats (Tools > Plugins), see [docs/PLUGINS.md](docs/PLUGINS.md) (in French).
- DXF and SVG import into the sketch, DXF export (layers, hidden lines dashed).

**3D**
- Fast multithreaded display, animated exploded view, part or face selection, Front / Back, Top / Bottom,
  Left / Right planes and dotted origin, X / Y / Z triad in the bottom left corner.
- Section view: Front, Back, Top, Bottom, Left, Right plane or parallel to a planar face (right-click), moved with a
  slider, cut side can be flipped, section filled in blue. Section properties: area (mm²), centre of gravity, second
  moments of area, per part and in total for the checked parts, copyable.
- Dimensioned drawings (2D drawing as DXF): overall dimensions, grouped hole callouts (“4 × M6”, counterbores,
  countersinks), hole position dimensions, centre lines, threads drawn per ISO 6410.
- Printable drawing: vector PDF to scale (and/or DXF) on an ISO 5457 sheet from A4 to A0, automatic or forced
  ISO 5455 scale, ISO 7200 title block (title, number, author, company, material, scale, mass, date, first-angle
  symbol), bill of materials above the title block; several sheets (assembly drawing, one sheet per subassembly,
  then one per part, multi-page PDF).
- Editable drawings (File > Drawing), saved in the project: sheets, views that follow the parts, associative manual
  dimensions (horizontal, vertical, aligned, between parallel edges, diameter, radius, angle, chamfer) with tolerances (±, deviations, fits
  such as H7 / g6, limits), item balloons, ISO 1302 surface texture symbols, ISO 1101 geometric tolerance frames and
  datum features, ISO 2553 weld symbols and free text, snapping to vertices, centres and edge midpoints; aligned
  projected views, auxiliary views, hatched sections (straight, oblique, stepped, half sections), enlarged detail views and
  sheet metal flat patterns; movable bill of materials; PDF and DXF export. The AI assistant can make the drawing
  from a text request: sheets, views, sections, details, dimensions with tolerances and annotations.
- Sheet metal (Sketch > Sheet metal): the closed outline of a sketch becomes a plate of constant thickness, with
  flanges bent on the sides you click (angle up to 180°, straight length, up or down), inside bend radius and K-factor
  (DIN 6935 or set), radius per bend (closed hems); flanges on part of a side (start and end setbacks), flanges on a flange (U or C returns, Z steps, hat profiles), with bend
  reliefs (rectangular or obround notches), round or square corner reliefs where two flanges meet, identical in 3D
  and in the flat pattern; flanges added by right-clicking an edge of the plate; flat pattern with the holes and cuts
  made afterwards, exported as DXF with bend lines (layer PLIAGE) or shown in a drawing.
- Modelled threads (Features > Thread, or right-click a cylindrical face): real helical external threads on shafts
  and internal threads in holes, ISO 261 / 262 sizes from M1.6 to M30 with coarse and fine pitches, or any diameter
  and pitch; left-hand threads; tapped holes of the hole wizard can be modelled too.
- Bill of materials (Tools > Bill of materials): identical parts grouped with their quantity, material, unit and
  total mass, overall size; by subassembly (indented, item numbers 2.1, 2.2…); CSV export and a table on the 2D
  drawing.
- Interference detection (Evaluate > Assembly): common volume of each pair of visible parts in mm³, shown in red,
  touching parts listed separately.
- Assembly mates (Assembly tab): coincident and distance between planar faces, edges and vertices (point on point,
  point on plane, edge in a plane, aligned edges), concentric between cylindrical or conical faces or circular edges,
  parallel, angle, tangent (cylinder on plane, two cylinders); distance or angle between a minimum and a maximum
  (slide, hinge); click an element on each part and the part moves into place (translation and rotation); fixed
  parts, mates listed in the tree with their status, redundant mates flagged, remaining degrees of freedom of each
  part; drag a part with the mouse while respecting its mates; preview of each new mate before confirming, with
  flip; automatic repositioning after a part is modified or moved; linear or circular component patterns.
- Surface analysis (Evaluate > Surfaces): zebra stripes (continuous stripes = tangent blend, broken = sharp edge) or
  curvature map (colour by the smallest local radius, logarithmic scale from R ≥ 1000 mm to R ≤ 1 mm).
- Display styles: shaded with edges, shaded, hidden lines removed, hidden lines dashed, wireframe; perspective or
  parallel projection; gradient or plain background, colours of your choice (VLCAD, light, SolidWorks, CATIA…
  presets); **Space** key: choice of orientation (6 views, isometric, normal to the selected face).
- Mouse: wheel = zoom, wheel pressed (or Alt / Option + left-drag, handy on a trackpad) = rotate, right-drag (or
  Ctrl / Shift + wheel) = pan.
- Measurements (M key): distances, diameters, radii, angles, centre distances, curvatures; dimensions kept on screen.
- Distance between 2 points (Shift+M): point A, point B, snapping to vertices, result in mm and cm.
- Calculations in every value box: “200 mm - 50 mm” then Enter gives 150 mm (mm, cm, m, °).
- Industry materials (72, standard designations) per part, with their look; mass of each part in the properties,
  Mass window (total and centre of gravity of the checked parts).
- Copy / paste (Ctrl+C / Ctrl+V: offset copy next to the original, history kept), Ctrl+A, multiple selection
  (Ctrl / Shift + click), deleting several parts; in the sketch, copy-paste with the relations.
- View image export (PNG, JPEG, up to 4K).
- Toolbar on click on a face or an edge (possible features next to the cursor), edge right-click menu (fillet,
  chamfer, measure), measure on hover in Measure mode, commands greyed out when they do not apply.
- AI assistant: Claude (Anthropic API), ChatGPT (OpenAI API), Ollama server or **custom AI** (your own server,
  “VLCAD ↔ local AI” protocol v1 revision 9: sign-in with user name, files, view capture, history, follow-ups during
  a reply, editing a sent message, server queue); keys and tokens in the
  system's secret store; the AI reads the model and builds (sketches, extrusions, revolves, fillets, shells,
  patterns, mirrors, sweeps, named dimensions, planes, axes, points, materials, measurements); one Ctrl+Z undoes a
  whole request.
- Primitives (box, cylinder), exploding a part into separate solids.

**Direct editing of imported parts** (without construction history)
- Change a length (stretch / shorten a wall; holes and cut-outs follow without distortion), including a shaft
  directly from its cylindrical face.
- Diameter of a hole / bore, moving a hole (through or blind).
- Radius of a fillet or of a rounded corner.
- Everything can be undone with Ctrl+Z.

**2D sketch → 3D**
- Lines, rectangles, circles, arcs, fillets and chamfers between two lines, grid and keyboard input.
- Editing lengths, angles, radii; display of all dimensions.
- **Relations**: horizontal, vertical, coincident, parallel, perpendicular, equal, tangent, concentric, fixed,
  midpoint, point on; **driving dimensions** (length, Ø, R, angle, distance) editable by double-click; remaining
  degrees of freedom shown, incompatible relations refused with the relation involved.
- Sketch on a plane, a reference plane or a face; extrusion (new part, add, cut) blind, through all, midplane, up to
  a plane or a planar face (with offset) or a curved face (extended), in 1 or 2 directions; revolve.
- Reference planes: offset from a plane or a face, through 3 points, midplane of two planes, perpendicular to an
  edge, inclined around an X / Y / Z axis of the origin (without a part) or an edge; in the tree, with sketch and
  section view on the plane (inclined parts: sketch on an inclined plane, then extrusion).
- Reference axes (edge, circle, cylinder or cone, 2 points, intersection of 2 planes) and points (vertex, clicked
  point, centre of a circle or face, midpoint of an edge, coordinates); plane perpendicular to an axis through a point.
- Standard holes at the centers of the sketch circles: simple (ISO 273 clearance or free Ø), tapped (tap drill,
  thread not modelled), counterbored for ISO 4762 screws (DIN 974-1), countersunk for ISO 10642 screws, M3 to M20,
  through or blind; values suggested from the standards and editable.
- Switching sketch ↔ 3D (F3), the sketch staying displayed in 3D in its place.

**Drawings and manufacturing**
- 2D projection of the parts (fast or exact, multithreaded) in 1, 3 or 6 views.
- Quotes: 19 materials and editable rates (CNC machining, 3D printing, laser / plasma cutting, sheet metal), margin,
  VAT, numbering, company logo and terms, PDF and CSV export, history.

## Planned features

Roadmap towards a complete parametric modeller (planned order):

1. ~~Sketch relations and driving dimensions~~: **available since alpha 0.16**; ~~symmetry~~ (**alpha 0.36**).
   Still to come: relations added automatically while drawing, dragging a constrained sketch with the mouse.
2. ~~Parametric history~~: **first level available since alpha 0.17** (editable feature tree). Still to come:
   sketches linked to faces (followed when the part changes).
3. **3D features**: ~~fillets and chamfers on edges~~ (**available since alpha 0.19**); ~~shell, linear and
   circular patterns, mirror~~ (**available since alpha 0.34**); ~~sweep, named dimensions~~ (**available since
   alpha 0.35**); ~~standard holes (tapping, counterbores, countersinks)~~ (**available since beta 0.2**);
   ~~modelled threads and tapped holes~~ (**available since beta 0.5**).

After the meeting of 3 December 2026 with Vincent (SolidWorks / CATIA demonstration), the detailed order is in
[docs/REUNION_2026-12-03.md](docs/REUNION_2026-12-03.md) (in French): shell, patterns, mirror, sweep, zebra stripes,
interference detection, then constrained assemblies.

4. **Complete drawings**: ~~title block, printable PDF to scale~~ (**available since beta 0.7**); ~~several sheets~~
   (**available since beta 0.10**); ~~manual dimensioning, section and detail views~~ (**available since beta
   0.11**); ~~angle and chamfer dimensions, tolerances, balloons, surface symbols, aligned projected and auxiliary
   views, stepped and half sections~~ (**available since beta 0.12**); ~~dimensions between parallel edges, oblique
   sections~~ (**available since beta 0.15**); ~~bill of materials sheet, edge-to-point dimensions~~ (**available since beta
   0.16**); ~~bill of materials~~ (**available since beta 0.4**, link to quotes still to come); ~~automatic
   dimensioning, hole callouts, ISO 6410 threads~~ (**available since beta 0.6**).
5. **Assemblies** with mates between parts: ~~coincident, distance, concentric~~ (**available since beta 0.2**);
   ~~parallel, angle, tangent, automatic repositioning~~ (**available since beta 0.3**); ~~subassembly tree kept in
   STEP import and export~~ (**available since beta 0.8**); ~~assemblies made of separate part files (.vlasm, .vlpart
   with their STEP, relative and absolute paths)~~ (**available since beta 0.9**); ~~drag and drop in the tree,
   indented BOM, Pack and Go~~ (**available since beta 0.10**); ~~mates on edges and vertices, limits, degrees of
   freedom, constrained dragging~~ (**available since beta 0.14**); ~~mate preview with flip, linear and circular
   component patterns~~ (**available since beta 0.15**); ~~parametric component patterns, gear and rack and pinion
   mates~~ (**available since beta 0.16**). Later: cam mate.
6. ~~Sheet metal (bends, flat pattern)~~ (**available since beta 0.12**: plate and flanges; **beta 0.13**: holes in the
   flat pattern, flange by clicking an edge, radius per bend and closed hems, flat pattern in drawings; **beta 0.14**:
   partial flanges, bend and corner reliefs; **beta 0.15**: flanges on a flange — U, C, Z and hat profiles;
   **beta 0.16**: K-factor by material, flange length to the virtual sharp). Later: flange on an arc of the outline,
   `.blend` import.

## Building from source

- **Linux**: `./build_linux.sh` (lists the packages to install), then `./package_linux.sh` for the AppImage.
- **Windows**: Visual Studio 2022, CMake and vcpkg (`VCPKG_ROOT`), then `build_windows.bat` and
  `package_windows.bat` (Inno Setup 6.3+ for the installer).
- **macOS**: Xcode, CMake, Ninja and vcpkg (`VCPKG_ROOT`), then `./build_macos.sh`; `./package_macos.sh` for a
  standalone application (one architecture). The universal application is assembled by the automatic release
  (Intel and Apple Silicon builds merged, `package_macos_universal.sh`).
- Details (in French): [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md), [docs/INSTALLATEUR.md](docs/INSTALLATEUR.md),
  [docs/APPIMAGE.md](docs/APPIMAGE.md). Publishing a version: [docs/PUBLIER.md](docs/PUBLIER.md).

C++20, Qt 6, Open CASCADE Technology. 41 automatic test suites (`ctest`).

**Translations**: texts are written in French in the source code (`vt("…")`); the catalogues
`src/resources/i18n/<language>.json` hold their translations. `python3 tools/i18n/i18n.py check` verifies that no
text is missing (also run by `ctest`); `python3 tools/i18n/i18n.py missing de` lists what remains to translate.
Corrections from native speakers are welcome.

## Contributing and forking

VLCAD is free software, and **it moves faster with you**. Report a bug with the file that shows it, fix a
translation, test on your system, suggest or build a feature: see **[CONTRIBUTING.md](CONTRIBUTING.md)**.
German, Spanish and Italian translations in particular need native-speaker review.

You may also **fork VLCAD** and adapt it to your needs, under the GPL (your version stays free software, under
another name: see [NOTICE.md](NOTICE.md)). If your changes can help others, a pull request is the best way to
share them.

## Authors

VLCAD is a software project by **Luigi Laplace** and **Vincent Belloy**.

- **Luigi Laplace** — design, development and maintenance.
- **Vincent Belloy** — modelling engineer (SolidWorks, ZWCAD): trade requirements, user feedback and steering the
  software towards professional use.

## Licence

© 2026 **Luigi Laplace** and **Vincent Belloy**. VLCAD is free software under the **GNU General Public License
version 3 or later** ([LICENSE](LICENSE)): use, study, modify and share it, including commercially, as long as
derived versions stay free software. The name and logo “VLCAD” are reserved, and contributions are made under a
contributor licence agreement: see [NOTICE.md](NOTICE.md) and [docs/CLA.md](docs/CLA.md).
Compiled versions are free of charge. Third-party libraries: [THIRD_PARTY.md](THIRD_PARTY.md).
