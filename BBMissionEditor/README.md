# BBMissionEditor

A standalone C++/Qt editor for Beasts & Bumpkins missions. No Tiled, Python,
BBRemake checkout, or other BBTools projects are required to build or run it.
Original game files are read from a user-selected game folder and are not bundled.

## Build

Requires CMake 3.21+, a C++20 compiler, Qt 6.4+ Widgets development files, libpng,
and zlib. Optional local test sources require Qt Test; they are not needed to
build the application. Disable them with `-DBUILD_TESTING=OFF` when present.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
```

## Windows x64 cross-build

Use a separate MinGW64 SDK containing Windows Qt 6 Widgets, libpng, zlib and
runtime DLLs. Native Qt host tools provide `moc`/`rcc`; no other BBTools project
is a build or runtime dependency. On this openSUSE host:

```sh
cmake -S . -B build-windows -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DCMAKE_PREFIX_PATH=/path/to/mingw64-sdk \
  -DQT_HOST_PATH=/usr -DQT_HOST_PATH_CMAKE_DIR=/usr/lib64/cmake
cmake --build build-windows -j4
python3 tools/package_windows.py \
  --binary build-windows/BBMissionEditor.exe \
  --sdk /path/to/mingw64-sdk \
  --output build-windows/dist/BBMissionEditor-0.1-windows-x64 --version 0.1
```

The packaging helper uses Python's standard library and MinGW `objdump`; it
never runs Windows programs. It creates a new folder and ZIP with DLL import
closure, `plugins/platforms/qwindows.dll`, Qt Base image readers, `qt.conf`,
license texts and a SHA-256 manifest. Existing outputs are preserved; choose
a fresh output name to package another build. The SDK's `share/licenses` folder
is required. Do not copy the SDK, `.a` files or game assets into the package.

Extract the ZIP and run `BBMissionEditor.exe` on Windows, keeping its DLLs,
plugins and `qt.conf` together. The current x64 package has passed cross-build,
PE/import and archive checks; execution on a real Windows machine remains to be
checked. Wine is not part of this workflow. File paths in the asset layer are
UTF-8, including game folders with non-ASCII names.

## Run

```sh
./build/BBMissionEditor --game-dir /path/to/game M1.MIS
./build/BBMissionEditor --game-dir /path/to/game /path/to/custom.MIS
```

A bare name such as `M1.MIS` opens the campaign when no local file with that
name exists. An explicit path, including `./M1.MIS`, always refers to a disk
file and reports an error if missing. **File → Open campaign mission** always
uses `missions.box`, even when a same-name local file exists.

Alternatively start the binary, set **File → Game folder**, and choose **Open
campaign mission** or **Open mission**. The game folder must contain `beasts.exe`
and `video.box`; campaign loading also requires `missions.box`.

## MCP: create and edit maps with an LLM

The native editor includes an optional local MCP server. Claude Code, Codex or
another compatible client can connect to the open editor, inspect a map,
edit it and review PNG previews. No Python, Node, SDK, HTTP server or model API key
is required at runtime. The LLM runs in the client; the editor supplies map tools.

Register the built executable with an **absolute path**. For Claude Code, run
this from the project where you want to use it:

```sh
claude mcp add --transport stdio bb-map -- /absolute/path/to/BBMissionEditor \
  --mcp-stdio
```

For Codex:

```sh
codex mcp add bb-map -- /absolute/path/to/BBMissionEditor \
  --mcp-stdio
