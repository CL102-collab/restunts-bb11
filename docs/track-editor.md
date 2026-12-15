# Chocolate Stunts HTML track editor

Open `tracked.html` beside the browser game, or follow **Track editor** in
the browser launcher. Every native SDL3 package, including 32-bit DOS and the
Android ZIPs, includes `share/restunts/editor/tracked.html`. Open that file in
a browser; the editor is a single offline HTML file with its styles and scripts
embedded. From a source checkout, open
`src/restunts/platform/wasm/track-editor.html`
with its adjacent CSS and JavaScript sources. The game's **Edit** button opens
the HTML editor when an extended track is selected.

Select your Stunts folder before editing. The editor reads the original local
MAIN, TEDIT and SDTEDIT resources for its palette and icons. It does not bundle
or upload game files. Supported browsers can write tracks into that folder;
other browsers require folder selection and download the resulting files.
Reconnect a remembered folder when the browser requests permission.

On Linux, the launcher's **Track editor...** button and the game's **New/Edit Tracks**
entry for an extended track open the same persistent copy under
`Downloads/Chocolate Stunts/Track Editor/tracked.html` (or the home-folder
fallback if no Downloads folder is configured). You can reopen or bookmark
this self-contained file after closing the game or launcher. Opening the editor
again refreshes it from the bundled version when needed. Flatpak browsers receive
explicit document-portal access; the temporary AppImage mount is not needed.

The controls occupy the left 30% of a desktop window and the 2D track occupies
the right 70%. Use Hide tools / Show tools above the canvas to collapse or reopen
the toolbar while keeping the same zoom and map center. On small screens the
tools use a wide scrollable drawer below that toggle. The Terrain / Track library
switch shows one section at a time. Each section remembers its settings; selecting
Build, Remove or an element group opens the track library. New tracks can have
any dimensions from 1 by 1 through 90 by 90 tiles. Use the New dialog to choose
dimensions. Track filenames use 1–14 ASCII characters before `.cstrk`, without
spaces, dots, or reserved filename characters.

Choose **3D preview** above the canvas to explore the current track with WebGL.
The preview reads GAME1 and GAME2 `.P3S` or `.3SH` model archives from your selected
Stunts folder when first opened. Terrain, road materials, stunts, scenery and pine
groups appear in 3D. Native patterned fills use solid palette colors in this
preview. Changes, including undo and redo, refresh the preview. Choose
**2D editor** to continue building; its zoom and map position are preserved.

Click the 3D view for mouse look, and press **Esc** to release the pointer. If the
browser cannot capture the pointer, hold the left mouse button and drag to look.
Use **WASD** to move horizontally relative to your view, **Space** to rise, and
**Shift** to descend. Hold **Alt**, or turn **Caps Lock** on, to move at **3×**
speed; using both keeps the same 3× speed. This ghost camera can pass freely
through scenery, track pieces and terrain. **Reset camera** returns to the initial
view. Movement stops when the preview loses focus or you return to 2D. The
browser must support WebGL; if it is unavailable, you can continue editing in 2D.

Below Build, Remove and Pan, choose **Select** and drag with the left mouse
button to mark a rectangle. The selection expands to include whole multi-tile
pieces. **Copy** keeps the originals; **Cut** removes them in one undo step.
The clipboard preserves track pieces, road materials, variants and spacing.
Terrain heights and ground paint stay at their existing locations.

Choose **Paste** to preview the complete block under the pointer, then click
to place it. **Flip horizontally** and **Flip vertically** reflect the whole
preview, including its arrangement and piece directions. While Paste is active,
**Q** rotates the whole block 90 degrees counterclockwise and **E** rotates it
90 degrees clockwise. Positions, directions and the block outline rotate
together; four turns restore the original block. Existing mirrored piece
variants are used where available; one-handed stunts retain their kind.
Pasting requires free space and compatible destination terrain. Each paste
is one undo step, and the clipboard stays available for repeated placement.
Use Ctrl/Cmd+C, X or V for copy, cut or paste, and Escape to cancel a preview.

