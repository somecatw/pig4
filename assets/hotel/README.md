# Hotel assets

Each room is self-contained for baked geometry, but door/window models are global
styles shared by all rooms:

```
building.json                   # room grid cells, portals, building transform
styles.json                     # PH_DOOR_<style> / PH_WIN_<style> -> shared asset
dev/                            # cross-room screenshots / temporary test assets
shared/props/
  door_9.obj                    # canonical source: X width, Y height, Z thickness
  door_9_engine.obj/.mtl
  Door_9_*.png
  window_1.obj
  window_1_engine.obj/.mtl
  Window_1_*.png

room_301/
  room_301.obj                  # 3ds Max source, contains PH_* markers
  room_301_engine.obj/.mtl      # pig4 runtime room
  *_VRayCompleteMap.png         # baked room textures
  room_301.markers.json         # generated from PH_* markers
  sprites/<id>.png              # alpha-tested 2D sprites
  dev/                          # screenshots, old tests, unused bake iterations
```

## Building placement

`building.json` places rooms on a grid:

```json
{
  "scale": 28.0,
  "flipX": true,
  "floorOffsetY": -2.3328,
  "anchorRoom": "room_301",
  "rooms": [
    { "id": "room_301", "cell": [0, 0, 0], "yaw": 0.0,
      "scene": "room_301/room_301_engine.obj",
      "markers": "room_301/room_301.markers.json" },
    { "id": "room_303", "cell": [1, 0, 0], "yaw": 0.0,
      "scene": "room_303/room_303_engine.obj",
      "markers": "room_303/room_303.markers.json" }
  ]
}
```

`cell = [col, row, floor]` maps to X / Z / Y. An optional `label` overrides the
room-name label for non-room spaces such as the third-floor west corridor.
Do **not** write per-room translations: RoomManager computes each room's
non-PH AABB and normalizes its min/floor corner to the cell. The cell size is the per-axis maximum room AABB.
The anchor room keeps its original world position; every other room is placed
relative to it. `PH_*` geometry is skipped by the loader and therefore never
contributes to the placement AABB. Irregular rooms (the pool) will get an
explicit override later.

Current 1F west wing: `room_1wcorridor` is cell `[2, 0, -2]`, and
`room_lobby` is cell `[2, -1, -2]` (the lobby sits on the corridor's
front/connecting side; its north wall opening lines up with the existing
`1W_lobby` door).

Current 1F east wing: `room_1ecorridor` is cell `[2, -2, -2]`, reached from
the lobby through `lobby_ec`. It contains the first stairwell; its
`verticalLinks` entry connects it to `room_2ecorridor`.

Current 2F east wing: `room_2ecorridor` is cell `[2, -2, -1]`, directly above
the 1F east corridor. The stair opening is represented by the same vertical
link, so both rooms join the render/collision sets when either is current.

Current 5F west wing: `room_5wcorridor` is cell `[2, 0, 2]`,
`room_billard` is cell `[2, -1, 2]`, and `room_lifesong` is cell `[1, 0, 2]`.
The lifesong room's east-wall opening lines up with the corridor's
`5W_lifesong` door; its own `lifesong_manager` marker is an interior door.

Current 6F north wing: `room_6ncorridor` is cell `[0, -1, 3]`,
`room_lab` is cell `[1, -1, 3]` (east of the corridor, through `6N_lab`),
and `room_doc` is cell `[2, -1, 3]` (east of the lab, through `lab_doc`).
The archive's west wall opens into the lab. Unlock `doc_6E` directly inside
the archive or with key 4 from the sixth-floor east corridor.

The conference room at `[0, -2, 3]` has an empty marker manifest. The north
corridor owns both `6N_conference` and the portrait panel `puzzle_6N`.
The floor (`Rectangle259`), walls (`Rectangle260`) and ceiling (`Rectangle269`)
share the same footprint in the source OBJ.

The upper east corridors occupy `[2, -2, 2]` and `[2, -2, 3]`. Their stairs
connect both ways. The fifth-floor entrance from the billiard room unlocks on
`pickup.key_3`. The sixth-floor side door retains the exported marker name
`4e_406` for the future table tennis room.

### Render room set

Rendering is culled by room without baking visibility. The engine submits the
current room, every room on the same floor with the same `col` or `row`, and
any room connected by a vertical link. Other rooms remain loaded and in the
collision BVH, but are not submitted.

Room-level stair/ceiling openings that do not follow the grid use an explicit
link; the relation is symmetric at runtime:

```json
"verticalLinks": [
  { "lower": "room_1wcorridor", "upper": "room_2wcorridor" }
]
```

A link that only lines up in some world state (stairs that meet after the cube
rotation) adds `enableEvent` / `disableEvent`. Such a link starts disconnected
and joins the render/collision sets only after `enableEvent` is published:

```json
{ "lower": "room_4ecorridor", "upper": "room_manager",
  "enableEvent": "cube.turned", "disableEvent": "cube.reset" }
```

No automatic `floor ± 1` expansion is done.

### Static collision set

Each room owns a static BVH built from its static room meshes. Collision and
static occlusion queries use only the current room plus same-floor rooms one
grid step away, `verticalLinks` endpoints, and portal endpoints. This keeps
door thresholds and window transitions covered without querying the whole
building. Dynamic OBB colliders (doors/windows/elevator doors) stay global and
are still tested from either side of a boundary.

## Portals

Portals are only for transitions that cannot be walked normally, such as
climbing through a window. Ordinary room doors are normal collision openings:
once unlocked/opened, the player walks through with WASD, so they do **not**
need a portal entry.

A portal links a marker in one room to another room. It is directional:

```json
{
  "id": "bath_window_301_303",
  "from": "room_301",
  "marker": "window_1",
  "to": "room_303",
  "kind": "window",
  "ends": {
    "room_301": { "pos": [30.0, 17.7, -27.2], "lookAt": [36.0, 14.0, -27.2] },
    "room_303": { "pos": [55.0, 17.7, -27.2], "lookAt": [85.0, 14.0, -27.2] }
  }
}
```

`ends.<room>.pos` / `lookAt` use that **room's own OBJ source coordinates**
(before the building scale is applied), so moving a room on the grid does not
require editing portal data. The same window can be climbed from either side:
the camera path is `current camera -> near-side end -> far-side end`. The
legacy single-sided `enter` object is still parsed as the `to`-side end.

## Locks and connections

Locks live in `building.json` because model re-exports regenerate the per-room
marker JSON. `type: "key"` uses the currently selected inventory item (not just
ownership): aiming at the door with the right key selected shows
`[F] 用 <key> 开锁`, and F only unlocks. A second F opens the door/window.
`type: "event"` starts locked and waits for an event connection.

A door can have multiple unlock methods. Keep the existing key lock and add
puzzle/story event connections as additional paths; the first successful path
unlocks the same door state. Do not replace a valid key lock just because a
password or story event can also unlock the door.

An optional `directRoom` marks a lock that is also a deadbolt on one side.
When the player's current room matches `directRoom`, the locked prompt shows the
normal key line plus `从这一侧反锁着，可以直接解锁`, and F unlocks it without the
key (showing `门锁解除`); a second F opens the door. From any other room only the
key line is shown, and the key is still required. Unlock and open are separate
actions for every door.

```json
"locks": [
  { "room": "room_301", "marker": "9", "type": "key", "id": "key_8", "label": "8号钥匙" },
  { "room": "room_303", "marker": "9", "type": "event", "label": "机关" },
  { "room": "room_1wcorridor", "marker": "1W_lobby", "type": "key",
    "id": "key_1", "label": "1号钥匙", "directRoom": "room_1wcorridor" }
],
"connections": [
  { "event": "puzzle_303.solved", "room": "room_303", "marker": "9", "action": "unlock" },
  { "event": "puzzle_303.solved", "room": "room_303", "marker": "9", "action": "open" }
]
```

Actions are `unlock`, `lock`, `open`, `close`, `toggle`. They are registered on
the game's `GameEvents` bus at load time, so a door can be unlocked/locked by
any later story event without adding puzzle-specific code. Actions run in JSON
order; use `unlock` before `open` on a locked door.

A connection whose `room + marker` is a blocker instead uses `enable` /
`disable` and calls `RoomManager::setBlockerEnabled`.

## Door interaction states

Door locks are not the whole story. A door can enter a story-controlled
interaction state (0 = locked, 1 = unlocked, 2+ = configured behavior) without
changing its physical open/closed state. Add a `doorStates` entry when a state
needs its own prompt/action:

```json
"doorStates": [
  {
    "room": "room_5wcorridor",
    "marker": "5W_billard",
    "state": 2,
    "prompt": "[F] 开门",
    "notice": "危险！不要把门打开……",
    "action": "none"
  }
]
```