```

Reconnect/restart the client if necessary and check its MCP tool list. On Windows,
use the packaged `BBMissionEditor.exe` path with its DLLs/plugins alongside it.
Open the editor, select the game folder, and check **Tools → Enable MCP server**
before connecting the client. It starts disabled on first use and remembers your
last enabled/disabled choice between launches. The editor must still be running;
the stdio relay never opens a GUI window itself.
Unchecking the item stops listening and disconnects all clients immediately.
The stdio command is a lightweight relay to this already-open editor; it creates
no additional editor window and needs no graphical platform. If the server is
off, enable it and reconnect the client. Only one editor can host MCP at a time
for the current user/settings profile. Connections use a local, user-restricted
socket (a named pipe on Windows), not a network port.
`bb_editor` can show/hide this window or report its visibility; the mission and
Undo history are shared with your manual edits. Configure the game folder in the
editor rather than passing `--game-dir` to the relay.

Example request:

> Create a playable autumn map with a small riverside village, woodland clearings,
> a winding road, nearby food and water, and a ruined area with a zombie threat
> across the river. Inspect the preview and refine the composition. Save a new
> mission as /absolute/output/path/Riverbank.MIS and describe what needs playtesting.

You can also ask the model to open `M1.MIS` from the campaign, or a complete path
to an existing `.MIS` or `.SAV`, explain its scripts, and modify a copy.

- `bb_editor`: explicitly show/hide the editor window or query its visibility.
- `bb_catalog`: discover creatable objects, canonical names, unit types, terrain,
  script types, named command fields and a compact editing guide.
- `bb_new` / `bb_open`: create a native 192x192 mission or load a file/campaign map.
- `bb_inspect`: read mission/player settings, paginated objects, detailed stats,
  object references, generator settings, routes, terrain regions and script blocks.
- `bb_edit`: apply an **atomic batch with one Undo**. Paint rectangles, circles and
  polygons with native terrain blending; stamp heights; draw connected road paths;
  create starting villages, objects and deterministic groves/resources; assign
  orders; edit stats, owners, stock, spring water, players, world settings, camera
  and script blocks. The guide documents exact fields and limits. Named creation
  IDs can be referenced later in the same batch; returned slots work across calls.
- Legacy fireball launchers expose physical firing targets and reload configuration
  in the UI and through MCP `combat_target` / `firebomb_reload`; completing a reload
  retains older emitted fireballs, following the original game.
- `bb_preview`: return a bounded PNG of the whole map or a region for visual review.
  The image omits the grid by default (`grid: true` includes it); the live view's
  grid visibility is restored after rendering.
- `bb_validate`: check native serialization and script/reference issues. This does
  **not** simulate a game or establish that a mission is balanced or winnable.
- `bb_save` / `bb_history`: save `.MIS`, undo or redo. Replacing unsaved work needs
  `discard: true`; overwriting an existing output needs `overwrite: true`.

Edits use the same typed native operations and placement restrictions as the UI.
A failed batch leaves the map and history unchanged. Scatter explicitly reports
blocked samples and requires the requested count unless `min_count` is lowered.
Unknown fields are rejected. Script commands use named fields from the catalog,
not binary offsets; conditions have typed catalog arguments and block destinations.
Some object properties and active transitions remain unavailable, as in the UI.
Closing the client leaves the editor and unsaved work open. Save explicitly;
MCP edits are not automatically written to the source mission.

Protocol support: MCP stdio/JSON-RPC with initialization revisions 2024-11-05,
2025-03-26, 2025-06-18 and 2025-11-25. Unknown versions negotiate 2025-11-25 rather
than claiming support. Runtime messages occupy stdout; diagnostics use stderr.

Connection references: [Claude Code MCP](https://code.claude.com/docs/en/mcp),
[Codex MCP](https://developers.openai.com/codex/mcp/),
[MCP stdio](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports).

The optional standard-library Python integration test runs the real binary over
stdio, builds a sample mission, inspects it, saves/reopens it, and verifies PNG,
validation, rollback and byte-exact Undo/Redo:

```sh
BB_GAME_DIR=/path/to/game ctest --test-dir build -R mcp_checks --output-on-failure
```

## Current milestone

- Open native MIS files and all 30 campaign missions directly from `missions.box`.
- Reopen the last ten maps through **File → Recent missions**, with separate file
  paths and campaign entries. Clear the history from the same menu.
- Display isometric terrain, roads and object sprites, using original palettes.
- Preview saved walking, harvesting, construction, healing and supported combat
  poses, sleeping residents and carried-resource sprites without advancing the
  world; retain native frame directions and offsets.
- Zoom at the cursor; left-drag empty space to pan, or left-drag an object to move it. Middle mouse and Space + left drag pan from anywhere.
- Keep the isometric grid visible, with **G** to toggle it.
- Select visible sprite pixels with a yellow tint, without resize handles.
- Hover objects for a subtle blue tint while keeping the normal arrow cursor.
  Selected objects retain their yellow tint. Occluded silhouettes and occupant
  portraits also provide hover feedback; placement and target-picking modes keep
  their own feedback.
- **Shift-click** adds/removes objects from a selection. **Shift-drag on empty
  ground** adds objects with a selection rectangle; Esc or right click cancels.
  Drag a selected object to translate the group by whole tiles, preserving spacing and fractional
  positions. The whole move succeeds or fails together and shares one Undo.
  Building companions use their normal linked relocation rules.
- **Delete** removes the selected group as one Undo operation, including supported
  building companions. References from scripts or objects outside the group
  prevent the entire deletion. Undo restores both objects and their selection.
- **Ctrl+C / Ctrl+V** on the map or object list copies and previews an independent
  group snapshot, including required companions, saved properties and movement.
  Click to paste; **Esc** or switching tools cancels. Red previews cannot be placed.
  Copies with outgoing references offer **Include referenced objects** or Cancel;
  no links are silently dropped. Destination identities and internal links are
  remapped, building yards transfer and entrances connect to destination roads.
  One Undo restores the previous map and selection. Normal text copy/paste stays
  available in input fields.
- With multiple objects selected, **Group properties → Owner** changes their owner
  in one transaction. Mixed owners are shown explicitly; directly linked
  companions follow the original game's ownership rules.
- **Group properties → Parameter** edits common health, age, needs and character
  attributes. Enter a **Value** and choose **Apply to all** (or Enter). Mixed
  values stay blank until entered; health limits respect every selected object.
  Typing alone does not change the mission. One Undo restores the entire group.
- Select a building to reveal occupant portraits. Drag a portrait onto the map
  to move the resident outside, or drag a resident onto a finished building to
  place it inside. This edits placement without assigning a home or service order.
- Occluded residents, creatures and generators remain selectable through a
  translucent silhouette of their hidden pixels. Palette and object-list icons
  stay in daylight when the map switches to night.
- Follow object references into scripts with a brief, fading highlight on the exact command/event.
- Right-click a command or condition row for **Move earlier / Move later**.
  Delays and event destinations stay with their records; Undo/Redo follows the
  open record. The game sorts commands by delay, using row order for equal delays.
- Drag a compatible resident's order arrow onto a training building to assign
  training or return to its original profession; the game applies it on arrival.
- Assign **Military** to a suitable resident, then drag its order arrow onto an
  owned object to guard it. Buildings use their exterior approach point; Ctrl
  requests attack and Alt chooses ground movement.
- **Ctrl+F** focuses object search. Search by name/class or use **#9** for an exact
  native slot. **Enter** locates the first result; list entries also support keyboard
  activation. Owner and unit-type dropdowns can be combined with text search;
  unit filters match actual villagers/creatures, not generator settings. Unit
  names also appear in list entries and text search. **Reset** clears all filters.
  The result count stays visible, and edits/Undo preserve all filters.
  **F3 / Shift+F3** and the arrow buttons beside the count locate the next/previous
  matching object, wrapping at either end. Shortcuts work on the map, in object
  search and in the object list; script/text editors retain their own shortcuts.
- Identify palette entries, unit-type choices and map objects by sprite thumbnails.
  Palette previews follow the selected owner/type; map-object icons use their
  actual frame and player color. Missing/empty art shows a question mark.
  Images are decoded from the user's game files and cached in memory.
- Inspect class, owner, unit type, exact position, elevation, state and activity.
- **F** fits the map, **Ctrl+0** restores actual size, **Escape** clears selection.
- Remember window geometry, dock arrangement and game folder.
- Remember map zoom, camera position and grid visibility for each mission content
  fingerprint on Save, mission switch and close. Renamed/copied identical MIS files
  share their view; different content does not reuse it. User settings hold this
  metadata separately from MIS files. Missing/invalid settings fit the map with the
  grid enabled. Press **F** to fit the map whenever needed.

## Creating a mission

Use **File → New mission…** (**Ctrl+N**). Choose a title and terrain seed to
create a fresh 192 × 192 grass map, five initialized players and empty script
chains. Titles support up to 63 Latin-1 characters. The map starts at technology
level 5; no campaign objects, orders, messages or script progress are copied.

The placement owner starts at **Player 0**. Placing or moving that player's
residents, creatures and buildings opens the surrounding area using the native
sight rules. Construction sites and other players' objects do not open it.
Deleting an object retains explored terrain; Undo restores the complete edit.

New missions are unsaved until **Save** or **Save As…** chooses a MIS filename.
Creating/opening another mission offers Save/Discard/Cancel. The empty script
editor starts on block 0 at a readable scale; add commands/conditions and draw
connections as usual. Unconnected conditions remain drafts and prevent saving.
Basic player settings are available under **Mission → Players**. Clock, season, technology and starting camera are under **Mission → Settings**. This dock opens automatically when a mission is opened, created or recovered.
An empty file has no starting settlement.
To add one, choose **143 · campfire**, select its owner, enable **Starting village**,
and click clear ground. This creates the native eight-object settlement in one
Undo operation: flag, campfire, two men, two women, hut and water spring.

## Inspecting terrain

Choose **Inspect tile** (**T**) and click a ground cell to open **Terrain cell**.
The cell under the pointer is highlighted in yellow, accounting for terrain
height. The panel shows coordinates, texture and road IDs, elevation, owner,
territory/occupancy masks, blocker count, redraw timer and saved flags. Its preview
combines the current-season terrain and road sprites from the user's game files.
Inspecting alone does not change MIS data or Undo history. The **Road** checkbox
adds/removes a road on the selected cell and recomputes its four neighboring
connections. One edit is one Undo operation and is saved in the native MIS.
Road editing currently supports clear land; occupied/reserved cells, structures,
water and transitional/unknown road states are rejected with an explanation.
Elevation has its own controls below; the remaining properties are read-only.
Connection shapes follow the original
`RecomputeRoadShape` (`0x4183c0`), checked in IDA; the editor authors one cell per
operation and preserves unrelated tile/object/player data.
Masks and flags retain their saved hexadecimal values without guessing bit meanings.

Middle mouse / Space + drag still pans. **Escape**, another tool or closing the
panel leaves inspection mode. The last inspected values remain visible until
another cell is inspected; opening another mission clears them. This tool is
separate from the script editor's **Pick tile** and does not assign script fields.

## Terrain height

In **Inspect tile (T)**, select a cell and use **Raise** / **Lower** beside its
elevation. Each click changes one level and is one shared Undo operation.
Raising applies the original `StampTerrain` gap rules: nearby one-cell gaps
between equal heights may be raised too. Lowering changes only the selected cell.
The inspector, ground marker and saved MIS update with the resulting heights.

At elevation zero the changed cell receives a native water variant; raising a
zero-height cell selects a grass variant. This stamp uses the original direct
texture switches, independently of the terrain brush's edge blending. Heights
are limited to 0–255; outer border cells remain read-only. Objects, occupied or
reserved cells, structures, crop states and unknown data are protected across
all changed cells, including gaps outside the selected cell. A road cannot be
lowered into water. Rejected operations leave both data and Undo/Redo unchanged.
Disabled buttons show the reason in the panel and tooltip.

The rules were checked against `StampTerrain` (`0x41cab0`),
`StampTerrain_CheckValid` (`0x41ca10`) and `StampTerrain_RelaxPass` (`0x41ccf0`)
in IDA. Object coordinates/heights and unrelated tile/player/script data are
preserved; the operation does not advance runtime RNG.

## Height brush

Choose **Height brush** (**H**). Left-drag to raise terrain; right-drag to lower
it, then release to apply. It uses a one-cell-wide path and fills gaps in fast drags.
Each directly visited cell is stamped once per stroke; native raising rules may
also raise nearby gaps. The whole result is one Undo operation. Overlapping a
cell again in the same stroke does not add a second direct stamp.

Preview is green for raising, orange for lowering and red when rejected. The
complete stroke is validated before applying it; a protected cell or affected
neighbor rejects all changes. Cells already at height 0 when lowering, or 255
when raising, are skipped. An unchanged stroke creates no Undo entry. Zero-height
texture switches share a repeatable random sequence within the stroke, without
changing the mission's runtime RNG. Changes to mode/tool, Escape, pan/zoom or
loss of focus cancel an unfinished stroke, as with other brushes.

## Road brush

Choose **Road brush** (**R**). Left-drag adds roads; right-drag erases them.
Release the corresponding button to apply the whole path.
Fast and diagonal drags fill intervening cells with a connected cardinal path.
The pending path is green for adding, orange for erasing and red when rejected.
An invalid cell rejects the entire stroke, with its coordinates and reason in
the status bar. A stroke is one Undo operation; repeating an unchanged stroke
adds no history. Road connection sprites update together when the stroke commits.

**Escape** cancels and returns to selection. Changing tools,
losing focus, zooming, or starting to pan cancels an unfinished stroke. Releasing
outside the map also cancels. Clear land and live bridge sections support roads. The mission is not modified
until the drawing button is released.

## Terrain brush

Choose **Terrain brush** (**B**) and a material: **Grass**, **Light grass**,
**Water**, **Mud**, **Rock**, **Sand**, **Forest** or **Green forest**.
**Ctrl+click** on the map samples that cell’s material, including transition edges,
without painting or changing the brush radius. Unsupported textures leave the
current material unchanged.
Drag and release to apply one Undo operation. The dropdown previews use the
current season's original tile art. **Radius** (0–8 cells) sets a circular footprint;
0 selects one cell. **[ / ]** changes radius while the map has focus. The footprint
matches the original `PaintTextureCircle` distance test and visits cells by row.
Hover previews the complete footprint; dragging combines overlapping circles into
one stroke without duplicate cells. Roads keep their one-cell width. Pending cells
use the same green/red preview and cancellation controls as roads; changing material
or radius cancels a draft. A footprint crossing the protected map margin rejects
the whole stroke rather than clipping it.

Painting uses native `SetTileTexture` / `SetTileTexture_FixNeighbors` and edge
blending rules (checked in IDA at `0x421a80`, `0x421920`, `0x421b90`). Neighboring
cells can change to form transitions, and all those changes share one Undo.
When replacing a whole patch, include its transition cells; overlapping passes
can be needed around shorelines.
The complete result is validated before applying it: objects, occupied/reserved
cells, unsupported terrain and road states are protected, including neighbors
outside the drawn path. A rejected stroke changes nothing. Painting requires a
four-cell margin from the map edge. Heights and non-texture tile data are retained.

Water, mud, rock and both forest types can also be replaced with another
material. Surface changes preserve elevation; painting water does not lower the
ground. Roads cannot be covered with water or an impassable material. Objects,
occupied cells, bridges, crop states and unknown legacy data remain protected.
The eight bases match the original terrain-brush objects in `MapObject::Init`
(`0x435340`); their definitions and visual-variant counts share one typed catalog.
Variants use a repeatable seed, and repainting the same material is a no-op.
This authoring operation does not advance the mission's runtime RNG or start
any villagers' actions.

## Editing objects

Choose an object class in the left **Place objects** panel, select its owner and
(for villagers/creatures) unit type, then click the map. The translucent preview
is green for a valid position and red when rejected; the status bar explains why.
The palette currently contains 121 classes with supported native initialization,
including 20 finished buildings and 17 construction sites. Buildings reserve their full native footprint,
paint their yard and create entrance roads where applicable. Wells, farms,
bakeries and breweries include their native stock records. Select one (or its
construction site) and edit **General → Stored output**: water, milk, bread or
cider. Native stock Set accepts 0–127; production adds cap stock at 24, while wells regenerate only up to 20. Existing
larger values remain intact when opened. Stock changes use Save and Undo/Redo;
this field is finished product, separate from production input materials. Construction sites
create the native rock/wood work piles and their home links. In the editor,
construction sites show a translucent silhouette of the future building; material
piles remain opaque. This visual aid does not change the saved construction state. Move or delete the
site to move or remove its materials together, as one Undo operation. A pile
referenced by another object or script prevents deleting the entire site. Town halls
create seven separate trees, and temples create a separate rock; these remain
independent after placement. The minstrels guild creates a linked flag, which
moves and is deleted with its guild. External references prevent splitting this
linked pair.
Village flagposts (class 98) can be placed, moved and deleted. Edit **Village
name** in the General inspector; names support up to 31 Latin-1 characters.
This is the village's name, separate from the player's name. Changes participate
in Save and Undo/Redo. The game discovers each player's flagpost by ownership.
Campfires (class 143) create two men, two women (age 12) and a hut five cells
above, matching the native constructor, including its four recorded births.
The residents and hut are independent: moving/deleting the campfire leaves them
in place. Enable **Starting village** below the palette to include the native
village flag and spring; placement validates the whole settlement before applying.
**Place similar** uses the ordinary class constructor and resets that option.
Water springs (class 144) paint their native water terrain. Select the water cell
to inspect or move the spring; it does not render a crate. Moving/removing a spring
restores grass at its former cell. These edits include surrounding terrain blends
and share Save and Undo/Redo with the rest of the document.
Mushrooms offer states 0–6 and potions offer red/green/blue variants in the
**Variant** dropdown. The thumbnail, placement preview and saved native object use
the selected variant. Existing mushrooms are also rendered from their state,
matching the original `MapObject::Draw` branch at `0x4384b0` (verified in IDA).
Classes not listed in the palette cannot yet be created.
Existing mission objects remain visible and selectable.

- Scenery snaps to cell centers. Villagers, creatures, calves, cows and chickens
  can use cell centers and intersections.
- Press **Escape** or **S** to return to **Select / move**. Drag an object's visible
  sprite to move it; its original position remains visible until release.
- Scenery moves in whole-cell steps while preserving any original fractional
  offset. Characters can move between centers and intersections.
- **Escape** during dragging cancels the move. Invalid moves leave the document
  unchanged and report the reason in the status bar. Not every active, carried or
  specially linked native object can be relocated yet.
- Select an object and use **Edit → Place similar** (**Ctrl+D** on the map or in
  its object list) to start placing fresh objects with the same class, owner and
  unit type, mushroom variant or potion color. The palette is revealed and its
  search is cleared. Other parameters use native defaults: health, inventory,
  links and script references are not cloned. Only classes, unit types and variants
  already supported by the palette offer this action. Escape cancels; each placed
  object is one Undo operation.
- Right-click a visible object in Select / move mode for **Place similar** and
  **Delete object**. The menu selects the object under the pointer without moving
  the camera. The keyboard context-menu key opens it for the current selection.
  Placement and script-picking modes keep their current tool.
- **Delete** on the map or in its object list removes the selected supported
  object; **Edit → Delete object** is also available. Active, carried, unsupported
  or externally referenced objects are rejected with an explanation in the status
  bar. Linked companion pairs are removed together. Delete in text fields and the
  script panel does not delete the map selection.
- **Ctrl+Z** undoes and **Ctrl+Shift+Z** / **Ctrl+Y** redoes. Placement and movement
  each count as one operation, including associated native metadata changes.
- New objects receive real native slots immediately, shown as `#slot` in the
  object list. There is no `slot = -1` workspace state or Refresh step.
