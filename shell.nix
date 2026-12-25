# What the CMake build needs, on NixOS or with Nix: nix-shell --run 'cmake -B out/build && cmake --build out/build'
{ pkgs ? import <nixpkgs> { } }:
pkgs.mkShellNoCC {
  packages = with pkgs; [
    cmake gnumake python3 git curl jq unzip cacert
    cargo rustc gcc
    dotnet-sdk_8 # RXDK's tools
    # oxos: LLVM 21 without Nix's wrappers, which add options for Linux programs
    llvmPackages_21.clang-unwrapped llvmPackages_21.lld llvmPackages_21.llvm
  ];
  shellHook = ''
    export DOTNET_ROOT=${pkgs.dotnet-sdk_8}/share/dotnet
  '';
}
