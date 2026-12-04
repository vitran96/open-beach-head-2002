# Ray-vs-shape hit test `0x423D9D` (tank ray test, W1-A)

Source: `out/assets/BH2Game/BH2.exe` (sha256 `0860509c...8768`). Every address below was read from `objdump -d -M intel` (listing `0x423D00..0x424896`, call sites in the full `.text` dump); constants decoded from `.rdata`. Ghidra was used only for names. Behaviour in our own words (ADR-0005). Entity table base `0x44ABE0`, stride `0x84` (layout in `derived-2026-11-27-c3.md`): active `+0x00`, matrix m00..m22 `+0x14..+0x34` (row-major), render pos `+0x38..+0x40`, pitch/yaw/roll deg `+0x44/+0x48/+0x4C`, world pos `+0x5C..+0x64`.

Confidence tags: **[bytes]** read directly from the listing; **[derived]** follows from bytes by tracing the tick order, not seen at run time; **[open]** unproven.

## 0a. Correction (2026-12-04, S0-a): the pose rule in section 4 and SPEC-GAME-110 was wrong
The ray test itself (sections 1-3), the pool setup and the identity pose of tank / APC are right. The claim that the hull sits at the previous tick's **camera-space** position (hit only while aiming, section 4 "Conclusion") is **disproved by the original trace**: `out/trace/lvl-4-s1`, tank slot 0x27 in state 10 (never state 9) consumes enemy MG bullets that pass its world position (bullet pool slots 13 / 14 vanish at the step ending at `(1383,516,-1071)`, 125 units from the hull at `(1443,410,-1040)`; no player hit roll follows, while the same fire hits the player when the hull stands elsewhere). Our ray test returns part 0 for that ray with the identity hull at the world position and -1 with the camera-space position. Rule now: identity hull at the unit's **current** world position (after this tick's AI move), every state (SPEC-GAME-115). The current position, not last tick's: `lvl-32-s1` tick 653, tank slot 37 in state 6 moving 9.5 per tick, is hit by a shell with last tick's position and missed with the current one; the original keeps the tank. The end-of-tick trace render position is camera space (camera pass), yet the hit loops evidently see the world position; the port no longer keeps a render position for tanks and APCs. Why the original stays at the world position was not located in the bytes (the camera pass `0x42286F..0x422D40` has no call site found by `grep 'call 0x42286f'`; it may belong to the render stage), so the tick order in section 4 is [open]; the rule is [trace-proved].

## 0. Status (2026-12-03, W2-A; pose rule superseded, see 0a)
Ported: `src/game/ray.c` (`ray_shape_hit`, `ent_matrix`), pool rays and the tank / APC pose in `src/game/game.c`, aim-state `rp` write in `src/game/ai.c`; requirements SPEC-GAME-107..111 in `spec/game/enemy-ai.md`. P0 evidence: end-of-tick trace render pos of slot 0x25 equals `C^T(pos - (0,820,0))` including the shake wobble (`out/trace/lock-tank-long-s1`, ticks 555..561), jump table `0x415130` index 9 = `0x405D2F` (the only state that copies world pos); the live hit use is proved by the lockstep first-divergence moves (L32 tank wreck now matches, L70 381 -> 1004, L95 1564 -> 2011).

## 1. What it is

`ray_vs_shape_hit_test` (name set in Ghidra, was `segment_vs_shape_hit_test`) is **not** a segment-triangle test. It builds a frame in which the ray is the Z axis, moves the polygons of one entity's shape into it, and asks for each polygon: does the origin of the XY plane lie inside the polygon projected along the ray, and where along the ray. It returns the part index of the **nearest** polygon hit, or -1. Size `0x423D9D..0x424896`, cdecl (caller does `add esp,0x40`), locals `0x1EC` bytes.

### Arguments (stack, offsets from `ebp` at entry) [bytes]
| off | type | meaning |
|---|---|---|
| +0x08 | int | entity slot (table `0x44ABE0`, stride `0x84`) |
| +0x0C | int | shape index into the pointer table `0x463020` (0 tank, 1 APC, 2 jet, 3 bomber, 4 cobra, 5 CH53, 6 C130, 7 carrier parachute / crate) |
| +0x10 / +0x18 / +0x20 | double | ray origin x, y, z (world) |
| +0x28 / +0x30 / +0x38 | double | ray direction dx, dy, dz (see 4: **not necessarily unit length**) |
| +0x40 | double | ray length L (negated on entry, `0x423DCB..0x423DD0`) |

The entity's own matrix (`+0x14..+0x34`) and render position (`+0x38..+0x40`) are read **from the table at call time**; the function does not rebuild them. The caller decides what is in them (section 6).

### Outputs [bytes]
- `eax` = part index of the nearest hit polygon, -1 if none (`0x42488D`).
- global `0x44ABB0` (`ray_hit_z_out`) = float: Z of the nearest hit in ray frame (negative = distance ahead), -32768.0 when no hit (`0x424888`). **Nothing reads it** (only one reference in the image), so ignore it in the port.

## 2. Step by step [bytes]

All "float" values are stored as 32-bit floats; the x87 runs at 53-bit precision (control word `0x27F`), so every statement is computed wider and rounded **once, at the store**. In C: compute each statement in `double`, cast to `float` where the listing has an `fstp dword`.

### 2.1 Ray frame (`0x423DA6..0x423F18`)
1. best = -32768.0 (`0xC7000000`, local `-0x19C`), result part = -1 (`-0x178`), part counter = -1 (`-0x6C`), L = -L.
2. `r = sqrt(dx*dx + dz*dz)` (double, CRT `0x430784`). Yaw angle `Y = acos(-dz / r)` (CRT `0x4306B4`, divide uses the unrounded `r`), stored as float; **negated when `dx < 0.0`** (strict, double 0.0 at `0x43A030`). `dx == 0` does not negate.
3. Pitch angle `P = asin(-dy)` (CRT `0x4305E4`; it returns NaN for `|dy| > 1`). `cP = (float)cos(P)` uses the **unrounded double P**; `sP = (float)sin((float)P)` uses the float-rounded P. Yaw: `cY = (float)cos((float)Y)`, `sY = (float)sin((float)Y)` (both from the float-rounded Y).
4. Ray rotation (rows), floats:
   `R0 = ( cY, 0, sY )`, `R1 = ( sP*sY, cP, -cY*sP )`, `R2 = ( -cP*sY, sP, cP*cY )`.
   Check: for a unit direction `(cP*sY, -sP, -cP*cY)` the frame direction is exactly (0, 0, -1). Hence "the ray runs from the frame origin along -Z for length L".
5. `T = render_pos - origin` (float, three subtractions of double operands: `(float)((double)rp - origin)`).
6. Entity matrix `E` (m00..m22, `+0x14..+0x34`) is combined: for each model vertex `v` the frame point is
   `p' = R * ( E * v + T )`, computed as `p'.x = a*c0 + b*c1 + c*c2 + t0` with `c0 = R0 . (m00, m10, m20)`, `c1 = R0 . (m01, m11, m21)`, `c2 = R0 . (m02, m12, m22)`, `t0 = R0 . T`, same for Y (R1) and Z (R2). Each coefficient is a three-term sum rounded to float once (`0x423F54..0x424188`, `0x424199..0x4241DF`).

### 2.2 Shape record stream (`0x4241E5..0x424875`)
`ptr = [0x463020 + shape*4]`. Loop: read `n` (int, advance 4):
- `n == 1`: end of shape (sets the done flag; the loop ends after this record).
- `n == 2`: part marker, part counter `+= 1` (the first marker makes it 0). Polygons before any marker report part -1 (counts as no hit).
- `n >= 3`: polygon of `n` vertices, `n` x 3 floats follow (stream advances 12 per vertex).
- any other `n` (0, negative): skipped, 4 bytes consumed.
The port's `ObhShapePoly.part` (`src/assets/shape.c`) follows the same rule (`Part` keyword = marker); `ShapeData` has no polygon before the first `Part` (checked), max 16 vertices per polygon (the local array holds ~21).

### 2.3 Per polygon (`0x42422C..0x424875`) for `n >= 3`
1. Transform all `n` vertices to the frame (2.1 step 6); store at `[ebp-0x168 + 12*i]`; copy vertex 0 to index `n` (closed ring). Track float min/max of X, Y, Z (init +/-9999.0 = `0x461C3C00`).
2. **Bounding reject** (float compares against float 0.0 at `0x43A064`, Z against the double -L): skip the polygon when `minX > 0`, `maxX < 0`, `minY > 0`, `maxY < 0`, `minZ >= 0` or `maxZ <= -L` (`0x4244FE..0x424576`). Equal values do not reject (except the last two).
3. **Crossing scan** over edges `i = 0..n-1` (vertex i -> i+1): if `y_i > y_{i+1}` swap the two endpoints (all three coordinates). Skip the edge unless `y0 <= 0 <= y1` and `y0 != y1` (`0x4246AE..0x4246ED`). Then `sx = (x1-x0)/(y1-y0)`, `sz = (z1-z0)/(y1-y0)` (floats), `xc = (-y0)*sx + x0`, `zc = (-y0)*sz + z0` (the point where the edge crosses y = 0). If `xc > 0`: remember `(xc, zc)` as the **right** crossing and `nR += 1`. If `xc < 0`: remember as the **left** crossing and `nL += 1`. `xc == 0` counts for neither. Each side keeps the **last** crossing found, not the nearest.
4. After the edges: if `nR < 1` or `nL < 1` the polygon is not hit. Otherwise `m = (zL - zR) / (xL - xR)` (0 when `xL == xR`), `zhit = (-xR)*m + zR` (float): the Z of the polygon plane on the ray axis.
5. Accept the polygon when **all three** hold: `zhit > -L` (strict), `zhit > best` (strict), `zhit < 0` (strict). Then `best = zhit` and `result = part counter`. Nearest = the largest (closest to 0) `zhit`; ties keep the first polygon.
No early exit: all polygons of the shape are scanned.

### 2.4 Behaviour worth stating [bytes]
- Planar-polygon assumption: inside test is "one crossing on each side of the origin along the line y = 0". Fine for convex polygons (all of `ShapeData` is meant to be convex); for non-convex or self-overlapping polygons the "last crossing per side" rule decides, not geometry.
- No back-face culling; both sides hit.
- Vertical ray (`dx = dz = 0`): `r = 0`, the division gives NaN/Inf, all later compares are "unordered" and the function returns -1 with no hit [bytes, not exercised in game: no vertical projectile is tested].
- The segment tested is `[origin, origin + L * u]` where `u` is the unit vector with the **yaw of (dx,dz)** and the **elevation `asin(dy)`** (not `asin(dy/|d|)`): exact only if `|d| = 1`.

## 3. Call sites (19, all inside `projectile_and_hit_update` `0x4154B7`) [bytes]

Pools: bullets `0x462260` (80 x 0x28, speed 500 player MG / jets / cobra / soldier bullets / etc.); shell pool `0x476E00` (`pool_gun_shells_6x40B`, cursor `0x447854` ring 0..5; **written by the player cannon (speed 400) and by tank / APC shells (speed 500, `0x420686..0x4207AB`, constant 500.0 at `0x43A4E8`)**); missile entities `0x1D6..0x1D7` (state table `+0x0C..+0x14` heading).

Ray setup per pool (pushed args):
| pool | loop head | origin | direction passed | L | K |
|---|---|---|---|---|---|
| bullets (A) | `0x4156D2` (idx 0..0x50) | pool pos **before** the move (`0x415707..0x41572B`) | `vel * K` (double product rounded to float; vy read **before** this tick's gravity `-0.16`, `0x4157D6`) | 500.0 (`0x407F4000` high dword) | 0.002 (`0x43A3E8`) |
| shells (B) | `0x417A6B` (idx 0..6) | pos before the move (`0x417AA0..0x417ABE`) | `vel * K` (`0x417B3C..0x417B6C`) | 400.0 (`0x40790000`, `0x43A428`) | 0.0025 (`0x43A420`) |
| missiles (C) | `0x419BF1` (0x1D6..0x1D7) | `pos - 280 * heading` (`0x41AACA..0x41AB33`) | heading from the state table (`0x46316C..0x463174`, used as is) | 280.0 (`0x40718000`, `0x43A490`) | none |

Hit-loop order and radius gates (gate = 3D distance from the entity world pos `+0x5C` to the **post-move** projectile pos, `< radius`; missiles use the missile's own pos): same order and radii as `ent_hit` in `src/game/game.c` (CH53 900, carrier 700, tank/APC 500, jet 670, bomber 1100 in A / 640 in B, cobra 590, C130 1270; Y gate 750, missiles 800). Sites:

| group | CH53 `0xB2..0xB9` shape 5 | carrier `0x126..0x165` shape 7 | tank `0x25..0x30` shape 0 | APC `0x49..0x54` shape 1 | jet shape 2 | bomber shape 3 | cobra shape 4 | C130 shape 6 |
|---|---|---|---|---|---|---|---|---|
| A bullets | `0x415BDA` | `0x41605D` | `0x4167B6` | `0x41697D` | `0x416C1F` | `0x41702A` | `0x417374` | `0x4177BB` |
| B shells | `0x4183AD` | `0x4186BD` | `0x418ADE` | `0x418EB0` | `0x419240` | `0x4194FA` | `0x4197A4` | `0x419A8D` |
| C missiles | `0x41B470` | - | `0x41AB7C` | `0x41B015` | - | - | - | - |

Return handling: caller treats `< 0` as no hit.

## 4. Pose given to the test (the key finding)

Before the call, **every site except tank and APC** (A: `0x415ABD..0x415B55` etc.) does: reset the entity matrix to identity (`0x403EC6`), rotate by roll (Z, `0x40464D`, if `+0x4C != 0`), pitch (X, `0x404511`, if `+0x44 != 0`), yaw (Y, `0x4045AF`, if `+0x48 != 0`), i.e. `M = Ry * Rx * Rz`, then copy world pos (`+0x5C..+0x64`) to render pos (`+0x38..+0x40`). This equals the port's `ent_hit_shape` pose (inverse Y, X, Z; signs checked against `0x4045AF/0x404511/0x40464D`: forward Ry `x' = xc + zs, z' = zc - xs`; Rx `y' = yc - zs, z' = zc + ys`; Rz `x' = xc - ys, y' = yc + xs`).

**The tank sites (`0x4167B6`, `0x418ADE`, `0x41AB7C`) and APC sites (`0x41697D`, `0x418EB0`, `0x41B015`) do only the identity reset (`0x416932`, `0x416B02`..) [bytes]: no rotation, no position copy.** So the hull is tested **un-rotated** (yaw, pitch and roll ignored), at whatever render pos is in the table.

What is in the table at that moment [derived]:
- Per tick: AI loops (`0x4051C8`, calls `0x401E9A`) -> `projectile_and_hit_update` (`0x401E9F`): its hit loops run first, **then** `entity_transform_pass_in_tick` (`0x41E7EB`: reset, angle rates, rotate Z/X/Y, copy pos -> render pos for every active entity) and `entity_camera_pass_in_tick` (`0x42286F..0x422D40`: `render = C^T-style rotate(render - camPos)`, matrix likewise; camera pos `0x478EE4..EC`, camera matrix `0x478EC0..E0`, `rx = p.x*C[0] + p.y*C[3] + p.z*C[6]`, etc.).
- The probe (end of tick) confirms the end state: in `out/trace/lock-tank-s1` tick 100 slot `0x25` has `pos = (775.9, 168, -6342)` and `render_pos = (-775.9, -652, 6342)`, i.e. camera pos (0, 820, 0), view yaw 180 (default). So at the start of the next tick the hull's render pos is in **camera space**.
- The only per-tick writes of the tank / APC hull render pos before the hit loops are the gun-aim states: tank orig state 9 (`0x405D2F..0x405E85`), APC orig state 0xE (`0x407703..0x40784F`), which rebuild the hull matrix and copy the world pos. Every other state leaves the previous tick's camera-space values.
- Conclusion [derived, **REFUTED by `lvl-4-s1`, see 0a**]: a tank or APC is hit in the original only while it is in its gun-aim state (hull at the correct world position, but un-rotated); in all other states the hull model sits at the camera-space position `Cam(pos - camPos)` (mirrored through the Y axis for the default view and 820 lower), un-rotated, where a world-space shell almost never passes. The earlier note "target pos/rot sync runs if rot != 0" (`derived-2026-11-27-c4.md`, WPN-07) is wrong for tanks and APCs.

## 5. Differences to our `seg_tri` / `ent_hit_shape` (`src/game/game.c:95..145`)

| # | original | ours | effect |
|---|---|---|---|
| 1 | tank / APC hull identity matrix, render pos stale or camera-space (section 4) | hull rotated by yaw/pitch/roll at `e->pos` every tick | **ours hits tanks/APCs far more often** (L70, L32, L95) |
| 2 | ray starts at old pos, fixed length L (500 / 400 / 280), direction `vel*K` | segment old pos -> new pos (full step) | shell pool: tank / APC shells move **500** per tick but L = **400**: the last 100 units of each step are never tested; ours tests all |
| 3 | elevation `asin(vy*K)`; `|d|` is 1.25 for 500-speed shells in pool B, 1.0 for player shells, 0.8 for the 400-speed pistol bullet in pool A | true direction | ray pitch exaggerated 25% (tank shells), reduced 20% (pistol): tilt of a few degrees, tens of units at the far end |
| 4 | nearest polygon wins (largest `zhit`), part of that polygon | first polygon in file order that the fan hits | different `part` when two polygons overlap on the ray (parts matter for jets/cobra/CH53 damage, not tanks) |
| 5 | polygon inside test = crossings on both sides of the origin along y = 0, strict compares (`zhit` in `(-L, 0)`, `xc == 0` counts nothing) | triangle fan from vertex 0 with Moller-Trumbore, inclusive bounds, `det < 1e-9` reject | edge / vertex grazes and non-convex polygons differ |
| 6 | polygon before the first part marker -> part -1 = miss | `part < 0 -> 0` = hit | none today (no such polygon) |
| 7 | double/x87 intermediates rounded once at float stores, `cos` of unrounded double P | float math, `D2R` rounded first | last-bit differences, irrelevant unless a ray grazes an edge |

## 6. Meaning for the symptoms

- **L70 soldiers orig 48 / ours 12** (`levels-p6a.md`, `F8b-l70.md`): soldiers come out of APCs when they stop and unload. Ours loses an APC to another tank's shell that the original misses (row 1 and 2), so ours unloads 12 instead of 48. Brake/wander timing was shown equal (`F8-b-finding.md`), so the rng split is a consequence.
- **L32 tank wreck ours t=654 / orig 685** (`F8c-l32.md`): the idle-player level kills tanks only with other tanks' shells (pool B). Ours kills tank#0 at 654; the original keeps it in state 3 at 685. Same mechanism. F8-c's doubt about rotation order is closed: the inverse order matches `0x404511/45AF/4064D` and is not the cause.
- **L95 ours 1505 / orig 1564, soldiers 48 / 42**: same family (APC loss earlier in ours).
Nothing here needs a change of the gate radii, post-move gate, kill rule or `destroy`.

## 7. Proposed requirements (next free `SPEC-GAME-107`; the duplicate `SPEC-GAME-105` was renumbered: crash debris is now `SPEC-GAME-112`)

- **SPEC-GAME-107** Ray test `ray_vs_shape_hit_test`: frame build, shape stream, bounding reject, crossing scan, acceptance rules of 2.1..2.3, precision rule (double per statement, round to float at the listed stores).
- **SPEC-GAME-108** Ray setup per pool: origin, `vel*K` rounding, L and K of section 3 (bullets 500 / 0.002, shells 400 / 0.0025, missiles 280, heading, origin `pos - 280*heading`); shell speed 500 for tank / APC shells goes through the 400 / 0.0025 ray.
- **SPEC-GAME-109** Pose rule: all kinds except tank / APC test with `M = Ry*Rx*Rz` at the world pos; tank and APC test with identity orientation.
- **SPEC-GAME-110** Tank / APC hull position: render pos is the previous tick's camera-space position (`rp = C^T (pos - cam)`, camera = (0, 820, 0) and the player's view matrix of that tick) unless the unit is in its gun-aim state this tick (tank orig 9, APC orig 0xE), where it is the world pos. Status `derived` until P0 passes.
- **SPEC-GAME-111** Test return: nearest polygon, strict ties, no hit when part < 0.

## 8. Port plan (pieces; signatures only)

- **P0 verify (no game code)**: probe hook at `0x423D9D` entry logging slot, shape, origin, direction, L, render pos, matrix (9 floats) and the return value, on the lockstep levels L70 / L32 (tools: `tools/bh2-probe/probe.c`, `tools/trace/`). Confirms or rejects SPEC-GAME-110; gives oracle numbers for P2 and the hull pose per state.
- **P1** `static void ray_frame(const double d[3], float R[9]);` frame matrix of 2.1 (float/double rules, NaN on `|dy| > 1`).
- **P2** `static int ray_shape_hit(const ObhShapeData *sd, int shape, const float E[9], const float rp[3], const float origin[3], const double d[3], double L);` returns part or -1 (steps 2.1 `T`, vertex transform, 2.2, 2.3). Replaces `seg_tri` for **all** callers; keep `ent_hit_shape`'s radius gate.
- **P3** `static int ray_hit_pool(const Game *g, const GameEnt *t, int pool, const float prev[3], const float vel[3]);` builds origin, `vel*K`, L per pool (A/B/C) and dispatches by pose rule; missiles: `ray_hit_missile(g, t, pos, heading)`.
- **P4** hull pose bookkeeping: `float rp[3]` per tank/APC entity, updated at the end of `game_step` (camera pass), overwritten with world pos in tank state 9 / APC state 0xE (in `ai.c`); `ent_pose(const GameEnt *e, float E[9], float rp[3])` returns identity + `rp` for tank/APC, `Ry*Rx*Rz` + `pos` otherwise.
- **P5** switch `proj_pass`, `missile_hit` to P3 and remove `seg_tri`; add the test `tests/` unit for P2 with P0 oracle values, then re-run L70 / L32 / L95 / L79 (`levels.mjs`), ctest and `tests/play`.
Order: P0 -> P1 -> P2 (+ unit test, behaviour of non-tank kinds must not change except rows 2..5) -> P3 -> P4 -> P5. P1..P3 can land with the tank/APC pose still rotated (smaller, reviewable step); P4 is the behaviour change.

## 9. Open questions

1. Runtime proof of the hull pose (P0). The static chain is complete but the claim "hull is camera-space except in aim states" was not seen live.
2. How the loader (`0x427225..0x427D2A`) fills the shape table `0x463020` from `ShapeData` (mirroring, scale/translate): the port's parse (`src/assets/shape.c`) is assumed equal; compare vertex counts against a memory dump.
3. Missile site (C): origin `pos - 280*heading` assumes the heading in the state table equals the velocity direction after guidance; the gate point and slot pos of the missile were read, the guidance code (`0x419D...`) was not re-checked here.
4. `0x44ABB0` has no reader (checked), so the hit Z is dead data.

## 10. PROOF (commands)

- Listing: `objdump -d -M intel --start-address=0x423d00 --stop-address=0x424a00 out/assets/BH2Game/BH2.exe` (function `0x423D9D..0x424896`).
- Call sites: `objdump -d -M intel out/assets/BH2Game/BH2.exe | grep 'call   0x423d9d'` (19 lines: `415bda 41605d 4167b6 41697d 416c1f 41702a 417374 4177bb 4183ad 4186bd 418ade 418eb0 419240 4194fa 4197a4 419a8d 41ab7c 41b015 41b470`).
- Tank / APC sites without rotation: in the same dump, the lines between the preceding `call 0x430784` and the `call 0x423d9d` contain only `call 0x403ec6` (`416932`, `41676b`, `418a93`, `418e65`; missile sites have no `403ec6` at all in their window: `41aa8e..41ab7c`, `41af27..`), versus `0x40464d/0x404511/0x4045af` plus the `0x44ac18` copy for the other kinds (e.g. `415abd..415b55`).
- Constants (`.rdata`, file offset = `0x400 + ...`, read with Python `struct`): `0x43A3E8 = 0.002`, `0x43A420 = 0.0025`, `0x43A490 = 280.0`, `0x43A428 = 400.0`, `0x43A4E8 = 500.0`, `0x43A3F0 = 0.16`, `0x43A030 = 0.0` (double), `0x43A064 = 0.0` (float), `0x461C3C00 = 9999.0`, `0xC7000000 = -32768.0`.
- Camera-space render pos: `node tools/trace/decode.mjs out/trace/lock-tank-s1/ticks.bin --tick 100 --slot 0x25`.