- **Ctrl+S** saves a custom MIS. Campaign missions loaded from `missions.box`
  prompt for a separate MIS filename. **Save As** always writes a separate chosen
  file. Unsaved changes prompt before opening another mission or closing.
- Saves use atomic replacement. If the source MIS changed externally, use
  **Save As** to retain both versions.

## Object properties

Select an object on the map or in the object list. **Object inspector** is a
separate dock from **Mission objects**: drag its title bar to move or detach it,
and use **View → Object inspector** to reopen it. Its position, floating size and
preferred tab are restored on the next launch. The selected object's thumbnail,
name, class and owner remain visible above the tabs.

- **General**: coordinates, owner, unit type, elevation and appearance/state.
- **Stats**: health, age, needs and character attributes.
- **Behavior**: class-specific gate/generator controls, current activity and supported orders/targets.
- **Links**: saved object links and script references.

Only applicable tabs are shown. Changing selection retains the preferred tab when
available; navigation, docking and tab changes do not modify the mission.

Spell availability is edited under **Mission → Spell availability**, independently
of the selected object. Wizard and Priest tabs show all five saved players,
including neutral Player 4. Each column has All/None controls for that caster
type. The flags are shared by the player's casters; computer-controlled casting
follows separate AI rules. OK applies the whole table as one Undo operation;
Cancel leaves it unchanged. Unknown table bytes and noncanonical true values
remain intact unless the corresponding availability changes.

