# Mnemosyne module for MSXgl - attribution

The code in this folder is a port of **MnemoSyne-X**, a virtual memory
system for the MSX RAM mapper, originally written by Danilo "Damned Angel"
Angelo: https://github.com/DamnedAngel/MnemoSyne-X

`rammapper.h`/`.asm` is in turn heavily based on FUSION-C's `rammapper.s`,
by Eric Boez & Fernando Garcia (Bitvision, 2018):
https://github.com/ericb59/FUSION-C-1.3

## License

This folder is licensed under the **GNU Affero General Public License v3**
(see `LICENSE`), the same license as upstream MnemoSyne-X - **not** MSXgl's
own CC BY-SA 4.0 license, which covers the rest of the engine. Keep that in
mind if you redistribute a program that links this module.

## What changed from upstream

The z80 assembly logic itself (segment allocation, activation, release,
persistence, "dirty" page switching) was ported essentially unchanged. What
did change is how it's wired into a project and its public C surface:

- **Build integration.** MnemoSyne-X shipped as raw `.s` files built through
  its own "MDO" toolchain for one specific application. This port follows
  MSXgl's own convention for asm-heavy ported modules (see `arkos/`,
  `ayfx/`, `network/`): a thin `.c` file per `LibModules` entry that pulls
  the ported `.asm` body in via `__asm #include "..." __endasm`, so the
  module builds into `msxgl.lib` and is added to a project the same way as
  `vdp` or any other MSXgl module.
- **Public API renamed** to MSXgl's naming/typing conventions (`Mnemo_Init`,
  `Mnemo_ActivateSeg`, `RamMapper_AllocateSeg`, `u8`/`u16`/`bool`, `//
  Function:` doc-comment style) instead of MnemoSyne-X's own camelCase. The
  underlying assembly entry points keep their original internal names -
  only a thin alias layer (`jp` from the new name to the old one) was added,
  since MSXgl's default C calling convention (SDCC calling convention 1) is
  the same one MnemoSyne-X's own header already targeted.
- **BIOS/BDOS glue de-duplicated.** The `.include`s of MnemoSyne-X's own
  `msxbios.s` / `applicationsettings.s` were replaced with the small set of
  raw `.equ` constants actually used (MSXgl already has its own BIOS
  abstraction in `bios.h`, but the ported files predate it and manipulate
  the BIOS/BDOS directly by address, as upstream did).
- **Cosmetic BDOS-console init messages removed.** `_initMnemoSyneX` used to
  print progress text (`"Allocating segments..."`, etc.) through `print`/
  `printchar`/`_PrintDec`. Those symbols aren't implemented anywhere in the
  upstream snapshot this was ported from (they lived in the original app's
  own library) and BDOS console text is MSX-DOS specific, while this module
  also targets ROM/BASIC builds. The values that used to only be printed are
  still computed and stored exactly as before.
- **Random number source replaced.** `call _rnd16` (used to jitter the
  free-segment search) referenced a routine not present anywhere in the
  upstream snapshot either; it was replaced with MSXgl's own `Math_GetRandom16`
  (`math.h`). A project using this module must link MSXgl's `math` module.
- **`_mnemoSetStandardPersistence` (upstream `mnemosyne-x-standardpersistence.s`)
  was not ported.** As written, its fallthrough into `_mnemoSetPersistence`
  leaves the wrong value where that routine reads back its own return
  address, which would crash on return. `Mnemo_SetStandardPersistence()` in
  `mnemosyne_persist.h` provides the same convenience purely at the C level
  (`Mnemo_SetPersistence(bank, Mnemo_StandardLoad, Mnemo_StandardSave)`)
  instead, without touching the flawed assembly.
- **One return-value bug fixed.** `_initMnemoSyneX`'s success path used to
  leave `A` (the documented `0 = Success` return value) as a side effect of
  the now-removed `_PrintDec`/`print` calls. An explicit `xor a` was added
  before the fallthrough to `_initMnemoSyneX_end` so `A` is reliably 0 on
  success, matching its own documented contract.
- **`_mnemo_releaseAll`, `_mnemo_flushAll`, `_mnemoGetFreeSegments` and
  `_mnemoSetPersistence` exposed.** These were fully implemented and
  globally exported in upstream's `.s` files but were never declared in its
  C header (`mnemosyne-x.h`). They're now exposed as `Mnemo_ReleaseAll`,
  `Mnemo_FlushAll`, `Mnemo_GetFreeSegments` and `Mnemo_SetPersistence`.
  `releaseSeg`, which *was* declared in upstream's header, was not: no
  implementation for it exists anywhere in the source this was ported from
  (only `releaseLogSeg`'s implementation, `_mnemo_releaseLogSeg`, does).

None of the above changes the segment-allocation, activation or persistence
*algorithms* themselves - those are upstream's, unmodified.