Use **Horizon**, above **Track notes**, to choose Desert, Tropical, Alpine, City,
or Country, matching the original editor. The choice is saved in the track and
used in the game and its track preview. Horizon changes support undo and redo.
New tracks default to Desert.

Custom horizons appear in the same selector when the game folder contains
`horizons/*.png`. Each image's filename, without `.png`, supplies its label;
spaces and Unicode names are preserved. Reselect the game folder after adding
images. Both direct folder access and read-only folder selection discover them.
Use a single opaque 8-bit RGB or indexed PNG, exactly 4,096 pixels wide and
64 through 120 pixels high, including every intermediate height. Use RGB
`93, 255, 255` for sky. The game aligns the image's bottom edge with the horizon.

**Antarctica** is bundled with the editor and game packages. Its snowy mountain
ranges alternate with low ice shelves, and it appears in the selector even when
the chosen game folder has no `horizons` directory. The offline editor embeds
the PNG, so it needs no extra download. A local `horizons/Antarctica.png` takes
priority over the bundled artwork. Invalid or ambiguous local replacements
use the track's built-in fallback, as with other custom horizons.

Choosing a custom image retains the last built-in horizon as its fallback.
The track stores its PNG filename, including `.png`, rather than the image;
keep that file in `horizons` on each computer used to play the track, unless it
is included with the game like Antarctica. The filename
must be a basename of at most 127 UTF-8 bytes. Custom horizons require `.cstrk`
v15. Choosing a built-in horizon removes the custom reference, and either
selection supports undo and redo. If a selected image is missing or unreadable,
the editor keeps its filename and shows it as unavailable. Saving preserves that
reference while the game uses the stored built-in fallback. Filenames differing
only in A–Z letter case are ambiguous and left out of the list, as are invalid
PNGs. Other valid images and the built-in horizons remain available.

The footer shows the editor's current `.cstrk` version after "Built for the next
great track." The current version is v16. Revisions v3 through v15 also open
and are upgraded to v16 while preserving their original overpass road materials.
Revisions below v3 cannot be opened. Tracks store their version in the file
header; saving keeps the version after any upgrade. Opening a newer version shows an OK-only warning
before loading it; features from newer editors may not work correctly.

## Terrain

Terrain tools appear in the order Paint, Shore, Level, Raise and Lower.
Paint shows **Brush size** choices for **1x1**, **2x2**, **4x4** and **8x8** tiles,
labeled below previews of the current grass, ice, dirt or water surface. Choose
a size, then click or drag to paint that square starting at the hovered tile. The brush clips to the map
edges, preserves terrain heights and track pieces, and each stroke undoes as one
edit. The selected size applies to whole-tile painting; Lower surface and Shore
keep their single-tile behavior.
Select a primary surface, then choose Shore to show a second material
row above the four corner previews. The second row contains only the other three
surfaces, so any two different materials can meet at a corner, including Water
as the primary surface. The first corner is selected initially. Click another
preview or use Q / E to change the corner independently of track pieces.
Mixed material strokes support undo and redo.

Paint also shows a **Lower surface** section with **Grass, Dirt, Ice, Water**
choices, in that order. Each icon shows the selected material below a neutral,
locked hill. Choose one to paint the lower flat part of a tile at any elevation
without changing the hill surface or any heights. On an outer hill corner it
finds the low flat triangle automatically, preserving any grass, dirt, ice or
water on the hill. The same rule applies to 0–1, 1–2, 2–3 and 3–4 hill levels.
Entirely flat tiles are painted in full at any elevation, including level 4.
You can drag over different hill materials, orientations and elevations in one
stroke. Straight inclines and inner corners have no lower flat part and stay
as they are.
If an existing material boundary crosses the hill, Lower surface leaves that
tile unchanged and explains that it cannot preserve both hill materials.
Click a Paint brush size or a primary surface to paint whole tiles
again. Lower surface strokes support undo and redo and save in the existing
track format.

