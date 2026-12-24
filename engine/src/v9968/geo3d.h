// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  Geo3D module for MSXgl
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  by DjogoPatrao (NemesisV project)
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  under CC BY-SA license (same as MSXgl)
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//─────────────────────────────────────────────────────────────────────────────
// Geo3D geometry coprocessor (by Alex Moncks) of the V9968 cartridge FPGA.
//
// Ports: V9968 base + 5 (index on write, status on read) and base + 7 (data),
// i.e. 8Dh/8Fh on the cartridge, 9Dh/9Fh with an internal V9968. The port
// base comes from g_V9968_Port (call V9968_Detect first).
//
// Model: up to 255 vertices and 255 quad faces resident in the Geo3D (v1.0.0,
// the official firmware); v2.0 raises that to 1023 (or 511 on a build with
// 9 address bits: Geo3D_GetAddrBits) in the extended mode, and a RUN can
// work on a range of the RAMs only (VFIRST, FFIRST, EFIRST). v2.0 runs v1
// programs unchanged. The *At functions and Geo3D_SetRange are v2.0 only.
// Face indices are absolute in the vertex RAM, and a face's UVs are the
// record of its own (absolute) face number.
// A RUN transforms (3x3 matrix in Q2.14 + translation), projects
// (SX = CX + X*F/Z, SY = CY - Y*F/Z; +Y up, camera looking at +Z), culls back
// faces (faces must be clockwise on screen), lights (7 levels added to the
// face BASE colour), sorts (painter) and draws through the V9968 command
// engine (one LINE per span; one LRMM per span for textured faces).
// While RUN is busy, do not write R#32-R#46 nor the Geo3D configuration.
//
// References:
//   - https://github.com/alexmoncks/V9968_Cartridge/tree/geo3d-v2.0/geo3d
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"
#include "v9968/v9968.h"

//=============================================================================
// DEFINES
//=============================================================================

#define GEO3D_P_INDEX				5		// Write: index / read: status
#define GEO3D_P_DATA				7

// Versions (value read at index 49h)
#define GEO3D_VERSION_NONE			0
#define GEO3D_VERSION_1				1		// reads FFh (v1.0.0, official)
#define GEO3D_VERSION_2				2		// reads 20h (v2.0)

// Registers (indices)
#define GEO3D_R_MATRIX				0x00	// M00..M22 (Q2.14), TX, TY, TZ
#define GEO3D_R_VIEW				0x18	// F, CX, CY, ZNEAR, W, H
#define GEO3D_R_LIST				0x40	// VADDR, EADDR, NVERT, NEDGE, COLOR, LOP
#define GEO3D_R_YPAGE				0x46	// Added to every DY (16 bits)
#define GEO3D_R_CTRL				0x48
#define GEO3D_R_ID					0x49
#define GEO3D_R_SKIPPED				0x4A	// Read: counters (16 bits each)
#define GEO3D_R_DRAWN				0x4C
#define GEO3D_R_CULLED				0x4E
#define GEO3D_R_VERTS				0x50	// Vertex stream: X, Y, Z (16 bits)
#define GEO3D_R_EDGES				0x51	// Edge stream: A, B
#define GEO3D_R_FACES				0x52	// Face stream: I0-I3, NX NY NZ (Q2.14), BASE
#define GEO3D_R_UVS					0x53	// UV stream: U0 V0 .. U3 V3
#define GEO3D_R_FACELIST			0x58	// FADDR, NFACE, LX, LY, LZ
#define GEO3D_R_TEXTURE				0x60	// TEXX, TEXY, TSTRIDE, TADDR
#define GEO3D_R_VFIRST				0x54	// v2.0: VFIRST (54h-55h), FFIRST (56h-57h)
#define GEO3D_R_FFIRST				0x56
#define GEO3D_R_EFIRST				0x66	// v2.0: EFIRST (66h-67h)
#define GEO3D_R_VADDR_H				0x68	// v2.0: bits 9-8 of VADDR, EADDR, NVERT,
#define GEO3D_R_EADDR_H				0x69	//  NEDGE, FADDR, NFACE, TADDR
#define GEO3D_R_NVERT_H				0x6A
#define GEO3D_R_NEDGE_H				0x6B
#define GEO3D_R_FADDR_H				0x6C
#define GEO3D_R_NFACE_H				0x6D
#define GEO3D_R_TADDR_H				0x6E
#define GEO3D_R_XCTRL				0x6F	// v2.0: bit 0 = extended mode; read bits 7-4 = AW

