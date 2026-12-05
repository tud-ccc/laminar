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
        let
          pkgs = nixpkgs.legacyPackages.${system};
          rflow = pkgs.callPackage ./nix/rflow.nix { mlir = mlir; };
        in
        {
          packages.default = rflow;
          packages.laminar = pkgs.callPackage ./nix/laminar.nix { mlir = mlir; rflow = rflow; };
          devShells.default = import ./shell.nix { inherit pkgs; mlir = mlir; };
        }
      );
}
