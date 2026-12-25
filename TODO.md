# TODO
The one list of open work. Take the top item of **Now**, then **Next**. One line per task: ID, what, why or where, how to know it is done.
- Start a task: move it to **Now**. Finish it: delete the line in the same commit (the commit is the record). IDs are never reused; next free ID: T-10.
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
