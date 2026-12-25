# TODO
The one list of open work. Take the top item of **Now**, then **Next**. One line per task: ID, what, why or where, how to know it is done.
- Start a task: move it to **Now**. Finish it: delete the line in the same commit (the commit is the record). IDs are never reused; next free ID: T-16.
- Fidelity differences live in `spec/KNOWN-GAPS.md`, session state in `out/session/STATE.md`. Do not copy them here.

## Now
(nothing in progress)

## Next
- **T-01** Try the Linux zip on Ubuntu 22.04 and Debian 12 (podman). The glibc 2.35 claim (ADR-0025) is only read from the binary. Done: `obh --headless-check` renders in both containers.
- **T-02** Web build: set `-ffp-contract=off` as in the Windows and Linux release builds (L125); emcc is clang too. Done: flag in `CMakeLists.txt`, `scripts/test-web.mjs` passes.
- **T-03** Release zips ship every `docs/*.md`, also our `lessons.md`. Copy only what a player needs. Where: `scripts/package.mjs`. Done: the zip holds `USER-GUIDE.md` and `BUILDING.md` only.
- **T-04** `docs/USER-GUIDE.md` describes a build from source. Add how to start the release zips, and the controls. Done: a player can use it without the README.
- **T-05** Docs still say CI builds Windows and macOS, but there is no `.github/`. Where: `README.md`, `docs/BUILDING.md`, SPEC-PLAT-006, SPEC-PLAT-015. Done: no CI claim left.
- **T-06** `spec/ROADMAP.md` phase statuses are from November (audio "partial", fidelity "open"). Done: they match the scorecard and `KNOWN-GAPS.md`.

## Later
- **T-07** Script the release steps (both zips, `obh2002-*` names, start check, notes); done by hand for rc4. Done: one command makes `out/dist/<version>/`.
- **T-08** `scripts/package.mjs` without `--win` always makes the Linux build, also on macOS. Done: it packages the native build on macOS, or says it cannot.
- **T-09** Visual Studio and `cl.exe` support: SPEC-PLAT-010..015.

## Enhancements (maintainer, 2026-12-25)
Additions the original does not have. Each needs a spec item first, and must leave the original behaviour and the lockstep runs unchanged.
- **T-10** Mobile support: touch screen controls (aim, fire, weapon and action buttons, menus). To decide: web build on phones only, or also a native Android app.
- **T-11** Improve the keyboard controls. To decide: what exactly. Known today: letter keys work in lowercase only, as in the original (SPEC-GAME-046), so Caps Lock silently disables them; `Esc` ends the run with no question; keys cannot be changed.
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
