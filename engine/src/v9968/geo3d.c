// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  Geo3D module for MSXgl
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  by DjogoPatrao (NemesisV project)
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  under CC BY-SA license (same as MSXgl)
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//─────────────────────────────────────────────────────────────────────────────
// Geo3D coprocessor handler (see geo3d.h)
//─────────────────────────────────────────────────────────────────────────────
#include "geo3d.h"

#define IDX()		(u8)(g_V9968_Port + GEO3D_P_INDEX)
#define DAT()		(u8)(g_V9968_Port + GEO3D_P_DATA)

//-----------------------------------------------------------------------------
static void Index(u8 reg)
{
	V9968_Out(IDX(), reg);
}

//-----------------------------------------------------------------------------
static void Put16(u16 v)
{
	u8 p = DAT();
	V9968_Out(p, (u8)v);
	V9968_Out(p, (u8)(v >> 8));
}

//-----------------------------------------------------------------------------
static void PutBlock(const u8* data, u16 n)
{
	V9968_OutBlock(DAT(), data, n);	// OTIR (manual 9.3.4: OTIR is fine)
}

//-----------------------------------------------------------------------------
u8 Geo3D_Detect()
{
	u8 id;
	Index(GEO3D_R_ID);
	id = V9968_In(DAT());
	if (id == 0xFF)
		return GEO3D_VERSION_1;
	if (id == 0x20)
		return GEO3D_VERSION_2;
	return GEO3D_VERSION_NONE;
}

//-----------------------------------------------------------------------------
u8 Geo3D_GetAddrBits()
{
	u8 x;
	Index(GEO3D_R_XCTRL);
	x = V9968_In(DAT());
	if (x == 0xFF)						// v1.0.0: index not decoded
		return 8;
	return x >> 4;
}

//-----------------------------------------------------------------------------
void Geo3D_SetExtended(bool on)
{
	Index(GEO3D_R_XCTRL);
	V9968_Out(DAT(), on ? 1 : 0);
}

#if GEO3D_USE_V2
//-----------------------------------------------------------------------------
// A 10-bit value: the low byte at lo, bits 9-8 at hi (indices of the v2.0 window)
static void Put10(u8 lo, u8 hi, u16 v)
{
	u8 p = DAT();
	Index(lo);
	V9968_Out(p, (u8)v);
	Index(hi);
	V9968_Out(p, (u8)(v >> 8));
}

#endif

//-----------------------------------------------------------------------------
void Geo3D_SetView(u16 focal, u16 cx, u16 cy, u16 znear, u16 w, u16 h)
{
	Index(GEO3D_R_VIEW);
	Put16(focal); Put16(cx); Put16(cy); Put16(znear); Put16(w); Put16(h);
}

//-----------------------------------------------------------------------------
void Geo3D_SetLight(i16 lx, i16 ly, i16 lz)
{
	Index(GEO3D_R_FACELIST + 2);		// LX (after FADDR, NFACE)
	Put16((u16)lx); Put16((u16)ly); Put16((u16)lz);
}

#if GEO3D_USE_V1
//-----------------------------------------------------------------------------
void Geo3D_UploadVertices(u8 first, const u8* data, u8 count)
{
	Index(GEO3D_R_LIST);				// VADDR
	V9968_Out(DAT(), first);
	Index(GEO3D_R_VADDR_H);		// v2.0: high bits 0 (v1.0.0 ignores it)
	V9968_Out(DAT(), 0);
	Index(GEO3D_R_VERTS);
	PutBlock(data, (u16)count * GEO3D_VERTEX_SIZE);
}

//-----------------------------------------------------------------------------
void Geo3D_UploadFaces(u8 first, const u8* data, u8 count)
{
	Index(GEO3D_R_FACELIST);			// FADDR
	V9968_Out(DAT(), first);
	Index(GEO3D_R_FADDR_H);		// v2.0: high bits 0 (v1.0.0 ignores it)
	V9968_Out(DAT(), 0);
	Index(GEO3D_R_FACES);
	PutBlock(data, (u16)count * GEO3D_FACE_SIZE);
}

