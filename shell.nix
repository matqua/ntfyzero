# Development shell for building this CardputerZero app on NixOS.
#
#   nix-shell
#   sim                                         # build and run the desktop simulator
#   cmake --workflow --preset cp0-cross-package # device build, .deb written to dist/
{ pkgs ? import <nixpkgs> { } }:

let
  crossPkgs = pkgs.pkgsCross.aarch64-multiplatform.buildPackages;
  crossGcc = crossPkgs.gcc-unwrapped;
  crossBinutils = crossPkgs.binutils-unwrapped;
  nixPrefix = "aarch64-unknown-linux-gnu-";

  # The project's toolchain file looks for Debian-style `aarch64-linux-gnu-*`
  # tools and links against the Debian BSP sysroot in .cache/. Nixpkgs names
  # them `aarch64-unknown-linux-gnu-*`, and its gcc would record a /nix/store
  # dynamic linker that does not exist on the device, so gcc and g++ are
  # wrapped to use the device's loader path.
  cp0Cross = pkgs.runCommand "cp0-cross-tools" { } ''
    mkdir -p $out/bin
    for t in ar as ld nm objcopy objdump ranlib readelf strip; do
      ln -s ${crossBinutils}/bin/${nixPrefix}$t $out/bin/aarch64-linux-gnu-$t
    done
    ln -s ${crossGcc}/bin/${nixPrefix}cpp $out/bin/aarch64-linux-gnu-cpp
    for t in gcc g++; do
      cat > $out/bin/aarch64-linux-gnu-$t <<EOF
    #!${pkgs.runtimeShell}
    exec ${crossGcc}/bin/${nixPrefix}$t -Wl,--dynamic-linker=/lib/ld-linux-aarch64.so.1 "\$@"
    EOF
      chmod +x $out/bin/aarch64-linux-gnu-$t
    done
  '';

  # The linux-x86-64 preset hardcodes /usr/bin/gcc, which NixOS does not have.
  sim = pkgs.writeShellScriptBin "sim" ''
    set -euo pipefail
    cmake --preset linux-x86-64 -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
    cmake --build --preset linux-x86-64-dbg
    exec build/linux-x86-64/Debug/ntfyzero "$@"
  '';
in
pkgs.mkShell {
  nativeBuildInputs = [
    pkgs.cmake
    pkgs.ninja
    pkgs.pkg-config
    pkgs.dpkg
    pkgs.file
    crossBinutils
    cp0Cross
    sim
  ];

  # Desktop simulator dependencies.
  buildInputs = [
    pkgs.SDL2
    pkgs.freetype
    pkgs.fmt
    pkgs.libpng
    pkgs.libjpeg
    pkgs.zlib
    pkgs.curl
  ];

  # miniaudio opens PulseAudio or ALSA with dlopen at run time; NixOS has no global lib path.
  LD_LIBRARY_PATH = pkgs.lib.makeLibraryPath [ pkgs.libpulseaudio pkgs.alsa-lib ];
}
