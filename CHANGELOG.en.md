# VLCAD — What's new (English)

The complete history, since the first version, is in French in [CHANGELOG.md](CHANGELOG.md). This file holds the
English release notes from alpha 0.33 onwards.

## beta 0.18 — 30 December 2026

### Files
- **Drag and drop**: one or more files dropped onto the window are opened, plugin formats included (Forza zips,
  `.blend`…). The manual already said so, wrongly.
- **File > Export with a plugin**: plugins can now add export formats. First one: **GLB** (glTF 2.0) for video games, with
  names, subassemblies, colours and shared identical parts.
- **Blender** plugin 1.1: also saves `.blend` files, for Blender 4.0 and later, without Blender installed.
- **STEP of meshes**: a part imported as a mesh (Forza, `.blend`, STL, OBJ, 3MF) is written to STEP as small flat faces,
  one per triangle, with its name and subassembly; as a solid if the mesh is closed. Above 20,000 triangles, choice of
  the level of detail, showing the number of faces and the file size.
- **Materials kept up to GLB and `.blend`**: a Forza model (plugin 1.1) opens with its materials, shown in the 3D view:
  clear-coated paint in the original colour, transparent windows, plastics, metals, leather, rubber… A colour given to a
  part replaces the tints ("Default colour" restores them), a material replaces everything.

### Materials
- **Glass and transparent plastics**: float, toughened, laminated, tinted, frosted and borosilicate glass, quartz, glass
  ceramic; clear, smoked or opal polycarbonate and PMMA, PETG, clear PVC, PS, SAN, clear resin… Transparent in the 3D view
  and in exports.

### Tree
- **Tools > Translate the tree** (plugin): parts and subassemblies renamed in one click to VLCAD's language, offline
  (`wingMirrorR_a` becomes "Right wing mirror").

### Fixes
- Exporting an imported mesh (STL, OBJ, 3MF, plugins) to STL failed; in an assembly, it was silently left out.
- Exporting an imported mesh to STEP gave an empty file or closed VLCAD.

## beta 0.17 — 30 December 2026

### Plugins
- **Tools > Plugins…**: catalogue of optional plugins downloaded from the VLCAD repository (install, update, remove). A
  plugin is a separate program that adds a file format; its checksum is verified.
- First plugin, **Forza**: car zips, `.carbin` and `.modelbin` files from the Forza games, assembled, in mm. Meshes
  without textures or tyres; encrypted archives are refused. Based on ForzaTech extraction tools by Doliman100.

## beta 0.16 — 27 December 2026

### Assemblies
- **Parametric component patterns**: the pattern is kept in the project (tree > "Component patterns") and its copies,
  in italics, **follow the original**: shape, history, material, colour and moves. Double-click the pattern to change
  the count, spacing, direction or patterned parts (copies added or removed). A deleted copy stays deleted;
  right-click: "Make the copies independent" or "Delete the pattern and its copies". Copies are fixed and not mated.
  Also in file assemblies (`.vlasm` version 3).
- **Gear mate**: rotations of two wheels linked by a ratio (suggested: ratio of the radii), opposite or same direction
  (belt, internal ring gear), from the current position.
