{
  description = "REA analysis engines (Ghidra, JADX) for this project";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs = { nixpkgs, ... }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};
      # Version and hash pinned by `rea doctor`; bump together with REA.
      jadxMcpJar = pkgs.fetchurl {
        url = "https://github.com/1013503897/jadx-headless-mcp/releases/download/v0.7.1/jadx-headless-mcp-0.7.1-all.jar";
        sha256 = "6e5eacf500b64292bfb73c49797c1958f6ee44646e43e868039ae7feb573ff75";
      };
    in {
      devShells.${system}.default = pkgs.mkShell {
        packages = [ pkgs.ghidra pkgs.jdk25 pkgs.gcc pkgs.cmake pkgs.ninja pkgs.pkg-config pkgs.raylib pkgs.p7zip pkgs._7zz pkgs.wineWow64Packages.stable pkgs.pkgsCross.ucrt64.stdenv.cc
          # MSVC-ABI cross build from Linux (clang-cl + xwin SDK, see cmake/toolchains/msvc-clang-cl.cmake)
          pkgs.xwin pkgs.llvmPackages.clang-unwrapped pkgs.llvmPackages.lld pkgs.llvmPackages.llvm
          # Headers for the portable Linux build (zig from mise.toml, see cmake/toolchains/linux-zig.cmake)
          pkgs.libx11 pkgs.libxrandr pkgs.libxinerama pkgs.libxcursor pkgs.libxi pkgs.libxext pkgs.wayland pkgs.wayland-scanner pkgs.libxkbcommon
          # Web build (ADR-0015/0017) and its browser test: emcc, plus Playwright with nix-provided browsers (no npm install)
          pkgs.emscripten pkgs.playwright-driver
          # Video/screenshot capture of the original under Wine and of our game (ADR-0020): Xvfb virtual display, xdotool (XTEST input for scripted play, tools/wine-ref/play.mjs), grim/wf-recorder for niri
          pkgs.xvfb pkgs.xdotool pkgs.grim pkgs.wf-recorder pkgs.wayland-utils ];
        GHIDRA_INSTALL_DIR = "${pkgs.ghidra}/lib/ghidra";
        JAVA_HOME = "${pkgs.jdk25}/lib/openjdk";
        PLAYWRIGHT_BROWSERS_PATH = "${pkgs.playwright-driver.browsers}";
        PLAYWRIGHT_SKIP_VALIDATE_HOST_REQUIREMENTS = "true";
        PLAYWRIGHT_DRIVER_DIR = "${pkgs.playwright-driver}";
        REA_JADX_MCP_JAR = "${jadxMcpJar}";
      };
    };
}
