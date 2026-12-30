---
title: User manual
subtitle: Mechanical CAD / drafting — Windows, Linux, macOS
lang: en
---

# Welcome to VLCAD

VLCAD is mechanical design (CAD) and technical drawing software for Windows, Linux and macOS, written by Luigi
Laplace and Vincent Belloy and released under the free GNU GPL v3 licence. It lets you:

- **open** STEP, STL, OBJ or 3MF parts and assemblies, measure them and edit them directly;
- **design** parts from dimensioned sketches: extrusions, revolves, sweeps, standard holes, threads, fillets, shells,
  patterns, sheet metal;
- **assemble** parts with mates (coincident, concentric, distance…);
- **draw** dimensioned and toleranced drawings, printed as PDF to scale or exported as DXF;
- **quote** a manufacturing job (machining, 3D printing, cutting, sheet metal);
- **ask** an artificial intelligence assistant for a part or a drawing in plain English.

This manual follows the version shown on the cover; it is rebuilt with every release, with screenshots taken
automatically in the software. What is new in each version is listed in `CHANGELOG.en.md` and in the update window.

> VLCAD is a beta: it is usable for real work but still under active development. Always check the dimensions,
> drawings and quotes it produces before manufacturing.

**Conventions.** Commands are written like this: **Sketch > Sheet metal…** (menu, then command), keys like this:
<kbd>Ctrl</kbd>+<kbd>Z</kbd>. Units are millimetres and degrees. On a Mac, <kbd>Ctrl</kbd> is <kbd>⌘</kbd> and
<kbd>Alt</kbd> is <kbd>Option</kbd>.

# Installation and updates

## Installing VLCAD

Releases are downloaded from **vlcad.crea-dictive.fr** and from the GitHub releases
(github.com/Luigi084/VLCAD/releases).

| System | File | Installation |
|---|---|---|
| Windows 10 / 11, 64-bit | `VLCAD-Setup-….exe` | Double-click, choose the folder and the language, done. |
| Linux 64-bit | `VLCAD-…-x86_64.AppImage` | Make the file executable (right-click > Properties, or `chmod +x`), then double-click. |
| macOS 14.4 or later | `VLCAD-…-macos-universal.dmg` | Open the disk image, drag VLCAD onto the Applications folder. |

**Windows** may show "Windows protected your PC" (the installer is not signed): click "More info" then "Run anyway".

**macOS** refuses to open an application not signed by an Apple developer account the first time: open
**System Settings > Privacy & Security**, scroll down to the message about VLCAD and click "Open Anyway" (once only).
A release that only has `…-macos-x86_64.dmg` also runs on Apple Silicon Macs through Rosetta 2.

## Updates

Each time it starts, VLCAD checks whether a newer version has been published. A window then shows what is new and
offers to install it in one click, or to skip that version. **Help > Check for updates…** checks by hand; **Help >
Check for updates at startup** turns the check on or off. An update keeps your settings, rates and saved quotes.

## Language

The interface is available in English, French, German, Spanish and Italian. On Windows the language is chosen during
installation; on Linux and macOS VLCAD follows the system language. Change it at any time with **Help > Language**;
VLCAD then offers to restart.

# Getting to know the interface

![The VLCAD window at startup.](image:fenetre)

The window is made of:

- **the menu bar** (File, Create, Edit, Sketch, Selection, Tools, Quotes, View, Help), which holds every command;
- **the ribbon**, just below: the most useful commands, sorted into tabs by trade;
- **the Parts panel** on the left: the tree of parts, their construction features, subassemblies and assembly mates;
- **the 3D view** in the centre (or the sketch being drawn);
- **the Properties panel** on the right: size, volume, centre of gravity, material and mass of the selected part;
- **the Commands panel** at the bottom: a log of what VLCAD does and a command line (type `aide` for the list of
  text commands);
- **the status bar**: help for the current command and the number of computing threads.

Panels can be moved, detached and closed as in any application; the **View** menu shows them again.

## The ribbon

Each tab groups one trade. The **Sketch** tab appears by itself while a sketch is being drawn.

![Home tab: files, 3D / sketch mode, views, display, undo.](image:ruban-accueil)

![Sketch tab: drawing tools, edits, relations, input, going to 3D.](image:ruban-esquisse)

![Features tab: primitives, references, holes, fillets, shell, patterns, sheet metal, named dimensions, AI assistant.](image:ruban-fonctions)

![Direct editing tab: change an imported part that has no history.](image:ruban-edition-directe)

![Evaluate tab: measurements, mass, section, interferences, surface analysis.](image:ruban-evaluer)

![Assembly tab: mates, solving, drag, fixed part, component patterns, checks.](image:ruban-assemblage)