//-----------------------------------------------------------------------------
void Geo3D_UploadUVs(u8 first, const u8* data, u8 count)
{
	Index(GEO3D_R_TEXTURE + 5);			// TADDR: the UV write pointer (face)
	V9968_Out(DAT(), first);
	Index(GEO3D_R_TADDR_H);		// v2.0: high bits 0 (v1.0.0 ignores it)
	V9968_Out(DAT(), 0);
	Index(GEO3D_R_UVS);
	PutBlock(data, (u16)count * GEO3D_UV_SIZE);
}

#endif

//-----------------------------------------------------------------------------
void Geo3D_SetTexture(u16 texx, u16 texy, u8 tstride)
{
	Index(GEO3D_R_TEXTURE);				// TEXX, TEXY, TSTRIDE
	Put16(texx); Put16(texy);
	V9968_Out(DAT(), tstride);
}

//-----------------------------------------------------------------------------
void Geo3D_SetLop(u8 lop)
{
	Index(GEO3D_R_LIST + 5);			// LOP (after VADDR, EADDR, NVERT, NEDGE, COLOR)
	V9968_Out(DAT(), lop);
}

#if GEO3D_USE_V1
//-----------------------------------------------------------------------------
void Geo3D_SetModel(u8 nvert, u8 nface)
{
	u8 p = DAT();
	Index(GEO3D_R_LIST);				// VADDR, EADDR, NVERT, NEDGE, COLOR, LOP
	V9968_Out(p, 0); V9968_Out(p, 0); V9968_Out(p, nvert); V9968_Out(p, 0);
	V9968_Out(p, 0); V9968_Out(p, V9968_LOP_IMP);
	Index(GEO3D_R_FACELIST);			// FADDR, NFACE
	V9968_Out(p, 0); V9968_Out(p, nface);	// v2.0: from vertex 0 and face 0, 8-bit counts (v1.0.0 ignores these)
	Index(GEO3D_R_VFIRST);				// VFIRST, FFIRST (auto-increment 54h-57h)
	V9968_Out(p, 0); V9968_Out(p, 0); V9968_Out(p, 0); V9968_Out(p, 0);
	Index(GEO3D_R_VADDR_H);				// VADDR_H .. NFACE_H (auto-increment 68h-6Dh)
	V9968_Out(p, 0); V9968_Out(p, 0); V9968_Out(p, 0); V9968_Out(p, 0);
	V9968_Out(p, 0); V9968_Out(p, 0);
}

#endif

#if GEO3D_USE_V2
//-----------------------------------------------------------------------------
void Geo3D_UploadVerticesAt(u16 first, const u8* data, u16 count)
{
	Put10(GEO3D_R_LIST, GEO3D_R_VADDR_H, first);		// VADDR
	Index(GEO3D_R_VERTS);
	PutBlock(data, count * GEO3D_VERTEX_SIZE);
}

//-----------------------------------------------------------------------------
// Faces from the v1 format to the extended one, vbase added to the indices:
// parameters in statics (set by Geo3D_UploadFacesAt)
static const u8* s_FaceSrc;
static u16 s_FaceCount;
static u16 s_FaceBase;
static u8 s_FacePort;
static void FacesOut() __NAKED
{
__asm
	ld		hl, (_s_FaceCount)
	ld		a, h
	or		l
	ret		z
	ld		de, (_s_FaceBase)
	ld		a, (_s_FacePort)
	ld		c, a
	ld		hl, (_s_FaceSrc)
1$:
	ld		b, #0					; H: high bits of the indices, I0 in bits 1-0
	.rept 4
	ld		a, (hl)					; index + vbase: the low byte goes out
	inc		hl
	add		a, e
	out		(c), a
	ld		a, d					; bits 9-8 (wrapping at 1024) to bits 7-6 of H,
	adc		a, #0					;  after the earlier ones moved down 2
	and		#3
	rrca
	rrca
	srl		b
	srl		b
	or		b
	ld		b, a
	.endm
	out		(c), b
	ld		b, #7					; NX NY NZ, BASE as they are
	otir
	push	hl
	ld		hl, (_s_FaceCount)
	dec		hl
	ld		(_s_FaceCount), hl
	ld		a, h
	or		l
	pop		hl
	jr		nz, 1$
	ret
__endasm;
}

