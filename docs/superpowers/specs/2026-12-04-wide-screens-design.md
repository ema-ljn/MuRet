# Wide screens: more resolutions, widescreen and the world to the screen's edges

- **Status:** design for Emanuel's review. Implementation starts after the 60 FPS project (plan
  [`2026-12-04-smooth-60-fps.md`](../plans/2026-12-04-smooth-60-fps.md)), as he asked.
- **Plan:** [`2026-12-04-wide-screens.md`](../plans/2026-12-04-wide-screens.md).

## The ask

Emanuel, 2026-12-04 18:38Z: "cuando terminemos esto del FPS me gustaria que agregemos dos soportes mas, aumentar el
dibujado del personaje con respecto a su entorno, porque entiendo que se ven cubos negros en los bordes [...] y esta
atado a la resolucion [...] la idea es usar un conjunto mas de resoluciones que las tres basicas [...] y tambien
agregar soporte widescreen". He asked to look first at how OpenMU and other projects on GitHub solve it.

Earlier decisions that still hold:

- 2026-11-03 (memory `client-resolutions`): a window is one of the original's five sizes or a real mode of the
  monitor; the window does not resize. Done in PR #72.
- 2026-11-25, his choice on a card: on screens that are not 4:3, each 2D panel is **anchored to its edge** with one
  scale, like MuMain's `UITransform` (over a centered 4:3 block and over stretching like main.exe). At the original's
  five sizes the bytes stay the original's.
- 2026-12-04 16:15Z (memory `sixty-fps-own-behavior`): fidelity binds the original mode only; a new feature takes
  its behavior from how other clients do it.

**Intent.** Play on today's monitors (16:9, 16:10, 21:9, any size the monitor offers) with the world reaching every
edge of the screen, the 2D at its proportions and the mouse hitting what it sees, and the original's look untouched
at the original's sizes.

## What happens today

Every address below was read in the research repo's ASM (`client-research/mainexe-vmxp-c32bbd5f/decompiled`) or in
the GameServer's pseudocode (`gameserver/ghidra/out/all`).

1. **Resolutions.** MuRet already opens at the original's five sizes or any monitor mode (`Platform/Resolution.h`,
   `Platform/Sdl/DisplayModes.cpp`), set by `[Video] Width` and `Height`. Only a framed window: no borderless, no
   fullscreen, no command-line size.
2. **The 3D sees more on a wide screen.** `0x620db0(x, y, w, h)` scales its rectangle per axis (`W · x / 640`,
   `H · y / 480`) and calls `gluPerspective(35°, w / h, 20, far · 1.4)` with the **real** viewport's `w / h`
   (`0x6203c0`). The vertical angle is fixed, so a wider window shows more world at the sides (Hor+). MuRet's
   `Render::MakePass3D` does the same.