Casting energy remains under **Stats → Intelligence / Maximum intelligence**.
These are the original attributes spent by casting, without a separate mana
field. Spell availability does not change energy or interrupt units.

Verified class-specific state fields have concrete names: **Door pose**, **Cloud
phase**, **Farm animation**, **Mushroom effect**, **Unlocked spell**, **Script flag**,
**Generated count**, **Work points remaining** or **Appearance frame**. Appearance
choices and thumbnails come from the object's actual sprite file. Remaining
unreviewed classes retain **State (raw)**; the full property audit is ongoing.

For **144 · water spring**, General exposes **Water level** (Empty, 1/3, 2/3,
Full) separately from **Visitor reservation**. Only a full spring supplies water.
Changing its level also updates the water image. A reserved spring shows its
remaining timeout as **1–256 slow updates**; the running game decrements this
only while the spring is full. These are slow AI updates, not individual world
ticks. The reservation flag makes water-source searches skip the spring; it does
not assign a visitor. Normal refill releases the reservation. Moving/removing a
filled spring also transfers/clears its water image. All edits support shared
Undo, Save and reopen; nonstandard loaded values remain intact until changed.

**Damage immunity** exposes the original invulnerability flag. It blocks damage
through the game's TakeDamage handler; health remains independently editable and
explicit deletion is still possible. **Fertility** uses the original 0–100 normal
range. Existing nonstandard fertility values are preserved on inspection/no-op
edits, rather than silently clamped.

The inspector edits:

- **Owner**: player 0–4, including native color and directly linked ownership updates.
- **Unit type**: supported villagers, creatures and generators. This retains the
  object class; unsupported active/linked transitions are rejected atomically.
- **Elevation**: object height, independent of terrain height. Buildings,
  contained objects, cargo and linked companions can restrict changes.
- **State / variant**: named choices where recovered, otherwise a byte value.
  Mushroom choices show their appearance and effect; potion activities show color
  and effect. Both use the same names and sprite previews as the placement palette.
  This does not start an activity or rebuild collision/construction state.
- **Health and age**: current/maximum health for objects with health, plus the
  saved age counter for villagers and creatures. Health cannot exceed its maximum;
  lowering the maximum below current health is rejected.
- **Needs**: villager food and water reserves on the native 0–255 scale.
- **Character**: villager intelligence, personal wealth, lawfulness, faith,
  happiness and fertility, including saved maximum values where present.
  These fields are hidden for other classes. Scroll down inside the inspector
  to reach all groups; the wheel over a stat scrolls the panel instead of changing it.
- **Activity**: supported generator enable/disable, magic-gate poses/transitions,
  levers and potion colors. Other classes' activities are displayed read-only.

Statistics edit the saved initial state. Changing age does not change unit type,
and changing health or fertility does not execute death or reproduction actions.
Other saved fields remain untouched.

Edits apply immediately and share Undo/Redo with placement and movement. Numeric
input is committed before saving or closing, including when Enter was not pressed.
Unsupported changes restore the previous value and report the reason in the status
bar. Mouse wheel over a property does not change its value.

**Behavior → Assigned job** lists the native `SexTypes.jobs` choices for the
selected unit type, plus **No assigned job**. For example, male peasants support
construction, female peasants support milking, priests support burial, and builders
support maintenance. Values saved outside that type's list are shown as stored
values rather than silently rewritten. No jobs are offered for scenery.

Changing a job follows `MapObject::SetJob` (`0x438220`): current activity, action,
work links and serialized paths are preserved. Leaving the military job clears
its native follow/attack-order flag. **Stand still** suppresses normal decision
making for non-neutral villagers, including seeking food and water while their
reserves continue to deplete; it does not interrupt a current action or path.
Logging and hunting are separate action mechanisms, not invented job values.

The **Combat** group edits the current combat target of supported residents
(class 103) and creatures (class 104): choose a present object in the dropdown
or use **Pick from map**. This includes zombies, wolves, wasps, bats, giants,
ogres and vampires.
**No combat target** clears that reference. Map picking validates the candidate;
an invalid click keeps the picker active and displays the reason. Changes share
Save and Undo/Redo, including attacker-counter updates on both targets.