//-----------------------------------------------------------------------------
void Geo3D_UploadFacesAt(u16 first, const u8* data, u16 count, u16 vbase)
{
	Put10(GEO3D_R_FACELIST, GEO3D_R_FADDR_H, first);	// FADDR
	Index(GEO3D_R_FACES);
	s_FaceSrc = data;
	s_FaceCount = count;
	s_FaceBase = vbase;
	s_FacePort = DAT();
	FacesOut();
}

//-----------------------------------------------------------------------------
void Geo3D_UploadUVsAt(u16 first, const u8* data, u16 count)
{
	Put10(GEO3D_R_TEXTURE + 5, GEO3D_R_TADDR_H, first);	// TADDR
	Index(GEO3D_R_UVS);
	PutBlock(data, count * GEO3D_UV_SIZE);
}

#if GEO3D_USE_EDGES
//-----------------------------------------------------------------------------
void Geo3D_UploadEdgesAt(u16 first, const u8* data, u16 count)
{
	Put10(GEO3D_R_LIST + 1, GEO3D_R_EADDR_H, first);	// EADDR
	Index(GEO3D_R_EDGES);
	PutBlock(data, count * GEO3D_EDGE_SIZE_EXT);
}
#endif

//-----------------------------------------------------------------------------
void Geo3D_SetRange(u16 vfirst, u16 nvert, u16 ffirst, u16 nface)
{
	u8 p = DAT();
	Index(GEO3D_R_VFIRST);				// VFIRST, FFIRST (auto-increment 54h-57h)
	V9968_Out(p, (u8)vfirst); V9968_Out(p, (u8)(vfirst >> 8));
	V9968_Out(p, (u8)ffirst); V9968_Out(p, (u8)(ffirst >> 8));
	Put10(GEO3D_R_LIST + 2, GEO3D_R_NVERT_H, nvert);	// NVERT
	Put10(GEO3D_R_FACELIST + 1, GEO3D_R_NFACE_H, nface);	// NFACE
}

#if GEO3D_USE_EDGES
//-----------------------------------------------------------------------------
void Geo3D_SetEdgeRange(u16 efirst, u16 nedge)
{
	u8 p = DAT();
	Index(GEO3D_R_EFIRST);				// EFIRST (66h-67h)
	V9968_Out(p, (u8)efirst); V9968_Out(p, (u8)(efirst >> 8));
	Put10(GEO3D_R_LIST + 3, GEO3D_R_NEDGE_H, nedge);	// NEDGE
}
#endif

#endif

//-----------------------------------------------------------------------------
void Geo3D_SetYPage(u16 ypage)
{
	Index(GEO3D_R_YPAGE);
	Put16(ypage);
}

//-----------------------------------------------------------------------------
void Geo3D_SetPose(const Geo3D_Pose* pose)
{
	Index(GEO3D_R_MATRIX);
	PutBlock((const u8*)pose, sizeof(Geo3D_Pose));
}

//-----------------------------------------------------------------------------
void Geo3D_Run(u8 ctrl)
{
	Index(GEO3D_R_CTRL);
	V9968_Out(DAT(), ctrl | GEO3D_CTRL_RUN);
}

//-----------------------------------------------------------------------------
bool Geo3D_IsBusy()
{
	return (V9968_In(IDX()) & GEO3D_STATUS_BUSY) != 0;
}

//-----------------------------------------------------------------------------
void Geo3D_Wait()
{
	while (Geo3D_IsBusy()) {}
	V9968_WaitCommand();
}

//-----------------------------------------------------------------------------
u16 Geo3D_GetCounter(u8 reg)
{
	u8 lo, hi;
	Index(reg);
	lo = V9968_In(DAT());
	Index((u8)(reg + 1));
	hi = V9968_In(DAT());
	return ((u16)hi << 8) | lo;
}