3. **The culling does not.** The trapezoid of `0x5fb570` (06 § El trapecio completo) is sized by the world width of
   `0x5bb8d0`, in reference units: 640, 450 with one window open, 260 with two. In the game it reaches 2,400 ahead
   with half widths 1,190 · k and 540 · k, k = width / 640, turned 45°. It never looks at the real aspect. Its
   consumers: the terrain's 4 × 4 blocks and cells (`0x5fc190`, `0x5fc0e0`), the objects and their sectors (`0x6046a0`),
   the birds and fish (`0x446b60`, `0x446f00`) and the characters (`0x508f00`, the previous draw's trapezoid). The block
   range and the five planes of `0x5fbb00` use `tan(35°) · D · k + 100` and a height of `0.75` times that.
4. **Measured** (Lorencia's camera from the trace, flat ground, every screen point's ground hit tested against the
   trapezoid; script in this thread, not in the repo):

   | Window | World viewport aspect | Screen past the trapezoid |
   | --- | --- | --- |
   | 640 × 480, 1024 × 768 (4:3) | 1.48 | 0 % |
   | 1280 × 1024 (5:4) | 1.39 | 0 % |
   | 1920 × 1200 (16:10) | 1.78 | 0.9 % |
   | 1920 × 1080 (16:9) | 1.98 | 7.1 %, the top corners |
   | 2560 × 1080 (21:9) | 2.63 | 30 % |

   So the "black squares" are the terrain blocks the trapezoid cuts. At 4:3 there are none at any size; they come with
   wide screens. Characters, objects, birds and fish vanish at the same line. The character selection is not affected
   (its trapezoid is about 6,900 wide).
5. **The 2D stretches** per axis (W / 640, H / 480; `Render/ReferenceScreen.h`), text is drawn in pixels with the letter
   step of the real width, capped at 15 (`Render/Text/FontSet.h`), some code switches on the real width (`0x448580`,
   `0x448fa0`, `0x5b0550`, `0x4b9b80`), the world viewport narrows as windows open (`0x5bb8d0`: 640, 450, 260), and the
   loading screens and the credits use a second design screen of 800 × 600 (`0x65eeb0`).
6. **The server sends only the 4:3 view.** The 1.02 GameServer builds the same trapezoid for each player (`0x470a30`:
   2,400 ahead, half widths 1,190 and 550, turned 45°) and sends an object only within ±15 cells on each axis **and**
   inside it (`0x470d70`). Ground past it can be drawn by the client alone; monsters, players and floor items past it
   never arrive. Rendered with Lorencia's real terrain and objects at two spots of the town (images shown to Emanuel on
   2026-12-04), the share of the drawn ground the server leaves empty is 0 % at 4:3 and already 3 to 6 % at 16:9
   today: the ±15 box cuts the screen's sides.
   (The server's target and near factors, `0x50d7d0` and `0x50d7d4`, were not read: `gameserver.exe` is packed; the
   renders assume the client's 0.47 and 0.19.)
7. **The original has a zoom nobody can reach.** `0x632dd0` steps the camera level from 0 to 4 with Ctrl and the wheel,
   but nothing calls it (02 § El WndProc). Levels 1 to 4 already carry their far (2,500 to 3,200), their camera
   distance (1,000 to 1,400, `0x636270`) and their own wider trapezoids (2,700 to 3,400 ahead); MuRet ports all three
   (`Terrain/TerrainCulling.cpp`, `Camera::GameCamera`) for the camera tour, which sets the level.

## What other projects do

| Project | 3D on wide screens | 2D | Resolutions |
| --- | --- | --- | --- |
| [MuMain](https://github.com/sven-n/MuMain) (MUnique, OpenMU's client) | [#335](https://github.com/sven-n/MuMain/pull/335) (camera rework) replaced the trapezoid with a hull built from the real modelview, field of view and aspect, out to a terrain cull range where its fog ends, clipped by the far plane on the ground (`CreateFrustrum2D`). Its notes: "On 16:9 the upper-left and upper-right screen corners no longer show missing terrain". A zoom ladder of 8 rungs (1,000 to 1,700) in `Data/Camera/PlayerZoom.json`, which grows the far and the culling | `UI/Scaling/UITransform`: one uniform scale per layout, capped at 2 to 2.25; docks to the right; the bottom HUD split into three bands (left, center, right); a stretch transform for what is drawn over the world (names, balloons, notice band). [#161](https://github.com/sven-n/MuMain/pull/161), still open, works on the stretched UI | Options window: Windowed, Borderless fullscreen and Fullscreen, the monitor's modes, applied live through SDL ([#530](https://github.com/sven-n/MuMain/pull/530)) |
| [bernatvadell/muonline](https://github.com/bernatvadell/muonline) (a C# MonoGame client) | real frustum against each terrain block's box, out to the far · 1.7 | a virtual 1,280 × 720 screen, uniform with bars or stretched | MonoGame's modes, changed live |
| OpenMU | a server; its client is MuMain | | |
| Webzen | nothing public | | |

## Goals

1. Any monitor mode works, in a window, borderless over the desktop or in exclusive fullscreen, chosen in the config
   and on the command line.
2. From 5:4 to 21:9, the ground, the objects and the characters reach every edge of the screen, with the original's
   camera: same place, same 35° vertical angle (Hor+).
3. On a size that is not one of the original's five, the 2D keeps its proportions: each piece anchored to its edge at
   one uniform scale, and the mouse reads each piece through the same transform it is drawn with.
4. At the original's five sizes nothing changes: the same culling inputs, the same stretch, every golden green.

## Non-goals and anti-goals

- Not in this plan: seeing **more** world because the screen is bigger, and any new camera control (both were options
  on Emanuel's card of 2026-12-04; he left them for after a server change), fog, the Options window's resolution
  picker (MuMain has one; offered as a follow-up), aspects past 21:9 (at 32:9 the top corners pass the far plane: an
  accepted gap), and any server change.
- A failure even if it runs: a changed byte at the original's sizes; a widescreen UI that is still stretched; a panel
  the mouse misses; text that shrinks while its panel grows.

## Constraints

- Fidelity binds the original's five sizes, the same way it binds the original pace. Everything else is a new feature.
- The layout's home is `engine/Render`, beside `ReferenceScreen.h`; which piece goes to which anchor is the game's.
- English, few comments, no magic numbers in touched code; lint before each push; milestone PRs, stacked when they
  share files.

## Approaches

### The culling

Emanuel's choice, 2026-12-04 19:23Z, after the renders: "haria la opcion 1, o sea en lugar de generar cuadros negros,
que el cliente dibuje el terreno de esos bordes sin nada, a futuro en todo caso ajustamos el servidor para que mande
mas datos asi podemos usar otras alternativas".

1. **Widen the original trapezoid by the real aspect (chosen).** A culling width replaces `0x5bb8d0`'s width where
   the culling reads it, and is the original width at the five sizes, so they do not change by construction. Every
   consumer (terrain, objects, birds, fish, characters, the range and the planes) widens at once. The original's
   zoom levels keep working, since each level's trapezoid scales by the same width. It keeps the server's shape, so
   what the client draws and what the server sends differ only in the side slivers. Measured: 0 % of the screen past it
   up to 21:9.
2. **MuMain's hull from the real frustum.** Covers any camera, also cliffs and valleys, where the original at 4:3 shows
   black too. But it is a second culling whose shape the consumers' margins (−40, −180 and −30, −20) were not tuned
   for, it draws well past what the server sends, and the five sizes would still need the old path. Worth it only for
   a zoom past the original's levels.
3. **No trapezoid outside the five sizes**, just the block range. Simplest, but it draws far past the screen and past
   the server's actors, and objects pop in and out at the range's square edge.

### The 2D

Decided by Emanuel on 2026-11-25: anchors, not a centered 4:3 block, not the original's stretch.

### The display modes

MuMain's three (window, borderless, fullscreen) through SDL3, chosen at start. Considered: a window only (today), which
leaves a 1,920 × 1,080 window with a frame on a 1,920 × 1,080 monitor; and a live switch in the Options window, left as
the follow-up.

## The design

### 1. Two layouts, picked by the size

`Render::ScreenLayout` (new, `engine/Render/ScreenLayout.h`) is built from the window's pixel size:

- **Original** when the size is one of `Platform::OriginalResolutions`. Today's code path: the 2D stretches per axis
  and the culling reads `0x5bb8d0`'s width. 1,280 × 1,024 is 5:4 and stays here.
- **Anchored** for any other size of at least 640 × 480 (a smaller monitor mode is refused, so `s ≥ 1`). One scale
  `s = min(W / 640, H / 480)`, not capped (our call: the 2D keeps the original's proportion to the screen at every
  size, as the stretch did; MuMain caps its panels at 2 to 2.25 and leaves the rest to its UI-scale option, a possible
  later setting), and three canvases of 640 × 480 reference units at that scale: **left** (offset 0), **center**
  (offset `(W − 640 s) / 2`) and **right** (offset `W − 640 s`), all vertically centered (offset `(H − 480 s) / 2`,
  0 on any screen at least as wide as 4:3). A piece keeps its reference coordinates and picks its canvas, as MuMain's
  `DockRightTransform`; the mouse reads it back with `(pixel − offset) / s`. A **stretch** canvas (the original's
  mapping) stays for what covers the whole screen.

### 2. The 3D in the anchored layout

- **The world viewport in pixels** comes from the layout: full width minus the open windows, which stand on the right
  canvas: `W − (640 − w) · s` for the world width `w` of `0x5bb8d0` (640, 450, 260); its height `432 · s`. The login and
  the selection: the full width and their rows times `s`.
- **The projection does not change:** `gluPerspective(35°, vw / vh, 20, far · 1.4)` on that viewport.
- **The culling width** is `max(w, round(432 · vw / vh))`, where 432 is the world pass's reference height (the login
  and the selection use theirs, 430). It goes where `0x5bb8d0`'s width goes today: `TerrainPolygonInput::worldWidth` and
  the `widthFactor` of `TerrainRangeOf` and `SphereFrustumOf`. At 4:3 it rounds to the original width; at 16:9 it is
  853 (k = 1.33), at 21:9 1,138 (k = 1.78).
- **Picking** already casts through the pixel viewport (`Pass3D::RayThrough`). The far plane does not change.

### 3. The 2D in the anchored layout

- Every 2D draw site gets a canvas. The rule, settled per site by a sweep that lists each site with its canvas in a
  table, and a check that keeps the table complete (as the 60 FPS audit does):
  - **right:** the windows that open over the world (inventory, character, shops, trade, warehouse, party list, the
    NPC windows), what `0x5bb8d0`'s width places on the world's right edge and the bottom bar's right band;
  - **center:** the bottom bar's center band, the login and selection 2D, dialogs and notices placed at the screen's
    middle,
    what `0x5bb8d0`'s width centers in the world (guild scores, event timers), measured from the world viewport's
    center;
  - **left:** the chat, the message area and the bottom bar's left band;
  - **stretch:** full-screen fills and darkening, and what is projected from the world (names, balloons, damage
    numbers) for its **position**, with its size at `s`, as MuMain's `ScopedScreenStretch`.
- **3D inside the 2D** (item models in windows, the create preview's `PreviewViewport`) takes its viewport from its
  panel's canvas.
- **Text** picks its letter step from the 4:3 width at that scale, `640 · s`, not the real width: the original's
  steps up to 1,280 (12, 13, 14, 15), and past it the height grows in proportion, `15 · 640 s / 1280`, so text keeps
  its size inside its panel at 1440p and 4K (the fonts are TrueType, any height renders). The credits' font, which
  matches exact widths (800, 1,024, 1,280), takes the largest of those not above `640 · s` (10 below 800, as at any
  other width in the original) and grows the same way past 1,280. The code that switches on the real width reads the
  same `640 · s`.
- **The 800 × 600 screens** (loading, world loading, credits) are drawn on the center canvas, with black at the sides.
- **The bottom bar in three bands**, like MuMain's split HUD (Emanuel's choice, 2026-12-04 19:40Z, after mockups of
  four layouts: stretched, a centered 4:3 block, anchored with the bar centered, anchored with the bar in three
  parts): left (reference x 0 to 124, with `Menu04`'s left dragon) on the left canvas; center (124 to 515: the potions,
  the experience and the three buttons) on the center canvas; right (515 to 640, with the right dragon and the last
  buttons) on the right canvas. Each band draws the parts of `Menu01_new`, `Menu02` and `Menu03_new` (`0x5a9290`)
  inside it, their u clipped to it. The two gaps take a flat strip of the same bar stretched to fit (columns 117 to
  131 and 508 to 522, whose pixels do not change along x), so there is no new image and nothing repeats: he disliked
  the repeated plates of the first mockup. Everything drawn on the bar (experience, potions, buttons) and its mouse
  test take their band's canvas. With the centered bar, the right dragon covered the right-anchored inventory's
  close button; the bands put it back where it is at 4:3. A drawn filler piece (a new image in MuRet's own Data
  folder) stays possible if he prefers it.

### 4. Display modes

`[Video] DisplayMode = windowed | borderless | fullscreen` (default `windowed`) and `--display-mode`, plus
`--resolution WxH` over `[Video] Width` and `Height`.

- **windowed:** today's framed window, not resizable.
- **borderless:** `SDL_SetWindowFullscreenMode(window, NULL)` then `SDL_SetWindowFullscreen(window, true)`: the
  desktop's size, whatever Width and Height say.
- **fullscreen:** `SDL_GetClosestFullscreenDisplayMode(display, W, H, 0, false, &mode)`, then
  `SDL_SetWindowFullscreenMode` with it; the mode it got is logged.
- The layout is built from the size the window really got (`SDL_GetWindowSizeInPixels`, after `SDL_SyncWindow`), so a
  borderless window on a 2,560 × 1,440 desktop is anchored. On Windows SDL3 windows count in pixels at any display
  scale (SDL's `README-highdpi`); MuRet keeps reading pixel sizes only.
- The mode applies at start; switching while playing is the Options follow-up.

### 5. The server

Nothing here needs it. With the widened culling, the side strips show ground and the client's own objects, but
monsters, players and floor items there appear only once inside the server's view: at 16:9 that is 7 to 9 % of the
drawn ground (3 to 6 % today), with the original's zoom at its last level 37 to 39 %, and with "more world" at
2,560 × 1,440 64 to 65 %.
To fill option 1's strips, the GameServer would need a wider box than ±15 cells in `0x470d70` and wider half widths in
`0x470a30` (up to 1,190 · 1.78 and 550 · 1.78 for 21:9), for everyone, with more viewport traffic per player.

## Testing

- **The five sizes:** for each, the layout is Original, the culling width equals `0x5bb8d0`'s and the 2D mapping
  equals `ReferenceScreen`'s. The goldens (`GoldenTerrainTrace`, `GoldenPass3DTrace` and the rest) stay green.
- **Coverage:** at 16:10, 16:9 and 21:9 with Lorencia's camera on flat ground, every screen point's ground hit passes
  the widened trapezoid at the cell test (`PolygonContains`), as this design's measurement does.
- **Layout:** each canvas's offsets per aspect, draw and mouse round trips, the world viewport with 0, 1 and 2 windows.
- **Display modes:** parsing of the config and the command line; the SDL calls are syntax-checked in the container,
  and CI and Emanuel's monitor have the final word.

## Milestones

| PR | What | Why in this order |
| --- | --- | --- |
| M1 | `ScreenLayout` core and the culling width from the world pass's real viewport | the black squares go; the UI is still stretched on wide screens |
| M2 | display modes and `--resolution` | lets him try borderless at his desktop's size |
| M3 | the anchored 2D of the game scene: canvases, the world viewport in pixels, the sweep and its check, HUD, windows, world-relative pieces, mouse, text | the largest part |
| M4 | the anchored front end: login, selection, loading and credits (800 × 600), cursor, notices | |

## Left to the builder

The canvas of each draw site (the sweep), type and function names, the exact rounding of the culling width, and
whether a site the sweep finds ambiguous is right or center (decided by looking at it at 16:9 and 21:9).