![Drawing tab: editable drawing, projection, 2D drawing, bill of materials.](image:ruban-mise-en-plan)

![Quote tab: costing, rates, saved quotes.](image:ruban-devis)

A greyed-out command does not apply to the current selection (for example "Hole Ø" with no cylindrical face
selected). Hovering over a button shows a tooltip.

## Undo, redo

Every change is undone with <kbd>Ctrl</kbd>+<kbd>Z</kbd> (**Edit > Undo**) and redone with <kbd>Ctrl</kbd>+<kbd>Y</kbd>
(<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Z</kbd> on Linux and macOS). In a sketch, undo works on the sketch; in a
drawing, on the drawing. A request to the AI assistant is undone with a single <kbd>Ctrl</kbd>+<kbd>Z</kbd>, even if it
created several parts.

## Theme

VLCAD has a dark theme (the default) and a light theme: type `theme clair` (light) or `theme sombre` (dark) in the
command line. The 3D view background is set with **View > View background…**.

# Moving around the 3D view

## Mouse and keyboard

| Action | Mouse | Alternative |
|---|---|---|
| Zoom | Wheel | |
| Rotate | Drag with the wheel pressed | <kbd>Alt</kbd> + left-drag (handy on a trackpad) |
| Pan | Right-drag | <kbd>Ctrl</kbd> or <kbd>Shift</kbd> + wheel pressed |
| Select | Left click | <kbd>Ctrl</kbd> or <kbd>Shift</kbd> + click: several parts |
| Element menu | Right-click a face, an edge or a part | |

| Key | Effect |
|---|---|
| <kbd>F</kbd> | Fit the view |
| <kbd>Space</kbd> | Choose the orientation: 6 views, isometric, normal to the selected face |
| <kbd>F3</kbd> | Switch between 3D and the current sketch |
| <kbd>F4</kbd> | Exploded view (animated) |
| <kbd>G</kbd> | Move the selected part with the mouse |
| <kbd>M</kbd> | Measure mode |
| <kbd>Shift</kbd>+<kbd>M</kbd> | Distance between 2 points |

The Isometric, Front, Top and Right buttons of the Home tab give the standard views. The Front / Back, Top / Bottom,
Left / Right planes and the origin are shown dotted (**View > Planes and origin**); the X / Y / Z triad in the bottom
left corner shows the orientation.

## Selecting elements

The **Selection** menu sets what a click selects: **Whole parts** (the default), **Select faces**, **Measure**
(vertices, edges, faces) or **Distance between 2 points**. Clicking a face or an edge brings up a small toolbar next to
the cursor with the commands that apply (sketch, length, fillet, chamfer, section, measure…); it fades out when the
mouse moves away.

**Right-clicking** a face offers measurements, "look at the face", a sketch on the face, its outline as DXF and direct
editing; on a part, its properties, hide, isolate, explode or delete.

## Display styles

**View > Display style** (**Style** button of the ribbon): shaded with edges, shaded, hidden lines removed, hidden
lines dashed, wireframe. **View > Perspective** switches between parallel projection and perspective.

## Section view

**View > Section view…** cuts every visible part with a plane (Front, Back, Top, Bottom, Left, Right, or parallel to a
planar face by right-clicking that face). The slider moves the plane; "Flip the cut side" keeps the other half; the
cut material is filled in blue. **Section properties…** gives, per part and in total, the cut area (mm²), its centre
of gravity and its second moments of area. **Close** returns to the full view.

![Section view through the front plane.](image:coupe)

## Surface analysis

**View > Surface analysis** (Evaluate tab, Surfaces group): **zebra stripes** show how surfaces blend (continuous
stripes: tangent blend; broken stripes: sharp edge); the **curvature map** colours each area by its smallest local
radius, from R ≥ 1000 mm to R ≤ 1 mm.

# Files

## Opening and importing

**File > Open…** (<kbd>Ctrl</kbd>+<kbd>O</kbd>) reads:

- VLCAD projects `.vlcad`, assemblies `.vlasm` and parts `.vlpart`;
- **STEP** (`.step`, `.stp`): an assembly is split into named parts, with its subassembly tree and positions;
- **STL**, **OBJ** (one part per object) and **3MF** (one part per plate object, Bambu Studio, OrcaSlicer and
  PrusaSlicer files included).

A file can also be dropped onto the window. When a file with several objects is opened, each object gets a colour;
identical objects (screws, bearings) share the same one. Right-click > **Colour…** changes the colour of a part, and
optionally that of all identical objects.

## Saving

