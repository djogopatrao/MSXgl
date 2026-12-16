; ----------------------------------------------------------------
;	mnemosyne_internal.asm
; ----------------------------------------------------------------
;	MnemoSyne-X for MSXgl - ported by DjogoPatrao
;	Original MnemoSyne-X by Danilo Damned Angel Angelo (AGPLv3)
; ----------------------------------------------------------------
;	Shared constants, macros and cross-module symbol declarations for the
;	Mnemosyne module. This file is pasted (via the C preprocessor, see
;	mnemosyne.c / mnemosyne_persist.c) into every translation unit that
;	needs it - it defines no code or data of its own, only .equ / .macro /
;	.globl. Ported from MnemoSyne-X mnemosyne-x-internal_h.s,
;	mnemosyne-x_h.s and rammapper_h.s, merged into one file since this
;	port build pipeline (SDCC/cpp + sdasz80) does not give raw .asm bodies
;	an assembler-level include search path back into this directory.
;
;	IMPORTANT: the C preprocessor runs over this whole file exactly as it
;	does over ordinary C code (it has no notion of "inside an asm block"),
;	so any name this file would define that is ALSO a #define in
;	mnemosyne.h/mnemosyne_config.h (already #included by the time
;	mnemosyne.c/mnemosyne_persist.c reach their asm block) gets replaced by
;	its literal value before sdasz80 ever sees it - turning, e.g., a would-be
;	"MNEMO_SUCCESS = 0x00" line into the nonsensical "0x00 = 0x00". Do not
;	(re)define any of MNEMO_MAIN_SWAP_PAGE, MNEMO_INDEX_SEGMENTS,
;	MNEMO_PRIMARY_MAPPER_ONLY, MNEMO_MAX_PHYSICAL_SEGMENTS, MNEMO_SUCCESS,
;	MNEMO_WARN_*, MNEMO_ERROR_BIT, MNEMO_ERROR_*, MNEMO_SEGMODE_*,
;	MNEMO_SEG_HEADER_SIZE, MNEMO_MAIN_SWAP_PAGE_ADDR or
;	MNEMO_SEGPAYLOAD_SIZE here - they already reach the pasted asm as
;	literals via that same substitution, straight from their one and only
;	definition in the C headers.
;
;	Differences from upstream:
;	- The .include of msxbios.s is replaced by the small set of raw BIOS/
;	  BDOS .equ constants actually used below (MSXgl already exposes the
;	  same BIOS calls at the C level in bios.h, but this file is pasted
;	  into raw asm bodies that predate that abstraction).
;	- The .include of printinterface.s / printdec_h.s is dropped: those
;	  referenced symbols (__print, printchar, _PrintDec, _msgdbg) are not
;	  implemented anywhere in the upstream MnemoSyne-X snapshot this was
;	  ported from (they lived in the original app own library). The
;	  cosmetic init-time console messages that used them were removed from
;	  mnemosyne_core.asm rather than carried forward as a dependency on
;	  code that does not exist in this repo.
;	- The "clamp MNEMO_MAX_PHYSICAL_SEGMENTS down to 3072 if higher" logic
;	  upstream did with .ifgt/.define cannot work here (for the same reason
;	  as above, it would already have been substituted down to a numeric
;	  literal): MNEMO_MAX_PHYSICAL_SEGMENTS must not be set above 3072 in
;	  mnemosyne_config.h in the first place.
; ----------------------------------------------------------------

; ----------------------------------------------------------------
;	- Raw BIOS / BDOS entry points (replaces MnemoSyne-X msxbios.s)
; ----------------------------------------------------------------
BIOS_EXPTBL							.equ	0xfcc1
BIOS_ENASLT							.equ	0x0024

BDOS_SYSCAL								.equ	0x0005
BDOS_OPEN								.equ	0x43
BDOS_CREATE								.equ	0x44
BDOS_CLOSE								.equ	0x45
BDOS_ENSURE								.equ	0x46
BDOS_READ								.equ	0x48
BDOS_WRITE								.equ	0x49
BDOS_SEEK								.equ	0x4a

; ----------------------------------------------------------------
;	- RAM mapper (rammapper.c / rammapper.asm) cross-module symbols
; ----------------------------------------------------------------
.globl _InitRamMapperInfo
.globl _GetRamMapperBaseTable
.globl _AllocateSegment
.globl _FreeSegment
.globl _Get_PN
.globl _Put_PN
.globl _Put_PN_ab