This uses the checked `SetTarget` (`0x43f440`) and `UpdateDestFromTarget`
(`0x4559c0`) field transitions with explicit targeting and ally alerts disabled.
Jobs, work orders, paths and animation phases are retained; the running game
handles the attack. Giant and vampire speech cooldown changes follow the native
transition, including the separate vampire branch when the target carries a cross. Other action orders (such as harvesting via `SetAction`)
are not editable yet. Units inside buildings, carrying resources or unable to
attack cannot be given a new combat target. Existing malformed references and
inconsistent attacker counters are reported without partial changes.

The **Object links** group lists nonempty saved references such as home, spouse,
work object and attack target. Double-click a valid row (or press Enter) to select
and locate that object on the map. Invalid and absent targets are marked and cannot
be followed. Links are read-only; viewing or following them does not modify the MIS.

## Mission scripts

Open **View → Mission scripts** (**Ctrl+E**) to edit the mission as a node graph.
The panel can be docked or detached into a separate window. Use `--scripts` to
open it at startup.

- Edit commands, conditions, event connections and the current block.
- Object choices use the live map: placed objects appear immediately with their
  native slots. No export or Refresh is needed.
- Select a map object to see every explicit script reference in its inspector.
  Double-click a reference (or press Enter) to open the exact command or condition
  in its chain and block. The list updates after edits and Undo/Redo. Multiple
  fields referring to the same object in one record count once. Unknown packets
  are reported as an incomplete check; native object/player links are not listed
  in this script-only view.
- **Pick from map** beside an object-slot field assigns the clicked sprite's native
  slot to that field, as one shared Undo operation. **Escape** cancels. Empty map
  clicks do not assign a slot; picking does not move the object. Closing the form,
  hiding the script panel, changing tools or changing the mission cancels a pending
  pick. Object classes and non-object property values do not offer this button.
- **Show tile** centers the map on a command/condition's coordinates and marks the
  ground cell in yellow, taking its height into account. Outside coordinates report
  a message without moving the view. Click the map, press Escape or change tools
  to clear the marker. Navigation does not change the mission or Undo history.
- **Pick tile** in a coordinate command or the object-at-tile condition highlights
  the ground cell under the cursor and fills X/Y together from one map click.
  Terrain height is taken into account. Both coordinates share one Undo operation;
  Escape cancels and clicks outside the map are ignored. This changes script
  parameters, not the terrain or object positions.
- **Show on map** in command/condition properties selects and centers its referenced
  object. Records with multiple explicit targets offer a choice. Runtime selection
  (`slot 0`) is not treated as the editor selection; absent slots report an error.
  Pending fields are committed before navigation.
- Map edits and script edits share **Undo/Redo** and **Ctrl+S**. One MIS contains
  both; there is no separate script save step.
- Pending script fields are committed before saving or switching missions.
- Block positions survive closing and reopening and participate in Undo. Layouts
  live in the application's user settings, separate from game files, and are keyed
  by a SHA-256 fingerprint of the complete MIS content. Renaming or copying an
  unchanged mission retains its layout; externally changed content does not reuse
  it. Saving an edited mission also remembers the layout for its new content.
- Arranging blocks does not mark a MIS as modified. Layouts are remembered on Save,
  mission switch and close, without requiring a separate layout save.

Rendering currently uses static object poses; animation and full terrain/object
occlusion are not final.

## Mission checks

Use **View → Mission checks** (**F7**) or **Check** in the script panel. The single
results panel updates after edits, Undo/Redo and mission switches. Double-click a
result or press Enter to open its exact command, condition or block. `--checks`
opens the panel at startup.

These are static script diagnostics, including invalid command player IDs,
unsupported command/condition or catalog IDs and missing object references. Object
references in property values use their typed meaning, not the field's label.
Errors and notes are displayed separately. A missing object may be created at runtime;
checks do not simulate the mission or add a save-confirmation step. Native format
constraints still apply when reading or writing MIS files. No game data is changed
by checking or navigating results.

## Verification

```sh
BB_GAME_DIR=/path/to/game ctest --test-dir build --output-on-failure
QT_QPA_PLATFORM=offscreen ./build/BBMissionEditor --game-dir /path/to/game M1.MIS --smoke
QT_QPA_PLATFORM=offscreen ./build/BBMissionEditor --game-dir /path/to/game M1.MIS --screenshot build/M1.png
```

Campaign verification checks byte-for-byte round trips of all 30 missions and map
dimensions. Editing tests cover real mouse placement/dragging, rejection of an
occupied cell, Escape cancellation, character intersections and half-cell moves,
byte-exact Undo, native save/reopen, external-write conflicts and cancelled close.
Variant checks cover all seven mushroom states, three potion colors, invalid
initial values, preview/render agreement, state edits, Undo and native saving.
Thumbnail checks cover palette/list availability, changing unit types and matching
new-object previews. Camera checks cover reopening, renamed content, independent mission views,
rapid mission switches, edited-file saves and invalid settings.
Place-similar checks cover Ctrl+D, palette synchronization, cancellation, fresh
slots, unchanged original references and byte-exact Undo/Redo.
Deletion checks cover the actual Delete shortcut, script references, linked pairs,
byte-exact Undo/Redo, vacant-cell reuse and save/reopen.
Property checks cover ownership, subtype stats, height, state, generator activity,
unsupported transitions, inspector synchronization and pending input on Save.
Script reference checks cover multiple occurrences, command and condition
navigation in both directions, duplicate fields, live updates, pending input,
missing targets and unknown-packet reporting. Mission-check tests cover live diagnostics, record/block navigation, Undo, mission
switches and saving without extra dialogs. Map picking checks use real sprite
clicks and cover Escape, no accidental movement, shared Undo and closed forms.
Tile picking checks cover command/condition coordinates, atomic X/Y Undo,
elevation-aware hit testing and points outside the map. Tile navigation checks
cover marker location, raised ground, Escape, unchanged history and invalid targets.
Script integration checks cover live object references, shared Undo/Redo, pending
field commits, layout-only history and native save/reopen. Layout checks cover
reopening, renamed/copied missions, changed content, Save As, reset and malformed
cached coordinates.
Automated UI runs use temporary preferences and do not change source missions or
game files. Without `BB_GAME_DIR`, game-dependent UI tests are skipped. Recovery
tests use generated missions and temporary folders and do not require game assets.

## Source provenance

`core/` contains an independent copy of the typed MIS structures and native-map
operations previously verified in BBScriptEditor and BBTiled. `assets/` contains
the existing BOX/MFB/palette readers and sprite tables. Namespaces were separated
for this application; these are local source files, not links or runtime imports.
`scripts/` is an independent local copy of the node editor and recovered catalogs,
adapted to the shared document. `resources/` contains recovered labels only, not
original game art or mission text.
No changes to the existing editor projects are needed to build this project.

## Player settings

Open **Mission → Players** to edit names, gold, colors and human/computer control
for players 0–3. Player 4 remains neutral. Player 0 is always human-controlled in
the original game. Names support up to 63 Latin-1 characters and are separate
from village names. Color changes update existing owned objects and future
placements. All rows apply together as one Undo/Redo operation; Cancel changes
nothing. Other saved player data is preserved.