**File > Save** (<kbd>Ctrl</kbd>+<kbd>S</kbd>) writes a `.vlcad` project: parts, positions, colours, materials,
construction history, sketch, mates, drawing. The format is open and documented (`docs/FORMAT_VLCAD.md`). A project
written by a newer version that uses a new feature is refused by an older version, which would lose it.

## File assemblies

As in SolidWorks, an assembly can be saved as separate files: one `.vlpart` per part (with its `.step`) and one
`.vlasm` per subassembly. Paths are kept both relative and absolute; a file that cannot be found stays in the tree and
can be looked for (right-click > **Look for…**). Only changed files are rewritten. **File > Insert a part or
subassembly…** adds an existing file; **File > Pack and Go…** copies the assembly and all its files into a folder (to
send or archive it).

In the tree, parts are grouped into a subassembly (right-click > Group into a subassembly…), moved by drag and drop,
renamed with <kbd>F2</kbd> and hidden with their check box.

## Exporting

- **Export to STEP…**: named parts, with the tree and the instances of identical parts;
- **Export to STL…**: a mesh for 3D printing;
- **Export with a plugin**: formats added by plugins (**Tools > Plugins…**), such as GLB for video games;
- **Export the view image…**: PNG or JPEG, up to 4K;
- **Export the outline of the selected face (DXF)…**: for laser or plasma cutting;
- **Export sheet metal flat pattern (DXF)…**: see the Sheet metal chapter;
- **Export the parts as a 2D drawing…** and **Drawing…**: see the Drawings chapter.

# Sketches

A sketch is a 2D drawing placed on a plane. It is the profile of extrusions, revolves, sweeps, holes and sheet metal.
Its dimensions and relations make it parametric: changing a dimension redraws the sketch and the part made from it.

## Starting a sketch

- **Sketch > New sketch — Top / Bottom plane**, **Front / Back** or **Left / Right**;
- **Sketch > New sketch…** then click a plane, a reference plane or a planar face;
- **New sketch on the selected face**, or **Sketch from the outline of the selected face** (the outline becomes a
  reference you can snap to);
- **Sketch from the 3D parts (projection)**: the edges of the parts projected onto the plane.

The Sketch tab opens and the view switches to 2D. <kbd>F3</kbd> switches between the sketch and 3D, where the sketch
stays displayed in place.

![Sketch of a base plate: outline, bore, 4 holes, dimensions and relations.](image:esquisse)

## Drawing

| Tool | Key | Use |
|---|---|---|
| Selection | <kbd>S</kbd> | Select entities (<kbd>Ctrl</kbd>+click: several), move them |
| Line | <kbd>L</kbd> | Click at the start, click at each vertex; double-click or <kbd>Esc</kbd> to finish |
| Rectangle | <kbd>R</kbd> | Two opposite corners |
| Circle | <kbd>C</kbd> | Centre then radius |
| Arc | <kbd>A</kbd> | Centre, start, end |
| Fillet | <kbd>F</kbd> | Click the corner between two lines; radius typed in the input box + <kbd>Enter</kbd> |
| Chamfer | <kbd>H</kbd> | Click the corner; distance typed in the input box |

Points snap to end points, midpoints, centres and the grid (**Grid** box and its step). The **input box** of the
ribbon takes exact values while drawing: `x;y` (absolute point), `length;angle` for a line, `width;height` for a
rectangle, `radius` for a circle, then <kbd>Enter</kbd>.

The **Dimensions** box shows every length, diameter, radius and angle. **Edit** (<kbd>E</kbd>) changes the length,
angle or radius of the selected entity, or the angle between two lines. **Mirror** copies the selected entities about
the last selected line (linked copy). **Construction** turns entities into construction geometry (chain line: axes,
references, not part of profiles). **Explode** breaks polylines into lines and arcs.

## Relations and driving dimensions

The buttons of the **Relations** group put a relation on the selection: horizontal, vertical, coincident, parallel,
perpendicular, equal, tangent, concentric, fixed, midpoint, point on, symmetric. **Dimension** (<kbd>D</kbd>) adds a
driving dimension suited to the selection: length of a line, Ø of a circle, R of an arc, angle between two lines,
distance between two points or from a point to a line. Double-clicking a dimension changes it and the sketch is
redrawn.

Relations are marked with small green labels (H, V…), dimensions with values boxed in blue. An impossible relation is
refused, naming the conflicting constraint. The number of remaining degrees of freedom is shown: at zero, the sketch is
fully defined.

A dimension can be linked to a **named dimension** (for example `width = thickness * 12`, see below).

## Importing, exporting

**Import a DXF into the sketch…** and **Import an SVG…** (logos, cut-outs: curves become segments and arcs);
**Export the sketch to DXF…**.