.globl __Allocate
.globl __Free
.globl __Read
.globl __Write
.globl __Call_Seg
.globl __Calls
.globl __PutPH
.globl __GetPH
.globl __PutP0
.globl __GetP0
.globl __PutP1
.globl __GetP1
.globl __PutP2
.globl __GetP2
.globl __PutP3
.globl __GetP3

; MSXgl math module 16-bits RNG (used to jitter the free-segment search
; starting point); replaces upstream own, unavailable "_rnd16".
.globl _Math_GetRandom16

; Standard (disk-backed) persistence handlers - mnemosyne_persist.c /
; mnemosyne_persist.asm. Every bank defaults to these at Mnemo_Init() time,
; so a project that links the core module MUST also link mnemosyne_persist.
.globl _standardLoad
.globl _standardSave

; ----------------------------------------------------------------
;	- Segment mode mask (individual MNEMO_SEGMODE_* values come from
;	  mnemosyne.h, see note above)
; ----------------------------------------------------------------
MNEMO_SEGMODE_MASK					= 0b00000011

; ----------------------------------------------------------------
;	- LogSegHandlers offsets
; ----------------------------------------------------------------
MNEMO_LOGSEGHOFFSET_SEGHANDLER			= 0
MNEMO_LOGSEGHOFFSET_PSEGHANDLER			= 2
MNEMO_LOGSEGHOFFSET_PLOGSEGTABLEITEM	= 4
MNEMO_LOGSEGHOFFSET_LOGSEGNUMBER		= 6
MNEMO_LOGSEGHOFFSET_SEGMODE				= 8

; ----------------------------------------------------------------
;	- allocation status
; ----------------------------------------------------------------
MNEMO_ALLOC_MASK						= 0b00110000
MNEMO_ALLOC_KEEPPRIORITY0				= 0b00000000	; lowest priority
MNEMO_ALLOC_KEEPPRIORITY1				= 0b00010000
MNEMO_ALLOC_KEEPPRIORITY2				= 0b00100000	; highest priority
MNEMO_ALLOC_INUSE						= 0b00110000
MNEMO_FLUSH								= 0b01000000

MNEMO_FLUSH_BIT							= 6

; ----------------------------------------------------------------
;	- Segment header offsets (MNEMO_SEG_HEADER_SIZE itself comes from
;	  mnemosyne.h, see note above)
; ----------------------------------------------------------------
MNEMO_SEGHDROFFSET_LOGSEGNUMBER		= 0
MNEMO_SEGHDROFFSET_SEGMODE			= 2
MNEMO_SEGHDROFFSET_LOADHOOK			= 3
MNEMO_SEGHDROFFSET_PLOADSEG			= 4
MNEMO_SEGHDROFFSET_SAVEHOOK			= 6
MNEMO_SEGHDROFFSET_PSAVESEG			= 7

MNEMO_SEGPAYLOAD_OFFSET				= MNEMO_SEG_HEADER_SIZE

; ----------------------------------------------------------------
;	- Derivative Configuration (MNEMO_MAIN_SWAP_PAGE, MNEMO_INDEX_SEGMENTS,
;	  MNEMO_MAX_PHYSICAL_SEGMENTS and MNEMO_MAIN_SWAP_PAGE_ADDR come from
;	  mnemosyne_config.h / mnemosyne.h, see note above)
; ----------------------------------------------------------------
MNEMO_AUX_SWAP_PAGE					= 3 - MNEMO_MAIN_SWAP_PAGE

MNEMO_MAX_LOGICAL_MEMORY			= MNEMO_INDEX_SEGMENTS * 128		; in Mbytes
MNEMO_AUX_SWAP_PAGE_ADDR			= 0x4000 * MNEMO_AUX_SWAP_PAGE

MNEMO_MAIN_SEGPAYLOAD				= MNEMO_MAIN_SWAP_PAGE_ADDR + MNEMO_SEGPAYLOAD_OFFSET
MNEMO_AUX_SEGPAYLOAD				= MNEMO_AUX_SWAP_PAGE_ADDR + MNEMO_SEGPAYLOAD_OFFSET

MNEMO_MAPPER_DEVICE_ID				= 4									; always 4 (memory mapper)