Moving a building removes terminal paving at its former doorway, preserves
through roads/junctions, and connects its new entrance to nearby roads. The
complete move, including roads and associated objects, shares one Undo operation.

## Clock, season and starting camera

Open **Mission → Settings**. Edit **World tick** directly, or choose **Season** and
**Day / night**. The original game derives these from the clock: 2880 ticks per
season, 11520 per year, night starts at tick 2240 within a season. The editor shows
the resulting year/season and refreshes seasonal/night artwork. Changing the clock
preserves existing script start times and does not simulate the world.
The same panel edits the mission title and saved technology level.

Under **Player's starting view**, **Pick from map** selects a ground cell,
**Use current view** saves the editor viewport's center, and **Show saved view**
navigates to it without changing the file. This writes the native MIS camera,
including its target and zeroed movement/velocity, independently of editor zoom
and window preferences. Camera and clock edits support Save and Undo/Redo.

To rename a village/base, select its **village flagpost (98)** and edit
**General → Village name**. This is separate from the player name in Players
and the mission title in Settings.

## Disease settings

**Mission → Settings → Disease / fire threshold** edits the saved threshold for
certain random disease/fire checks. Eligible checks compare a roll from 0–99 with
this value. Zero disables those checks; 100 or more always passes their chance
test. This is not a probability of infecting every resident each tick and does
not disable other causes of disease or fire. The saved byte range is 0–255.

Select a villager, cow, chicken or corpse and use **Stats → Disease** to edit its
saved state: **None**, **Flu**, **Lurgititis** or **Plague**. Health stays a separate
parameter; the original game applies later effects after loading. Existing unknown
disease values remain intact until explicitly changed. Both controls support the
shared Save and Undo/Redo history.

**Mission → Players → Player restrictions** exposes the original bans on
building, attacking human players and attacking computer players, separately
for players 0–3. These settings are saved with the mission and support Undo.
Technology is global: the original editor describes levels 1–5; level 0 hides
the game's build bar. The selector offers these values only. Existing byte values
above 5 are displayed as a disabled Stored value entry and preserved until an
explicit supported level is selected.

**Mission → Spell availability** provides separate Wizard and Priest tabs for
all five saved players. These settings control the spell ring, support Save and
Undo/Redo, and do not change individual units' actions or energy.

**Mission → Players → Special rules** edits the
original per-player Exploding cows, Farting, Burping and Possession flags.
These settings support Save and Undo/Redo; their effects occur during gameplay.

**Mission → Settings → Briefing background** selects one of nine original
briefing images by filename. MIS versions before 1.20 display **Random on load**,
matching the original game. Changes support Save and Undo/Redo. Background images
remain in the user's game resources.

Select an existing generator or zombie tomb and open **Behavior → Generation**.
Edit the period (native slow updates), population limit, current timer and initial
unit destination. Ordinary generators also expose generated class/unit type and
an emission limit (0 = unlimited) with its saved counter. Activity 0 enables and
1 disables ordinary generators. Zombie tombs always create neutral zombies at
night and count zombies of all players. Both destination coordinates must be
nonzero for the game to issue a movement order. Changes support Save and Undo/Redo.

The placement palette includes **171 · configurable object generator**,
**191 · zombie tomb**, and **226 · hive-backed object generator**. Place one, then
configure it under **Behavior → Generation**. Ordinary generators and zombie tombs start with the native zero population limit.
Hive placement defaults to a Wasps preset (limit 3, period 16 slow updates); choose
Native defaults in the palette for an unconfigured hive. The ordinary generator appears as a **G**
marker in the editor because it is invisible during gameplay; the marker is also
used for selection and placement preview.

Under **Behavior → Generation → Orders for spawned units**, select a target object
and choose **Target order** or **Combat target**. These values are inherited by
new units before their initial movement order. Creature generators also expose
named prey player, class and unit-type filters. Default values retain native
prey-search rules; player labels account for the game's one-based filter encoding.
Target order uses the native forced-order state even with no target selected.
These settings support Save and Undo/Redo.

The **Wasps** hive preset uses the selected Owner, spawns creature subtype 24,
allows normal prey searches and replenishes casualties up to the population cap.
It is an editor placement preset; the original constructor remains unchanged.
Creating and configuring the hive is one undoable placement.

In Select / move mode, a click selects an object; clicking empty space clears
selection. Dragging empty space with the left button pans while keeping the
selection and inspector. Dragging an object moves it with a distinct move cursor.
Placement, terrain painting and map picking retain their own left-button actions.
**Pick from map** in Orders for spawned units highlights the hovered object and
keeps the generator selected after choosing its target. Escape, right click,
switching inspector tabs or hiding the inspector cancels picking.

The palette also includes **199 · magic gate** and **210 · mission flag lever**.
For a lever, **General → Script flag** selects a flag from 0–31; its switching
animations set or clear that flag during gameplay. Static on/off poses are visual
saved states. Gate opening/closing animations change its collision blocking.
For a magic gate, **Behavior → Initial state** sets Closed, Open, Opening or
Closing and updates its passage blocker together with its pose. Reselecting the
current state preserves saved animation progress. Raw script Set activity keeps
its original pose-only semantics. Magic gates are barriers, not paired teleport
exits. The editor previews stable open/on poses and preserves saved passability
when moving a gate. Placement and supported movement/deletion use shared Undo.

**70 · bolt trap launcher** creates its linked **71 · trap bolt projectile**.
**128 · bolt trap construction site** creates one linked wood work point on a
construction tile. Move or delete the parent to handle both objects together;
Undo/Redo restores the full operation. The editor renders the trap's facing and
its loaded/fired sprite using the original Draw rules.

Wasps from the hive preset initially have **47/60 HP**. Native creature creation
starts at 200/255 health; assigning the wasp subtype preserves that fraction of
its 60 maximum health. The hive's own 30/30 HP does not determine offspring HP.

Walls, fences and gates
-----------------------

The placement palette supports stone walls (29), stone arches (82), fences
(129), wooden gates (169), and their construction sites (122, 130, 170).
Creating, moving or deleting a finished section updates neighbouring section
shapes using the original game's connection rules. Construction sites create
their native material work point; moving or deleting a site includes that
work point in the same undoable operation.

For an ordinary gate, **Behavior → Passage mode** selects Always open,
Automatic — closed or Automatic — open. Newly built gates in the original game
start Always open with closed pose 0, then open over two game updates. The editor
shows the saved pose without advancing the world; General → Door pose edits that
initial pose independently of the passage mode. Villagers of any owner open an automatic gate on contact;
they do not need a gate-use order. Draw a movement destination beyond the gate.
The gate waits until its tile is unoccupied before closing. The Passage delay
holds a temporary blocker; Close delay controls the automatic closing timer.
Both use saved tick values. Switching gate mode is a direct player control in
the game, independently of resident orders.

Ordinary gates can be relocated with their saved mode, pose and timer. A temporary
passage blocker follows to the new cell and expires there during gameplay. Wall
connections update at both positions. Overlapping colliders, occupied destinations,
invalid saved states and units actively targeting a gate prevent ambiguous moves.

Saving and recovering a mission
------------------------------

Before replacing an existing mission with changed contents, Save atomically
writes its previous contents to `<filename>.bak`. Saving unchanged contents
keeps the existing backup. If the backup cannot be written, the mission is
not replaced and edits remain unsaved. This keeps one previous version, not
a history of every save.

