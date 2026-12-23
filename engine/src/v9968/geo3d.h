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
// the official firmware); v2.0 raises that to 1023 (extended mode, not
// handled here yet) and is backward compatible with v1 programs.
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
#define GEO3D_R_XCTRL				0x6F	// v2.0: bit 0 = extended mode

// CTRL bits
#define GEO3D_CTRL_RUN				0x01
#define GEO3D_CTRL_FACES			0x02	// Filled faces (else edges)
#define GEO3D_CTRL_TEXTURES			0x04

// Status bits (read at the index port)
#define GEO3D_STATUS_BUSY			0x01

// Sizes of the stream records
#define GEO3D_VERTEX_SIZE			6
#define GEO3D_FACE_SIZE				11
#define GEO3D_UV_SIZE				8

// Q2.14 one
#define GEO3D_ONE					16384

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

// Function: Geo3D_SetView
// Projection: focal length, screen centre, near plane, screen size.
void Geo3D_SetView(u16 focal, u16 cx, u16 cy, u16 znear, u16 w, u16 h);

// Function: Geo3D_SetLight
// Direction towards the light in camera space (Q2.14).
void Geo3D_SetLight(i16 lx, i16 ly, i16 lz);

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

// Function: Geo3D_SetTexture
// Texture origin in VRAM (TEXX 9 bits, TEXY 13 bits: 512 = Graphic7 page 2)
// and TSTRIDE, the lines between the 7 pre-shaded copies (0 = one copy, no
// shading). The V9968's LRMM window (R#51-R#58) must cover the texture.
void Geo3D_SetTexture(u16 texx, u16 texy, u8 tstride);

// Function: Geo3D_SetModel
// Vertices and faces used by the next RUN (from 0; v1 always starts at 0).
void Geo3D_SetModel(u8 nvert, u8 nface);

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
