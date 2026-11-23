# 0020. Video capture in a private virtual display (Xvfb + ffmpeg x11grab)
- Status: accepted (prototyped and measured 2026-11-23)
- Date: 2026-11-23
## Context
`tools/wine-ref/record.mjs` takes `niri msg action screenshot-window` shots in a loop: about 440 ms apart (2.3 fps), so effects shorter than 1 s (muzzle flash, explosions, deploy ramps) cannot be timed. We need real video of the ORIGINAL (Wine) and of our game, with per-frame timestamps, that an unattended agent can start and stop. Host: Fedora, niri 26.04 (Wayland), `/usr/bin/ffmpeg` (Fedora build: no libx264; has ffv1, libopenh264).

## Options tried (all measured here)
1. **Xvfb + `ffmpeg -f x11grab`, game inside the private display (chosen).** Wine runs fine under Xvfb with Mesa llvmpipe (EGL); the original needs no real GPU. Our raylib game also runs (nix Xvfb needs `LD_LIBRARY_PATH=/usr/lib64 LIBGL_DRIVERS_PATH=/usr/lib64/dri` to get host Mesa for GLX). Nothing appears on the desktop, only the game is in the picture, no compositor involved, no user interaction, any frame rate x11grab can sustain (60 fps sampling used). Cost: the original needs about 50 s to show its first picture with software GL.
2. **wf-recorder (wlr-screencopy).** niri supports `zwlr_screencopy_manager_v1` (checked with wayland-info), and wf-recorder works (a 6 s region capture gave 347 frames, about 58 fps). Rejected as primary: it records a screen rectangle, so it also records whatever else is there (private windows, notifications), niri does not tell us a window's absolute position, the game window must be visible on the active workspace (an occluded Xwayland window stayed black), it only emits frames on damage, and it disturbs the maintainer's desktop. Kept installed for manual use.
3. **grim (wlr-screencopy), single frames.** Works (screen and region); not video. Installed for `tools/wine-ref/shot.mjs`.
4. **ffmpeg x11grab on the Xwayland window of the game in the real session.** Returns one frozen frame: Xwayland does not expose GL window content through XGetImage. Rejected.
5. **PipeWire / xdg-desktop-portal screencast.** Needs a portal backend and a per-session user consent dialog; not unattended. Not tried further.
6. **gpu-screen-recorder, wl-screenrec.** Not packaged here, need GPU/KMS access or wlr-screencopy dmabuf like wf-recorder; no advantage over 1 and 2. Not tried.
7. `niri msg action screenshot-window` (the old method): stays as the no-install fallback for one window (`shot.mjs window`).

## Decision
- `flake.nix` adds `xvfb`, `grim`, `wf-recorder`, `wayland-utils` (diagnostics, `wayland-info`) and `_7zz`. Project-local only.
- `tools/wine-ref/video.mjs original|ours` starts Xvfb on a free display, starts the game in it, waits for the first non-black frame, then records with `-use_wallclock_as_timestamps 1` and `mpdecimate` set so only bit-identical frames are dropped (verified: 67 frames kept = 67 distinct images in an md5 run-length count). The result is one frame per DISTINCT image with its real timestamp: `rec.mkv` (lossless ffv1), `rec.mp4` (preview, libopenh264), `frames/NNNNNN.png`, `frames.tsv`, `events.log` (supports `video.mjs mark TEXT`). The frame list therefore is the game's real frame rate; no duplicated frames.
- `tools/wine-ref/frames.mjs` measures from that: `info`, `at`, `sheet` (ImageMagick contact sheet), `diff` (changed pixels per frame, optional crop).
- `tools/wine-ref/shot.mjs` (screen / region via grim, window via niri) for single shots.
- 7-Zip: the dev shell has p7zip (`7z`) and 7-Zip 26.04 (`7zz`); both open the ISO. `scripts/lib.mjs` `sevenZip()` picks the first of `7zz`, `7z`, `7za` on PATH; `extract-assets.mjs` and `wine-setup.mjs` use it.
## Consequences
- Measured frame rates (machine loaded by other agents, load average 7..10): ours 24..37 distinct fps (60 Hz sampling), the original under Wine + llvmpipe about 11 fps (frame intervals 60..120 ms, median about 100 ms). That is 4-5x better than 440 ms, but below 30 fps for the original: it is the game's own rendering rate in this setup (capture overhead was ruled out: the same count appears with a bare md5 run and a full ffv1 recording), not the recorder. The original's logic is wall-clock timed (34.5 ticks/s, GetTickCount), so event times are still true; one frame is about 3 ticks. Rendering on the real GPU through niri was not faster in a rough test (about 6.5 distinct fps) and needs the window on screen.
- ffv1 is large (about 15 MB/s of busy picture); keep recordings short, they live in `out/` (gitignored).
- The `LD_LIBRARY_PATH=/usr/lib64` Mesa trick is Fedora-specific (same as `scripts/run.mjs` and `scripts/lib.mjs`).
- `record.mjs` stays for recording the real desktop session with the launcher and menu windows.
