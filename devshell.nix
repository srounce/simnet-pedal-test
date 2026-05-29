{ pkgs }:
let
  mingw = pkgs.pkgsCross.mingwW64;
in
pkgs.mkShell {
  # Add build dependencies
  packages = [
    pkgs.cmake
    pkgs.gnumake
    mingw.stdenv.cc
  ];

  # Add environment variables
  env = { };

  # Load custom bash code
  shellHook = ''
    if [ ! -f "CMakeCache.txt" ] || ! grep -q "x86_64-w64-mingw32" "CMakeCache.txt" 2>/dev/null; then
      cmake -S . -B . -DCMAKE_TOOLCHAIN_FILE=./mingw-toolchain.cmake
    fi
  '';
}