`action` may be `none`, `unlock`, `lock`, `open`, `close` or `toggle`. With
`none`, F displays `notice` and leaves the door unchanged. While a door is in a
custom state, generic `connections` actions are ignored; use the story command
`setDoorState room marker state` to enter or leave it. The physical lock still
exists underneath, so scripts normally lock the door first and then set state 2.

Optional `fromRoom` limits the prompt and action to the player's side of the
door. The other side uses the underlying lock. For example, room 301's escape
routes warn the player in the north corridor or in room 303, while the inside
of room 301 still uses the original keys.

## Blockers

A marker exported as `PH_DOOR_*` is not always a door. Stair blockers and other
non-animated obstacles can be listed under `blockers` instead. RoomManager
skips normal door creation for that marker and builds a wood-colored box using
the marker's position/basis/size, plus a dynamic OBB collider. It has no lock,
prompt or animation; `RoomManager::setBlockerEnabled(room, marker, false)` can
remove its collision and visibility later.

```json
"blockers": [
  {
    "room": "room_2ecorridor",
    "marker": "2E_stairblock",
    "color": "#8a5a32",
    "depth": 8.0
  }
]
```

`depth <= 0` uses the marker thickness.

Blockers are toggled by events through `connections` (`enable` / `disable`),
for example the stair blockers that open up once the cube is rotated:

```json
{ "event": "cube.turned", "room": "room_manager", "marker": "manager_stairblock", "action": "disable" },
{ "event": "cube.reset",  "room": "room_manager", "marker": "manager_stairblock", "action": "enable" }
```

Doors, windows and blockers share a separate scene node per room. It follows
the same floor transform as the room and remains visible when an adjacent
room is rendered. Export each opening only once. To check this from 5E,
use the 6E render set. The billiard room and 4E interiors are culled, but
the billiard door and the closed stair cover should still be visible.

The 4E stair opening uses `4E_stairblock` for both floors. At load time,
the engine copies the aligned opening to the stationary 5E floor. No second
marker is needed. `RoomManager::syncEastStairs()` derives both covers from
the current floor rotation and `event.puzzle_4e.solved` after activation,
rotation, load and reset.

## Story triggers

`storyTriggers` maps a transient `GameEvents` event to a story. Generic pickups
publish `pickup.<itemId>`; the story runtime also publishes
`story.<plotId>:<module>.started` and `.finished` for optional chaining.

```json
"storyTriggers": [
  { "event": "pickup.key_3", "story": "_5_MeetShadow:module_1", "once": true },
  {
    "id": "meet_shadow_ready",
    "event": "room.entered",
    "room": "room_5wcorridor",
    "requiresItems": ["shard_pink", "shard_orange", "idcard"],
    "story": "_5_MeetShadow:module_2",
    "once": true
  }
]
```

Triggers with a non-empty `room` are evaluated when the current room changes,
after item pickup/removal, and when a story closes. `requiresItems` must all be
in the inventory. `once` defaults to true and is keyed by `id` (falling back to
`event + story`), so a condition-gated trigger and a plain event trigger can
share an event without consuming each other. The story module itself is
hand-authored in `assets/story/custom/<plotId>.json`; commands such as `teleport`,
`giveItem`, `lockDoor` and `setDoorState` belong there rather than in the door
connection table. Unknown story commands are passed, so a module can be wired
before every command has a handler.

## Interactable props (INTERACT_ / HOT)

3D props that stay part of the room model (clocks, fake doors, etc.) should be
**separate object groups named `INTERACT_<id>`**. The loader keeps them as normal
room geometry, registers `<id>` as an interact target, raycasts the actual mesh,
and tints that mesh with the hover highlight. Multi-material submeshes with the
same object name are merged into the same target.

```json
"interactions": [
  { "room": "room_1lobby", "marker": "clock_1",
    "prompt": "查看 时钟", "notice": "时钟停在三点十五分。" },
  { "room": "room_1lobby", "marker": "fake_door",
    "prompt": "查看 门", "notice": "这扇门打不开，像是装饰。" }
]
```

`prompt` is shown after the automatic `[F] ` prefix; pressing F shows `notice` in
the bottom bar. The interaction is repeatable. A fake door is just
`INTERACT_fake_door` geometry, **not** a `PH_DOOR_*` marker, so it gets no door
state or collider. Keep each prop in its own `o INTERACT_<name>` group; do not
merge it into the wall mesh, or the wall will highlight too.

