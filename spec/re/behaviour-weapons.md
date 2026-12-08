# Behaviour: player weapons
- Card: P1-16   - Author tier: elephant   - Date: 2026-11-22
- Sources: `BH2.exe` 0x4154B7 (fire + bullet update + hit test, decompile lines ~300-2000), 0x40101D (trigger/cooldown), 0x423D9D (hit test), 0x429201 (ammo limits), `README.TXT`
- Status: draft. **Superseded in part by `behaviour-damage.md` (REA pass 2026-11-23): the hit-and-damage rules below marked CORRECTED are wrong or incomplete; read that file first.**

Ticks run at 32 per second in the port (SPEC-GAME-049; Wine measured 34.5 per second). Speeds are units per tick; gravity pulls shells down.

| Weapon (key) | Ammo store (cap) | Fire rule | Projectile | Notes |
|---|---|---|---|---|
| Machine gun (default, mode 0; muzzle flash scale 0.15, 4 active ticks, `behaviour-damage.md` section 6) | bullets, level value, cap 500, -1 per shot | button held: phase counter 0..6; a shot on phases 0 and 3, left and right barrel alternately: **2 shots per 7 ticks (about 9.8 shots/s)** | pool of 80; muzzle 220 units ahead and 30 to the side; **speed 500**, gravity -0.16 per tick on vertical speed, dies when beyond +-25000 in x/z, above 10000 in y, or below the terrain | sound MachineGun.wav (10 round-robin buffers); tracer + smoke puff on ground hit |
| AltGun (level flag `AltGun`, same slot, mode 0) | bullets | phase counter 0..2: **1 shot per 3 ticks (about 11.5/s)** | same pool, speed 500, muzzle 80 ahead, 8 to the side | M60 model (AltGun2: Mortor); replaces the twin gun on levels that say `AltGun`; muzzle flash 30 units at 80 ahead + brass casing (SPEC-ENGINE-072) |
| AltGun2 (level flag) | bullets | 1 shot per 3 ticks | pool shot with a random spread and a visible shell casing; speed 500 | only 17 of 99 levels use it |
| Cannon / shells (mode 1) | shells, cap 20, -1 per shot | button: one shell then **30-tick cooldown (about 0.9 s)** | separate pool of 6; **speed 400**; muzzle 265 ahead | CannonClose / CannonFar wav; big explosion, splash damage not found |
| Pistol (key G, mode 2) | clip 15 at each level start, -1 per shot | one shot per button press (needs release); 4-tick phase | shared bullet pool, **speed 400**, muzzle 100 ahead | Pistol.wav |
| Missile (key M) | missiles, cap 20 | two launcher slots; a free slot is consumed per press | entity in slots 0x1D6..0x1D7 (likely; life counter starts at 130 ticks) | Missile.wav; guidance SPEC-GAME-032 |
| Flares (key F, night only) | flares, cap 20 | key press (night level, flares > 0) | flare entities | **lights only, no decoy** (SPEC-GAME-031) |
| Bomber air strike (key B) | one use per level when `Bombers` in the level file | activates all 9 BOMBER slots (0x85..0x8D) at once | bombs kill soldiers within 500 and hurt the player within 300; never vehicles (SPEC-GAME-027) | B58 model; friendly aircraft; they are not counted in ENEMY |

## Hit test and damage
- Each bullet moves, then every live enemy of a class within a class-specific radius (CH53 900, jets 670, enemy shots 700, others between 300 and 900) is tested with the **segment-vs-polygon test** `0x423D9D` (soldiers: a narrow ray box, `0x424897`, not a sphere) against that enemy's `ShapeData` shape, which returns the index of the part that was hit (the order the parts appear in `ShapeData`), or no hit.
- **CORRECTED (confirmed):** part 0 destroys the target outright only for jets, cobras, CH53 and C130 hit by *bullets*. **Bullets (machine gun, AltGun, AltGun2, pistol) do no damage to tanks and APCs**; cannon shells and missiles destroy them on any polygon. Cannon shells and missiles destroy aircraft on any part. Full matrix: `behaviour-damage.md` section 2.
- Other parts remove hit points from the target's counter: second part (jet/bomber `body`, helicopter `body_primary`) -2, third part (`body_secondary`) -1; at 0 or below the target blows up. Starting hit points come from the level loader: **4 for JET and BOMBER slots, 8 for COBRA / CH53 / C130 slots, tank and APC slots have no hit points (not hurt by bullets at all)**. (The loader reuses its "current hit points" local across objects, a likely original quirk: a tank or APC declared after a jet in a level file inherits 4.) (likely)
- Each kill subtracts the unit's weight from ENEMY (see `behaviour-scoring.md`) and spawns 40 debris/fire entities (`0x4232FA`, count 0x28).
- A bullet that reaches the ground leaves a small hit sprite and ends. A bullet that destroys an enemy shot (slots 0x126..0x165) subtracts 1 from ENEMY.

## Open questions
- Splash: cannon/missile ground impact kills soldiers within 400, no damage to vehicles (answered, `behaviour-damage.md`).
- Exact angular spread of AltGun2.
- Missile guidance (turn rate, speed).
