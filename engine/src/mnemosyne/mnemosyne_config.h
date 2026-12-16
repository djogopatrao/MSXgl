// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │   ▄  ▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ▄█▄█ ▄█▀▄ ██▄▀ █ ██
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ██ █ ▀█▄▀ ██    ▀██
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                            ▀▀
//  MnemoSyne-X for MSXgl - ported by DjogoPatrao
//  Original MnemoSyne-X by Danilo "Damned Angel" Angelo (AGPLv3)
//─────────────────────────────────────────────────────────────────────────────
// Mnemosyne module configuration
//
// Copy the defines below into your project's "msxgl_config.h" (or leave this
// file as-is and #include it from there) to override the defaults. These
// values also drive the ported z80 sources (see "mnemosyne_internal.asm"):
// the whole module is compiled through the C preprocessor even where it is
// raw assembly (see "mnemosyne.c"), so a #define made here reaches it as a
// literal automatically - do not also redefine these names in an .asm file.
//─────────────────────────────────────────────────────────────────────────────
#pragma once

// MNEMO_MAIN_SWAP_PAGE
// CPU page (1 or 2) MnemoSyne-X uses as its "main" swap window when
// activating/saving segments. The other of {1,2} is used as the "aux" window.
#if !defined(MNEMO_MAIN_SWAP_PAGE)
	#warning MNEMO_MAIN_SWAP_PAGE is not defined in "msxgl_config.h"! Default value will be used: 1
	#define MNEMO_MAIN_SWAP_PAGE			1
#endif

// MNEMO_INDEX_SEGMENTS
// Number of 8 KB physical segments reserved to hold the logical-segment index
// table (1 to 8). Determines the addressable virtual memory size:
// MNEMO_INDEX_SEGMENTS * 128 Mbytes.
#if !defined(MNEMO_INDEX_SEGMENTS)
	#warning MNEMO_INDEX_SEGMENTS is not defined in "msxgl_config.h"! Default value will be used: 8
	#define MNEMO_INDEX_SEGMENTS			8
#endif

// MNEMO_PRIMARY_MAPPER_ONLY
// 1 = only allocate segments from the primary RAM mapper (simpler, smaller
//     and faster; enough for most machines).
// 0 = also allocate segments from secondary mappers, when available.
#if !defined(MNEMO_PRIMARY_MAPPER_ONLY)
	#warning MNEMO_PRIMARY_MAPPER_ONLY is not defined in "msxgl_config.h"! Default value will be used: 1
	#define MNEMO_PRIMARY_MAPPER_ONLY		1
#endif

// MNEMO_MAX_PHYSICAL_SEGMENTS
// Upper bound (in 16 KB segments) MnemoSyne-X will ever try to manage.
// Must not be set above 3072 (48 Mbytes).
#if !defined(MNEMO_MAX_PHYSICAL_SEGMENTS)
	#warning MNEMO_MAX_PHYSICAL_SEGMENTS is not defined in "msxgl_config.h"! Default value will be used: 3072
	#define MNEMO_MAX_PHYSICAL_SEGMENTS		3072
#endif