MNEMO_SEGHDR_LOGSEGNUMBER			= MNEMO_MAIN_SWAP_PAGE_ADDR + MNEMO_SEGHDROFFSET_LOGSEGNUMBER
MNEMO_SEGHDR_SEGMODE				= MNEMO_MAIN_SWAP_PAGE_ADDR + MNEMO_SEGHDROFFSET_SEGMODE
MNEMO_SEGHDR_LOADHOOK				= MNEMO_MAIN_SWAP_PAGE_ADDR + MNEMO_SEGHDROFFSET_LOADHOOK
MNEMO_SEGHDR_PLOADSEG				= MNEMO_MAIN_SWAP_PAGE_ADDR + MNEMO_SEGHDROFFSET_PLOADSEG
MNEMO_SEGHDR_SAVEHOOK				= MNEMO_MAIN_SWAP_PAGE_ADDR + MNEMO_SEGHDROFFSET_SAVEHOOK
MNEMO_SEGHDR_PSAVESEG				= MNEMO_MAIN_SWAP_PAGE_ADDR + MNEMO_SEGHDROFFSET_PSAVESEG

MNEMO_MAX_PSEGHANDLE				= MNEMO_AUX_SWAP_PAGE_ADDR + MNEMO_MAX_PHYSICAL_SEGMENTS * 2

MNEMO_BANK_PERSISTENCE_TABLE		= MNEMO_MAX_PSEGHANDLE
MNEMO_NUM_BANKS						= MNEMO_INDEX_SEGMENTS * 32		; (each index_segment holds 8k SegHandlers, which demands 32 banks)

; ----------------------------------------------------------------
;	- Macros
; ----------------------------------------------------------------
.macro	__PutSeg PAGE
.ifeq PAGE
	call	__PutP0
.else
	.ifeq PAGE - 1
	call	__PutP1
	.else
		.ifeq PAGE - 2
	call	__PutP2
		.endif
	.endif
.endif
.endm

.macro	__PutSegAux
	__PutSeg MNEMO_AUX_SWAP_PAGE
.endm

.macro	__PutSegMain
	__PutSeg MNEMO_MAIN_SWAP_PAGE
.endm

; -----

.macro	__GetSeg PAGE
.ifeq PAGE
	call	__GetP0
.else
	.ifeq PAGE - 1
	call	__GetP1
	.else
		.ifeq PAGE - 2
	call	__GetP2
		.else
	call	__GetP3
		.endif
	.endif
.endif
.endm

.macro	__GetSegAux
	__GetSeg MNEMO_AUX_SWAP_PAGE
.endm

.macro	__GetSegMain
	__GetSeg MNEMO_MAIN_SWAP_PAGE
.endm

; -----

.macro	__GetSlot PAGE
	ld		h, #PAGE * 0b01000000
	call	mnemo_getSlot
.endm

.macro	__GetSlotAux
	__GetSlot MNEMO_AUX_SWAP_PAGE
.endm

.macro	__GetSlotMain
	__GetSlot MNEMO_MAIN_SWAP_PAGE
.endm

; ----------------------------------------------------------------
;	- Dirty Page Switch macros
; ----------------------------------------------------------------
.macro	_DirtySwitch	PAGE
.ifeq	(PAGE - 2)
	call	_dirtySwitchP2
.else
	.ifeq	(PAGE - 1)
	call	_dirtySwitchP1
	.else
	call	_dirtySwitchP0
	.endif
.endif
.endm

.macro	_DirtySwitchMain
	_DirtySwitch	MNEMO_MAIN_SWAP_PAGE
.endm

.macro	_DirtySwitchAux
	_DirtySwitch	MNEMO_AUX_SWAP_PAGE
.endm

; ----------------------------------------------------------------
;	- Get number of Managed Physical Segments
; ----------------------------------------------------------------
; OUTPUTS: HL
; ----------------------------------------------------------------
.macro	__mnemoGetManagedSegments
	ld		hl, (#_nPhysicalSegs)
.endm

; ----------------------------------------------------------------
;	- Get Managed Physical Memory Size
; ----------------------------------------------------------------
; OUTPUTS: HL
; ----------------------------------------------------------------
.macro	__mnemoGetManagedMemorySize
	ld		hl, (#_managedMemorySize)
.endm

; ----------------------------------------------------------------
;	- Get number of Used Physical Segs
; ----------------------------------------------------------------
; OUTPUTS: HL
; ----------------------------------------------------------------
.macro	__mnemoGetUsedSegments
	ld		hl, (#_nPhysicalSegsInUse)
.endm
