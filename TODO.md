# TODO
The one list of open work. Take the top item of **Now**, then **Next**. One line per task: ID, what, why or where, how to know it is done.
- Start a task: move it to **Now**. Finish it: delete the line in the same commit (the commit is the record). IDs are never reused; next free ID: T-27.
- Fidelity differences live in `spec/KNOWN-GAPS.md`, session state in `out/session/STATE.md`. Do not copy them here.

## Now
(nothing in progress)

## Next
- **T-26** (high) Release build without game assets, and a simple way for players to add their own, so the project can be listed on Quiver (quiverlauncher.com) (maintainer, 2026-12-26).
  - Known: `scripts/package.mjs --no-assets` exists, but the zip ships `extract-assets.mjs` without the `lib.mjs` it imports, so the script cannot start there; it also needs Node, and `7z` for an ISO. The game reads `assets/` next to the executable (`src/assets/path.c`), with the original names and relative paths, in any letter case. The web build already has an import screen (SPEC-PLAT-020).
  - Quiver (read 2026-12-26 in its README and source, not tried): it installs from our own GitHub release files and never hosts game files. For apps that support it, the player gives their own copy and Quiver puts it where the app needs it; that is set per app in Quiver's catalog (`setupFiles`). The copy can be a whole folder, checked by the names it must hold, and is put in the app's folder or passed by a flag or an environment variable (we already read `BH_ASSET_DIR`). An ISO would need our own import step. To find out: how to ask for this when submitting (quiverlauncher.com/submit).
  - Keep: the source uses the original asset names and relative paths as they are, so the release note can say "copy these folders here".
  - Decided (maintainer, 2026-12-26): GitHub Actions builds it. The rule today is local builds only (`CLAUDE.md`), so write an ADR and change that rule first; T-05 then describes the new CI instead of removing the claims. CI never has the assets, so its zips are always no-assets.
  - To decide: copy by hand, a script, or an import step in the game.
  - Done: the no-assets zips start with a clear message when assets are missing, run after the steps in the release note, and hold no game file (checked by a script).
- **T-16** (major bug, desktop) The Windows build opens a console window when the game starts. Same check for Linux.
  - Known: `CMakeLists.txt` never sets the Windows GUI subsystem (`WIN32_EXECUTABLE`), so `obh.exe` is a console program. Keep the text output of `--help` and `--headless-check` usable from a terminal.
  - Done: a double click on the MSVC release shows only the game window; the Linux release opens no terminal.
- **T-17** (bug, desktop) Remember resolution, fullscreen and window position between starts.
  - Known: `obh.ini` has `Width`, `Height` and `Fullscreen`, written when the front-end ends (`src/ui/ui.c`, `flush_cfg`); the position is not saved. Check first why size and fullscreen are lost, if they are. Wayland does not let a program set its position.
  - Done: closing and starting again gives the same size, mode and position (position where the system allows it), also after closing during a run, and never off-screen when a monitor is gone.
- **T-18** (bug, desktop) Resolution is chosen in the settings only; the player cannot resize the window, or at least not below a minimum. If the window size does change, the resolution stays and the picture is scaled.
  - Known: the window is resizable with a 640x480 minimum (`src/main.c`), and the battlefield draws at window size. Tiling window managers (niri) resize windows anyway, so the scaling case is needed. The menu offers three sizes only. Changes SPEC-ENGINE-061.
  - Done: dragging an edge does nothing on Windows; a forced resize keeps the chosen render size.
- **T-19** (bug, desktop) Black bars left and right on a wide screen.
  - Known: widescreen works but is off by default (`Widescreen=0`, decided 2026-11-24, SPEC-ENGINE-062) and can only be turned on in `obh.ini` or with `--widescreen 1`. Menus are 4:3 art and keep their bars (SPEC-ENGINE-066).
  - To decide: a settings row only, or also on by default. Done: a player can turn it on in the game.
- **T-20** (bug, render) Flying vehicles and objects disappear after some distance; helicopters are mostly fine (maintainer play test, 2026-12-26).
  - Known: the original has no distance cull, only the 32700 far clip (SPEC-ENGINE-074), and our old cull was removed (FX-22). Jets turn back only past 25000 on x or z, so on a diagonal they can pass the far clip.
  - Suspects, not proven: that far clip, or the view-cone test in `src/engine/gfx.c`. Check: log kind, position and active state when one vanishes, and compare with the original.
  - Done: a cause with evidence; fixed if ours differs from the original, else a decision whether to draw farther.