## Going to 3D

The **To 3D** group finishes the sketch: **Extrude** (<kbd>Ctrl</kbd>+<kbd>Enter</kbd>), **Revolve** (about the
selected line), **Sweep**, **Hole**, or **Sketch > Sheet metal…**. **Quit** leaves the sketch.

# Building parts

Every operation becomes a **feature** in the part's tree. Double-clicking a feature reopens its dialog or its sketch;
the part is rebuilt with everything that follows. Right-click > Delete removes a feature.

![A built part: the extrusion feature in the tree, the properties on the right.](image:piece)

## Extrusion

![Extrusion dialog.](image:extrusion)

- **Operation**: new part, add to the target part, or remove material.
- **End condition**: blind (distance), through all, mid-plane (symmetric), up to a plane or a planar face (with an
  offset), up to a curved face (cylinder, cone, sphere… extended if needed).
- **Reverse direction**, and **Direction 2** on the other side of the sketch plane.

Every value box accepts calculations (`200 mm - 50 mm`, `2 * 15`, units mm, cm, m, °) and named dimensions.

## Revolve and sweep

A **revolve** turns the profile about a line selected in the sketch; a half profile drawn against the axis is closed
automatically. A **sweep** makes a closed profile follow a path drawn in a first sketch (lines and arcs end to end, or
a circle): the profile sketch opens perpendicular to the start of the path. Bent tubes, handrails, circular grooves.

## Standard holes

In a sketch, draw one circle per hole (only its centre matters), then **Hole**.

![Hole wizard.](image:percage)

Types: simple (ISO 273 fine or medium clearance, or free Ø), tapped (tap drill), counterbored for ISO 4762 screws
(DIN 974-1), countersunk for ISO 10642 screws, from M3 to M20; through or blind. The proposed values follow the
standards and can be changed.

## Modelled threads and tapped holes

**Features > Thread**, or right-click a cylindrical face: a real helical thread is built on a shaft (external thread)
or in a hole (internal thread).

![Thread dialog.](image:filetage)

ISO 261 / 262 sizes from M1.6 to M30 with coarse and fine pitches, or any diameter and pitch; threaded length or full
length; start from the other end; left-hand thread. ISO 68-1 basic profile (60°), without tolerance.

## Fillets and chamfers

**Fillet** and **Chamfer** (Features tab): click the edges, or a face for all its edges (<kbd>Ctrl</kbd>+click to add
more), then the value. The edges are found again when the part changes upstream.

## Shell

![Shell dialog.](image:coque)

Click in the view the faces to remove (openings), set the wall thickness, inward or outward. With no face removed,
the part becomes hollow and closed.

## Patterns and mirror

![Linear pattern.](image:repetition)

**Linear pattern** (one or two directions, spacing and count) and **circular pattern** (axis, count, angle) of
features: holes, cuts, bosses. Changing the original updates the copies; a live preview warns when copies fall outside
the part. **Mirror** reproduces features, or the whole part, about a base plane, a reference plane or a planar face.

## Primitives

**Create > Box…** and **Create > Cylinder…** give simple solids, editable in the tree.

## Reference planes, axes and points

**Create** menu (Features tab, Reference group):

- **Planes**: offset from a plane or a face, through 3 points, midway between two planes, perpendicular to an edge,
  inclined about an X, Y, Z axis or an edge, perpendicular to an axis through a point;
- **Axes**: of an edge, a cylinder or a cone, through 2 points, intersection of 2 planes;
- **Points**: vertex or clicked point, centre of a circle or midpoint of an edge, centre of a face, coordinates.

They serve as sketch supports, extrusion limits, pattern axes or section planes.

## Named dimensions

**Tools > Named dimensions…**: a list of named values (`thickness = 3`, `width = thickness * 12`).

![Named dimensions.](image:cotes-nommees)

A name can be typed in any value box; right-click a feature > **Link to named dimensions…** for its sketch dimensions.
Changing a named dimension updates every linked part.

# Editing an imported part

A STEP or STL part has no construction history. The **Direct editing** tab changes it anyway:

- **Length**: select a planar face and give the new length; the wall is stretched or shortened, holes and cut-outs
  follow without being distorted (also works from the cylindrical face of a shaft);
- **Hole Ø**: new diameter of a hole or bore, through or blind;
- **Move a hole**: new position of the selected hole;
- **Round radius**: new radius of a fillet or rounded corner;
- **How to?** explains the steps.

Fillets, chamfers, shells and patterns also apply to imported parts. The starting body and the direct edits appear in
the tree as frozen shapes.

# Measuring and evaluating

## Measurements