`PH_HOT_<id>` still works as an invisible OBB trigger for props that cannot be
split into their own object, but it does not tint the prop: place the box so it
sticks out toward the room, otherwise static geometry is hit first. The
`INTERACT_` path uses a small surface tolerance instead because the prop's own
mesh is in the static BVH.

## Surface decals

Use a `PH_SPR_<id>` and a matching `decals` entry in `styles.json` for a
non-interactive image on a static floor or wall. The manifest builder resolves
`image` under `assets/images`, applies the optional `size` in model units and
`rotate` in degrees, and emits a `DECAL` marker. The renderer fits the image
inside that size and snaps to a surface within 2.5 units of the PH center.
Keep the PH normal perpendicular to the surface.

The archive's `papers1` and `papers2` share `papers.png`. The study's
`5_eq_10.png` comes from Flash shape 1541. For a puzzle sprite with a
slightly tilted PH, set `alignToSurface` in `building.json` to align the
quad to the hit triangle, as on the fourth floor at `char_4n`.

## Door and window clues

Use a unique puzzle marker ID without a separate PH. Set `attachToDoor`
to a door or window marker in the same room and specify `spriteSize`.
`leafOffset` gives the center in source units along the closed marker's
X, Y and Z axes. Set Z just outside the leaf. Negative Z selects the
back face and reverses the horizontal axis to keep text readable.

The m34 clues on `lab_doc`, `6N_conference` and the 303 side of
`room_301/window_1` move with their leaves. Their `sharedWith` owner is
`eyechart` at `room_pool/char_pool`. The saved `glyphs` string follows
the Flash room order SWIM, COOK, SOFA, DARK, BEAR, DEAD, WOOD, IRON, BATH.
Digits 1 through 9 select 一、八、川、六、工、土、天、王、正 respectively from
symbol 808, frames 2 through 10.

## Eye chart and clocks

The four lobby clocks (`lobby_C1` through `lobby_C4`) share the same m34
instance as the nine glyphs, the wall chart in 401 and the sixth-floor panel.
`ClockArt` draws 1, 2, 6 and 12 o'clock. Press F for the corresponding
time zone. Only the panel opens a view. The chart and glyphs are read
directly in the world.

The east corridor owns the ping-pong room door (`4e_406`). The only marker
in `room_pingpong` is `item_purple_shard` on the table near the entrance.

## Text sprites and pickups

`textSprites` draws a text card for a `PH_SPR_*` marker that has no exported
PNG. `rotate` rotates the final card (useful for table markers whose basis axes
are swapped); text wraps anywhere so long strings fit.

```json
"textSprites": [
  { "room": "room_lobby", "marker": "lobby_timeclue",
    "text": "ABC...VWX\nABC...VWX\n=day*2", "font": "Consolas",
    "pixelSize": 64, "width": 512, "height": 512, "rotate": 90 }
]
```

Pure text sprites are **not** interact targets by default. Set
`"interactive": true` plus `prompt` / `notice` if the player should be able to
aim at them.

`pickups` binds a marker to an inventory item **id**; name, icon and detail
view all come from that item's `assets/items.json` definition:

```json
"pickups": [
  { "room": "room_lobby", "marker": "item_key1", "item": "key_1" }
]
```

The pickup prompt is automatic (`[F] 拾取 <name>`); F adds the item and removes
the world sprite. The world sprite texture is the item's icon unless the marker
provides its own texture.

## Puzzles

Puzzles are attached to existing `SPR` targets by `room + marker`. The scene
sprite is unchanged; `interactive: false` marks a clue sprite that highlights
but does not open a view.

### Puzzle/door conventions

Door-bound puzzles (a puzzle whose event unlocks a door through `connections`)
must follow two fixed conventions:

1. **Fixed solve text, silent solving**: the solve notice is always exactly
   `门锁解除。`. Set `solvedText` to that string or omit it to use the default;
   do not add custom flavour text. While the player is working on the puzzle,
   show no text feedback at all (no `errorText`, no wrong-input or progress
   messages); use only visual feedback.
2. **Unlock only, never auto-open**: use `"action": "unlock"` in
   `connections`, never `"action": "open"`. The player opens the door
   explicitly with F after the lock is released.

Puzzle-target sprites are placed against the wall using a short ray from the
marker in the outward direction: the sprite snaps to the first wall surface and
is lifted by a very small offset (1.4 world units at the default scale) to
avoid z-fighting. Other sprites (items, text cards, paintings) keep the
old marker-thickness offset.