// CTRL bits
#define GEO3D_CTRL_RUN				0x01
#define GEO3D_CTRL_FACES			0x02	// Filled faces (else edges)
#define GEO3D_CTRL_TEXTURES			0x04

// Status bits (read at the index port)
#define GEO3D_STATUS_BUSY			0x01

// Sizes of the stream records
#define GEO3D_VERTEX_SIZE			6
#define GEO3D_FACE_SIZE				11		// v1 format (8-bit indices)
#define GEO3D_FACE_SIZE_EXT			12		// extended: I0-I3, H, NX NY NZ, BASE
#define GEO3D_EDGE_SIZE				2
#define GEO3D_EDGE_SIZE_EXT			3		// extended: A, B, H
#define GEO3D_UV_SIZE				8

// Q2.14 one
#define GEO3D_ONE					16384

// Parts of the module that are built (set them in msxgl_config.h; the
// SDCC linker takes a module whole, so what is not used still takes space):
// the v1.0.0 uploads and SetModel, and the v2.0 functions (Geo3D_GetAddrBits
// and Geo3D_SetExtended are always built)
#ifndef GEO3D_USE_V1
	#define GEO3D_USE_V1			TRUE
#endif
#ifndef GEO3D_USE_V2
	#define GEO3D_USE_V2			TRUE
#endif
#ifndef GEO3D_USE_EDGES					// the v2.0 edge functions (with GEO3D_USE_V2)
	#define GEO3D_USE_EDGES			TRUE
#endif

//=============================================================================
// TYPES
//=============================================================================

// Pose: 3x3 rotation (rows = output axes, Q2.14) and translation (integers)
typedef struct
{
	i16 m[9];
	i16 t[3];
} Geo3D_Pose;

//=============================================================================
// FUNCTIONS
//=============================================================================

// Function: Geo3D_Detect
// Read the Geo3D ID (index 49h).
//
// Return:
//   GEO3D_VERSION_1, GEO3D_VERSION_2 or GEO3D_VERSION_NONE
u8 Geo3D_Detect();

// Function: Geo3D_GetAddrBits
// Address bits of the model RAMs (XCTRL bits 7-4): 10 (1024 entries), 9 (512)
// on v2.0; 8 (256) on v1.0.0.
u8 Geo3D_GetAddrBits();

// Function: Geo3D_SetExtended
// v2.0: the extended mode (XCTRL bit 0). On, the write pointers count on
// 10 bits and the face and edge streams carry the indices' high bits (the
// *At functions need it on). Off (reset), v1.0.0's formats.
void Geo3D_SetExtended(bool on);

// Function: Geo3D_SetView
// Projection: focal length, screen centre, near plane, screen size.
void Geo3D_SetView(u16 focal, u16 cx, u16 cy, u16 znear, u16 w, u16 h);

// Function: Geo3D_SetLight
// Direction towards the light in camera space (Q2.14).
void Geo3D_SetLight(i16 lx, i16 ly, i16 lz);

#if GEO3D_USE_V1
// Function: Geo3D_UploadVertices
// Write count vertices (6 bytes each) from index first.
void Geo3D_UploadVertices(u8 first, const u8* data, u8 count);

// Function: Geo3D_UploadFaces
// Write count faces (11 bytes each) from index first.
void Geo3D_UploadFaces(u8 first, const u8* data, u8 count);