<kbd>M</kbd> (Evaluate tab > **Measure**): click a vertex, an edge or a face, then optionally a second element:
lengths, diameters, radii, angles, centre distances, distances and curvatures are shown in the properties and as a
dimension in the view. **Keep the dimension** (<kbd>Ctrl</kbd>+<kbd>K</kbd>) keeps it on screen; **Clear dimensions**
removes them. **View > Measure on hover** shows the measurement of the element under the cursor.
<kbd>Shift</kbd>+<kbd>M</kbd> measures the distance between two points (snapping to vertices), in mm and cm.

## Material and mass

**Tools > Part material…** (right-click a part > Material…): 72 industry materials with their standard designation and
density; search by name or designation (316, 1.0038, POM…). The part takes the look of the material and its mass is
shown in the properties.

![Choosing the material.](image:materiau)

**Tools > Mass of the parts…**: mass of each checked part, total mass and centre of gravity of the whole.

![Mass and centre of gravity.](image:masse)

## Interferences

**Tools > Interference detection…** computes the common volume of each pair of visible parts (in mm³, in red in the
view) and lists separately the parts that only touch. Clicking a line zooms on the common volume.

![Interference detection.](image:interferences)

# Sheet metal

A sheet metal part starts from a closed sketch: the outline becomes a plate of constant thickness, and **flanges** are
bent on the sides you choose. VLCAD computes the bent part and its **flat pattern** (the flat sheet to cut).

## Creating a sheet metal part

Draw the outline of the plate in a sketch (holes included), then **Sketch > Sheet metal…** (Features tab > Sheet
metal).

![Sheet metal dialog: flat pattern preview on the left, settings on the right.](image:tole-dialogue)

- **Thickness** and **Inside bend radius**;
- **K-factor**: automatic per DIN 6935 (from R / t), **by material**, or set. "By material" takes the row of the table
  that matches the part's material (its exact name, otherwise its family: steels, stainless steels, aluminiums, copper
  alloys, titanium); each row gives three K-factors, for R ≤ t, t < R ≤ 3 t and R > 3 t. The **Table…** button edits
  the table (add a row for a specific material, go back to the default values) to match your press brake trials; it is
  kept on the computer. The chosen factors are saved in the part, which rebuilds the same on another machine;
- **Flange length**: the length typed is the **straight after the bend** (default), or the length **to the outer
  virtual sharp** or **to the inner virtual sharp**, as on a drawing dimensioned without the radii (for a bend of 90°
  or less; beyond that, dimensions are taken at the extended tangent). A flange too short for the chosen length is
  refused;
- **Thickness on the other side of the sketch plane**;
- a table of the straight sides of the outline: tick a side to bend a **flange** on it (or click it in the preview),
  then its **angle** (up to 180°), its **straight length**, its **radius** ("sheet": the sheet's radius; 0 with 180°:
  closed hem) and its **direction** (up or down);
- **Start setback / End setback**: the flange takes only part of the side;
- **Next flanges**: more flanges bent at the end of this one, one after the other (see below);
- **Bend relief**: a notch in the plate at the end of a set-back flange, rectangular or obround (round end), with
  automatic (t and R + t) or set width and depth;
- **Corner relief**: a round or square hole at the corner where two flanges meet (2 (R + t) by default); the flanges
  start at its edge.

The preview shows the flat pattern live, with its size and the number of bends.

![Bent sheet: three flanges, one of them with a return (C profile), a round corner relief, a set-back flange with its notches.](image:tole)

A flange can also be added by right-clicking an edge of the plate in 3D > **Flange on this side of the sheet…**.

## Flanges on a flange