To recover it, use File → Open and select the Mission backups filter. Saving
an opened `.MIS.bak` suggests a separate `.recovered.MIS` file. Backups contain
mission data; editor-only graph positions are stored separately.

Unsaved document edits are checkpointed every 1.5 seconds while editing, in a
separate recovery folder under the application's local user-data directory.
The original mission file is never changed by checkpointing. On startup, the
editor offers snapshots left by stopped sessions; **File → Recover unsaved
missions…** opens the same list later. **Later** keeps a snapshot; **Delete
snapshot** removes it after confirmation. Running editors' snapshots are excluded.

Recovery includes map edits, script drafts with unconnected conditions, and
graph positions. It restores the original saved baseline and external-change
protection; Undo history starts at the recovered state. Conditions still need
connections before normal MIS saving is allowed. A successful Save, mission
replacement or confirmed close removes the live session's snapshot. Cancelling
close keeps it. Text still being typed in a field has not yet become a document
edit and is not checkpointed. Edits since the last checkpoint can be lost in a
crash; the timer normally runs every 1.5 seconds while edits are pending.
Recovery files use atomic replacement and a checksum; unreadable snapshots are
retained until explicitly deleted. Automated smoke/screenshot runs disable recovery.

Bridge sections
---------------

Place class74 to add a bridge section on clear land or water. Adjacent sections
connect automatically, including sections owned by different players. Use the
road brush to draw the route across the bridge: the section and its road are
separate native map data. Moving a water crossing transfers its road; removing
a section clears its bridge flag and updates neighbouring sections. Occupied
or reserved sections cannot be moved or removed.

Additional scenario objects
---------------------------

The palette includes target213, fountain of youth214 and graveyard fences219/220.
Fountain previews follow the mission season. Graveyard fence219 connects to
219/220 using the native rules: placing or deleting220 does not itself trigger
a neighbouring219 refresh. Shrubbery215, chair216 and graveyard variant220
previews use their saved State / variant.

Building display and movement
-----------------------------

Buildings and construction sites show their native footprint when selected,
placed or dragged: yellow for selection, green for a valid destination and red
for an invalid one. Other objects do not show tile footprints. Bakery previews
include the original separate sail layer, including palette icons and placement
ghosts; the map uses the saved animation phase.

Moving a building transfers its yard textures and edge variants. Vacated cells
receive the displaced destination terrain; overlapping moves use a snapshot so
the patch is not duplicated or smeared. Roads, elevations, visibility and native
collision flags follow their separate rules. The whole move is one Undo.

The upper bar keeps its height when brush options appear. Open commands are in
the File menu. Menus and the bar have icons. Wheel zoom anchors to the current
cursor position in every map tool. Ordinary edits retain unchanged tile items;
large terrain or lighting changes rebuild the background together.

Held artifacts
--------------

Select a villager or creature and open **Behavior → Held artifact**. Choose an
existing artifact from the list or use **Pick from map**. **Drop item** returns
it to the unit's location. Editing requires a living unit outside buildings.

Supported artifacts are the silver/gold goblets, holy sword, helmet of strength,
ring of fire protection, shield of the gods, crucifix, magic key, shovel, cloak
of invisibility and ring of absolute power. Gold piles and potions are consumed
on pickup and are not held artifacts.

Carried artifacts stay in the object list with a carried label and a link back
to their carrier; they are hidden on the map as in the game. Moving the carrier
moves its artifact. Assign, replace, drop and deleting the carrier are atomic
Undo operations. Deleting a carrier drops its artifact; an item still held by
a unit must be dropped before it can be deleted directly. Native cloak flags
are updated together. Resource cargo and corpse/prisoner transport use separate
mechanics and are not editable through this group.

Resource cargo
--------------

Select a villager and open **Behavior → Resource cargo**. Choose grain, apples
or raw milk, or select **No cargo** to remove the load. Changes support Undo/Redo.
Editing requires a living, idle villager outside buildings with no active
order or target. Held artifacts remain unchanged.

After loading in the game, the villager seeks an owned finished receiver:
grain supplies 3 stock to a bakery, apples 4 to a brewery, and raw milk 4 to a
farm. Stock saturates at 24. These are fixed production loads, not an editable
quantity. The inspector warns when the Stand still job prevents delivery.
Corpse/prisoner transport and other saved resource states remain read-only here.

For an existing prisoner escort, **Release prisoner** releases and pardons the
prisoner using the game's no-prison release behavior. Both units must be living,
idle and outside buildings without active orders or paths. The operation clears
the prisoner's crime/timer, stops the prisoner and resets its job, preserving
the carrier's dormant work link. It supports Undo/Redo. This does not author a
new arrest, cancel an active path, or drop a corpse.

Corpse appearances
------------------

Select class 58 **corpse** and choose **Corpse appearance**: 37 named variants
cover human bodies, skeletons, animals, creatures and special death animations.
The skeleton is the default. Map, placement preview and thumbnail share the
native activity/state sprite rules. Death animations begin at their initial
frame; butchered cow remains use the native final frame. Creation supports
Save/reopen and Undo/Redo. The deceased human type is stored in state, separate
from the live-unit type field.

To change an existing body, select it and use **General → Corpse appearance**.
The choice preserves the saved animation frame, decay timer, disease and any
transport links. It does not restart the animation. **Place similar** selects
the same appearance for a fresh object with placement defaults. Nonstandard
saved work/movement activities require their own cleanup and cannot be replaced
through the appearance field.

These are ordinary temporary game corpses. They retain the native decay timer;
they are not permanent scenery. A nearby priest with Bury corpses assigned can
collect and bury one, producing a grave cross. A long journey can outlast the
corpse's remaining lifetime.

Movement orders
---------------

Select a villager or creature, open **Behavior → Movement**, click **Move to…**,
then point at the map. A cyan line previews the route and the destination text
shows its endpoint. Click to record the order; Escape cancels without edits.
The unit walks after the mission is loaded in the game. Interrupting an attack
first applies the game's snap to the saved attack destination; the preview
starts there. Other movement orders retain the starting position. Selecting a moving unit shows its saved route.

**Hold position after arrival** assigns Stand still, matching the game's manual
move command. This also stops the AI from seeking food and water. Uncheck it
to keep the currently assigned job; an existing Stand still job remains until
changed explicitly. The checkbox is hidden for types that cannot hold position and for neutral
player 4, whose AI ignores this job. These units keep their assigned job.
A movement order clears the combat target and updates that object's attacker count, while
preserving cargo and held items. Assigning a new goal, stopping and Undo/Redo
share the mission's normal history and save file.

Move to also interrupts exterior work using the game's activity cleanup:
harvesting and the three work activities that release work-object links update
their related object together. Other activities retain the links the original
game retains. Animation progress, timers and already collected cargo are kept.
Attack activity 7 also uses native cleanup: it snaps to the saved goal and
fractional position while retaining animation progress, timers and the work
link. Punishment remains unsupported; invalid work links reject the whole
order without partially cancelling work.

Select a villager or creature and use **Behavior → Movement → Stop movement**.
The unit snaps to its tile center, its travel action clears and the destination
reservation moves to that tile. Assigned job, combat target, cargo and stored
path data are preserved. AI can choose another task after loading; stopping is
separate from assigning Stand still. The operation supports Undo/Redo.