// Function: Geo3D_UploadUVs
// Write count UV records (8 bytes each: U0 V0 .. U3 V3 for I0..I3, texels from
// TEXX/TEXY) from face first (TADDR). Used by faces whose BASE has bit 7 set,
// in a RUN with GEO3D_CTRL_TEXTURES.
void Geo3D_UploadUVs(u8 first, const u8* data, u8 count);

#endif

// Function: Geo3D_SetTexture
// Texture origin in VRAM (TEXX 9 bits, TEXY 13 bits: 512 = Graphic7 page 2)
// and TSTRIDE, the lines between the 7 pre-shaded copies (0 = one copy, no
// shading). The V9968's LRMM window (R#51-R#58) must cover the texture.
void Geo3D_SetTexture(u16 texx, u16 texy, u8 tstride);

#if GEO3D_USE_V1
// Function: Geo3D_SetModel
// Vertices and faces used by the next RUN, from 0 (on v2.0 it also sets
// VFIRST, FFIRST and the counts' high bits to 0), and LOP IMP.
void Geo3D_SetModel(u8 nvert, u8 nface);

#endif

#if GEO3D_USE_V2
// Function: Geo3D_UploadVerticesAt
// v2.0, extended mode: write count vertices (6 bytes each) from vertex first.
void Geo3D_UploadVerticesAt(u16 first, const u8* data, u16 count);

// Function: Geo3D_UploadFacesAt
// v2.0, extended mode: write count faces from face first. The data is in the
// v1 format (11 bytes, 8-bit indices relative to the mesh): vbase is added to
// each index, which is sent with its high bits (12 bytes a face).
void Geo3D_UploadFacesAt(u16 first, const u8* data, u16 count, u16 vbase);

// Function: Geo3D_UploadUVsAt
// v2.0: write count UV records from face first (TADDR, TADDR_H).
void Geo3D_UploadUVsAt(u16 first, const u8* data, u16 count);

// Function: Geo3D_SetRange
// v2.0: the next RUN transforms nvert vertices from vfirst and draws nface
// faces from ffirst (each range wraps at the end of its RAM). nvert = 0 keeps
// the projections left by earlier RUNs. The LOP is not changed.
void Geo3D_SetRange(u16 vfirst, u16 nvert, u16 ffirst, u16 nface);

#if GEO3D_USE_EDGES
// Function: Geo3D_UploadEdgesAt
// v2.0, extended mode: write count edges (3 bytes each, already in the
// extended format) from edge first.
void Geo3D_UploadEdgesAt(u16 first, const u8* data, u16 count);

// Function: Geo3D_SetEdgeRange
// v2.0: the next edge RUN draws nedge edges from efirst.
void Geo3D_SetEdgeRange(u16 efirst, u16 nedge);
#endif

#endif

// Function: Geo3D_SetLop
// Logical operation of the faces' draw commands (V9968_LOP_*; SetModel sets
// IMP): TIMP leaves the colour-0 texels of textured faces unwritten.
void Geo3D_SetLop(u8 lop);

// Function: Geo3D_SetYPage
// Value added to every DY: page * 256 in Graphic7.
void Geo3D_SetYPage(u16 ypage);

// Function: Geo3D_SetPose
// Write the 24-byte pose (matrix + translation).
void Geo3D_SetPose(const Geo3D_Pose* pose);

// Function: Geo3D_Run
// Start the RUN (ctrl = GEO3D_CTRL_* without RUN, it is added).
void Geo3D_Run(u8 ctrl);

// Function: Geo3D_IsBusy
bool Geo3D_IsBusy();

// Function: Geo3D_Wait
// Wait for the RUN to end and for the V9968 command engine to be free.
void Geo3D_Wait();

// Function: Geo3D_GetCounter
// Read a 16-bit counter (GEO3D_R_SKIPPED, GEO3D_R_DRAWN or GEO3D_R_CULLED).
u16 Geo3D_GetCounter(u8 reg);