A `PH_SPR_*` marker is often only a placeholder and its box may be smaller than
the real prop. Optional `spriteSize` (`[width, height]` in room source units)
and `spriteOffset` (`[x, y, z]` in source space, relative to the marker) resize
and move the puzzle's world sprite onto the actual model surface. The 301 TV
uses these to cover the larger TV mesh instead of its 5×5 marker.

```json
"puzzles": [
  {
    "room": "room_303",
    "marker": "puzzle_303",
    "kind": "keypad",
    "interactive": true,
    "solution": "9132",
    "event": "puzzle_303.solved",
    "solvedText": "密码正确，门锁解除"
  }
]
```

`kind` selects the runtime subclass (`keypad` → `KeypadPuzzle`,
`pool_keypad` → `PoolKeypadPuzzle`, `lifesong` → `LifesongPuzzle`,
`lab` → `LabPuzzle`). The completed puzzle publishes `event`; the existing
locks/connections table unlocks the door. The current solution is `9132`,
revealed on the back of the moon block.

For a reusable letter password pad, use `letter_keypad` (alias
`password_keypad`). The wood panel and key faces are generated; no PNG is
required. `keys` are row-major, `columns` sets keys per row, and the number of
characters in `solution` is the password length. `clearKey`, `backspaceKey`
and `submitKey` are optional action labels that must also appear in `keys`;
without `submitKey`, the pad validates automatically when the solution length
is reached.

```json
{
  "room": "room_5wcorridor",
  "marker": "5W_puzzle1",
  "kind": "letter_keypad",
  "interactive": true,
  "solution": "retaw",
  "keys": ["a", "b", "c", "d", "e", "f", "r", "s", "t", "w", "z", "C"],
  "columns": 3,
  "clearKey": "C",
  "event": "5W_puzzle1.solved"
}
```

The 5F west corridor password comes from the paper clue:
`18 05 20 01 23` → `RETAW`. It is entered as `RETAW`, not reversed to `WATER`.
The green `C` key clears the input; the display shows one green mark per
entered character, not the letters themselves. Action labels are matched
exactly, so the normal `c` key and the clear key `C` can coexist on the same
pad. Solving it unlocks the adjacent billiard-room door `5W_billard`, but does
not open it; the player still opens the door explicitly with F.

The pool keypad uses `kind: "pool_keypad"` with the same 9-key input shape.
Its solution is `591274638`; on success the panel slides left and reveals the
temporary access card. The view only emits a generic panel `click`; the
`PoolKeypadPuzzle` logic decides when the card can be taken and emits the
`idcard` reward. Item rules live in code rather than in this manifest, which
also keeps future multi-shard ordering puzzles out of the data file.

```json
{
  "room": "room_pool",
  "marker": "puzzle_pool",
  "kind": "pool_keypad",
  "interactive": true,
  "solution": "591274638",
  "solvedText": "密码正确。",
  "errorText": "密码错误。"
}
```

The lifesong mechanism uses `kind: "lifesong"` (`puzzle_lifesong`). Its two
triangular shard slots and four digit wheels are implemented in
`game/puzzle/views/lifesong/`; the manifest only supplies the solution
`2041`. Solving publishes `puzzle_lifesong.solved`, which unlocks
`room_lifesong/lifesong_manager`.

```json
{
  "room": "room_lifesong",
  "marker": "puzzle_lifesong",
  "kind": "lifesong",
  "interactive": true,
  "solution": "2041",
  "event": "puzzle_lifesong.solved",
  "solvedText": "门锁解除。"
}
```

The 6F north corridor 8-puzzle uses `kind: "lab"` (`puzzle_6N_lab`). Its tile
layout, slide/reset rules, slide-up reader animation and card swipe all live in
`game/puzzle/views/lab/`; the manifest only selects `idcard` as the required
item and names the event. Swiping the card unlocks `room_6ncorridor/6N_lab`.

```json
{
  "room": "room_6ncorridor",
  "marker": "puzzle_6N_lab",
  "kind": "lab",
  "interactive": true,
  "requireItem": "idcard",
  "event": "puzzle_6N_lab.solved",
  "solvedText": "门锁解除。"
}
```

Elevators use the panel itself as the teleport anchor. There is no separate
trigger volume: selecting a floor finds `elevator_panel_<floor>` in the target
room and maps the camera's transform relative to the current panel onto it.

```json
{
  "room": "room_3wcorridor",
  "marker": "elevator_panel_3F",
  "kind": "elevator_panel",
  "floors": ["1F", "2F", "3F", "4F", "5F", "6F"]
}
```