Level shows a **Brush size** section above **Elevation**, with **1x1**, **2x2**,
**4x4** and **8x8** choices. Elevation has five choices, starting with Ground (0),
then heights 1 through 4. Choose the brush size and elevation independently, then
click or drag to level that square starting at the hovered tile. The brush clips
to the map edges. Its corners take the chosen height, and the selected terrain
surface covers the square and any slopes created by the height change.
Level supports grass, dirt, ice and water. Switching between these surfaces keeps
Level active and preserves both its brush size and height selection.
Grass shades progress from the original ground green at level 0 to the original
yellow-green at level 4, with evenly spaced colors for levels 1, 2 and 3. The map,
elevation previews and navigator use the same gradient to distinguish heights.
Height and material changes undo together; unrelated cells keep their materials.
Raise and Lower also show **Brush size** choices for **1x1**, **2x2**, **4x4**
and **8x8**. The size is shared between Raise and Lower and remembered
independently of Paint and Level. With **1x1**, each click changes the nearest
shared corner by one level. Larger brushes raise or lower the corners of a
square of tiles, starting at the hovered tile and clipping to the map edges.
Overlapping brush areas change each selected corner only once per drag, and
the whole stroke undoes as one edit. Raise and Lower preserve ground materials.
Adjoining corners adjust to retain the original game's flat tiles, straight
inclines, and inner and outer hill corners. Each tile spans at most one level;
alternating high/low corners and two-level diagonal slopes are not supported.
The same 450-unit rise over a 1,024-unit tile is used at every elevation, so
higher hills keep the original slope angles. Paint can apply any surface,
including water, to terrain at any elevation without changing its shape.

On a straight incline, place track pieces in any direction. Palm tree, Cactus
and Pine tree scenery, including both pine tree groups, and Wheat, Tulip and
Vine fields also accept straight inclines. The editor requires level ground for divided highways, highway
transitions and other scenery; raised
flat ground is allowed. Existing files containing these elements on slopes still
open, validate, save and play normally. Use Remove to delete those elements in
the editor.

Multi-tile elements, including big turns, work when every occupied tile follows
one continuous straight slope with the same direction and grade. The piece's
rendering, collision and route geometry follow that plane; banked roads, elevated
decks, loops and other stunts retain their own shape above the incline. A piece
cannot span a change in slope direction or a flat-to-slope transition.

With HyperVision, Palm tree, Cactus and Pine tree stay upright on inclines.
Their trunks extend down to meet the terrain while the foliage and branches
keep their original shape. Each pine in a group follows the same behavior at
its own position on the slope.

These generalized placements require `.cstrk` v6. Aligned roads and compatible
ramps keep their original hill-road or hill-span models. The aligned tunnels and
slaloms supported by v5 retain their slope behavior. Original `.trk` placement
and driving behavior remain unchanged.

Hill-corner tiles under occupied cells still accept no track pieces. The empty
corners of chicanes, big turns, banked turns, elevated turns and large branches
can contain hill corners beside a flat road; the road's supporting vertices must
stay on its support plane. Terrain edits that would invalidate an existing piece
are rejected; remove or move that piece first.

## Track pieces

Choose a road surface independently of the element group. Dirt and ice variants
are not separate palette groups. Every road and stunt piece supports paved,
dirt and ice, including loops, pipe entrances, pipes, half pipes and all
corkscrews. Scenery is available with every road surface selection and keeps
its original appearance.

The **Roads** group includes **Blue checkpoint** and **Red checkpoint**. Both use
the start/finish sign without its arrow, with blue or red in place of white.
The **Blue / red checkpoint** has blue on the top half of its flag and red on
the bottom half. Passing it counts for both colors, so it must be passed on
either route. Blue and red checkpoints require `.cstrk` v13; the combined
checkpoint requires v14. All three support paved, dirt and ice, rotation, and
the 2D editor and 3D preview.