The button in the **Next flanges** column ("none…" at first) opens the list of the flanges bent at the end of the
flange on that side, in order: **Add** one row per bend, then its **angle**, **straight length**, **radius** ("sheet":
the sheet's radius) and **direction**:

- **Same direction (U, C)**: the bend comes back towards the top face of the sheet — a 10 mm return at 90° makes a
  C profile, two returns a closed profile;
- **Opposite direction (Z)**: the bend goes towards the other face — a Z step or, with one more flange, a hat profile.

The button sums up the chain ("90° × 10"); the preview and the number of bends take every bend into account. The flat
pattern lays all the straight lengths and bend allowances end to end, with one bend line per bend (direction and
angle).

## Flat pattern

**File > Export sheet metal flat pattern (DXF)…** writes the flat outline, holes included, with the bend lines on the
PLIAGE layer (direction and angle of each bend). Holes and cuts made after the sheet metal feature, perpendicular to
the plate or to the wall of a flange, are carried over; those that cannot be are named. The flat pattern can also be
shown in a drawing ("flat pattern" view).

# Assemblies

An assembly is a set of parts placed relative to one another. VLCAD positions them with **mates**: click an element
on each part, and the part moves into place.

![Assembly: fixed plate, pin concentric with the bore, block placed on the plate; degrees of freedom in the tree.](image:assemblage)

## Placing by hand

<kbd>G</kbd> (**Move**) drags the selected part along the X, Y, Z arrows, with snaps: contact, face to face, aligned
faces, aligned axes, centres (<kbd>Shift</kbd>: free movement). The move panel also takes ΔX, ΔY, ΔZ typed in.
Right-click > **Move by a distance…** moves the part along X, Y, Z or a face normal, stopping on contact with the part
it meets.

## Mates

**Assembly** tab:

| Mate | Elements | Effect |
|---|---|---|
| Coincident | planar faces, edges, vertices | planes against each other, vertex on vertex or on a plane, edge in a plane, aligned edges |
| Distance | the same | the same, at a given distance |
| Concentric | cylindrical or conical faces, circular edges | axes on the same line |
| Parallel | planes, axes | parallel directions |
| Angle | two planes or two axes | given angle |
| Tangent | cylinder and plane, two cylinders | tangent surfaces |
| Gear | two cylindrical faces or circular edges | rotations linked by a ratio |
| Rack and pinion | cylindrical face or circular edge of the pinion, straight edge of the rack | pinion rotation linked to rack travel |

Choose the mate, then click an element on each of the two parts. An unsuitable pair is refused with the reason. Before
it is added, the mate is shown as a **preview**: the part appears where it will go. **Flip direction** turns it over
(faces pointing the same way instead of opposite, or tangency on the other side) when the other direction gives
another position; **OK** confirms, **Cancel** leaves the part where it was.

![Mate preview: the block is shown flush with the edge of the plate before being confirmed.](image:contrainte-apercu)

Mates are listed in the tree with their status (satisfied, conflicting, element not found); double-click to change
one.

![Editing a mate: faces aligned or facing each other.](image:contrainte)

**Gear and rack and pinion** (**Mechanical** group): these mates do not place the parts, they **link their motions**
from the current position. First put each wheel on its axis (concentric), then **Gear**: click the cylindrical face
(or circular edge) of each wheel; the suggested **ratio** is the ratio of the radii (wheel A / wheel B): when A turns
by 10°, B turns by 20° the other way with a ratio of 2. **Same direction of rotation** suits a belt or an internal ring
gear. **Rack**: click the pinion, then a straight edge of the rack along its travel; the suggested **pitch radius** is
the pinion's: one turn of the pinion moves the rack by 2 π R. The motion shows with **Drag**; the degrees of freedom
take it into account (each mate removes one motion).

![Gear between two wheels mounted on the frame: ratio 2.](image:engrenage)

**Limits**: a distance or an angle can stay free between a minimum and a maximum (slide with a limited stroke, hinge
with limited travel): double-click the mate > "… free between two limits".

## Fixed part, solving

**Fixed part** locks the selected part; without a fixed part, the first part of each group stays in place.
**Solve** repositions all the parts; with **Auto solve**, the assembly follows by itself when a part is changed or
moved.

## Degrees of freedom

Under the mates, the tree shows what is still free for each constrained part: "fully constrained", "free in
1 translation(s) and 1 rotation(s)", fixed or reference. **Redundant** mates (removing nothing the others do not
already remove) are flagged in blue.

## Dragging while respecting the mates

**Drag**: grab a part with the mouse and drag. It only moves the way it is still free (slide, rotation about an axis),
carries the linked parts along and stops at the limits. <kbd>Esc</kbd> during the drag cancels it; <kbd>Esc</kbd> or a
right-click ends the mode. Each drag is undone with <kbd>Ctrl</kbd>+<kbd>Z</kbd>.

## Component patterns

**Assembly** tab > **Linear** or **Circular** (Pattern group): copies of the ticked parts, offset by a **spacing** along
a direction, or turned about an **axis** (total angle spread evenly, or angle between two copies). The direction or
axis: X, Y, Z, a reference axis, or **Pick in the view…** (straight edge, circular edge or cylindrical face). The
**count** includes the original.

![Linear component pattern: parts to pattern, direction, count, spacing.](image:repetition-composants)

The pattern is **parametric**: it appears in the tree under **Component patterns**, and its copies ("Block (2)",
"Block (3)"…, in italics) **follow the original**: change its shape, material or colour, move it, and the copies are
remade in their places. Double-clicking the pattern reopens its dialog to change the count, the spacing, the direction
or the patterned parts; extra copies are removed, missing ones are added.