Only floors whose rooms and `elevator_panel_<floor>` markers exist are
teleportable; the panel reports a missing floor otherwise.

The whole elevator can be switched off by events (panel, call button and doors
all refuse with `disabledNotice`):

```json
"elevator": {
  "disableEvents": ["cube.turned"],
  "enableEvents": ["cube.reset"],
  "disabledNotice": "电梯因楼层旋转无法使用。"
}
```

`PH_DOOR_*elevator*` currently uses a generated gray placeholder leaf and
slides along its marker `basisX` by one door width (west for the current 3F
corridor). It does not need a `styles.json` entry yet.

Item inspection views and combination recipes live in `assets/items.json`
(`views` with image + caption, and `combines` with `with` / `result` / `notice`).

The 2D view is the single source of appearance. `PuzzleView::syncAppearance()`
renders its `appearanceWidget()` to a `QImage`; `Puzzle::setWorldTexture()`
applies that image to the in-world sprite material. Call `syncAppearance()`
again whenever the 2D puzzle art changes so the 3D sprite stays in sync.

## Item icons

Item appearance (name / icon / description / detail view) is defined per id in
`assets/items.json` through the `icon` descriptor (`image` / `key` / `shard` /
`coin` / `moon`). `build_room_manifest.py` still prefers
`assets/images/<id>.png` for `PH_SPR_<id>` markers and writes a relative path
such as `../../images/silver_key.png`. World pickups use the item icon from the
database; an explicit marker `texture` wins when present. Room-local
`sprites/<id>.png` remains a fallback for non-item decorations.

The sprite quad is fitted to the image aspect ratio, so portrait icons (for
example the silver key) are not stretched by a marker box.

## Marker naming

```
PH_DOOR_<style>_L|R             # e.g. PH_DOOR_9_L
PH_WIN_<style>_L|R              # e.g. PH_WIN_1_L
PH_SPR_<id>                     # alpha-tested sprite, texture sprites/<id>.png
PH_HOT_<id>                     # OBB hotspot; same id as a sprite merges targets
```

A room-number prefix is tolerated for older exports: `PH_DOOR_301_9L` is parsed as
style `9`, and `PH_WIN_301_L` (no explicit style) uses the style table's
`windows.default`. Unknown door styles also fall back to `doors.default`.

The green doors use `5N_secret` and `study_gym`. The steel doors use
`power_3n`, `6N_lab` and `lab_doc`. Run `python -I tools/build_special_doors.py`
to rebuild both meshes, materials and baked textures in `shared/props`.
For a different wooden door, add its marker ID as a key under `doors`
and regenerate the affected room manifest. Keep the marker ID unchanged
so door events and saved states continue to work.

`styles.json`:

```json
{
  "doors": {
    "default": { "scene": "shared/props/door_9_engine.obj", "openAngle": 1.4 },
    "9":       { "scene": "shared/props/door_9_engine.obj", "openAngle": 1.4 }
  },
  "windows": {
    "default": { "scene": "shared/props/window_1_engine.obj", "openAngle": 1.4 },
    "1":       { "scene": "shared/props/window_1_engine.obj", "openAngle": 1.4 }
  }
}
```

## Pipeline

Run from the repository root.

Room:

```powershell
python -I tools/merge_vray_rtx.py assets/hotel/room_301/room_301.obj
python -I tools/build_room_manifest.py assets/hotel/room_301/room_301.obj
```

Global door/window styles (only when the model or bake changes):

```powershell
python -I tools/merge_vray_rtx.py assets/hotel/shared/props/door_9.obj --size 1024
python -I tools/merge_vray_rtx.py assets/hotel/shared/props/window_1.obj --size 512
```

Clean up V-Ray intermediate passes (DiffuseFilter / RawLighting / RawTotalLighting
/ AO). The tool only keeps final Complete/Merged textures and never removes a
texture referenced by an MTL:

```powershell
# preview
python -I tools/merge_vray_rtx.py --prune-only --prune-root assets/hotel --dry-run
# apply; use --trash-dir for a recoverable move
python -I tools/merge_vray_rtx.py --prune-only --prune-root assets/hotel
```

Adding `--prune` to a room merge command performs the same cleanup after the
new engine MTL is written.

The manifest builder resolves the style table and writes asset paths relative to
the room directory (`../shared/props/...`). Sprite textures stay under
`sprites/`. `PH_WIN_*` markers are always treated as openable windows.
