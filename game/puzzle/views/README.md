# Puzzle views

Each subdirectory is one self-contained puzzle interface: implementation,
programmatic art, a reference image and this event table. A view must not
include `puzzle.h` or call puzzle logic directly.

## Contract

- Outbound: `PuzzleView::viewEvent(PuzzleViewEvent)` describes what the user did
  (`key`, `take`, `drop`, ...).
- Inbound: `PuzzleView::applyEvent(PuzzleViewEvent)` receives display state
  from the puzzle (e.g. `setInput` or `setState`).
- Send action results through `Puzzle::noticeRequested` when the action occurs.
  Opening or repainting a view must not replay past notices.
- `appearanceChanged(QImage)` and `closeRequested()` stay in the base class.
- Persistent state belongs to `Puzzle`. A view may keep only transient UI state
  (hover, animations) and must be rebuildable from an
  initial state event.
- Event `type` names and payload keys are constants in the view header and are
  listed in the view's own `README.md`.

## Current views

- `password/` — reusable letter/password keypad.
- `elevator/` — floor-selection panel and call-button art.
- `chess/` — 3×3 tic-tac-toe puzzle; AI rules are documented in `chess.md`.
- `lab/` — 6F north corridor 8-puzzle; solving slides the panel up and reveals
  the access-card reader.
- `lifesong/` — 生命之歌 two-shard recess + four-digit wheels; view, puzzle
  logic and art are all in this directory.
- `psw_pool/` — pool 3×3 numeric keypad; its view, puzzle logic and art all
  live in this directory (the central puzzle factory only calls
  `createPoolKeypadPuzzle`). The panel slides open to reveal the temporary
  access card (`idcard`).
- `TV/` — 301 snow-screen TV clue; it plays directly on the 3D sprite
  (no full-screen view); the grid/sequence spec is in `TV/TV.md`.
- `4wmoon/` — 4F west corridor moon recess: the moon block slides the cover
  down to a six-digit LCD board, the code is `0` + the 2F RLUD password + `0`,
  and entering it slides the digit board down to the five-digit clue and
  `key_5`.

Simple views that do not need their own art/model directory may stay in
`game/puzzle/puzzleui.cpp`; `KeypadPuzzleView` and `ShardPinkPuzzleView` are
there for now, but both use the same event contract.