- **Rack and pinion mate**: pinion rotation linked to rack travel (suggested pitch radius: the pinion's). "Mechanical"
  group of the Assembly tab; Drag, solving and degrees of freedom take them into account.
- AI assistant: `pattern_components` creates a parametric pattern and edits an existing one (`pattern`);
  `describe_document` lists the patterns.

### Sheet metal
- **K-factor by material**: table per material family (steels, stainless, aluminiums, copper alloys, titanium) or per
  specific material, three K-factors by R / t, editable ("Table…" button) and kept on the computer; the chosen factors
  are saved in the part.
- **Flange length**: straight after the bend (as before), or to the outer or inner virtual sharp (dimensions of a
  drawing without the radii). A flange too short for the chosen length is refused.

### Drawings
- **Bill of materials sheet** ("Bill of materials" button): the assembly table alone, at the top of the sheet, in
  several columns when it is long; rows that do not fit are reported. AI assistant: `create_drawing_sheet` with
  `bom_sheet`.
- **Edge – point dimension**: distance from a point to a straight edge, measured square to the edge. AI assistant:
  `add_drawing_dimension` with `"kind": "edge_point"`.

### Manual
- French and English PDF manual updated: parametric patterns, gear mate, K-factor by material, flange length, bill of
  materials sheet, edge – point dimension; 35 screenshots.

### Format
- Project format 15 as soon as one of these features is used.

### Not done yet
- Cam mate, flange on an arc of the outline, flange position (material inside / outside): to come.

## beta 0.15 — 23 December 2026

### User manual
- **Complete PDF manual** in French (`VLCAD-Notice-fr.pdf`) and English (`VLCAD-Manual-en.pdf`): installation,
  interface, 3D, files, sketches, parts, direct editing, measuring, sheet metal, assemblies, drawings, AI assistant,
  quotes, shortcuts and commands; 32 screenshots. Rebuilt with every release: the screenshots are taken automatically
  in the software (`vlcad --capture-notice=<folder>`), the PDF is laid out from `docs/notice/fr.md` and
  `docs/notice/en.md` (`tools/notice/make_notice.sh`) and attached to every release published on GitHub; the release's
  PDFs are also in `docs/notice/`.

### Sheet metal
- **Flanges on a flange**: "Next flanges" column in the sheet metal dialog; each flange can carry a chain of bends
  (angle, straight length, radius, direction): U or C return (same direction), Z step (opposite direction), hat
  profile… The part, the preview, the wall zones (holes carried over) and the flat pattern (one bend line per bend)
  take them into account. Project in format 14 as soon as they are used.

### Drawings
- **Dimension between edges**: distance between two parallel edges, measured square to them, at any angle; click
  anywhere on each edge (the hovered edge is highlighted). Non-parallel edges or edges seen end-on are refused.
- **Oblique section**: inclined section line, set by two clicks in a view; double-click: exact angle, side looked at.
  Hatching, thick chain line at the ends, arrows and letters as for the other sections.
- AI assistant: `add_drawing_dimension` accepts `"kind": "parallel"`, `add_drawing_view` a section `angle`.
- Project in format 14 as soon as they are used.

### Assemblies
- **Mate preview**: before being added, the mate shows the part where it will go; "Flip direction" turns it over when
  the other direction gives another position; OK or Cancel.
- **Component patterns**, linear or circular (Assembly tab > Pattern): copies of the chosen parts along a direction or
  about an axis (X, Y, Z, reference axis, picked edge or cylindrical face). The copies are independent parts
  ("Block (2)", "Block (3)"…) sharing the original's geometry; one undo step. AI assistant: `pattern_components` tool
  (custom AI: 39 tools declared).

### Fixes
- Tree: the bend count of a sheet metal part includes the flanges on a flange.
- Windows: file version number of `vlcad.exe` (left at 0.13.1 in 0.14).

## beta 0.14 — 23 December 2026

### Assemblies
- **Mates on edges and vertices**: coincident and distance between vertices (point on point, at a distance), vertex on
  a plane or on an axis, straight edge in a plane, aligned edges (same line), circular edge concentric with a bore or
  another edge; parallel and angle between edges. Click a face, an edge or a vertex on each part; an unsuitable pair
  is refused with the reason.
- **Limits**: a distance or an angle can vary freely between a minimum and a maximum (slide with a limited stroke,
  hinge with limited travel); double-click the mate > “… free between two limits”.
- **Degrees of freedom** in the tree: for each constrained part, “fully constrained”, “free in 1 translation(s) and
  1 rotation(s)”, fixed or group reference; **redundant** mates (removing nothing the others do not already remove)
  are flagged in blue.
- **Drag while respecting the mates** (Assembly tab > Drag): grab a part and drag; it only moves the way it is still
  free (slide, rotation about an axis), carries the linked parts along and stops at the limits; parts linked only to
  the fixed frame do not move. One undo step per drag.
- Solving: a mate that a plain translation satisfies no longer rotates the part.
- Project format 13 (`.vlasm` assembly version 2) as soon as one of these mates is used.

### Drawings by the AI assistant
- 7 tools: `describe_drawing`, `drawing_view_points` (snap points of a view), `create_drawing_sheet` (3 views,
  standard or forced paper size and scale, title block), `add_drawing_view` (aligned standard view, section, detail,
  flat pattern), `add_drawing_dimension` (horizontal, vertical, aligned, Ø, R, angle, chamfer dimensions, with ±,
  deviation, fit and limit tolerances), `add_drawing_annotation` (text, balloon, surface texture, geometric tolerance,
  datum, weld), `edit_drawing` (title block, paper size, scale, move, change, delete). Points are given by number or
  by 3D coordinates; an added view goes to a free place (a full sheet is reported); the drawing editor opens on the
  result; one Ctrl+Z undoes the request.
- Custom AI: 38 tools declared.

### Sheet metal
- **Flange on part of a side**: start and end setbacks (“Start setback” / “End setback” columns).
- **Bend reliefs** at the end of a set-back flange: rectangular or obround (round-ended) notch in the plate, automatic
  (t, R + t) or set width and depth.
- **Corner reliefs** where two flanges meet: round or square hole centred on the corner (2 (R + t) by default); the
  flanges start at the edge of the relief.
- Reliefs are removed from the plate before bending: identical in the 3D part and in the flat pattern (DXF, drawings).
  Project format 13 as soon as they are used.

## beta 0.13.1 — 23 December 2026

### macOS release
- GitHub's Apple Silicon Macs are saturated: the macOS arm64 job is never picked up and gets cancelled, so releases
  0.12 and 0.13 came out without a macOS disk image. The disk image is now made even when one architecture is
  missing: universal when both are there, otherwise `VLCAD-…-macos-x86_64.dmg` (Intel Macs, and Apple Silicon through
  Rosetta 2) or `…-macos-arm64.dmg`, with a warning. Assembly runs on an Intel Mac (less in demand).
- Automatic update on Macs: the universal image first, otherwise the one for the Mac's architecture, otherwise the
  Intel image on Apple Silicon; never an arm64 image on an Intel Mac.

## beta 0.13 — 22 December 2026

### Sheet metal
- **Holes and cuts in the flat pattern**: holes (hole wizard) and cuts made after the sheet metal are carried over to
  the exported flat pattern, whether they are in the plate or in a flange wall (unfolded in place). A through hole
  goes through every area it crosses; a blind hole or cut at least as deep as the thickness goes into the area closest
  to its sketch. Features that are not carried over (hole at an angle or straddling a bend, cut shallower than the
  sheet, fillets…) are named on export; a cut that splits the sheet in two is flagged.
- **Flange by clicking an edge**: right-click an edge of the plate in 3D > “Flange on this side of the sheet…”: the
  sheet metal dialog opens with that side checked.
- **Radius per bend** (“Radius” column; “sheet” = the sheet's radius); with R 0 and 180°: **closed hem**. Automatic
  K-factor computed bend by bend.
- **Flat pattern in drawings** (View > Flat pattern): flat outline, holes included, bend lines as thin chain lines
  with “UP 90° R2”, caption “FLAT PATTERN — THK. 2”, associative dimensions on its vertices, midpoints and holes.
- Flat pattern outline computed with 2D Boolean operations: aligned sides merged (plate edge and flange side), no more
  duplicate lines.

### Drawings
- **ISO 1101 geometric tolerances** (Annotation > Geometric tolerance): frame with the characteristic symbol (14:
  form, orientation, location, run-out), Ø for a cylindrical zone, Ⓜ / Ⓛ modifier, up to three datums (none for form
  tolerances), arrowed leader.
- **Datum features** (A, B…; next letter suggested): letter in a square linked to a filled triangle on the surface.
- **ISO 2553 weld symbols**: fillet, square (I), single-V, single-bevel, arrow side or other side (dashed
  identification line), size and length, “all around”, “field weld”.
- **Snap to the midpoint of straight edges** (square points) for dimensions and annotations.
- **Movable bill of materials** with the mouse; right-click on the sheet > “Put the bill of materials back on the
  title block”.
- Project format 12 as soon as one of these is used (otherwise 11 or lower, readable by beta 0.12).

## beta 0.12 — 22 December 2026

### Sheet metal (Sketch > Sheet metal, Features tab > Sheet metal)
- **Sheet metal from a sketch**: the closed outline (holes included) becomes a plate of constant thickness. A dialog
  shows the flat pattern and numbers the straight sides of the outline: clicking a side (or its box) adds a flange,
  with its angle (1 to 180°, 180° = hem), its straight length after the bend and its direction (up or down).
  Thickness, inside bend radius, K-factor (automatic per DIN 6935, or set), thickness on either side of the sketch
  plane. The bend starts at the edge of the plate: the plate keeps the sketch dimensions.
- **Flat pattern** live in the dialog (size, number of bends, K-factor used, flanges that overlap when unfolded are
  flagged) and **DXF export** (File > Export sheet metal flat pattern, or right-click on the part): flat outline on
  layer 0, a bend line in the middle of each bend on layer PLIAGE (chain line) with “UP 90° R2” / “DOWN 90° R2”. Flat
  length of a bend: angle × (R + K × t).
- “Sheet metal” feature in the tree: double-click to change thickness, radius, flanges; “Edit the sketch” to change the
  outline (flanges follow their sides); thickness and radius can be linked to named dimensions and set by the AI
  assistant. Project format 11.

### Drawings: annotations
- **Angle dimensions** (vertex, a point on each side, then the arc: the side where it is placed picks the angle or
  its supplement) and **chamfer dimensions** (“10 × 45°”, “2 × 30°”).
- **Tolerances** on all dimensions (double-click, or right-click > Text and tolerance): symmetric (“100 ±0.1”),
  stacked upper / lower deviations, fits (“Ø20 H7”, “40 h9”), limit dimensions (“100.1 / 99.95”).
- **Item balloons** (the bill of materials line number, kept up to date), ISO 1302 **surface texture symbols**
  (“Ra 1.6”, material removal required or not) and multi-line **free text**, moved with the mouse, edited with a
  double-click, Del to erase.

### Drawings: advanced views
- **Aligned projected views**: click a view, then beside it (above, below, left, right): the matching projected view,
  kept aligned with its source view. The views of the starting sheet are aligned; right-click > Break alignment, or
  Align with another view.
- **Auxiliary views**: both ends of an inclined edge clicked in a view give the view perpendicular to that edge
  (“VIEW C”, arrow and letter on the parent view).
- **Stepped sections** (cutting line with right-angled steps, clicked point by point, double-click or Enter to
  finish) and **half sections** (one click at the centre: half in section, half as an outside view, separated by the
  axis).
- Grouped toolbar (View, Section, Dimension, Annotation: each button keeps the last tool chosen); a new view goes to
  the least crowded spot when the sheet is full.

## beta 0.11 — 17 December 2026

### Editable drawings (File > Drawing, Drawing ribbon tab)
- **The drawing is now a document**, saved in the project (.vlcad, or the top .vlasm assembly; format 10): a drawing
  window with its sheets as tabs, each sheet with its format, scale, title block and, optionally, the bill of
  materials. A new sheet gets 3 views (front, top, left, first-angle) of the parts selected in the tree, otherwise of
  all parts, on the smallest format where they fit at 1:1.
- **Views follow the model**: they are recomputed when a part changes (in the background; views already computed
  are kept in memory); dragging a view moves it; double-click: direction, automatic dimensioning, hidden edges.
- **Manual dimensions**: horizontal, vertical, aligned (two points), diameter and radius (a circle), snapped to the
  vertices and circle centres of the parts (the point nearest the viewer), placed with a click, moved with the mouse,
  editable text (“<> H7”, “4 × <>”), Del to erase. **Associative**: attached to 3D points of the parts, they follow the
  part when it changes size or moves (point found at the same relative place in the part); a point that is gone (a
  deleted hole) leaves the dimension “dangling”, shown in red.
- **Section views** (ISO 128-40 / 128-50): horizontal or vertical cutting line clicked in a view, material on the
  viewer's side removed, section hatched at 45° (direction and spacing alternate between parts), chain cutting line
  with thick ends, arrows and letters on the parent view, “SECTION A-A” under the view; can be flipped.
- **Detail views**: circle clicked on a view (centre, then edge), enlarged 2:1 by default (adjustable), circle and
  letter on the parent view, “DETAIL B (2:1)”; dimensions in a detail give the true value.
- New views are placed in a free spot of the sheet. Ctrl+Z shared with the 3D. PDF export (one page per sheet, each at
  its own format) and DXF (sheets side by side at full size).

### Assemblies, finishing touches
- **Mates kept for a missing component**: instead of being dropped, they stay pending, are rewritten on save and come
  back when the component is found (“Look for…” in the tree).
- **Empty subassemblies**: right-click in the tree > “New empty subassembly…”; a subassembly no longer disappears with
  its last part (drag and drop, move out, delete); saved as a .vlasm without components.
- **2D drawing > Several sheets**: one sheet per subassembly (its parts, its bill of materials, number “-SE1”…)
  between the assembly drawing and the part sheets.

## beta 0.10 — 16 December 2026

### Assemblies, continued
- **Drag and drop in the parts tree**: a part, a selection or a subassembly dropped on a subassembly goes into it;
  dropped on a part, it joins that part's subassembly; dropped on empty space, it moves to the root. A subassembly
  cannot be placed inside itself. One Ctrl+Z undoes the move.
- **Bill of materials by subassembly** (Tools > Bill of materials, “By subassembly” box, ticked by default when there
  are subassemblies): indented BOM like SolidWorks, each subassembly (bold) followed by its contents, item numbers 1,
  2, 2.1, 2.2…, quantities per instance of the subassembly; two identical instances (“Roue (1)”, “Roue (2)”) make one
  “Roue” line, quantity 2. The part count is multiplied accordingly. CSV export and copy keep the hierarchical item
  numbers and indent the names.
- **A subassembly used twice = one .vlasm**: “Roue (1)” and “Roue (2)”, same parts at the same relative positions,
  are saved as Roue.vlasm, placed twice by the parent assembly (new `placement` of a subassembly component). A
  modified instance (part added, removed or moved) gets its own file, “Roue (2).vlasm”.
- **File > Pack and Go…**: copies the open assembly and all its files (parts, subassemblies, library parts outside
  the folder, STEP) into a chosen folder, with relative paths, to send or archive it. No existing file is
  overwritten; the open document stays linked to its original files; a missing component is not copied but its
  reference is kept (reported).

### Multi-sheet drawings
- **2D drawing > “Several sheets”**: sheet 1 = assembly drawing (view and BOM as before), then one sheet per BOM line:
  3 views of the part (dimensioned if dimensioning is ticked), automatic format and scale, title block with its name,
  drawing number “machine-2” (BOM item number), the part's material and mass, “Sheet 2/4”.
- **Multi-page PDF**, each page at its own format (assembly on A2, the screw on A4 at 2:1…).
- **DXF**: the sheets side by side in model space, at full size.

## beta 0.9 — 15 December 2026

### File assembly (Vincent's request: “the paths on the computer directly”)
- **Save as > File assembly (.vlasm)**: one part = one **.vlpart** file (feature tree included) with its **.step**
  next to it, one subassembly = one **.vlasm** file, the top assembly = a .vlasm that refers to its parts and
  subassemblies by path, as in SolidWorks. Instances of a part (the two screws) share a single file.
- **Paths**: relative to the assembly, plus the absolute path. On opening: relative, then absolute, then the same
  name in the assembly folder, then “Look for…” (one question per file, all its instances follow). A moved or copied
  project folder (USB stick, other PC) opens as is; a library part outside the folder keeps its path
  (“../library/Axle.vlpart”).
- **File not found**: kept in the assembly and in the tree (“Screw M6 (1) (not found)”, in red), written back
  unchanged on saving, never silently lost; right-click > **Look for…** puts it back in place.
- **Save (Ctrl+S)** only rewrites changed files (“0 file(s) written, 7 unchanged”). Part moved in the assembly: only
  the .vlasm changes. Part changed from the assembly: its file is rewritten and its other instances pick it up, each
  at its place; another assembly using it sees it on opening. Two instances changed differently: the second goes to
  “Shim (2).vlpart”, reported. File changed elsewhere since opening and then replaced: reported.
- **File > Insert a part or subassembly…**: reuses an existing .vlpart or .vlasm, linked to its file.
- **Open** accepts .vlasm and .vlpart; **Save as > VLCAD part (.vlpart)** for a single part. .vlcad projects stay as
  they are (everything in one file).
- Tooltip of parts and subassemblies: their file.

### Windows build fix (betas 0.7 and 0.8)
- The Windows installer of betas 0.7 and 0.8 was not published: the PDF test (`test_sheet`) asked for the Qt
  “offscreen” platform, missing next to the tests on Windows; Qt stopped on an error dialog and the build hung until
  it was cancelled (5 h). The plugin is now copied next to the tests, and any hung test fails after 10 minutes
  (Windows, Linux, macOS) instead of blocking the release.

## beta 0.8 — 15 December 2026

### Assembly tree (Vincent's request)
- **Subassemblies** in the parts tree, as many levels as needed: checkbox = visibility of all their parts (partial
  when some are hidden), F2 = rename, right-click = select its parts, isolate, group, **dissolve** (parts move up one
  level).
- Right-click a part (or a selection) > **Subassembly**: **Group into a subassembly…** (created in the parts' common
  subassembly), **Move into** an existing subassembly or the root, **Take out of the subassembly**. Everything undoes
  with Ctrl+Z.
- **STEP import**: the file's tree is kept (before: parts flattened, subassembly names lost). Instance name when there
  is one (SolidWorks “Screw-1”, CATIA “Part1.1”), otherwise the part name; two instances of the same subassembly are
  numbered “Wheel (1)”, “Wheel (2)”.
- **STEP export**: same tree, same names; instances of the same part (shared geometry) become a single STEP product
  placed several times, as in SolidWorks (before: a flat list of parts, each screw written separately). A part at the
  root is written at its position as a simple part.
- **.vlcad project**: subassemblies and part types saved (format 9 only when there are subassemblies; a file without
  them remains readable by earlier versions).
- AI assistant: each part's subassembly is part of the document description.
- Fix: with reference planes in the tree, clicking a part in the 3D view, “Select all” and selecting pasted parts
  targeted shifted tree items.

## beta 0.7 — 14 December 2026

### Printable drawing: title block and PDF
- **2D drawing**: two new destinations, “Save as PDF (drawing to print, to scale)” and “Save as DXF and PDF” (the PDF
  next to the DXF, same name).
- **ISO 5457 sheet**: A4 portrait or landscape, A3, A2, A1, A0; sheet edge, border 20 mm on the left and 10 mm
  elsewhere, centring marks.
- **ISO 5455 standard scale** (5:1, 2:1, 1:1, 1:2, 1:5, 1:10, 1:20, 1:50, 1:100; 10:1 on request). Automatic: the
  smallest size where the drawing fits at the largest scale, at least 1:1; otherwise the largest reduction that fits
  on A3, then on a larger size. Size and scale can be forced.
- **ISO 7200 title block** (180 × 30 mm, bottom right): title, drawing number, drawn by, company, material
  (prefilled when unique), scale, size, mass (bill of materials total when all masses are known), date (YYYY-MM-DD),
  sheet, first-angle projection symbol (ISO 5456-2). Title and number prefilled with the project name; author and
  company remembered.
- Bill of materials placed above the title block (ISO 7573), at its paper width.
- Dimensions keep their paper size whatever the scale: 3.5 mm text, 2.5 mm arrows, rows 10 mm then 7 mm from the
  drawing, once printed. Values remain the true dimensions.
- **Vector PDF** at the exact sheet size, to print at 100 %: outlines 0.5 mm, border 0.7 mm, thin lines 0.25 mm
  (dimensions, chain-line centre lines, dashed hidden edges, threads), filled arrows, embedded font.
- **DXF**: the sheet and title block surround the drawing at full size (border enlarged by 1 / scale), layers CADRE
  and CARTOUCHE. “Border and title block in the DXF” option.
- Lower projection dialog (two-column title block) for 768 px screens.

### AI assistant: protocol revision 9
- **Add** during a reply: the Send button becomes “Add”. The follow-up shows as pending above the input, then in the
  conversation where the model read it, with the rest of the reply below. A follow-up that was not read (turn
  stopped first) is marked.
- **Edit a sent message**: “edit” link next to each message. The text returns to the input (Esc cancels); on send,
  the server erases that message and everything after it, and VLCAD removes them from the display before the new
  reply.
- Shared server **queue**: “Waiting: 2 request(s) ahead of yours…”, “your request runs right after the current
  one”, “model change in progress on the server…”.
- Connection status with the user's name (“Connected (Luigi Laplace, model …)”).

## beta 0.6 — 14 December 2026

### Dimensioned drawings
- **2D drawing (DXF)**: new “Dimensioned drawing” option (checked by default, remembered). The drawing gets:
  - **overall dimensions**, each only once: in 3 or 6 views, width above the highest view of the front column,
    height to the right of the rightmost view of its row, depth to the left of the top view; a single view or each
    part side by side gets width and height, on the side free of neighbouring parts;
  - grouped **hole callouts**: “4 × M6”, “M8 × 1, 9 deep”, “2 × Ø9, counterbore Ø15 × 8”, “Ø6.6, countersink
    Ø13.44 × 90°”, in the first view where the holes are circles, preferably on the entry side; sizes taken from the
    history (hole wizard, threads), “Øx” otherwise; pattern copies keep the label of their hole;
  - **position dimensions** of the hole centres, baseline from the left and bottom edges of the view;
  - **centre lines**: crosses on holes seen end-on, axis of holes seen from the side (counterbore included);
  - **threads per ISO 6410** instead of the modelled helices: seen end-on, a thin three-quarter circle at the thread
    root; seen from the side, thin lines at the root and a thick thread end line (screw), dashed lines (internal
    thread); “M8” callout on an external thread. Cosmetic tapped holes are shown the same way.
- ISO 129 dimensions: 3.5 mm text, closed 15° arrows, extension lines 1 mm from the outline and 2 mm past the
  dimension line, outside arrows on short dimensions, vertical dimensions readable from the right; decimal comma when
  the system is set to French or German. Layers COTES (green), AXES (chain line, red), FILETAGE (blue).
- DXF: rotated and centred texts (codes 50 and 72), CENTER chain line type.

### Faster threads
- The crest of the tool (external thread) or its root (internal thread) lies on the cylindrical surface of the
  part: the boolean no longer has to compute the intersection helices. Cutting an M24 × 1.5 over 200 mm: 4.5 s
  instead of 7.4 s on 2 cores. The turns of the tool are built in parallel.
- Volume, mass and centre of gravity of threaded parts computed face by face on all cores (4 times faster); display
  meshing of a single part spread over the cores. The rest of OpenCASCADE's boolean is partly sequential.

### Fixes
- **Modelled internal threads of beta 0.5**: below D1, the tool narrowed the groove instead of widening it (sign
  error). The flanks were about 51° instead of 60°, and the groove was 0.64 P instead of 0.75 P wide at D1: a
  modelled screw of the same size would have interfered. A project saved by beta 0.5 is fixed when opened: parts
  with a modelled internal thread are recomputed, a message names them, and the project only needs to be saved.
  External threads on shafts were not affected.
- Fixed thread phase: a screw and an internal thread of the same size, started from the same plane in the same
  direction, fit exactly (checked point by point).
- Mesh faces (STL, OBJ, 3MF) are no longer taken for free-form surfaces when computing volumes.

## beta 0.5 — 14 December 2026

### Modelled external and internal threads
- **Features > Thread** (or right-click a cylindrical face > Modify the face > Thread this shaft / Tap this hole): a
  real helical thread, not a cosmetic mark. On a shaft, external thread; in an already drilled hole, internal thread.
- **Sizes**: ISO 262 (choices 1 and 2) from M1.6 to M30, coarse and fine pitches (M8 × 1.25 and M8 × 1, M10 × 1.5,
  × 1.25 and × 1, M12 × 1.75, × 1.5 and × 1.25…), plus M3 × 0.35, M4 × 0.5, M5 × 0.5 and M6 × 0.75 from ISO 261; or
  any diameter and pitch. The list only offers what suits the chosen cylinder: Ø 6.8 hole → M8, Ø 7 → M8 × 1;
  Ø 8 shaft → M8. The thread must keep at least half of its height (hole between D1 and d − 0.5 P, shaft between
  d − 0.5 P and d): an M7 in an M8 hole is refused, with the expected size.
- **ISO 68-1 basic profile** (60°, H = 0.866 P), without tolerance: a screw and an internal thread of the same size
  touch on the flanks, without clearance or interference. Internal thread: groove between D1 and D; external thread:
  groove between d and d3 (ISO 724), flat root at d3 instead of the rounded root R = P/6. The thread starts one pitch
  before the entry and stops cleanly at the thread length; “Full length” takes it out of a through hole. Starts at
  the open (or free) end, “Start from the other end” otherwise; **left-hand threads** available.
- **Hole wizard**: a tapped hole can be modelled (“Modelled thread” box), with the choice of the **standard pitch**
  of the size (the drill follows: usual tap drill for the coarse pitch, d − P for a fine pitch) and left-hand
  threads. Patterns of modelled tapped holes work.
- The feature can be edited in the tree (size, pitch, length, hand).
- AI assistant: new `create_thread` tool; 31 tools declared to the custom AI.
- Projects: format 8 as soon as a thread is modelled (refused by earlier versions, which would lose it), unchanged
  otherwise.

### Volumes and masses
- The volume, mass, area and centre of gravity of a part with free-form surfaces (threads, B-splines) are now
  computed by adaptive integration: OpenCASCADE's fast computation was several % off on a thread (−3 % on an
  M3 × 50 rod). Properties, measurement, bill of materials, quotes and interferences benefit from it; parts with
  planar, cylindrical, conical, spherical, toroidal, revolved or extruded faces keep the fast computation, exact for
  them.

### Fixes
- Merging coplanar faces after a boolean (cosmetic) is skipped on parts with free-form surfaces: OpenCASCADE 7.6
  never finished with a through tapped hole.

## beta 0.4 — 14 December 2026

### Bill of materials
- **Tools > Bill of materials** (Assembly and Drawing tabs): one line per part, identical parts grouped with their
  quantity. Two parts are identical when they have the same geometry (volume, area and principal moments of inertia)
  and the same material, whatever their position and orientation.
- Columns: item, description, quantity, material, unit and total mass (kg), overall size (minimal oriented box, sides
  from largest to smallest). Total number of parts and total mass; lines without a material are flagged. Options:
  group or not, count hidden parts or not; double-click a line to select the part.
- **CSV export** (UTF-8, opened directly by Excel: “;” separator and decimal comma when the system is set to French
  or German, “,” and decimal point otherwise) and **Copy** (paste into a spreadsheet).
- **2D drawing (DXF)**: “Bill of materials below the drawing” option (checked by default, remembered): table with
  item, quantity, description, material, unit mass, 3.5 mm text, 7 mm rows, NOMENCLATURE layer, aligned on the right
  edge of the drawing and 10 mm below it; as ISO 7573 above a title block, heading at the bottom and items upwards.
  Accented letters are written as Unicode codes (\U+00E9) understood by AutoCAD, ZWCAD and LibreCAD.
- AI assistant: new `bill_of_materials` tool (read-only); 30 tools declared to the custom AI.

### Interface
- The Home and Features tabs now fit on a 1366 px wide screen in all 5 languages: Save as and the STEP / STL exports
  as icons, Undo / Redo, Axis, Point, Move, Explode and Delete as small buttons (they used to be cut off on the right).

## beta 0.3 — 13 December 2026

### Assembly mates, second level
- **Parallel**: two planar faces, two axes (cylindrical or conical faces), or an axis parallel to a planar face.
- **Angle**: angle between the normals of two planar faces, or between two axes, from 0 to 180° (the current angle
  is suggested; editable by double-clicking in the tree).
- **Tangent**: cylinder resting on a planar face (on the outer side of the face, or on the other side with “Flip”),
  or two cylinders tangent externally (center distance = sum of the radii) or internally (difference of the radii).
- **Automatic repositioning** (Assembly tab, on by default, remembered): after a mated part is modified (dimension,
  feature, sketch, named dimensions, direct editing, AI assistant) or moved, the mates are solved again, in the same
  undo step (a single Ctrl+Z). A moved part keeps the motion its mates allow and returns on the others. The
  reference faces are updated after each repositioning so that later modifications still find them.
- The solver gets out of starting positions where the directions are identical or opposite while another angle is
  aimed at (for example a 90° angle between two faces that start parallel).

### Projects
- Format 7 if the project uses parallel, angle or tangent mates (beta 0.2 refuses it and asks for the update);
  otherwise the format stays the same as in beta 0.2.

## beta 0.2 — 9 December 2026

### Standard holes
- **Sketch > Standard hole at the circle centers** (Sketch ribbon > To 3D, and Features > Holes and edges): sketch on
  the face to drill, one circle per hole (its center gives the position and can be dimensioned from the edges), then
  “Hole”. Outside a sketch, with a face selected, the command opens the sketch on that face.
- Four types, sizes M3 to M20 (M3, M4, M5, M6, M8, M10, M12, M14, M16, M20), standard values suggested and always
  editable:
  - **simple hole**: ISO 273 clearance, fine or medium series, or free Ø;
  - **tapped**: usual tap drill (≈ d − pitch, ISO 2306: M6 → Ø 5, M8 → Ø 6.8, M10 → Ø 8.5), blind 2·d with a thread
    length of 1.5·d; the thread is not modelled (stated in the feature name);
  - **counterbored for socket head cap screws (ISO 4762)**: ISO 273 clearance, DIN 974-1 row 1 counterbore Ø
    (M6 → Ø 11, M8 → Ø 15, M10 → Ø 18), depth = maximum head height k (= d): flush head;
  - **countersunk for socket countersunk screws (ISO 10642)**: ISO 273 clearance, 90° countersink at the theoretical
    maximum head Ø (M6 → Ø 13.44, M8 → Ø 17.92, M10 → Ø 22.4): flush head.
- Through (through all) or blind (118° drill point, or flat bottom), reversible drilling direction. “Hole” feature in
  the tree: double-click to change the type or the dimensions, editable sketch (add, move or dimension circles);
  diameter and depth can be linked to named dimensions; a hole can be patterned (linear, circular, mirror) like an
  extrusion.

### Assembly mates
- New **Assembly** tab (and Tools > Assembly): **Coincident** (two planar faces against each other), **Distance**
  (two parallel planar faces at a given distance), **Concentric** (two cylindrical or conical faces on the same
  axis). Click the face of the part that stays in place, then the face of the part to position: the part moves at
  once (translation and rotation), as little as possible.
- **Fixed part** (Assembly tab, or right-click on the part): mates do not move it; without a fixed part, the first
  part of each group stays in place.
- “Mates” group in the tree: status of each mate (satisfied; remaining gap; face not found after a part was
  modified), double-click to change the distance or to flip (aligned faces instead of facing each other), deletion,
  **Solve** to reposition the parts. Conflicting mates are refused with their name and the remaining gap.
- Moving a part that has a history creates a **Move** feature, which can now hold a rotation (shown in the tree);
  everything can be undone with Ctrl+Z. A part moved by hand keeps its mates (their faces follow it).
- Limits of this first level: no angle, tangent or parallel mate yet; mates are solved when they are created or
  edited, or when “Solve” is clicked (not automatically after a part is modified).

### AI assistant
- `describe_document` lists the fixed parts and the assembly mates with their status; `move_part` keeps the mates of
  the moved part. Still 29 tools declared to the custom AI.

### Projects
- Format 6 (holes, assembly mates, fixed parts, moves with a rotation): beta 0.1 refuses these projects and asks for
  the update. Projects that do not use these features keep their previous format.

### Interface
- Sketch ribbon: Revolve, Sweep and Hole as small buttons and a slightly narrower input box: the tab now fits on a
  1366 px wide screen in all 5 languages (the Quit button used to be cut off). In German, “Extrude” reads
  “Extrusion” in the ribbon, like Rotation and Austragung.

## beta 0.1 — 8 December 2026

### Moving to beta
- After 36 alpha versions, VLCAD moves to **beta**: constrained sketches, parametric history, 3D features (extrusion,
  revolve, sweep, fillets, shell, patterns, mirror), named dimensions, drawings, quotes, surface analysis and the AI
  assistant make a set usable for real work. Always check the dimensions, drawings and quotes it produces.
- Numbering: beta 0.1 = version 0.1.0 (tag `v0.1.0`); published files are named `VLCAD-Setup-beta-0.1.exe`,
  `VLCAD-beta-0.1-x86_64.AppImage`… The update window shows "beta 0.1", and installed alpha versions do offer this
  update (0.1.0 is newer than 0.0.36).

### Interferences
- **Tools > Interference detection** (Evaluate > Assembly): common volume of each pair of visible parts, in mm³,
  largest first. Common volumes shown in red, parts made transparent; clicking a row zooms to the area. Parts that
  touch without overlapping are listed separately (normal contact); mesh parts (STL, OBJ…) are reported as not
  checkable.
- The result disappears as soon as the parts change (undo, recompute, move): "Recompute" checks again.
- AI assistant: `check_interferences` tool (read-only), 29 tools declared to the custom AI.

### Publishing
- macOS: building the disk image (.dmg) retries up to 3 times when `hdiutil` fails transiently on the build machines.

## alpha 0.36 — 8 December 2026

### Sketch symmetry
- **"Symmetric" relation** (Sketch > Relations, ribbon): select two lines, two circles or two arcs, then the axis line
  last. Lines: ends paired to the nearest; circles: symmetric centres and equal radii; arcs: symmetric ends (reversed
  direction) and equal radii. A single line or arc with the axis: its ends become symmetric. The axis itself may move
  with the sketch.
- **Sketch > Mirror selected entities** (ribbon, "Modify" group): mirror copy of the entities about the last selected
  line, **linked** to the original (changing the original moves the copy). Points lying on the axis stay on it;
  entities on the axis are not copied; polylines are copied without a link. Drawing one half and mirroring it gives a
  closed profile.
- **Construction geometry** (Sketch > Construction geometry, ribbon): lines, circles and arcs drawn dash-dot, outside
  profiles and sweep paths; they serve as axes or references. The axis of a mirror becomes one automatically.
- **Revolve**: with nothing selected, the sketch's only construction line is the axis; an open half profile whose two
  ends lie on the axis is closed along the axis (as in SolidWorks).
- **Change**: entities on the DXF layer "AXE" are now construction geometry; they are no longer part of profiles
  (before, only sweep paths ignored them).

### Surface analysis
- **Zebra stripes** (Evaluate > Surfaces, or View > Surface analysis): reflections of stripes on the faces, computed by
  the graphics card. Stripes continuous from one face to the next: tangent blend; broken stripes: sharp edge. The
  section view is respected.
- **Curvature map**: colour by the smallest local radius, from blue (flat, R ≥ 1000 mm) to red (R ≤ 1 mm), logarithmic
  scale at the bottom right. Mesh faces (STL, OBJ…) stay grey (curvature unknown). Follows the exploded view and the
  section view; selection and measurements stay on the part.

### Projects
- The "Symmetric" relation is saved with its axis. An alpha 0.35 opens these projects ignoring this relation (geometry
  intact); the format does not change.

## alpha 0.35 — 8 December 2026

### Sweep
- **Sketch > Sweep** (or the ribbon, "To 3D" group): a closed profile follows a path, in **two sketches**.
  1. Draw the **path**: lines and arcs end to end (open or closed), or a circle; then "Sweep".
  2. VLCAD opens a sketch **perpendicular to the start of the path** (origin = first point): draw the closed
     profile (an inner contour makes a hollow tube), then "Sweep"; new part, add or cut.
- Bent tubes, handrails, seals, circular grooves ("Swept cut"). Sharp corners of the path get a mitre joint.
- Clear refusals: path in several pieces, profile wider than the smallest arc of the path (the radius is given),
  open profile. Leaving the sketch abandons the sweep in progress.
- In the tree, the feature has two children, **Profile** and **Path**: double-click (or right-click > Edit profile
  / Edit path) to change them; the part is recomputed. Patterns and mirrors also copy a sweep.

### Named dimensions
- **Tools > Named dimensions** (ribbon, "Parameters" group): Name / Expression / Value / Used by table. A dimension
  can use others ("width = thickness * 12"); value computed live, loops and unknown names reported (OK disabled).
- **Type a name in a value box** ("thickness * 2"): box, cylinder, extrusion distance, revolution angle, fillet,
  chamfer, move, shell, pattern spacing, count and angle. The feature stays linked ("= thickness * 2" in the tree,
  tooltip on the box); typing a number removes the link.
- **Right-click a feature > Link to named dimensions**: also links the dimensions of its sketches (profile and path
  of a sweep included).
- Changing a dimension recomputes every linked part at once; if one part fails, nothing changes and the reason is
  given. Ctrl+Z undoes dimensions and parts together.

### AI assistant
- 2 tools: `create_sweep` (path in a plane, profile perpendicular to its start) and `set_named_dimensions`;
  `edit_feature` accepts a text value that uses named dimensions and links the parameter. `describe_document`
  lists named dimensions and links.
- Custom AI: 28 tools declared to the server.

### Projects
- Format 5 when the project contains a sweep, named dimensions or linked parameters: earlier versions refuse the
  file with a clear message. Other projects keep the previous format.

## alpha 0.34 — 8 December 2026

### Shell
- **Features > Shell** (or the Tools menu): click the faces to remove (openings), highlighted in orange; wall
  thickness (the last one is offered again); material inward (outer dimensions kept) or outward (inner dimensions
  kept). No face removed: closed hollow part.
- Feature of the tree: double-click to change the thickness or the faces (the part before the shell is shown while
  you pick). The removed faces are found again when the part changes upstream (wider box…).
- Imported part without history: the shell is applied directly (Ctrl+Z to undo).
- Known limitation: opening the top of a plate that carries a boss fails (OpenCASCADE); the message suggests opening
  the bottom or shelling before adding the bosses.

### Linear and circular patterns
- They repeat **features** of the tree, like SolidWorks: extrusion, cut (hole), revolve, box, cylinder, or another
  pattern or mirror. The feature selected in the tree is ticked in advance.
- **Linear**: direction (X, Y, Z axis, reference axis, or an edge clicked in the view), spacing, count (original
  included), “Reverse”; optional **second direction** (grid of holes).
- **Circular**: axis (origin axis, reference axis, straight or circular edge, cylindrical face), count, angle spread
  evenly (360°: full turn) or angle between two copies.
- **Live preview** in the view while you adjust; warning when copies fall outside the part (direction to reverse,
  spacing too large) or form separate bodies.
- Changing the original (hole diameter, depth…) updates all the copies. Deleting the original removes it from the
  patterns; a pattern that no longer repeats anything is deleted too, after confirmation.

### Mirror
- **Selected features**, or **the whole part**: draw one half, then mirror it (a single part when both halves
  touch).
- Plane: Front, Top, Right, reference plane, or a plane / flat face clicked in the view. Live preview.
- Imported part: mirroring the whole part is applied directly.

### AI assistant
- 4 tools: `shell`, `linear_pattern`, `circular_pattern`, `mirror` (features given by their history number);
  `edit_feature` also changes a shell thickness and a pattern's spacing, count and angle. A pattern whose copies all
  fall outside the part is refused (the AI fixes the direction).
- Custom AI: 26 tools declared to the server.

### Projects
- Format 4 when a part uses a shell, a pattern or a mirror: earlier versions of VLCAD refuse the file with a clear
  message. Other projects keep the previous format.
- Each feature gets a stable identifier (older projects: assigned when opened).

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
