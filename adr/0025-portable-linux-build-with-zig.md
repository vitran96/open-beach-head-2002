# 0025. Portable Linux release build with zig cc
- Status: accepted
- Date: 2026-12-25
## Context
The Linux package held the nix dev-shell binary: loader, raylib and libglvnd in `/nix/store`. On other machines it could not start; on Fedora outside nix it found no EGL driver. It also needed glibc 2.43.
## Decision
- `node scripts/build.mjs --linux` builds with CMake and `zig cc -target x86_64-linux-gnu.2.35` (`cmake/toolchains/linux-zig.cmake`); raylib 5.5 is linked in, with X11 and Wayland. The result needs only glibc >= 2.35 (Ubuntu 22.04, Debian 12) plus the player's own desktop libraries and GPU driver.
- zig is pinned in `mise.toml`, not installed on the system. The flake still gives CMake, Ninja and the X11/Wayland headers.
- `package.mjs` packages this build and refuses a binary that mentions `/nix/store`.
- Not chosen: gcc from an old nixpkgs (second nixpkgs input plus a patchelf step), an old-distro container, AppImage (the zip already runs as is).
## Consequences
Packaging no longer reconfigures the dev build in `out/build`. zig cc is clang, so `-ffp-contract=off` is set as for clang-cl (L125).
