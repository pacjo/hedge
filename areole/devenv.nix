{ pkgs, lib, config, ... }:
{
  languages.cplusplus.enable = true;

  packages = with pkgs; [
    tio
    esptool
    platformio-core

    # for nanopb via pio library
    python3Packages.protobuf
    python3Packages.grpcio-tools
  ];
}