Stop movement does not interrupt a work animation; use Move to to replace a
supported work activity. Move to also accepts a unit inside a finished building:
choose a destination outside to leave. Its home registration and the building's
contents remain. The containing-building reference stays until the game's
normal movement updates it. Invalid interior references reject the order.
Picking an interior tile can also author plain movement into a building. This
does not request a service, training or another object interaction.
If the current tile cannot be reserved, the button explains the rejection; native
search for an alternate stopping tile is not implemented yet. An inactive
saved path no longer prevents releasing a prisoner: native stopping retains
that allocation too.


Work orders
-----------

Select a male or female peasant younger than 88 and use **Behavior → Work orders
→ Harvest wheat…**, then click ripe wheat on the map. Invalid targets show a
reason and leave the picker active. Escape cancels. The order shares Save and
Undo/Redo and retains the assigned job; it does not assign Stand still.
The original game follows the saved path and starts harvesting on arrival.

An already-reached wheat field starts harvesting immediately in the saved state,
including the reciprocal wheat/resident link and animation timer. Merely placing
a resident on the wheat tile is a different native state: without a reached
reference or stored path, the native command stops without starting harvest;
the editor reports that outcome. Carrying resources, unripe/busy wheat and
unsupported resident types are rejected without partial changes.

Wheat and apple gathering have explicit work-order workflows. Construction,
cow handling, training and service orders remain under development. Combat targets and job
values are separate controls.

Wheat has a **Crop stage** choice when placing it and under **Behavior** for an
existing field: Freshly sown, Growing, or Ripe / ready to harvest. The preview,
map sprite and saved frame follow the selected stage. Changing the stage of
wheat being harvested or withering is blocked to preserve its active links.
After loading, the game continues seasonal growth normally; setting a ripe
stage does not override later seasonal withering.

**Behavior → Work orders → Harvest apples…** assigns an ordinary apple tree
(class79) to a young adult peasant. It retains the assigned job and uses the
saved native route. The game gathers the apples, creates the regrowth object
and delivers the cargo to an available brewery; delivery adds4 stock and starts
brewing. Saplings and already collected trees cannot be chosen.

If the peasant has already reached the tree, gathering begins immediately in
the saved state. The editor completes the consumed tree's removal and clears
its object/selection/group references as the game does at the end of a tick.
The whole operation can be undone, including restoring the consumed tree.


Map previews and orders
-----------------------

Saved rain and thunder clouds include their separate dark cloud, rain/lightning
and upper cloud layers, with the original frame selection and vertical offsets.
These layers are shared by map sprites, paste previews and object thumbnails.
Stone launchers also include the separate top, oriented from their saved heading.
Fireballs and bombs include their core and flame layers, using the saved flame
animation counter independently of their flight or impact state.
Spell projectiles use their saved direction and animation phase, including
direction wrapping at the end of the native heading range.

The Work orders area now has one order dropdown and one **Choose target on map…**
button. Unavailable orders are muted, including the closed dropdown label.
Changing order cancels an active target picker. Valid target objects are tinted
cyan and labelled with the action; the saved destination object is highlighted
when selecting its resident. Resource cargo is cleared through **No cargo** in
its dropdown; there is no duplicate Clear button.

Disease now displays the original animated **buzz.mfb** fly overlay on residents
and supported corpse poses. The preview animation does not advance mission ticks
or dirty the document; livestock keep their native visual behavior. Flagposts
include the separate player-colored flag layer in the map, palette and placement
preview. Saved flag animation phases also appear in mission-list and inspector
thumbnails. Actors walking in saved missions use their saved direction and walking
phase instead of a fixed idle frame. Work/attack pose coverage and contextual object actions from the movement
gesture remain in progress.

Select a living resident or creature in an idle/walking pose to show the curved
rotation arrow. Hold the left mouse button on the arc and move around the actor:
the sprite previews the direction without changing the document. Release to
commit one **Rotate actor** history entry; Escape or losing focus cancels.
Saved pose/animation state, position, path and reservations remain unchanged.
Native idle human state selects a random pose, not a direction. Stationary actors retain their native idle artwork and saved pose; heading
changes do not substitute walking artwork. The arc hides during
placement, picking and terrain tools. Work/attack poses remain a separate
rendering/rotation coverage item.

The rotation control is foreshortened into the isometric ground plane (39:20).
Its clockwise arc denotes rotation; there is no separate facing notch. The Mission objects owner/type filters and Reset use
a common control height, including after mission changes and icon refreshes.

When assigning movement, hovering an actual mushroom or potion sprite previews
**Consume**. Clicking saves the native consumption order; its effects happen in
the game on arrival. Hold **Alt** to choose ground movement instead. Consumption
of an already-reached item is still unsupported and reports an error without
changing the mission.

For a selected idle/walking actor, drag the small straight arrow beside the
rotation arc to a tile or object, then release to assign the order. Cyan object
highlighting and an action label preview the selected target. **Escape** or
right click cancels; **Alt** targets the ground through objects. The sprite
itself still drags to reposition the actor. Ground movement, artifact pickup,
consumption, crop harvesting, cow orders and individual physical combat targets
currently use this gesture. Hold **Ctrl** to request an attack explicitly (for
example, against a tree); hostile vulnerable targets are recognized automatically.
A dotted line marks the combat target, rather than claiming a computed pursuit
path. The edit sets the selected actor's target, as the Combat target inspector
does; it does not issue a live player command or alert nearby allies.
Construction and guard orders are also supported; unsupported actions report an
error instead of silently assigning a different action.

The rotation arc and order arrow scale with map zoom, together with the actor.
Clearing the selection removes its route, object-target tint/label and combat
connector; these overlays also clear when selecting an unrelated object.

Both actor handles are now half their former size, including their hit areas,
and scale with map zoom. Walking residents and creatures can be repositioned:
the editor rebuilds travel from the new position while preserving its goal,
job and object action. Preview changes do not edit the mission; Escape restores
the original route. Related travelling actors targeting a moved object also get
new routes, and combat pursuit coordinates update. These edits share one Undo.

To send a new resident into a building: press **Escape** to leave placement,
select the resident, drag the small straight arrow onto an owned building and
release when it highlights **Visit**. Dragging onto an owned campfire instead
shows **Rest by campfire**. The original game decides when to sleep (at night,
after reaching the fire on a free non-water tile). Visits retain the actual
object reference and use the native building entrance/interior destination;
Alt still forces plain ground movement. Visiting does not train a profession,
assign a permanent home, or force immediate sleep. Repeating the campfire order
on its already-reached tile keeps the native resting target without inventing a
path. A ready spring on the already-reached tile immediately adds 48 water
(capped at 255) and starts refilling; unready springs do not give water. Stale
reached references on other tiles still require travel. Other building service
effects on immediate arrival remain under development.

A selected **builder** can repair an owned damaged finished building by dragging
the order arrow onto it. Hold **Ctrl** while hovering/releasing to choose
**Demolish** instead. Both commands keep their native travel/arrival behavior,
including starting work when the builder is already inside. Repair assigns
Maintenance; demolition preserves the assigned job. The action label remains
Repair/Demolish after work starts, even if the builder also carries resources.
