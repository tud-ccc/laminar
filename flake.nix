{
  description = "A very basic flake";

  inputs = {
    nixpkgs.url = "github:nixos/nixpkgs/nixos-26.05";
    flake-utils.url = "github:numtide/flake-utils";
    mlir = {
      url = "github:tanneberger/mlir.nix/main";
    };
  };

  outputs = { self, nixpkgs, flake-utils, mlir }:
    flake-utils.lib.eachDefaultSystem
      (system:
        let pkgs = nixpkgs.legacyPackages.${system}; in
        {
          devShells.default = import ./shell.nix { inherit pkgs; mlir = mlir; };
        }
      );
}