![Parametric pattern: the group in the tree, the block's copy in italics.](image:repetition-parametrique)

The copies share the original's geometry (the bill of materials counts them together) and are fixed: they do not move
on their own and the original's mates are not copied. A deleted copy stays deleted (its place stays empty).
Right-click the pattern:

- **Make the copies independent**: the pattern goes away, the copies become ordinary parts (to mate or move one by
  one);
- **Delete the pattern and its copies**.

## Bill of materials

**Tools > Bill of materials…**: identical parts are grouped with their quantity, material, unit and total mass and
overall size; optionally by subassembly (item numbers 2.1, 2.2…). CSV export; the bill of materials can also be placed
on the drawing, or on a separate **bill of materials sheet** (see Drawings).

![Bill of materials.](image:nomenclature)

# Drawings

VLCAD makes drawings in two ways: a quick **2D drawing** (direct export), and an **editable drawing** saved in the
project.

## Quick 2D drawing

**File > Export the parts as a 2D drawing…** projects the parts in 1, 3 or 6 views (first-angle projection, optional
hidden lines) to a sketch, a DXF or a PDF to scale. Automatic dimensioning adds overall dimensions, grouped hole
callouts ("4 × M6", counterbores, countersinks), hole position dimensions, centre lines and threads drawn per
ISO 6410. The PDF is vector, on an ISO 5457 sheet from A4 to A0, at an automatic or forced ISO 5455 scale, with an
ISO 7200 title block; an assembly gives several sheets (assembly, then one per subassembly and per part).

## Editable drawing

**File > Drawing…** opens the drawing editor.

![Drawing editor: three views, a straight and an oblique section, toleranced dimensions, a dimension between edges, datum, position tolerance, surface texture, title block.](image:mise-en-plan)

- **Sheet**: paper size, scale, bill of materials; **Bill of materials** adds a **bill of materials sheet**: the
  assembly table alone, without views, at the top of the sheet, in several columns from right to left when the rows do
  not fit in the height (rows left over are reported: choose a larger paper size). The bill of materials then leaves
  the other sheets. **Title block**: title, number, author, company, material (mass and
  date are automatic).
- **View**: standard views, aligned projected views, auxiliary views, sheet metal flat pattern. Views follow the parts
  when they change; drag a view to move it.
- **Sections**: horizontal, vertical, stepped, half section, **oblique** (two clicks on the line, at any angle;
  double-click the section: exact angle, side looked at), hatched; **Detail**: enlarged circle.
- **Dimensions**: horizontal, vertical, aligned, **between edges** (distance between two parallel edges, measured
  square to them: click anywhere on each edge, then where the dimension goes), **edge – point** (distance from a point
  to a straight edge, measured square to the edge: click the edge, then the point — vertex, centre or edge midpoint —
  then where the dimension goes), Ø, R, angle, chamfer, attached to
  vertices, centres and edge midpoints (they follow the part). Double-click: displayed value, text ("<>" = value),
  **tolerance** (±, deviations, H7 / g6 fit, limits).
- **Annotations**: item balloon, ISO 1302 surface texture, ISO 1101 geometric tolerance (14 characteristics, Ø zone,
  Ⓜ Ⓛ modifiers, datums), datum feature (letter), ISO 2553 weld symbol, free text.
- **PDF** and **DXF**: export of all sheets.

![Bill of materials sheet: the assembly table alone, with its title block.](image:feuille-nomenclature)

Wheel: zoom; <kbd>F</kbd>: fit; double-click an element: its properties; **Delete** removes the selected element;
<kbd>Ctrl</kbd>+<kbd>Z</kbd> undoes.

The AI assistant can make the drawing too: "draw the base plate on A3 with the overall dimensions and the bore Ø as
H7" (see the next chapter).

# AI assistant

The assistant builds in VLCAD from a written request: it reads the parts (faces, edges, history), creates sketches,
extrusions, revolves, fillets, shells, patterns (of features or of components), sweeps and reference planes, sets
materials, measures, checks interferences, makes the bill of materials and **the drawing** (sheets, views, sections,
details, toleranced dimensions, annotations).

![AI assistant panel.](image:assistant-ia)

## Settings

**Tools > AI assistant settings…**:

![Assistant settings.](image:ia-reglages)

- **Claude** (Anthropic API) or **ChatGPT** (OpenAI API): paste your API key; it is stored in the system's password
  store (never in a file);
- **Ollama**: a local AI server, no key;
- **Custom AI**: your own server, reachable over the Internet (https), with a user name and password (protocol
  documented in `docs/IA_PERSONNALISEE.md`).

## Using the assistant

**Tools > AI assistant…** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>I</kbd>) opens the panel. Type the request, then
<kbd>Ctrl</kbd>+<kbd>Enter</kbd> or **Send**. Examples:

- "Plate 120 × 80 × 8 with 4 holes Ø 6.5 at 10 mm from the edges and 5 mm fillets";
- "Add an M8 tapped hole in the central hole";
- "What is the mass of the assembly in S235 steel?";
- "Draw part 1 on A3, with the overall dimensions, the hole diameters and a section through the bore".

For larger requests the assistant proposes a plan first, then builds; each step is shown. The whole request is undone
with a single <kbd>Ctrl</kbd>+<kbd>Z</kbd>. **Stop** interrupts it; **New conversation** starts afresh. Always check
the result: the AI can make mistakes.

# Quotes

**Quotes > New quote…** costs the visible parts: material, process (CNC machining, 3D printing, laser or plasma
cutting, sheet metal), quantity, finishing, labour; margin and VAT.

![Quote.](image:devis)

Rates and the 19 materials are set in **Quotes > Rates and materials…** (price per kg, machine time, hourly cost, your
company's logo and terms). The quote is exported as PDF and CSV; saved quotes are found with **Quotes > Folder of saved
quotes**. Costing is an estimate derived from the geometry: check it before sending it to a customer.

# Appendices

## Keyboard shortcuts

| Shortcut | Command |
|---|---|
| <kbd>Ctrl</kbd>+<kbd>N</kbd> / <kbd>O</kbd> / <kbd>S</kbd> | New project / Open / Save |
| <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> | Save as |
| <kbd>Ctrl</kbd>+<kbd>Z</kbd> / <kbd>Y</kbd> | Undo / Redo |
| <kbd>Ctrl</kbd>+<kbd>C</kbd> / <kbd>V</kbd> / <kbd>A</kbd> | Copy / Paste (offset copy, history kept) / Select all |
| <kbd>Delete</kbd> | Delete the selected parts |
| <kbd>F</kbd> | Fit to screen |
| <kbd>Space</kbd> | Orientation |
| <kbd>F3</kbd> | Switch 3D / sketch |
| <kbd>F4</kbd> | Exploded view |
| <kbd>G</kbd> | Move a part with the mouse |
| <kbd>M</kbd> / <kbd>Shift</kbd>+<kbd>M</kbd> | Measure / Distance between 2 points |
| <kbd>Ctrl</kbd>+<kbd>K</kbd> | Keep the displayed dimension |
| <kbd>Ctrl</kbd>+<kbd>D</kbd> | Change the hole diameter |
| <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>M</kbd> / <kbd>L</kbd> / <kbd>R</kbd> | Move the hole / Change a length / Round radius |
| <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>D</kbd> | New quote |
| <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>I</kbd> | AI assistant |
| Sketch: <kbd>S</kbd> <kbd>L</kbd> <kbd>R</kbd> <kbd>C</kbd> <kbd>A</kbd> <kbd>F</kbd> <kbd>H</kbd> | Selection, Line, Rectangle, Circle, Arc, Fillet, Chamfer |
| Sketch: <kbd>E</kbd> / <kbd>D</kbd> | Edit / Dimension |
| Sketch: <kbd>Ctrl</kbd>+<kbd>Enter</kbd> | Finish and extrude |

## Text commands

The command line (Commands panel) accepts these commands (their names are French, in every language):

| Command | Effect |
|---|---|
| `aide` | Lists the commands |
| `nouveau`, `ouvrir <path>`, `enregistrer` | New, open, save |
| `annuler`, `retablir` | Undo, redo |
| `vue iso`, `vue face`, `vue dessus`, `vue droite`, `vue ajuster` | Isometric, front, top, right view, fit |
| `boite L l h` | Creates a box (length, width, height) |
| `mesure` | Turns measuring on |
| `diametre <d>` | Changes the diameter of the selected hole |
| `eclater` | Explodes the selected part into separate bodies |
| `plan2d` | 2D projection |
| `devis`, `tarifs` | Quote, rates |
| `theme sombre`, `theme clair` | Dark, light theme |
| `threads [n]` | Number of computing threads |
| `version`, `quitter` | Version, quit |

## Where is my data?

Rates (`tarifs.json`) and quotes (`devis/*.json`) are in the application data folder: `%APPDATA%\VLCAD\VLCAD` on
Windows, `~/.local/share/VLCAD/VLCAD` on Linux. The assistants' API keys are in the system's password store.

## Help and contributions

Report a problem or suggest an idea on GitHub (github.com/Luigi084/VLCAD/issues), attaching the file concerned if
possible and the version (**Help > About VLCAD**). The code is free (GNU GPL v3): `CONTRIBUTING.md` explains how to
take part.