The **Stunts** group includes **Slalom with blue checkpoint**, **Slalom with red
checkpoint**, and **Slalom with blue / red checkpoint**. Each places a checkpoint
gate between the slalom barriers and follows the same scoring rules as its
matching road checkpoint. These variants require `.cstrk` v16 and support all
three road surfaces, all four rotations, and the same terrain as a standard
slalom.

During a race, pass every checkpoint of either color before crossing the finish.
If only one color is present, all checkpoints of that color are required. A track
without checkpoints keeps the usual finish rule. Checkpoints count in either
direction when the car passes below the sign and between its poles.

The **Scenery** group includes **Wheat field**, a one-tile patch of golden crop
rows. Place adjoining tiles to make a larger field, and rotate the tile to change
the row direction. Wheat supports raised flat ground and straight inclines and
appears in both the 2D editor and 3D preview. Cars can drive through the crops;
the underlying terrain determines driving grip. Wheat field requires `.cstrk` v11.

**Tulip field** adds ten narrow flower bands ordered green, red, pink, blue,
yellow, purple, teal, pink, white and yellow, with one color along each row and
green edging and soil separators between the bands. **Vine field** adds twenty-four
short, narrow green rows with triangular tops and evenly spaced soil separators.
Both occupy one tile, join into larger fields, and support rotation, raised
ground and straight hillside inclines in every direction.
They appear in the 2D editor, 3D preview and game. Both are drive-through
scenery and preserve the terrain beneath them. Tulip and Vine fields require
`.cstrk` v12.

The **Scenery** group also includes **Pine trees (10)** and **Pine trees (6)**. Each
occupies one tile with differently sized pines. Both groups vary positions and
sizes deterministically by tile, so neighboring tiles do not repeat the same
rows. The layout depends only on tile coordinates and tree index, so opening
the same track always restores the same forest. Rotate the element to turn its
layout. Both groups support straight inclines. Six-tree groups require `.cstrk`
v10; ten-tree groups are supported from v9.
Selecting either group shows **Brush size** above **Ready to build**, with
**1x1**, **2x2**, **4x4** and **8x8** choices. Click or drag to fill that square
with one selected pine group per empty compatible tile, starting at the hovered
tile and clipping at the map edges. Occupied tiles and unsupported hill corners
are skipped. Each group uses its tile's own elevation and slope. Rotation applies
to every group, and the stroke undoes as one edit. Other scenery and track pieces
keep single-element placement. Pine, Paint and Level brush sizes are independent.

The **Stunts** group includes **Tunnel with slalom**, combining the tunnel shell
and slalom barriers in one tile. It supports all four directions, every road
surface, flat ground and straight inclines. These combined elements require
`.cstrk` v7 and remain distinct from ordinary tunnels and slaloms after saving.

**Barrel roll ramp** is a directional, two-tile launch stunt in **Stunts**.
The first tile has an asphalt road on a solid concrete approach. Yellow dashed
center lines continue across the elevated second tile, whose black grille uses
the stock stunt pattern and concrete supports. Its banked launch lip starts the
car rolling around its front-to-rear axis. The car completes the roll freely in
the air after leaving the ramp. The editor arrow points from the concrete
approach toward the grille launch. Start near 100 mph on level paved terrain
and leave a clear landing straight beyond the lip; the car, speed and terrain affect the roll and landing. Route checks allow
up to six empty cells before a ground-level landing road. Barrel roll ramps
require `.cstrk` v8. With OWOOT enabled, the car must pass sideways, inverted,
the opposite side and back upright in order while airborne before landing; an
incomplete roll fails even when the tires reach the receiving road.

The **Elevated** group offers **Overpass over asphalt**, **Overpass over dirt**
and **Overpass over ice**. These choices set the road below the bridge. The
**Paved / Dirt / Ice** road selector sets the upper deck independently, allowing
all nine combinations. Both roads rotate together, and their separate materials
are shown in the palette, placement preview and saved track.

