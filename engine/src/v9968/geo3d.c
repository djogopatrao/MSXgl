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
void Geo3D_SetView(u16 focal, u16 cx, u16 cy, u16 znear, u16 w, u16 h)
{
	Index(GEO3D_R_XCTRL);				// v1 format (8-bit indices); ignored by v1
	V9968_Out(DAT(), 0);
	Index(GEO3D_R_VIEW);
	Put16(focal); Put16(cx); Put16(cy); Put16(znear); Put16(w); Put16(h);
}

//-----------------------------------------------------------------------------
void Geo3D_SetLight(i16 lx, i16 ly, i16 lz)
{
	Index(GEO3D_R_FACELIST + 2);		// LX (after FADDR, NFACE)
	Put16((u16)lx); Put16((u16)ly); Put16((u16)lz);
}

//-----------------------------------------------------------------------------
void Geo3D_UploadVertices(u8 first, const u8* data, u8 count)
{
	Index(GEO3D_R_LIST);				// VADDR
	V9968_Out(DAT(), first);
	Index(GEO3D_R_VERTS);
	PutBlock(data, (u16)count * GEO3D_VERTEX_SIZE);
}

//-----------------------------------------------------------------------------
void Geo3D_UploadFaces(u8 first, const u8* data, u8 count)
{
	Index(GEO3D_R_FACELIST);			// FADDR
	V9968_Out(DAT(), first);
	Index(GEO3D_R_FACES);
	PutBlock(data, (u16)count * GEO3D_FACE_SIZE);
}

//-----------------------------------------------------------------------------
void Geo3D_UploadUVs(u8 first, const u8* data, u8 count)
{
	Index(GEO3D_R_TEXTURE + 5);			// TADDR: the UV write pointer (face)
	V9968_Out(DAT(), first);
	Index(GEO3D_R_UVS);
	PutBlock(data, (u16)count * GEO3D_UV_SIZE);
}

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

//-----------------------------------------------------------------------------
void Geo3D_SetModel(u8 nvert, u8 nface)
{
	u8 p = DAT();
	Index(GEO3D_R_LIST);				// VADDR, EADDR, NVERT, NEDGE, COLOR, LOP
	V9968_Out(p, 0); V9968_Out(p, 0); V9968_Out(p, nvert); V9968_Out(p, 0);
	V9968_Out(p, 0); V9968_Out(p, V9968_LOP_IMP);
	Index(GEO3D_R_FACELIST);			// FADDR, NFACE
	V9968_Out(p, 0); V9968_Out(p, nface);
}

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
