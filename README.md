# Harvest Moon 64 Recomp Mods

This is a collection of mods made for [Harvest Moon 64 Recomp](https://github.com/HarvestMoon64Recomp/HarvestMoon64Recomp).

## Building

Initialize the shared submodules with `git submodule update --init --recursive`. Install LLVM 18 (clang and lld), make, and [RecompModTool](https://github.com/N64Recomp/N64Recomp), and place RecompModTool in the repository root.

- `make` builds all mods.
- `make list` lists available packages.
- `make MOD=AutoReel` builds one mod.
- `make MOD=AutoReel elf` builds an ELF without packaging.

On macOS, install LLVM with `brew install llvm@18`. Each `.nrm` is written to `build/packages/<Mod>/`.