Original editor grouping and icons come from the selected game resources.
Native rotations share one library entry; overpasses have three lower-road
choices. The four direction arrows update all piece thumbnails and select the
variation to place; Q / E also change direction.
Left/right branches and chicanes remain separate shapes. The Shore tool shows
its surface corner choices in the Terrain section when selected.
Big turns, banked turns and elevated turns leave both their inside and outside
corner cells available for scenery or another fitting track piece. Chicanes also
leave two opposite corner cells available. Large branches left and right leave
their empty inside corner available. These placement rules apply to extended
`.cstrk` tracks; original `.trk` rules remain unchanged.

Drag to build or paint. Right-button dragging always pans with any tool.
Click or hold and drag the Navigator minimap to reposition the main view.
Navigation does not edit the track or add undo steps. A building or painting
stroke is one undo operation. Notes changes, terrain operations and placements
also participate in undo and redo. Notes
support up to 8,000 printable ASCII characters, with tabs and line breaks.

| Action | Shortcut |
| --- | --- |
| Place / remove / pan | B / R / H |
| Rotate | Q / E |
| Pan temporarily | Right or middle mouse drag, or Space and drag |
| Zoom | Mouse wheel |
| Move tile cursor / place | Arrow keys / Enter |
| Undo / redo | Ctrl+Z / Ctrl+Shift+Z |
| Save / open | Ctrl+S / Ctrl+O |
| Check track | C |
| Element groups | F1–F10 |

## Files and game support

Use **Open** or drag a track onto the map to open a `.cstrk` or legacy `.trk`
file. The editor converts legacy tracks to `.cstrk` when you open them. Use
**Save** to write or download the converted `.cstrk` file.
Import skips Bliss metadata trailers and legacy car decorations. Tracks with
overlapping pieces or terrain that the `.cstrk` grid cannot represent show an
import error.
See [the track format](cstrk-format.md) for the versioned binary layout.

SDL3 builds, including the browser build, support the new formats. Track and
replay selectors include both legacy and new files; `.cstrk` and `.csrpl` names
are red, with extensions displayed to distinguish matching stems. Legacy builds
retain their original formats.

Use **Check track** or press **C** to check terrain, placement, surfaces and the race route.
The editor walks the route using the game's connection, branch and jump rules.
Errors identify the column and row using the editor's numbering (starting at 1).
A valid result confirms the data and route; it does not predict whether a car
can physically complete every jump. Unfinished tracks can still be saved.
The SDL3 game also checks the route before a race and displays any failure.

Scenery does not connect roads. Jumps retain the original game's runway and
gap-length requirements. Its runway counter requires two qualifying pieces,
including the takeoff ramp, before a gap. A chicane resets that counter, so a
chicane followed immediately by a ramp can leave too little runway. This is a
layout check; it does not measure the car's speed or change driving physics.
The browser's route tables are generated from the same catalog as the game;
regenerate them with `python3 tools/scripts/generate-editor-route-data.py` if
that catalog changes.

Racing on `.cstrk` records **.csrpl**, which embeds the full track and has a
32-bit frame count, growable input storage and replay checkpoints. It preserves
the complete recording beyond ten minutes. Seek, rewind and branching use the
full frame count. The practical recording limit is available memory and the
platform's file I/O capacity; the current file adapter supports files below
2 GiB. Original `.trk` recording behavior and `.rpl` files remain unchanged.
Each replay records its own revision, which also advances for physics changes,
and the seven driving rules enabled or disabled when recording began. Older
replay revisions are rejected; newer revisions show a warning before playback.
A driving-rule mismatch shows a separate warning listing all recorded rules.
The current game instance keeps its startup settings.
See [the replay format](csrpl-format.md) for details.

Completed eligible races on `.cstrk` save their seven best times in a matching
**.cshig** file beside the track. The table supports long races and includes
penalties. The track selector displays its best score. Original `.trk` tracks
continue to use `.hig`.

Scores belong to the terrain and placed pieces of that track revision. Editing
notes or changing the order of stored objects preserves the table; changing
the course starts an empty table, saved when its first qualifying result is
entered. If the track file changes during a race, the game refuses to award a
score against that different course. See [the score format](cshig-format.md).
