<div align="center">

<img src="assets/banner.svg" alt="wxl-modern-m2" width="100%">

[![License](https://img.shields.io/badge/license-GPLv3-d49a45?style=flat-square&labelColor=0a0a0a)](LICENSE)
![Client](https://img.shields.io/badge/client-3.3.5a%20·%2012340-c9ccd1?style=flat-square&labelColor=0a0a0a)
[![SDK](https://img.shields.io/badge/SDK-1.2-d49a45?style=flat-square&labelColor=0a0a0a)](https://github.com/WarcraftXL/wxl-sdk)

</div>

# wxl-modern-m2

A WarcraftXL client extension that reads the models (`.m2` files, with their `.skin`, `.anim`, `.bone`, `.skel` and `.phys` files) of newer clients natively, with levels of detail, retail characters and items, model physics, a wind field and its own shader programs.

```sh
cmake -S . -B build -A Win32 -DCMAKE_PREFIX_PATH=<sdk prefix>
cmake --build build --config Release
ctest --test-dir build -C Release
```

From Linux, with llvm-mingw and wine:

```sh
./build.sh --sdk <sdk prefix> --test
```

## Settings

The settings are in the `ModernM2` section of `wxl-modern-m2.ini`. Among them:

- `ProjectedDecals` (0 to 2, default 2, takes effect at once): newer models' projected decals (a batch of a model of
  version 274 whose second flags carry 0x2: ground decals, pools, caustics, spell marks). 0 leaves them out, 1 draws
  them as their quad where it lies, 2 projects them straight down onto the terrain and map objects under them through
  the client's projected-texture pass. With 2, a decal of three textures is drawn with the extension's programs, its
  third texture the mask of its shape (`src/render/DecalMasks.hpp`); without those programs it draws with the client's
  pass and loses its mask.
- `EmoteProps` (default on, followed live): a unit in a state emote holds the props retail gives that emote (a crate,
  a sack, a mug, a scroll, a scythe...): the SpellVisualKit its retail `Emotes.db2` row names, else the one the role
  table of `src/animate/EmoteProps.hpp` names (`EmotePropsFill`), played on the unit and taken off when the state
  ends. `EmotePropsKitAnims` (default on) plays the retail loop animation of a kit the emote's own row names over the
  emote's, when the model has it (a role table's kit never plays its animation); `EmotePropsFreeHands`
  (default on) leaves a hand that holds the unit's own item to that item. The kit rows come from wxl-db2
  (`RetailLoneKits`).

Documentation: `extensions/wxl-modern-m2/` in the WarcraftXL documentation.