- **T-01** Try the Linux zip on Ubuntu 22.04 and Debian 12 (podman). The glibc 2.35 claim (ADR-0025) is only read from the binary. Done: `obh --headless-check` renders in both containers.
- **T-02** Web build: set `-ffp-contract=off` as in the Windows and Linux release builds (L125); emcc is clang too. Done: flag in `CMakeLists.txt`, `scripts/test-web.mjs` passes.
- **T-03** Release zips ship every `docs/*.md`, also our `lessons.md`. Copy only what a player needs. Where: `scripts/package.mjs`. Done: the zip holds `USER-GUIDE.md` and `BUILDING.md` only.
- **T-04** `docs/USER-GUIDE.md` describes a build from source. Add how to start the release zips, and the controls. Done: a player can use it without the README.
- **T-05** Docs still say CI builds Windows and macOS, but there is no `.github/`. Where: `README.md`, `docs/BUILDING.md`, SPEC-PLAT-006, SPEC-PLAT-015. Wait for T-26, which adds GitHub Actions. Done: the docs say what CI really builds.
- **T-06** `spec/ROADMAP.md` phase statuses are from November (audio "partial", fidelity "open"). Done: they match the scorecard and `KNOWN-GAPS.md`.

## Later
- **T-07** Script the release steps (both zips, `obh2002-*` names, start check, notes); done by hand for rc4. Done: one command makes `out/dist/<version>/`.
- **T-08** `scripts/package.mjs` without `--win` always makes the Linux build, also on macOS. Done: it packages the native build on macOS, or says it cannot.
- **T-09** Visual Studio and `cl.exe` support: SPEC-PLAT-010..015.

## Enhancements (maintainer, 2026-12-25 and 2026-12-26)
Additions the original does not have. Each needs a spec item first, and must leave the original behaviour and the lockstep runs unchanged.
- **T-10** Mobile support: touch screen controls (aim, fire, weapon and action buttons, menus). To decide: web build on phones only, or also a native Android app.
- **T-11** Improve the keyboard controls. To decide: what exactly. Known today: letter keys work in lowercase only, as in the original (SPEC-GAME-046), so Caps Lock silently disables them; `Esc` ends the run with no question (T-22); keys cannot be changed.
- **T-12** A page and in-game hints that show what each button really does. The correct key list is in `README.md`, "Controls".
- **T-13** Add a secret cheat. To decide: what it does and how it is triggered. It must work in release builds, where the dev menu is compiled out (SPEC-DEBUG-001).
- **T-14** The gun movement and the objects feel too fast (maintainer play test, 2026-12-25). Gather data first, change nothing before that.
  - Known: the sim runs at 32 ticks per second, measured from 42 videos of the original on Windows (SPEC-GAME-049, `spec/analysis/yt-tick-rate.md`); per tick, speeds match the original's traces.
  - Measure: (a) real ticks per second in the nix build and in the release zips, on Wayland and X11, at the monitor's refresh rate; (b) degrees the gun turns for the same mouse travel, ours against the original (SPEC-GAME-040), at several window sizes and mouse settings; (c) seconds a unit needs over a known distance, ours against the videos.
  - Done: a note in `spec/analysis/` with the numbers and a verdict: a bug to fix, an option to add (game speed, mouse sensitivity), or no change.
- **T-15** Stop the view from spinning at the start of a run, until the mouse is moved (maintainer play test, 2026-12-25).
  - Known: the original does spin at start in 800x600 and up; we left that out on purpose (`spec/re/yaw-startup.md`, SPEC-GAME-040), so a spin in ours is a bug. The gun turns at a rate set by the mouse offset, so one stray offset keeps it turning.
  - Suspect, not proven: the first mouse delta after `DisableCursor()` holds the jump from the menu pointer, and `input_recentre` runs before it arrives (`src/main.c`, `src/engine/input.c`). The log also shows that Wayland refuses to set the cursor position.
  - Check: log the first deltas of a run on Wayland, X11, Windows and web, entered from PLAY, from `--play`, and after the dev menu closes.
  - Done: the yaw stays at 180 from the start of a run until the player moves the mouse, with a test that fails without the fix.
- **T-21** (low) Foot soldiers should not appear too far away: they are too easy to kill before they are a threat. To decide: how close, and for which carriers. Gather first where soldiers get out in ours and in the original (known: APCs unload below 2800, `spec/KNOWN-GAPS.md` row 3).
- **T-22** (low) Mouse and `Esc` in play: the wheel changes the weapon, right click fires a missile, `Esc` pauses and `Esc` again resumes. Pressing `Esc` repeatedly must never end the run.
  - Known: in the original `Esc` ends the run at once, also while paused (SPEC-GAME-061, ADR-0014), so both need a change. Decided (maintainer, 2026-12-26): the player leaves a run with a Quit button in the pause menu.
- **T-23** (lowest) Improve the debug menu (`src/engine/dev_overlay.c`, dev builds only). To decide: what exactly.
- **T-24** (lowest) Mod support. To decide: what a mod can change (art, sounds, levels, unit values) and how it is loaded; mods must not need changes to the original files.
- **T-25** (lowest) Level builder. To decide: a separate tool or inside the game, and whether it writes the original level format. Best after T-24, which would load its levels.
