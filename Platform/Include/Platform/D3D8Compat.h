// Command & Conquer Linux native port — Direct3D 8 / D3DX8 compatibility layer.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#ifndef CNC_PLATFORM_D3D8COMPAT_H
#define CNC_PLATFORM_D3D8COMPAT_H

#if defined(CNC_PLATFORM_LINUX) || !defined(_WIN32)

#include "Platform/PlatformCompat.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// =============================================================================
// Basic Win32 / COM compatibility macros & types needed by D3D8 headers
// =============================================================================

#ifndef CONST
#define CONST const
#endif

#ifndef CNC_INT_DEFINED
#define CNC_INT_DEFINED
typedef int32_t INT;
#endif

#ifndef TRUE
#define TRUE 1
#endif

#ifndef FALSE
#define FALSE 0
#endif

#ifndef LOWORD
#define LOWORD(l) ((WORD)(((uintptr_t)(l)) & 0xffffu))
#endif
#ifndef HIWORD
#define HIWORD(l) ((WORD)((((uintptr_t)(l)) >> 16) & 0xffffu))
#endif

#ifndef MAKEFOURCC
#define MAKEFOURCC(ch0, ch1, ch2, ch3)                              \
    ((DWORD)(BYTE)(ch0) | ((DWORD)(BYTE)(ch1) << 8) |               \
     ((DWORD)(BYTE)(ch2) << 16) | ((DWORD)(BYTE)(ch3) << 24))
#endif

#ifndef SUCCEEDED
#define SUCCEEDED(hr) (((HRESULT)(hr)) >= 0)
#endif
#ifndef FAILED
#define FAILED(hr) (((HRESULT)(hr)) < 0)
#endif

#ifndef S_OK
#define S_OK ((HRESULT)0x00000000L)
#endif
#ifndef S_FALSE
#define S_FALSE ((HRESULT)0x00000001L)
#endif
#ifndef E_NOTIMPL
#define E_NOTIMPL ((HRESULT)0x80004001L)
#endif
#ifndef E_NOINTERFACE
#define E_NOINTERFACE ((HRESULT)0x80004002L)
#endif
#ifndef E_FAIL
#define E_FAIL ((HRESULT)0x80004005L)
#endif
#ifndef E_OUTOFMEMORY
#define E_OUTOFMEMORY ((HRESULT)0x8007000EL)
#endif
#ifndef E_INVALIDARG
#define E_INVALIDARG ((HRESULT)0x80070057L)
#endif

#ifndef STDMETHODCALLTYPE
#define STDMETHODCALLTYPE
#endif
#ifndef STDMETHOD
#define STDMETHOD(method) virtual HRESULT STDMETHODCALLTYPE method
#endif
#ifndef STDMETHOD_
#define STDMETHOD_(type, method) virtual type STDMETHODCALLTYPE method
#endif
#ifndef PURE
#define PURE = 0
#endif

#ifndef CNC_GUID_DEFINED
#define CNC_GUID_DEFINED
typedef struct _GUID {
    DWORD Data1;
    WORD  Data2;
    WORD  Data3;
    BYTE  Data4[8];
} GUID;
typedef GUID IID;
typedef const IID& REFIID;
#endif

#ifndef CNC_PALETTEENTRY_DEFINED
#define CNC_PALETTEENTRY_DEFINED
typedef struct tagPALETTEENTRY {
    BYTE peRed;
    BYTE peGreen;
    BYTE peBlue;
    BYTE peFlags;
} PALETTEENTRY;
#endif

#ifndef CNC_RGNDATA_DEFINED
#define CNC_RGNDATA_DEFINED
typedef struct _RGNDATAHEADER {
    DWORD dwSize;
    DWORD iType;
    DWORD nCount;
    DWORD nRgnSize;
    RECT  rcBound;
} RGNDATAHEADER;

typedef struct _RGNDATA {
    RGNDATAHEADER rdh;
    char          Buffer[1];
} RGNDATA;
#endif

#ifndef CNC_GDI_HANDLES_DEFINED
#define CNC_GDI_HANDLES_DEFINED
typedef void* HDC;
typedef void* HBITMAP;
typedef void* HFONT;
typedef struct tagLOGFONTA {
    LONG lfHeight;
    LONG lfWidth;
    LONG lfEscapement;
    LONG lfOrientation;
    LONG lfWeight;
    BYTE lfItalic;
    BYTE lfUnderline;
    BYTE lfStrikeOut;
    BYTE lfCharSet;
    BYTE lfOutPrecision;
    BYTE lfClipPrecision;
    BYTE lfQuality;
    BYTE lfPitchAndFamily;
    char lfFaceName[32];
} LOGFONTA;
typedef LOGFONTA LOGFONT;
#endif

// =============================================================================
// Direct3D 8 SDK Version & Error Codes
// =============================================================================

#define D3D_SDK_VERSION 220

#define _FACD3D 0x876
#define MAKE_D3DHRESULT(code) ((HRESULT)((1u << 31) | ((_FACD3D) << 16) | (code)))

#define D3D_OK                                S_OK
#define D3DERR_WRONGTEXTUREFORMAT             MAKE_D3DHRESULT(2072)
#define D3DERR_UNSUPPORTEDCOLOROPERATION      MAKE_D3DHRESULT(2073)
#define D3DERR_UNSUPPORTEDCOLORARG            MAKE_D3DHRESULT(2074)
#define D3DERR_UNSUPPORTEDALPHAOPERATION      MAKE_D3DHRESULT(2075)
#define D3DERR_UNSUPPORTEDALPHAARG            MAKE_D3DHRESULT(2076)
#define D3DERR_TOOMANYOPERATIONS              MAKE_D3DHRESULT(2077)
#define D3DERR_CONFLICTINGTEXTUREFILTER       MAKE_D3DHRESULT(2078)
#define D3DERR_UNSUPPORTEDFACTORVALUE         MAKE_D3DHRESULT(2079)
#define D3DERR_CONFLICTINGRENDERSTATE         MAKE_D3DHRESULT(2081)
#define D3DERR_UNSUPPORTEDTEXTUREFILTER       MAKE_D3DHRESULT(2082)
#define D3DERR_CONFLICTINGTEXTUREPALETTE      MAKE_D3DHRESULT(2086)
#define D3DERR_DRIVERINTERNALERROR            MAKE_D3DHRESULT(2087)
#define D3DERR_NOTFOUND                       MAKE_D3DHRESULT(2150)
#define D3DERR_MOREDATA                       MAKE_D3DHRESULT(2151)
#define D3DERR_DEVICELOST                     MAKE_D3DHRESULT(2152)
#define D3DERR_DEVICENOTRESET                 MAKE_D3DHRESULT(2153)
#define D3DERR_NOTAVAILABLE                   MAKE_D3DHRESULT(2154)
#define D3DERR_OUTOFVIDEOMEMORY               MAKE_D3DHRESULT(380)
#define D3DERR_INVALIDDEVICE                  MAKE_D3DHRESULT(2155)
#define D3DERR_INVALIDCALL                    MAKE_D3DHRESULT(2156)
#define D3DERR_DRIVERINVALIDCALL              MAKE_D3DHRESULT(2157)

#define D3DXERR_CANNOTMODIFYINDEXBUFFER       MAKE_D3DHRESULT(2900)
#define D3DXERR_INVALIDMESH                   MAKE_D3DHRESULT(2901)
#define D3DXERR_CANNOTATTRSORT                MAKE_D3DHRESULT(2902)
#define D3DXERR_SKINNINGNOTSUPPORTED          MAKE_D3DHRESULT(2903)
#define D3DXERR_TOOMANYINFLUENCES             MAKE_D3DHRESULT(2904)
#define D3DXERR_INVALIDDATA                   MAKE_D3DHRESULT(2905)

// =============================================================================
// Color Macros & Core Scalar Types
// =============================================================================

typedef DWORD D3DCOLOR;

#define D3DCOLOR_ARGB(a, r, g, b) \
    ((D3DCOLOR)(((((a) & 0xffu) << 24) | (((r) & 0xffu) << 16) | (((g) & 0xffu) << 8) | ((b) & 0xffu))))
#define D3DCOLOR_RGBA(r, g, b, a) D3DCOLOR_ARGB(a, r, g, b)
#define D3DCOLOR_XRGB(r, g, b)    D3DCOLOR_ARGB(0xffu, r, g, b)
#define D3DCOLOR_COLORVALUE(r, g, b, a) \
    D3DCOLOR_RGBA((DWORD)((r) * 255.0f), (DWORD)((g) * 255.0f), (DWORD)((b) * 255.0f), (DWORD)((a) * 255.0f))

// =============================================================================
// Basic Structures (Vectors, Colors, Matrices, Rects, Boxes, Viewport, Lights)
// =============================================================================

typedef struct _D3DVECTOR {
    float x;
    float y;
    float z;
} D3DVECTOR;

typedef struct _D3DCOLORVALUE {
    float r;
    float g;
    float b;
    float a;
} D3DCOLORVALUE;

typedef struct _D3DRECT {
    LONG x1;
    LONG y1;
    LONG x2;
    LONG y2;
} D3DRECT;

typedef struct _D3DBOX {
    UINT Left;
    UINT Top;
    UINT Right;
    UINT Bottom;
    UINT Front;
    UINT Back;
} D3DBOX;

typedef struct _D3DMATRIX {
    union {
        struct {
            float _11, _12, _13, _14;
            float _21, _22, _23, _24;
            float _31, _32, _33, _34;
            float _41, _42, _43, _44;
        };
        float m[4][4];
    };
} D3DMATRIX;

typedef struct _D3DVIEWPORT8 {
    DWORD X;
    DWORD Y;
    DWORD Width;
    DWORD Height;
    float MinZ;
    float MaxZ;
} D3DVIEWPORT8;

typedef struct _D3DMATERIAL8 {
    D3DCOLORVALUE Diffuse;
    D3DCOLORVALUE Ambient;
    D3DCOLORVALUE Specular;
    D3DCOLORVALUE Emissive;
    float         Power;
} D3DMATERIAL8;

typedef enum _D3DLIGHTTYPE {
    D3DLIGHT_POINT       = 1,
    D3DLIGHT_SPOT        = 2,
    D3DLIGHT_DIRECTIONAL = 3,
    D3DLIGHT_FORCE_DWORD = 0x7fffffff
} D3DLIGHTTYPE;

typedef struct _D3DLIGHT8 {
    D3DLIGHTTYPE  Type;
    D3DCOLORVALUE Diffuse;
    D3DCOLORVALUE Specular;
    D3DCOLORVALUE Ambient;
    D3DVECTOR     Position;
    D3DVECTOR     Direction;
    float         Range;
    float         Falloff;
    float         Attenuation0;
    float         Attenuation1;
    float         Attenuation2;
    float         Theta;
    float         Phi;
} D3DLIGHT8;

typedef struct _D3DGAMMARAMP {
    WORD red[256];
    WORD green[256];
    WORD blue[256];
} D3DGAMMARAMP;

typedef struct _D3DRASTER_STATUS {
    BOOL InVBlank;
    UINT ScanLine;
} D3DRASTER_STATUS;

typedef struct _D3DCLIPSTATUS8 {
    DWORD ClipUnion;
    DWORD ClipIntersection;
} D3DCLIPSTATUS8;

// =============================================================================
// Direct3D 8 Enumerations & Constants
// =============================================================================

#define D3DADAPTER_DEFAULT              0
#define D3DENUM_NO_WHQL_LEVEL           0x00000002L
#define D3DPRESENT_RATE_DEFAULT         0x00000000L
#define D3DPRESENT_RATE_UNLIMITED       0x7fffffffL
#define D3DMAXUSERCLIPPLANES            32
#define D3DCLIPPLANE0                   (1u << 0)
#define D3DCLIPPLANE1                   (1u << 1)
#define D3DCLIPPLANE2                   (1u << 2)
#define D3DCLIPPLANE3                   (1u << 3)
#define D3DCLIPPLANE4                   (1u << 4)
#define D3DCLIPPLANE5                   (1u << 5)
#define D3DDP_MAXTEXCOORD               8
#define D3DMAXTEXTUREBLENDSTAGES        8

#define D3DPRESENT_INTERVAL_DEFAULT     0x00000000L
#define D3DPRESENT_INTERVAL_ONE         0x00000001L
#define D3DPRESENT_INTERVAL_TWO         0x00000002L
#define D3DPRESENT_INTERVAL_THREE       0x00000004L
#define D3DPRESENT_INTERVAL_FOUR        0x00000008L
#define D3DPRESENT_INTERVAL_IMMEDIATE   0x80000000L

#define D3DPRESENTFLAG_LOCKABLE_BACKBUFFER 0x00000001L

#define D3DCREATE_FPU_PRESERVE                  0x00000002L
#define D3DCREATE_MULTITHREADED                 0x00000004L
#define D3DCREATE_PUREDEVICE                    0x00000010L
#define D3DCREATE_SOFTWARE_VERTEXPROCESSING     0x00000020L
#define D3DCREATE_HARDWARE_VERTEXPROCESSING     0x00000040L
#define D3DCREATE_MIXED_VERTEXPROCESSING        0x00000080L
#define D3DCREATE_DISABLE_DRIVER_MANAGEMENT     0x00000100L

#define D3DCLEAR_TARGET     0x00000001L
#define D3DCLEAR_ZBUFFER    0x00000002L
#define D3DCLEAR_STENCIL    0x00000004L

#define D3DUSAGE_RENDERTARGET       0x00000001L
#define D3DUSAGE_DEPTHSTENCIL       0x00000002L
#define D3DUSAGE_WRITEONLY          0x00000008L
#define D3DUSAGE_SOFTWAREPROCESSING 0x00000010L
#define D3DUSAGE_DONOTCLIP          0x00000020L
#define D3DUSAGE_POINTS             0x00000040L
#define D3DUSAGE_RTPATCHES          0x00000080L
#define D3DUSAGE_NPATCHES           0x00000100L
#define D3DUSAGE_DYNAMIC            0x00000200L

#define D3DLOCK_READONLY            0x00000010L
#define D3DLOCK_DISCARD             0x00002000L
#define D3DLOCK_NOOVERWRITE         0x00001000L
#define D3DLOCK_NOSYSLOCK           0x00000800L
#define D3DLOCK_NO_DIRTY_UPDATE     0x00008000L

#define D3DCOLORWRITEENABLE_RED     (1L << 0)
#define D3DCOLORWRITEENABLE_GREEN   (1L << 1)
#define D3DCOLORWRITEENABLE_BLUE    (1L << 2)
#define D3DCOLORWRITEENABLE_ALPHA   (1L << 3)

#define D3DCURSOR_IMMEDIATE_UPDATE  0x00000001L
#define D3DSGR_NO_CALIBRATION       0x00000000L
#define D3DSGR_CALIBRATE            0x00000001L

#define D3DWRAP_U                   0x00000001L
#define D3DWRAP_V                   0x00000002L
#define D3DWRAP_W                   0x00000004L
#define D3DWRAPCOORD_0              0x00000001L
#define D3DWRAPCOORD_1              0x00000002L
#define D3DWRAPCOORD_2              0x00000004L
#define D3DWRAPCOORD_3              0x00000008L

// Flexible Vertex Format (FVF) flags
#define D3DFVF_RESERVED0        0x001
#define D3DFVF_POSITION_MASK    0x00E
#define D3DFVF_XYZ              0x002
#define D3DFVF_XYZRHW           0x004
#define D3DFVF_XYZB1            0x006
#define D3DFVF_XYZB2            0x008
#define D3DFVF_XYZB3            0x00a
#define D3DFVF_XYZB4            0x00c
#define D3DFVF_XYZB5            0x00e
#define D3DFVF_NORMAL           0x010
#define D3DFVF_PSIZE            0x020
#define D3DFVF_DIFFUSE          0x040
#define D3DFVF_SPECULAR         0x080
#define D3DFVF_TEXCOUNT_MASK    0xf00
#define D3DFVF_TEXCOUNT_SHIFT   8
#define D3DFVF_TEX0             0x000
#define D3DFVF_TEX1             0x100
#define D3DFVF_TEX2             0x200
#define D3DFVF_TEX3             0x300
#define D3DFVF_TEX4             0x400
#define D3DFVF_TEX5             0x500
#define D3DFVF_TEX6             0x600
#define D3DFVF_TEX7             0x700
#define D3DFVF_TEX8             0x800
#define D3DFVF_LASTBETA_UBYTE4  0x1000
#define D3DFVF_RESERVED2        0xE000

#define D3DFVF_TEXTUREFORMAT2   0
#define D3DFVF_TEXTUREFORMAT1   3
#define D3DFVF_TEXTUREFORMAT3   1
#define D3DFVF_TEXTUREFORMAT4   2

#define D3DFVF_TEXCOORDSIZE3(CoordIndex) (D3DFVF_TEXTUREFORMAT3 << ((CoordIndex) * 2 + 16))
#define D3DFVF_TEXCOORDSIZE2(CoordIndex) (D3DFVF_TEXTUREFORMAT2)
#define D3DFVF_TEXCOORDSIZE4(CoordIndex) (D3DFVF_TEXTUREFORMAT4 << ((CoordIndex) * 2 + 16))
#define D3DFVF_TEXCOORDSIZE1(CoordIndex) (D3DFVF_TEXTUREFORMAT1 << ((CoordIndex) * 2 + 16))

// Vertex Shader Declaration tokens (D3DVSD_*)
typedef enum _D3DVSD_TOKENTYPE {
    D3DVSD_TOKEN_NOP        = 0,
    D3DVSD_TOKEN_STREAM     = 1,
    D3DVSD_TOKEN_STREAMDATA = 2,
    D3DVSD_TOKEN_TESSELLATOR= 3,
    D3DVSD_TOKEN_CONSTMEM   = 4,
    D3DVSD_TOKEN_EXT        = 5,
    D3DVSD_TOKEN_END        = 7,
    D3DVSD_FORCE_DWORD      = 0x7fffffff
} D3DVSD_TOKENTYPE;

#define D3DVSD_TOKENTYPESHIFT   29
#define D3DVSD_TOKENTYPEMASK    (7u << D3DVSD_TOKENTYPESHIFT)
#define D3DVSD_STREAMNUMBERSHIFT 0
#define D3DVSD_STREAMNUMBERMASK (0x0Fu << D3DVSD_STREAMNUMBERSHIFT)
#define D3DVSD_DATATYPESHIFT    16
#define D3DVSD_DATATYPEMASK     (0x0Fu << D3DVSD_DATATYPESHIFT)
#define D3DVSD_VERTEXREGSHIFT   0
#define D3DVSD_VERTEXREGMASK    (0x1Fu << D3DVSD_VERTEXREGSHIFT)
#define D3DVSD_SKIPCOUNTSHIFT   16
#define D3DVSD_SKIPCOUNTMASK    (0x0Fu << D3DVSD_SKIPCOUNTSHIFT)

#define D3DVSD_MAKETOKENTYPE(tokenType) (((DWORD)(tokenType) << D3DVSD_TOKENTYPESHIFT) & D3DVSD_TOKENTYPEMASK)
#define D3DVSD_STREAM(StreamNumber) \
    (D3DVSD_MAKETOKENTYPE(D3DVSD_TOKEN_STREAM) | ((DWORD)(StreamNumber) & D3DVSD_STREAMNUMBERMASK))
#define D3DVSD_REG(VertexRegister, Type) \
    (D3DVSD_MAKETOKENTYPE(D3DVSD_TOKEN_STREAMDATA) | (((DWORD)(Type) << D3DVSD_DATATYPESHIFT) & D3DVSD_DATATYPEMASK) | ((DWORD)(VertexRegister) & D3DVSD_VERTEXREGMASK))
#define D3DVSD_SKIP(Count) \
    (D3DVSD_MAKETOKENTYPE(D3DVSD_TOKEN_STREAMDATA) | 0x10000000u | (((DWORD)(Count) << D3DVSD_SKIPCOUNTSHIFT) & D3DVSD_SKIPCOUNTMASK))
#define D3DVSD_END() 0xFFFFFFFFu

#define D3DVSDT_FLOAT1    0x00
#define D3DVSDT_FLOAT2    0x01
#define D3DVSDT_FLOAT3    0x02
#define D3DVSDT_FLOAT4    0x03
#define D3DVSDT_D3DCOLOR  0x04
#define D3DVSDT_UBYTE4    0x05
#define D3DVSDT_SHORT2    0x06
#define D3DVSDT_SHORT4    0x07

// D3DVSDE_* register aliases
#define D3DVSDE_POSITION     0
#define D3DVSDE_BLENDWEIGHT  1
#define D3DVSDE_BLENDINDICES 2
#define D3DVSDE_NORMAL       3
#define D3DVSDE_PSIZE        4
#define D3DVSDE_DIFFUSE      5
#define D3DVSDE_SPECULAR     6
#define D3DVSDE_TEXCOORD0    7
#define D3DVSDE_TEXCOORD1    8
#define D3DVSDE_TEXCOORD2    9
#define D3DVSDE_TEXCOORD3    10
#define D3DVSDE_TEXCOORD4    11
#define D3DVSDE_TEXCOORD5    12
#define D3DVSDE_TEXCOORD6    13
#define D3DVSDE_TEXCOORD7    14
#define D3DVSDE_POSITION2    15
#define D3DVSDE_NORMAL2      16

// Shader version macros
#define D3DVS_VERSION(Major, Minor) (0xFFFE0000u | (((DWORD)(Major) & 0xFFu) << 8) | ((DWORD)(Minor) & 0xFFu))
#define D3DPS_VERSION(Major, Minor) (0xFFFF0000u | (((DWORD)(Major) & 0xFFu) << 8) | ((DWORD)(Minor) & 0xFFu))

// Formats
typedef enum _D3DFORMAT {
    D3DFMT_UNKNOWN      = 0,

    D3DFMT_R8G8B8       = 20,
    D3DFMT_A8R8G8B8     = 21,
    D3DFMT_X8R8G8B8     = 22,
    D3DFMT_R5G6B5       = 23,
    D3DFMT_X1R5G5B5     = 24,
    D3DFMT_A1R5G5B5     = 25,
    D3DFMT_A4R4G4B4     = 26,
    D3DFMT_R3G3B2       = 27,
    D3DFMT_A8           = 28,
    D3DFMT_A8R3G3B2     = 29,
    D3DFMT_X4R4G4B4     = 30,
    D3DFMT_A2B10G10R10  = 31,
    D3DFMT_G16R16       = 34,

    D3DFMT_A8P8         = 40,
    D3DFMT_P8           = 41,

    D3DFMT_L8           = 50,
    D3DFMT_A8L8         = 51,
    D3DFMT_A4L4         = 52,

    D3DFMT_V8U8         = 60,
    D3DFMT_L6V5U5       = 61,
    D3DFMT_X8L8V8U8     = 62,
    D3DFMT_Q8W8V8U8     = 63,
    D3DFMT_V16U16       = 64,
    D3DFMT_W11V11U10    = 65,
    D3DFMT_A2W10V10U10  = 67,

    D3DFMT_UYVY         = MAKEFOURCC('U', 'Y', 'V', 'Y'),
    D3DFMT_YUY2         = MAKEFOURCC('Y', 'U', 'Y', '2'),
    D3DFMT_DXT1         = MAKEFOURCC('D', 'X', 'T', '1'),
    D3DFMT_DXT2         = MAKEFOURCC('D', 'X', 'T', '2'),
    D3DFMT_DXT3         = MAKEFOURCC('D', 'X', 'T', '3'),
    D3DFMT_DXT4         = MAKEFOURCC('D', 'X', 'T', '4'),
    D3DFMT_DXT5         = MAKEFOURCC('D', 'X', 'T', '5'),

    D3DFMT_D16_LOCKABLE = 70,
    D3DFMT_D32          = 71,
    D3DFMT_D15S1        = 73,
    D3DFMT_D24S8        = 75,
    D3DFMT_D16          = 80,
    D3DFMT_D24X8        = 77,
    D3DFMT_D24X4S4      = 79,

    D3DFMT_VERTEXDATA   = 100,
    D3DFMT_INDEX16      = 101,
    D3DFMT_INDEX32      = 102,

    D3DFMT_FORCE_DWORD  = 0x7fffffff
} D3DFORMAT;

typedef enum _D3DPOOL {
    D3DPOOL_DEFAULT     = 0,
    D3DPOOL_MANAGED     = 1,
    D3DPOOL_SYSTEMMEM   = 2,
    D3DPOOL_SCRATCH     = 3,
    D3DPOOL_FORCE_DWORD = 0x7fffffff
} D3DPOOL;

typedef enum _D3DRESOURCETYPE {
    D3DRTYPE_SURFACE       = 1,
    D3DRTYPE_VOLUME        = 2,
    D3DRTYPE_TEXTURE       = 3,
    D3DRTYPE_VOLUMETEXTURE = 4,
    D3DRTYPE_CUBETEXTURE   = 5,
    D3DRTYPE_VERTEXBUFFER  = 6,
    D3DRTYPE_INDEXBUFFER   = 7,
    D3DRTYPE_FORCE_DWORD   = 0x7fffffff
} D3DRESOURCETYPE;

typedef enum _D3DCUBEMAP_FACES {
    D3DCUBEMAP_FACE_POSITIVE_X = 0,
    D3DCUBEMAP_FACE_NEGATIVE_X = 1,
    D3DCUBEMAP_FACE_POSITIVE_Y = 2,
    D3DCUBEMAP_FACE_NEGATIVE_Y = 3,
    D3DCUBEMAP_FACE_POSITIVE_Z = 4,
    D3DCUBEMAP_FACE_NEGATIVE_Z = 5,
    D3DCUBEMAP_FACE_FORCE_DWORD = 0x7fffffff
} D3DCUBEMAP_FACES;

typedef enum _D3DDEVTYPE {
    D3DDEVTYPE_HAL         = 1,
    D3DDEVTYPE_REF         = 2,
    D3DDEVTYPE_SW          = 3,
    D3DDEVTYPE_FORCE_DWORD = 0x7fffffff
} D3DDEVTYPE;

typedef enum _D3DMULTISAMPLE_TYPE {
    D3DMULTISAMPLE_NONE        = 0,
    D3DMULTISAMPLE_2_SAMPLES   = 2,
    D3DMULTISAMPLE_3_SAMPLES   = 3,
    D3DMULTISAMPLE_4_SAMPLES   = 4,
    D3DMULTISAMPLE_5_SAMPLES   = 5,
    D3DMULTISAMPLE_6_SAMPLES   = 6,
    D3DMULTISAMPLE_7_SAMPLES   = 7,
    D3DMULTISAMPLE_8_SAMPLES   = 8,
    D3DMULTISAMPLE_9_SAMPLES   = 9,
    D3DMULTISAMPLE_10_SAMPLES  = 10,
    D3DMULTISAMPLE_11_SAMPLES  = 11,
    D3DMULTISAMPLE_12_SAMPLES  = 12,
    D3DMULTISAMPLE_13_SAMPLES  = 13,
    D3DMULTISAMPLE_14_SAMPLES  = 14,
    D3DMULTISAMPLE_15_SAMPLES  = 15,
    D3DMULTISAMPLE_16_SAMPLES  = 16,
    D3DMULTISAMPLE_FORCE_DWORD = 0x7fffffff
} D3DMULTISAMPLE_TYPE;

typedef enum _D3DSWAPEFFECT {
    D3DSWAPEFFECT_DISCARD     = 1,
    D3DSWAPEFFECT_FLIP        = 2,
    D3DSWAPEFFECT_COPY        = 3,
    D3DSWAPEFFECT_COPY_VSYNC  = 4,
    D3DSWAPEFFECT_FORCE_DWORD = 0x7fffffff
} D3DSWAPEFFECT;

typedef enum _D3DBACKBUFFER_TYPE {
    D3DBACKBUFFER_TYPE_MONO        = 0,
    D3DBACKBUFFER_TYPE_LEFT        = 1,
    D3DBACKBUFFER_TYPE_RIGHT       = 2,
    D3DBACKBUFFER_TYPE_FORCE_DWORD = 0x7fffffff
} D3DBACKBUFFER_TYPE;

typedef enum _D3DPRIMITIVETYPE {
    D3DPT_POINTLIST     = 1,
    D3DPT_LINELIST      = 2,
    D3DPT_LINESTRIP     = 3,
    D3DPT_TRIANGLELIST  = 4,
    D3DPT_TRIANGLESTRIP = 5,
    D3DPT_TRIANGLEFAN   = 6,
    D3DPT_FORCE_DWORD   = 0x7fffffff
} D3DPRIMITIVETYPE;

typedef enum _D3DFILLMODE {
    D3DFILL_POINT       = 1,
    D3DFILL_WIREFRAME   = 2,
    D3DFILL_SOLID       = 3,
    D3DFILL_FORCE_DWORD = 0x7fffffff
} D3DFILLMODE;

typedef enum _D3DSHADEMODE {
    D3DSHADE_FLAT        = 1,
    D3DSHADE_GOURAUD     = 2,
    D3DSHADE_PHONG       = 3,
    D3DSHADE_FORCE_DWORD = 0x7fffffff
} D3DSHADEMODE;

typedef enum _D3DBLEND {
    D3DBLEND_ZERO            = 1,
    D3DBLEND_ONE             = 2,
    D3DBLEND_SRCCOLOR        = 3,
    D3DBLEND_INVSRCCOLOR     = 4,
    D3DBLEND_SRCALPHA        = 5,
    D3DBLEND_INVSRCALPHA     = 6,
    D3DBLEND_DESTALPHA       = 7,
    D3DBLEND_INVDESTALPHA    = 8,
    D3DBLEND_DESTCOLOR       = 9,
    D3DBLEND_INVDESTCOLOR    = 10,
    D3DBLEND_SRCALPHASAT     = 11,
    D3DBLEND_BOTHSRCALPHA    = 12,
    D3DBLEND_BOTHINVSRCALPHA = 13,
    D3DBLEND_FORCE_DWORD     = 0x7fffffff
} D3DBLEND;

typedef enum _D3DBLENDOP {
    D3DBLENDOP_ADD         = 1,
    D3DBLENDOP_SUBTRACT    = 2,
    D3DBLENDOP_REVSUBTRACT = 3,
    D3DBLENDOP_MIN         = 4,
    D3DBLENDOP_MAX         = 5,
    D3DBLENDOP_FORCE_DWORD = 0x7fffffff
} D3DBLENDOP;

typedef enum _D3DTEXTUREADDRESS {
    D3DTADDRESS_WRAP        = 1,
    D3DTADDRESS_MIRROR      = 2,
    D3DTADDRESS_CLAMP       = 3,
    D3DTADDRESS_BORDER      = 4,
    D3DTADDRESS_MIRRORONCE  = 5,
    D3DTADDRESS_FORCE_DWORD = 0x7fffffff
} D3DTEXTUREADDRESS;

typedef enum _D3DCULL {
    D3DCULL_NONE        = 1,
    D3DCULL_CW          = 2,
    D3DCULL_CCW         = 3,
    D3DCULL_FORCE_DWORD = 0x7fffffff
} D3DCULL;

typedef enum _D3DCMPFUNC {
    D3DCMP_NEVER        = 1,
    D3DCMP_LESS         = 2,
    D3DCMP_EQUAL        = 3,
    D3DCMP_LESSEQUAL    = 4,
    D3DCMP_GREATER      = 5,
    D3DCMP_NOTEQUAL     = 6,
    D3DCMP_GREATEREQUAL = 7,
    D3DCMP_ALWAYS       = 8,
    D3DCMP_FORCE_DWORD  = 0x7fffffff
} D3DCMPFUNC;

typedef enum _D3DSTENCILOP {
    D3DSTENCILOP_KEEP        = 1,
    D3DSTENCILOP_ZERO        = 2,
    D3DSTENCILOP_REPLACE     = 3,
    D3DSTENCILOP_INCRSAT     = 4,
    D3DSTENCILOP_DECRSAT     = 5,
    D3DSTENCILOP_INVERT      = 6,
    D3DSTENCILOP_INCR        = 7,
    D3DSTENCILOP_DECR        = 8,
    D3DSTENCILOP_FORCE_DWORD = 0x7fffffff
} D3DSTENCILOP;

typedef enum _D3DFOGMODE {
    D3DFOG_NONE        = 0,
    D3DFOG_EXP         = 1,
    D3DFOG_EXP2        = 2,
    D3DFOG_LINEAR      = 3,
    D3DFOG_FORCE_DWORD = 0x7fffffff
} D3DFOGMODE;

typedef enum _D3DZBUFFERTYPE {
    D3DZB_FALSE       = 0,
    D3DZB_TRUE        = 1,
    D3DZB_USEW        = 2,
    D3DZB_FORCE_DWORD = 0x7fffffff
} D3DZBUFFERTYPE;

typedef enum _D3DMATERIALCOLORSOURCE {
    D3DMCS_MATERIAL    = 0,
    D3DMCS_COLOR1      = 1,
    D3DMCS_COLOR2      = 2,
    D3DMCS_FORCE_DWORD = 0x7fffffff
} D3DMATERIALCOLORSOURCE;

typedef enum _D3DVERTEXBLENDFLAGS {
    D3DVBF_DISABLE     = 0,
    D3DVBF_1WEIGHTS    = 1,
    D3DVBF_2WEIGHTS    = 2,
    D3DVBF_3WEIGHTS    = 3,
    D3DVBF_TWEENING    = 255,
    D3DVBF_0WEIGHTS    = 256,
    D3DVBF_FORCE_DWORD = 0x7fffffff
} D3DVERTEXBLENDFLAGS;

typedef enum _D3DPATCHEDGESTYLE {
    D3DPATCHEDGE_DISCRETE    = 0,
    D3DPATCHEDGE_CONTINUOUS  = 1,
    D3DPATCHEDGE_FORCE_DWORD = 0x7fffffff
} D3DPATCHEDGESTYLE;

typedef enum _D3DORDERTYPE {
    D3DORDER_LINEAR      = 1,
    D3DORDER_QUADRATIC   = 2,
    D3DORDER_CUBIC       = 3,
    D3DORDER_QUINTIC     = 5,
    D3DORDER_FORCE_DWORD = 0x7fffffff
} D3DORDERTYPE;

typedef enum _D3DDEBUGMONITORTOKENS {
    D3DDMT_ENABLE      = 0,
    D3DDMT_DISABLE     = 1,
    D3DDMT_FORCE_DWORD = 0x7fffffff
} D3DDEBUGMONITORTOKENS;

typedef enum _D3DSTATEBLOCKTYPE {
    D3DSBT_ALL         = 1,
    D3DSBT_PIXELSTATE  = 2,
    D3DSBT_VERTEXSTATE = 3,
    D3DSBT_FORCE_DWORD = 0x7fffffff
} D3DSTATEBLOCKTYPE;

// Transform states (exact DX8 values; DX8Wrapper allocates DX8Transforms[D3DTS_WORLD+1])
typedef enum _D3DTRANSFORMSTATETYPE {
    D3DTS_VIEW        = 2,
    D3DTS_PROJECTION  = 3,
    D3DTS_TEXTURE0    = 16,
    D3DTS_TEXTURE1    = 17,
    D3DTS_TEXTURE2    = 18,
    D3DTS_TEXTURE3    = 19,
    D3DTS_TEXTURE4    = 20,
    D3DTS_TEXTURE5    = 21,
    D3DTS_TEXTURE6    = 22,
    D3DTS_TEXTURE7    = 23,
    D3DTS_WORLD       = 256,
    D3DTS_WORLD1      = 257,
    D3DTS_WORLD2      = 258,
    D3DTS_WORLD3      = 259,
    D3DTS_FORCE_DWORD = 0x7fffffff
} D3DTRANSFORMSTATETYPE;

#define D3DTS_WORLDMATRIX(index) ((D3DTRANSFORMSTATETYPE)((index) + 256))

// Render states (exact DX8 values, all < 256 for DX8Wrapper::RenderStates[256])
typedef enum _D3DRENDERSTATETYPE {
    D3DRS_ZENABLE                   = 7,
    D3DRS_FILLMODE                  = 8,
    D3DRS_SHADEMODE                 = 9,
    D3DRS_LINEPATTERN               = 10,
    D3DRS_ZWRITEENABLE              = 14,
    D3DRS_ALPHATESTENABLE           = 15,
    D3DRS_LASTPIXEL                 = 16,
    D3DRS_SRCBLEND                  = 19,
    D3DRS_DESTBLEND                 = 20,
    D3DRS_CULLMODE                  = 22,
    D3DRS_ZFUNC                     = 23,
    D3DRS_ALPHAREF                  = 24,
    D3DRS_ALPHAFUNC                 = 25,
    D3DRS_DITHERENABLE              = 26,
    D3DRS_ALPHABLENDENABLE          = 27,
    D3DRS_FOGENABLE                 = 28,
    D3DRS_SPECULARENABLE            = 29,
    D3DRS_ZVISIBLE                  = 30,
    D3DRS_FOGCOLOR                  = 34,
    D3DRS_FOGTABLEMODE              = 35,
    D3DRS_FOGSTART                  = 36,
    D3DRS_FOGEND                    = 37,
    D3DRS_FOGDENSITY                = 38,
    D3DRS_EDGEANTIALIAS             = 40,
    D3DRS_ZBIAS                     = 47,
    D3DRS_RANGEFOGENABLE            = 48,
    D3DRS_STENCILENABLE             = 52,
    D3DRS_STENCILFAIL               = 53,
    D3DRS_STENCILZFAIL              = 54,
    D3DRS_STENCILPASS               = 55,
    D3DRS_STENCILFUNC               = 56,
    D3DRS_STENCILREF                = 57,
    D3DRS_STENCILMASK               = 58,
    D3DRS_STENCILWRITEMASK          = 59,
    D3DRS_TEXTUREFACTOR             = 60,
    D3DRS_WRAP0                     = 128,
    D3DRS_WRAP1                     = 129,
    D3DRS_WRAP2                     = 130,
    D3DRS_WRAP3                     = 131,
    D3DRS_WRAP4                     = 132,
    D3DRS_WRAP5                     = 133,
    D3DRS_WRAP6                     = 134,
    D3DRS_WRAP7                     = 135,
    D3DRS_CLIPPING                  = 136,
    D3DRS_LIGHTING                  = 137,
    D3DRS_AMBIENT                   = 139,
    D3DRS_FOGVERTEXMODE             = 140,
    D3DRS_COLORVERTEX               = 141,
    D3DRS_LOCALVIEWER               = 142,
    D3DRS_NORMALIZENORMALS          = 143,
    D3DRS_DIFFUSEMATERIALSOURCE     = 145,
    D3DRS_SPECULARMATERIALSOURCE    = 146,
    D3DRS_AMBIENTMATERIALSOURCE     = 147,
    D3DRS_EMISSIVEMATERIALSOURCE    = 148,
    D3DRS_VERTEXBLEND               = 151,
    D3DRS_CLIPPLANEENABLE           = 152,
    D3DRS_SOFTWAREVERTEXPROCESSING  = 153,
    D3DRS_POINTSIZE                 = 154,
    D3DRS_POINTSIZE_MIN             = 155,
    D3DRS_POINTSPRITEENABLE         = 156,
    D3DRS_POINTSCALEENABLE          = 157,
    D3DRS_POINTSCALE_A              = 158,
    D3DRS_POINTSCALE_B              = 159,
    D3DRS_POINTSCALE_C              = 160,
    D3DRS_MULTISAMPLEANTIALIAS      = 161,
    D3DRS_MULTISAMPLEMASK           = 162,
    D3DRS_PATCHEDGESTYLE            = 163,
    D3DRS_PATCHSEGMENTS             = 164,
    D3DRS_DEBUGMONITORTOKEN         = 165,
    D3DRS_POINTSIZE_MAX             = 166,
    D3DRS_INDEXEDVERTEXBLENDENABLE  = 167,
    D3DRS_COLORWRITEENABLE          = 168,
    D3DRS_TWEENFACTOR               = 170,
    D3DRS_BLENDOP                   = 171,
    D3DRS_POSITIONORDER             = 172,
    D3DRS_NORMALORDER               = 173,
    D3DRS_FORCE_DWORD               = 0x7fffffff
} D3DRENDERSTATETYPE;

// Texture stage states (exact DX8 values, all < 32 for DX8Wrapper::TextureStageStates[][32])
typedef enum _D3DTEXTURESTAGESTATETYPE {
    D3DTSS_COLOROP               = 1,
    D3DTSS_COLORARG1             = 2,
    D3DTSS_COLORARG2             = 3,
    D3DTSS_ALPHAOP               = 4,
    D3DTSS_ALPHAARG1             = 5,
    D3DTSS_ALPHAARG2             = 6,
    D3DTSS_BUMPENVMAT00          = 7,
    D3DTSS_BUMPENVMAT01          = 8,
    D3DTSS_BUMPENVMAT10          = 9,
    D3DTSS_BUMPENVMAT11          = 10,
    D3DTSS_TEXCOORDINDEX         = 11,
    D3DTSS_ADDRESSU              = 13,
    D3DTSS_ADDRESSV              = 14,
    D3DTSS_BORDERCOLOR           = 15,
    D3DTSS_MAGFILTER             = 16,
    D3DTSS_MINFILTER             = 17,
    D3DTSS_MIPFILTER             = 18,
    D3DTSS_MIPMAPLODBIAS         = 19,
    D3DTSS_MAXMIPLEVEL           = 20,
    D3DTSS_MAXANISOTROPY         = 21,
    D3DTSS_BUMPENVLSCALE         = 22,
    D3DTSS_BUMPENVLOFFSET        = 23,
    D3DTSS_TEXTURETRANSFORMFLAGS = 24,
    D3DTSS_ADDRESSW              = 25,
    D3DTSS_COLORARG0             = 26,
    D3DTSS_ALPHAARG0             = 27,
    D3DTSS_RESULTARG             = 28,
    D3DTSS_FORCE_DWORD           = 0x7fffffff
} D3DTEXTURESTAGESTATETYPE;

#define D3DTSS_TCI_PASSTHRU                    0x00000000
#define D3DTSS_TCI_CAMERASPACENORMAL           0x00010000
#define D3DTSS_TCI_CAMERASPACEPOSITION         0x00020000
#define D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR 0x00030000

typedef enum _D3DTEXTUREOP {
    D3DTOP_DISABLE                   = 1,
    D3DTOP_SELECTARG1                = 2,
    D3DTOP_SELECTARG2                = 3,
    D3DTOP_MODULATE                  = 4,
    D3DTOP_MODULATE2X                = 5,
    D3DTOP_MODULATE4X                = 6,
    D3DTOP_ADD                       = 7,
    D3DTOP_ADDSIGNED                 = 8,
    D3DTOP_ADDSIGNED2X               = 9,
    D3DTOP_SUBTRACT                  = 10,
    D3DTOP_ADDSMOOTH                 = 11,
    D3DTOP_BLENDDIFFUSEALPHA         = 12,
    D3DTOP_BLENDTEXTUREALPHA         = 13,
    D3DTOP_BLENDFACTORALPHA          = 14,
    D3DTOP_BLENDTEXTUREALPHAPM       = 15,
    D3DTOP_BLENDCURRENTALPHA         = 16,
    D3DTOP_PREMODULATE               = 17,
    D3DTOP_MODULATEALPHA_ADDCOLOR    = 18,
    D3DTOP_MODULATECOLOR_ADDALPHA    = 19,
    D3DTOP_MODULATEINVALPHA_ADDCOLOR = 20,
    D3DTOP_MODULATEINVCOLOR_ADDALPHA = 21,
    D3DTOP_BUMPENVMAP                = 22,
    D3DTOP_BUMPENVMAPLUMINANCE       = 23,
    D3DTOP_DOTPRODUCT3               = 24,
    D3DTOP_MULTIPLYADD               = 25,
    D3DTOP_LERP                      = 26,
    D3DTOP_FORCE_DWORD               = 0x7fffffff
} D3DTEXTUREOP;

#define D3DTA_SELECTMASK     0x0000000f
#define D3DTA_DIFFUSE        0x00000000
#define D3DTA_CURRENT        0x00000001
#define D3DTA_TEXTURE        0x00000002
#define D3DTA_TFACTOR        0x00000003
#define D3DTA_SPECULAR       0x00000004
#define D3DTA_TEMP           0x00000005
#define D3DTA_COMPLEMENT     0x00000010
#define D3DTA_ALPHAREPLICATE 0x00000020

typedef enum _D3DTEXTUREFILTERTYPE {
    D3DTEXF_NONE          = 0,
    D3DTEXF_POINT         = 1,
    D3DTEXF_LINEAR        = 2,
    D3DTEXF_ANISOTROPIC   = 3,
    D3DTEXF_FLATCUBIC     = 4,
    D3DTEXF_GAUSSIANCUBIC = 5,
    D3DTEXF_FORCE_DWORD   = 0x7fffffff
} D3DTEXTUREFILTERTYPE;

typedef enum _D3DTEXTURETRANSFORMFLAGS {
    D3DTTFF_DISABLE     = 0,
    D3DTTFF_COUNT1      = 1,
    D3DTTFF_COUNT2      = 2,
    D3DTTFF_COUNT3      = 3,
    D3DTTFF_COUNT4      = 4,
    D3DTTFF_PROJECTED   = 256,
    D3DTTFF_FORCE_DWORD = 0x7fffffff
} D3DTEXTURETRANSFORMFLAGS;

// =============================================================================
// Direct3D 8 Capabilities Flags & Structures (d3d8caps.h)
// =============================================================================

#define D3DCAPS_READ_SCANLINE                  0x00020000L

#define D3DCAPS2_NO2DDURING3DSCENE             0x00000002L
#define D3DCAPS2_FULLSCREENGAMMA               0x00020000L
#define D3DCAPS2_CANRENDERWINDOWED             0x00080000L
#define D3DCAPS2_CANCALIBRATEGAMMA             0x00100000L
#define D3DCAPS2_DYNAMICTEXTURES               0x20000000L

#define D3DCAPS3_ALPHA_FULLSCREEN_FLIP_OR_DISCARD 0x00000020L

#define D3DPRESENT_INTERVAL_MASK               0x8000000FL

#define D3DCURSORCAPS_COLOR                    0x00000001L
#define D3DCURSORCAPS_LOWRES                   0x00000002L

#define D3DDEVCAPS_EXECUTESYSTEMMEMORY         0x00000010L
#define D3DDEVCAPS_EXECUTEVIDEOMEMORY          0x00000020L
#define D3DDEVCAPS_TLVERTEXSYSTEMMEMORY        0x00000040L
#define D3DDEVCAPS_TLVERTEXVIDEOMEMORY         0x00000080L
#define D3DDEVCAPS_TEXTURESYSTEMMEMORY         0x00000100L
#define D3DDEVCAPS_TEXTUREVIDEOMEMORY          0x00000200L
#define D3DDEVCAPS_DRAWPRIMTLVERTEX            0x00000400L
#define D3DDEVCAPS_CANRENDERAFTERFLIP          0x00000800L
#define D3DDEVCAPS_TEXTURENONLOCALVIDMEM       0x00001000L
#define D3DDEVCAPS_DRAWPRIMITIVES2             0x00002000L
#define D3DDEVCAPS_SEPARATETEXTUREMEMORIES     0x00004000L
#define D3DDEVCAPS_DRAWPRIMITIVES2EX           0x00008000L
#define D3DDEVCAPS_HWTRANSFORMANDLIGHT         0x00010000L
#define D3DDEVCAPS_CANBLTSYSTONONLOCAL         0x00020000L
#define D3DDEVCAPS_HWRASTERIZATION             0x00080000L
#define D3DDEVCAPS_PUREDEVICE                  0x00100000L
#define D3DDEVCAPS_QUINTICRTPATCHES            0x00200000L
#define D3DDEVCAPS_RTPATCHES                   0x00400000L
#define D3DDEVCAPS_RTPATCHHANDLEZERO           0x00800000L
#define D3DDEVCAPS_NPATCHES                    0x01000000L

#define D3DPMISCCAPS_MASKZ                     0x00000002L
#define D3DPMISCCAPS_LINEPATTERNREP            0x00000004L
#define D3DPMISCCAPS_CULLNONE                  0x00000010L
#define D3DPMISCCAPS_CULLCW                    0x00000020L
#define D3DPMISCCAPS_CULLCCW                   0x00000040L
#define D3DPMISCCAPS_COLORWRITEENABLE          0x00000080L
#define D3DPMISCCAPS_CLIPPLANESCALEDPOINTS     0x00000100L
#define D3DPMISCCAPS_CLIPTLVERTS               0x00000200L
#define D3DPMISCCAPS_TSSARGTEMP                0x00000400L
#define D3DPMISCCAPS_BLENDOP                   0x00000800L

#define D3DPRASTERCAPS_DITHER                  0x00000001L
#define D3DPRASTERCAPS_PAT                     0x00000008L
#define D3DPRASTERCAPS_ZTEST                   0x00000010L
#define D3DPRASTERCAPS_FOGVERTEX               0x00000080L
#define D3DPRASTERCAPS_FOGTABLE                0x00000100L
#define D3DPRASTERCAPS_ANTIALIASEDGES          0x00001000L
#define D3DPRASTERCAPS_MIPMAPLODBIAS           0x00002000L
#define D3DPRASTERCAPS_ZBIAS                   0x00004000L
#define D3DPRASTERCAPS_ZBUFFERLESSHSR          0x00008000L
#define D3DPRASTERCAPS_FOGRANGE                0x00010000L
#define D3DPRASTERCAPS_ANISOTROPY              0x00020000L
#define D3DPRASTERCAPS_WBUFFER                 0x00040000L
#define D3DPRASTERCAPS_WFOG                    0x00100000L
#define D3DPRASTERCAPS_ZFOG                    0x00200000L
#define D3DPRASTERCAPS_COLORPERSPECTIVE        0x00400000L
#define D3DPRASTERCAPS_STRETCHBLTMULTISAMPLE   0x00800000L

#define D3DPCMPCAPS_NEVER                      0x00000001L
#define D3DPCMPCAPS_LESS                       0x00000002L
#define D3DPCMPCAPS_EQUAL                      0x00000004L
#define D3DPCMPCAPS_LESSEQUAL                  0x00000008L
#define D3DPCMPCAPS_GREATER                    0x00000010L
#define D3DPCMPCAPS_NOTEQUAL                   0x00000020L
#define D3DPCMPCAPS_GREATEREQUAL               0x00000040L
#define D3DPCMPCAPS_ALWAYS                     0x00000080L

#define D3DPBLENDCAPS_ZERO                     0x00000001L
#define D3DPBLENDCAPS_ONE                      0x00000002L
#define D3DPBLENDCAPS_SRCCOLOR                 0x00000004L
#define D3DPBLENDCAPS_INVSRCCOLOR              0x00000008L
#define D3DPBLENDCAPS_SRCALPHA                 0x00000010L
#define D3DPBLENDCAPS_INVSRCALPHA              0x00000020L
#define D3DPBLENDCAPS_DESTALPHA                0x00000040L
#define D3DPBLENDCAPS_INVDESTALPHA             0x00000080L
#define D3DPBLENDCAPS_DESTCOLOR                0x00000100L
#define D3DPBLENDCAPS_INVDESTCOLOR             0x00000200L
#define D3DPBLENDCAPS_SRCALPHASAT              0x00000400L
#define D3DPBLENDCAPS_BOTHSRCALPHA             0x00000800L
#define D3DPBLENDCAPS_BOTHINVSRCALPHA          0x00001000L

#define D3DPSHADECAPS_COLORGOURAUDRGB          0x00000008L
#define D3DPSHADECAPS_SPECULARGOURAUDRGB       0x00000200L
#define D3DPSHADECAPS_ALPHAGOURAUDBLEND        0x00004000L
#define D3DPSHADECAPS_FOGGOURAUD               0x00080000L

#define D3DPTEXTURECAPS_PERSPECTIVE            0x00000001L
#define D3DPTEXTURECAPS_POW2                   0x00000002L
#define D3DPTEXTURECAPS_ALPHA                  0x00000004L
#define D3DPTEXTURECAPS_SQUAREONLY             0x00000020L
#define D3DPTEXTURECAPS_TEXREPEATNOTSCALEDBYSIZE 0x00000040L
#define D3DPTEXTURECAPS_ALPHAPALETTE           0x00000080L
#define D3DPTEXTURECAPS_NONPOW2CONDITIONAL     0x00000100L
#define D3DPTEXTURECAPS_PROJECTED              0x00000400L
#define D3DPTEXTURECAPS_CUBEMAP                0x00000800L
#define D3DPTEXTURECAPS_VOLUMEMAP              0x00002000L
#define D3DPTEXTURECAPS_MIPMAP                 0x00004000L
#define D3DPTEXTURECAPS_MIPVOLUMEMAP           0x00008000L
#define D3DPTEXTURECAPS_MIPCUBEMAP             0x00010000L
#define D3DPTEXTURECAPS_CUBEMAP_POW2           0x00020000L
#define D3DPTEXTURECAPS_VOLUMEMAP_POW2         0x00040000L

#define D3DPTFILTERCAPS_MINFPOINT              0x00000100L
#define D3DPTFILTERCAPS_MINFLINEAR             0x00000200L
#define D3DPTFILTERCAPS_MINFANISOTROPIC        0x00000400L
#define D3DPTFILTERCAPS_MIPFPOINT              0x00010000L
#define D3DPTFILTERCAPS_MIPFLINEAR             0x00020000L
#define D3DPTFILTERCAPS_MAGFPOINT              0x01000000L
#define D3DPTFILTERCAPS_MAGFLINEAR             0x02000000L
#define D3DPTFILTERCAPS_MAGFANISOTROPIC        0x04000000L
#define D3DPTFILTERCAPS_MAGFAFLATCUBIC         0x08000000L
#define D3DPTFILTERCAPS_MAGFGAUSSIANCUBIC      0x10000000L

#define D3DPTADDRESSCAPS_WRAP                  0x00000001L
#define D3DPTADDRESSCAPS_MIRROR                0x00000002L
#define D3DPTADDRESSCAPS_CLAMP                 0x00000004L
#define D3DPTADDRESSCAPS_BORDER                0x00000008L
#define D3DPTADDRESSCAPS_INDEPENDENTUV         0x00000010L
#define D3DPTADDRESSCAPS_MIRRORONCE            0x00000020L

#define D3DSTENCILCAPS_KEEP                    0x00000001L
#define D3DSTENCILCAPS_ZERO                    0x00000002L
#define D3DSTENCILCAPS_REPLACE                 0x00000004L
#define D3DSTENCILCAPS_INCRSAT                 0x00000008L
#define D3DSTENCILCAPS_DECRSAT                 0x00000010L
#define D3DSTENCILCAPS_INVERT                  0x00000020L
#define D3DSTENCILCAPS_INCR                    0x00000040L
#define D3DSTENCILCAPS_DECR                    0x00000080L

#define D3DTEXOPCAPS_DISABLE                   0x00000001L
#define D3DTEXOPCAPS_SELECTARG1                0x00000002L
#define D3DTEXOPCAPS_SELECTARG2                0x00000004L
#define D3DTEXOPCAPS_MODULATE                  0x00000008L
#define D3DTEXOPCAPS_MODULATE2X                0x00000010L
#define D3DTEXOPCAPS_MODULATE4X                0x00000020L
#define D3DTEXOPCAPS_ADD                       0x00000040L
#define D3DTEXOPCAPS_ADDSIGNED                 0x00000080L
#define D3DTEXOPCAPS_ADDSIGNED2X               0x00000100L
#define D3DTEXOPCAPS_SUBTRACT                  0x00000200L
#define D3DTEXOPCAPS_ADDSMOOTH                 0x00000400L
#define D3DTEXOPCAPS_BLENDDIFFUSEALPHA         0x00000800L
#define D3DTEXOPCAPS_BLENDTEXTUREALPHA         0x00001000L
#define D3DTEXOPCAPS_BLENDFACTORALPHA          0x00002000L
#define D3DTEXOPCAPS_BLENDTEXTUREALPHAPM       0x00004000L
#define D3DTEXOPCAPS_BLENDCURRENTALPHA         0x00008000L
#define D3DTEXOPCAPS_PREMODULATE               0x00010000L
#define D3DTEXOPCAPS_MODULATEALPHA_ADDCOLOR    0x00020000L
#define D3DTEXOPCAPS_MODULATECOLOR_ADDALPHA    0x00040000L
#define D3DTEXOPCAPS_MODULATEINVALPHA_ADDCOLOR 0x00080000L
#define D3DTEXOPCAPS_MODULATEINVCOLOR_ADDALPHA 0x00100000L
#define D3DTEXOPCAPS_BUMPENVMAP                0x00200000L
#define D3DTEXOPCAPS_BUMPENVMAPLUMINANCE       0x00400000L
#define D3DTEXOPCAPS_DOTPRODUCT3               0x00800000L
#define D3DTEXOPCAPS_MULTIPLYADD               0x01000000L
#define D3DTEXOPCAPS_LERP                      0x02000000L

#define D3DFVFCAPS_TEXCOORDCOUNTMASK           0x0000ffffL
#define D3DFVFCAPS_DONOTSTRIPELEMENTS          0x00080000L
#define D3DFVFCAPS_PSIZE                       0x00100000L

#define D3DVTXPCAPS_TEXGEN                     0x00000001L
#define D3DVTXPCAPS_MATERIALSOURCE7            0x00000002L
#define D3DVTXPCAPS_DIRECTIONALLIGHTS          0x00000008L
#define D3DVTXPCAPS_POSITIONALLIGHTS           0x00000010L
#define D3DVTXPCAPS_LOCALVIEWER                0x00000020L
#define D3DVTXPCAPS_TWEENING                   0x00000040L

#define MAX_DEVICE_IDENTIFIER_STRING 512

typedef struct _D3DADAPTER_IDENTIFIER8 {
    char          Driver[MAX_DEVICE_IDENTIFIER_STRING];
    char          Description[MAX_DEVICE_IDENTIFIER_STRING];
    LARGE_INTEGER DriverVersion;
    DWORD         VendorId;
    DWORD         DeviceId;
    DWORD         SubSysId;
    DWORD         Revision;
    GUID          DeviceIdentifier;
    DWORD         WHQLLevel;
} D3DADAPTER_IDENTIFIER8;

typedef struct _D3DDISPLAYMODE {
    UINT      Width;
    UINT      Height;
    UINT      RefreshRate;
    D3DFORMAT Format;
} D3DDISPLAYMODE;

typedef struct _D3DPRESENT_PARAMETERS_ {
    UINT                BackBufferWidth;
    UINT                BackBufferHeight;
    D3DFORMAT           BackBufferFormat;
    UINT                BackBufferCount;
    D3DMULTISAMPLE_TYPE MultiSampleType;
    D3DSWAPEFFECT       SwapEffect;
    HWND                hDeviceWindow;
    BOOL                Windowed;
    BOOL                EnableAutoDepthStencil;
    D3DFORMAT           AutoDepthStencilFormat;
    DWORD               Flags;
    UINT                FullScreen_RefreshRateInHz;
    UINT                FullScreen_PresentationInterval;
} D3DPRESENT_PARAMETERS;

typedef struct _D3DDEVICE_CREATION_PARAMETERS {
    UINT       AdapterOrdinal;
    D3DDEVTYPE DeviceType;
    HWND       hFocusWindow;
    DWORD      BehaviorFlags;
} D3DDEVICE_CREATION_PARAMETERS;

typedef struct _D3DLOCKED_RECT {
    INT   Pitch;
    void* pBits;
} D3DLOCKED_RECT;

typedef struct _D3DLOCKED_BOX {
    INT   RowPitch;
    INT   SlicePitch;
    void* pBits;
} D3DLOCKED_BOX;

typedef struct _D3DSURFACE_DESC {
    D3DFORMAT           Format;
    D3DRESOURCETYPE     Type;
    DWORD               Usage;
    D3DPOOL             Pool;
    UINT                Size;
    D3DMULTISAMPLE_TYPE MultiSampleType;
    UINT                Width;
    UINT                Height;
} D3DSURFACE_DESC;

typedef struct _D3DVOLUME_DESC {
    D3DFORMAT       Format;
    D3DRESOURCETYPE Type;
    DWORD           Usage;
    D3DPOOL         Pool;
    UINT            Size;
    UINT            Width;
    UINT            Height;
    UINT            Depth;
} D3DVOLUME_DESC;

typedef struct _D3DVERTEXBUFFER_DESC {
    D3DFORMAT       Format;
    D3DRESOURCETYPE Type;
    DWORD           Usage;
    D3DPOOL         Pool;
    UINT            Size;
    DWORD           FVF;
} D3DVERTEXBUFFER_DESC;

typedef struct _D3DINDEXBUFFER_DESC {
    D3DFORMAT       Format;
    D3DRESOURCETYPE Type;
    DWORD           Usage;
    D3DPOOL         Pool;
    UINT            Size;
} D3DINDEXBUFFER_DESC;

typedef struct _D3DCAPS8 {
    D3DDEVTYPE DeviceType;
    UINT       AdapterOrdinal;

    DWORD Caps;
    DWORD Caps2;
    DWORD Caps3;
    DWORD PresentationIntervals;

    DWORD CursorCaps;
    DWORD DevCaps;
    DWORD PrimitiveMiscCaps;
    DWORD RasterCaps;
    DWORD ZCmpCaps;
    DWORD SrcBlendCaps;
    DWORD DestBlendCaps;
    DWORD AlphaCmpCaps;
    DWORD ShadeCaps;
    DWORD TextureCaps;
    DWORD TextureFilterCaps;
    DWORD CubeTextureFilterCaps;
    DWORD VolumeTextureFilterCaps;
    DWORD TextureAddressCaps;
    DWORD VolumeTextureAddressCaps;
    DWORD LineCaps;

    DWORD MaxTextureWidth;
    DWORD MaxTextureHeight;
    DWORD MaxVolumeExtent;
    DWORD MaxTextureRepeat;
    DWORD MaxTextureAspectRatio;
    DWORD MaxAnisotropy;
    float MaxVertexW;

    float GuardBandLeft;
    float GuardBandTop;
    float GuardBandRight;
    float GuardBandBottom;

    float ExtentsAdjust;
    DWORD StencilCaps;
    DWORD FVFCaps;
    DWORD TextureOpCaps;
    DWORD MaxTextureBlendStages;
    DWORD MaxSimultaneousTextures;

    DWORD VertexProcessingCaps;
    DWORD MaxActiveLights;
    DWORD MaxUserClipPlanes;
    DWORD MaxVertexBlendMatrices;
    DWORD MaxVertexBlendMatrixIndex;

    float MaxPointSize;
    DWORD MaxPrimitiveCount;
    DWORD MaxVertexIndex;
    DWORD MaxStreams;
    DWORD MaxStreamStride;

    DWORD VertexShaderVersion;
    DWORD MaxVertexShaderConst;

    DWORD PixelShaderVersion;
    float MaxPixelShaderValue;
} D3DCAPS8;

// =============================================================================
// D3DX8 Constants & Structures
// =============================================================================

#define D3DX_PI           3.14159265358979323846f
#define D3DX_1BYPI        0.31830988618379067154f
#define D3DX_DEFAULT      ((UINT)-1)
#define D3DX_DEFAULT_FLOAT 3.402823466e+38F

#define D3DX_FILTER_NONE             (1u << 0)
#define D3DX_FILTER_POINT            (2u << 0)
#define D3DX_FILTER_LINEAR           (3u << 0)
#define D3DX_FILTER_TRIANGLE         (4u << 0)
#define D3DX_FILTER_BOX              (5u << 0)
#define D3DX_FILTER_MIRROR_U         (1u << 16)
#define D3DX_FILTER_MIRROR_V         (2u << 16)
#define D3DX_FILTER_MIRROR_W         (4u << 16)
#define D3DX_FILTER_MIRROR           (7u << 16)
#define D3DX_FILTER_DITHER           (8u << 16)

#define D3DXASM_DEBUG                (1u << 0)
#define D3DXASM_SKIPVALIDATION       (1u << 1)

typedef enum _D3DXIMAGE_FILEFORMAT {
    D3DXIFF_BMP         = 0,
    D3DXIFF_JPG         = 1,
    D3DXIFF_TGA         = 2,
    D3DXIFF_PNG         = 3,
    D3DXIFF_DDS         = 4,
    D3DXIFF_PPM         = 5,
    D3DXIFF_DIB         = 6,
    D3DXIFF_FORCE_DWORD = 0x7fffffff
} D3DXIMAGE_FILEFORMAT;

typedef struct _D3DXIMAGE_INFO {
    UINT                 Width;
    UINT                 Height;
    UINT                 Depth;
    UINT                 MipLevels;
    D3DFORMAT            Format;
    D3DRESOURCETYPE      ResourceType;
    D3DXIMAGE_FILEFORMAT ImageFileFormat;
} D3DXIMAGE_INFO;

#ifdef __cplusplus

// =============================================================================
// D3DX8 Math Types (D3DXVECTOR3, D3DXVECTOR4, D3DXMATRIX, D3DXCOLOR)
// =============================================================================

struct D3DXVECTOR3 : public D3DVECTOR {
    D3DXVECTOR3() = default;
    D3DXVECTOR3(const float* pf) { x = pf[0]; y = pf[1]; z = pf[2]; }
    D3DXVECTOR3(const D3DVECTOR& v) { x = v.x; y = v.y; z = v.z; }
    D3DXVECTOR3(float fx, float fy, float fz) { x = fx; y = fy; z = fz; }

    operator float*() { return &x; }
    operator const float*() const { return &x; }

    D3DXVECTOR3& operator+=(const D3DXVECTOR3& v) { x += v.x; y += v.y; z += v.z; return *this; }
    D3DXVECTOR3& operator-=(const D3DXVECTOR3& v) { x -= v.x; y -= v.y; z -= v.z; return *this; }
    D3DXVECTOR3& operator*=(float f) { x *= f; y *= f; z *= f; return *this; }
    D3DXVECTOR3& operator/=(float f) { float inv = 1.0f / f; x *= inv; y *= inv; z *= inv; return *this; }

    D3DXVECTOR3 operator+() const { return *this; }
    D3DXVECTOR3 operator-() const { return D3DXVECTOR3(-x, -y, -z); }
    D3DXVECTOR3 operator+(const D3DXVECTOR3& v) const { return D3DXVECTOR3(x + v.x, y + v.y, z + v.z); }
    D3DXVECTOR3 operator-(const D3DXVECTOR3& v) const { return D3DXVECTOR3(x - v.x, y - v.y, z - v.z); }
    D3DXVECTOR3 operator*(float f) const { return D3DXVECTOR3(x * f, y * f, z * f); }
    D3DXVECTOR3 operator/(float f) const { float inv = 1.0f / f; return D3DXVECTOR3(x * inv, y * inv, z * inv); }
    bool operator==(const D3DXVECTOR3& v) const { return x == v.x && y == v.y && z == v.z; }
    bool operator!=(const D3DXVECTOR3& v) const { return !(*this == v); }
};

struct D3DXVECTOR4 {
    float x, y, z, w;

    D3DXVECTOR4() = default;
    D3DXVECTOR4(const float* pf) : x(pf[0]), y(pf[1]), z(pf[2]), w(pf[3]) {}
    D3DXVECTOR4(const D3DVECTOR& v, float fw) : x(v.x), y(v.y), z(v.z), w(fw) {}
    D3DXVECTOR4(float fx, float fy, float fz, float fw) : x(fx), y(fy), z(fz), w(fw) {}

    operator float*() { return &x; }
    operator const float*() const { return &x; }

    D3DXVECTOR4& operator+=(const D3DXVECTOR4& v) { x += v.x; y += v.y; z += v.z; w += v.w; return *this; }
    D3DXVECTOR4& operator-=(const D3DXVECTOR4& v) { x -= v.x; y -= v.y; z -= v.z; w -= v.w; return *this; }
    D3DXVECTOR4& operator*=(float f) { x *= f; y *= f; z *= f; w *= f; return *this; }
    D3DXVECTOR4 operator+(const D3DXVECTOR4& v) const { return D3DXVECTOR4(x + v.x, y + v.y, z + v.z, w + v.w); }
    D3DXVECTOR4 operator-(const D3DXVECTOR4& v) const { return D3DXVECTOR4(x - v.x, y - v.y, z - v.z, w - v.w); }
    D3DXVECTOR4 operator*(float f) const { return D3DXVECTOR4(x * f, y * f, z * f, w * f); }
};

struct D3DXCOLOR {
    float r, g, b, a;

    D3DXCOLOR() = default;
    D3DXCOLOR(DWORD argb)
        : r(((argb >> 16) & 0xffu) / 255.0f),
          g(((argb >> 8) & 0xffu) / 255.0f),
          b((argb & 0xffu) / 255.0f),
          a(((argb >> 24) & 0xffu) / 255.0f) {}
    D3DXCOLOR(const float* pf) : r(pf[0]), g(pf[1]), b(pf[2]), a(pf[3]) {}
    D3DXCOLOR(const D3DCOLORVALUE& c) : r(c.r), g(c.g), b(c.b), a(c.a) {}
    D3DXCOLOR(float fr, float fg, float fb, float fa) : r(fr), g(fg), b(fb), a(fa) {}

    operator DWORD() const { return D3DCOLOR_COLORVALUE(r, g, b, a); }
    operator float*() { return &r; }
    operator const float*() const { return &r; }
    operator D3DCOLORVALUE*() { return reinterpret_cast<D3DCOLORVALUE*>(this); }
    operator const D3DCOLORVALUE*() const { return reinterpret_cast<const D3DCOLORVALUE*>(this); }
};

struct D3DXMATRIX;
D3DXMATRIX* WINAPI D3DXMatrixMultiply(D3DXMATRIX* pOut, CONST D3DXMATRIX* pM1, CONST D3DXMATRIX* pM2);

struct D3DXMATRIX : public D3DMATRIX {
    D3DXMATRIX() = default;
    D3DXMATRIX(const float* pf) { memcpy(&_11, pf, sizeof(D3DMATRIX)); }
    D3DXMATRIX(const D3DMATRIX& mat) { memcpy(&_11, &mat._11, sizeof(D3DMATRIX)); }
    D3DXMATRIX(float f11, float f12, float f13, float f14,
               float f21, float f22, float f23, float f24,
               float f31, float f32, float f33, float f34,
               float f41, float f42, float f43, float f44) {
        _11 = f11; _12 = f12; _13 = f13; _14 = f14;
        _21 = f21; _22 = f22; _23 = f23; _24 = f24;
        _31 = f31; _32 = f32; _33 = f33; _34 = f34;
        _41 = f41; _42 = f42; _43 = f43; _44 = f44;
    }

    float& operator()(UINT row, UINT col) { return m[row][col]; }
    float  operator()(UINT row, UINT col) const { return m[row][col]; }

    operator float*() { return &_11; }
    operator const float*() const { return &_11; }

    D3DXMATRIX operator*(const D3DXMATRIX& mat) const {
        D3DXMATRIX out;
        D3DXMatrixMultiply(&out, this, &mat);
        return out;
    }
    D3DXMATRIX& operator*=(const D3DXMATRIX& mat) {
        D3DXMatrixMultiply(this, this, &mat);
        return *this;
    }
};

// =============================================================================
// COM-Style Reference-Counted Interfaces
// =============================================================================

#ifndef CNC_IUNKNOWN_DEFINED
#define CNC_IUNKNOWN_DEFINED
struct IUnknown {
    virtual ~IUnknown() = default;
    STDMETHOD(QueryInterface)(REFIID riid, void** ppvObj) PURE;
    STDMETHOD_(ULONG, AddRef)() PURE;
    STDMETHOD_(ULONG, Release)() PURE;
};
#endif

struct IDirect3D8;
struct IDirect3DDevice8;
struct IDirect3DSwapChain8;
struct IDirect3DResource8;
struct IDirect3DBaseTexture8;
struct IDirect3DTexture8;
struct IDirect3DVolumeTexture8;
struct IDirect3DCubeTexture8;
struct IDirect3DVertexBuffer8;
struct IDirect3DIndexBuffer8;
struct IDirect3DSurface8;
struct IDirect3DVolume8;
struct ID3DXBuffer;
struct ID3DXFont;

typedef IDirect3D8*              LPDIRECT3D8;
typedef IDirect3DDevice8*        LPDIRECT3DDEVICE8;
typedef IDirect3DSwapChain8*     LPDIRECT3DSWAPCHAIN8;
typedef IDirect3DResource8*      LPDIRECT3DRESOURCE8;
typedef IDirect3DBaseTexture8*   LPDIRECT3DBASETEXTURE8;
typedef IDirect3DTexture8*       LPDIRECT3DTEXTURE8;
typedef IDirect3DVolumeTexture8* LPDIRECT3DVOLUMETEXTURE8;
typedef IDirect3DCubeTexture8*   LPDIRECT3DCUBETEXTURE8;
typedef IDirect3DVertexBuffer8*  LPDIRECT3DVERTEXBUFFER8;
typedef IDirect3DIndexBuffer8*   LPDIRECT3DINDEXBUFFER8;
typedef IDirect3DSurface8*       LPDIRECT3DSURFACE8;
typedef IDirect3DVolume8*        LPDIRECT3DVOLUME8;
typedef ID3DXBuffer*             LPD3DXBUFFER;
typedef ID3DXFont*               LPD3DXFONT;

struct ID3DXBuffer : public IUnknown {
    STDMETHOD_(LPVOID, GetBufferPointer)() PURE;
    STDMETHOD_(DWORD, GetBufferSize)() PURE;
};

struct ID3DXFont : public IUnknown {
    STDMETHOD(GetDevice)(IDirect3DDevice8** ppDevice) PURE;
    STDMETHOD(GetLogFont)(LOGFONTA* pLogFont) PURE;
    STDMETHOD(Begin)() PURE;
    STDMETHOD_(INT, DrawTextA)(LPCSTR pString, INT Count, RECT* pRect, DWORD Format, D3DCOLOR Color) PURE;
    STDMETHOD_(INT, DrawTextW)(LPCWSTR pString, INT Count, RECT* pRect, DWORD Format, D3DCOLOR Color) PURE;
    STDMETHOD(End)() PURE;
    STDMETHOD(OnLostDevice)() PURE;
    STDMETHOD(OnResetDevice)() PURE;
};

struct IDirect3DResource8 : public IUnknown {
    STDMETHOD(GetDevice)(IDirect3DDevice8** ppDevice) PURE;
    STDMETHOD(SetPrivateData)(REFIID refguid, CONST void* pData, DWORD SizeOfData, DWORD Flags) PURE;
    STDMETHOD(GetPrivateData)(REFIID refguid, void* pData, DWORD* pSizeOfData) PURE;
    STDMETHOD(FreePrivateData)(REFIID refguid) PURE;
    STDMETHOD_(DWORD, SetPriority)(DWORD PriorityNew) PURE;
    STDMETHOD_(DWORD, GetPriority)() PURE;
    STDMETHOD_(void, PreLoad)() PURE;
    STDMETHOD_(D3DRESOURCETYPE, GetType)() PURE;
};

struct IDirect3DBaseTexture8 : public IDirect3DResource8 {
    STDMETHOD_(DWORD, SetLOD)(DWORD LODNew) PURE;
    STDMETHOD_(DWORD, GetLOD)() PURE;
    STDMETHOD_(DWORD, GetLevelCount)() PURE;
};

struct IDirect3DSurface8 : public IUnknown {
    STDMETHOD(GetDevice)(IDirect3DDevice8** ppDevice) PURE;
    STDMETHOD(SetPrivateData)(REFIID refguid, CONST void* pData, DWORD SizeOfData, DWORD Flags) PURE;
    STDMETHOD(GetPrivateData)(REFIID refguid, void* pData, DWORD* pSizeOfData) PURE;
    STDMETHOD(FreePrivateData)(REFIID refguid) PURE;
    STDMETHOD(GetContainer)(REFIID riid, void** ppContainer) PURE;
    STDMETHOD(GetDesc)(D3DSURFACE_DESC* pDesc) PURE;
    STDMETHOD(LockRect)(D3DLOCKED_RECT* pLockedRect, CONST RECT* pRect, DWORD Flags) PURE;
    STDMETHOD(UnlockRect)() PURE;
};

struct IDirect3DVolume8 : public IUnknown {
    STDMETHOD(GetDevice)(IDirect3DDevice8** ppDevice) PURE;
    STDMETHOD(SetPrivateData)(REFIID refguid, CONST void* pData, DWORD SizeOfData, DWORD Flags) PURE;
    STDMETHOD(GetPrivateData)(REFIID refguid, void* pData, DWORD* pSizeOfData) PURE;
    STDMETHOD(FreePrivateData)(REFIID refguid) PURE;
    STDMETHOD(GetContainer)(REFIID riid, void** ppContainer) PURE;
    STDMETHOD(GetDesc)(D3DVOLUME_DESC* pDesc) PURE;
    STDMETHOD(LockBox)(D3DLOCKED_BOX* pLockedVolume, CONST D3DBOX* pBox, DWORD Flags) PURE;
    STDMETHOD(UnlockBox)() PURE;
};

struct IDirect3DTexture8 : public IDirect3DBaseTexture8 {
    STDMETHOD(GetLevelDesc)(UINT Level, D3DSURFACE_DESC* pDesc) PURE;
    STDMETHOD(GetSurfaceLevel)(UINT Level, IDirect3DSurface8** ppSurfaceLevel) PURE;
    STDMETHOD(LockRect)(UINT Level, D3DLOCKED_RECT* pLockedRect, CONST RECT* pRect, DWORD Flags) PURE;
    STDMETHOD(UnlockRect)(UINT Level) PURE;
    STDMETHOD(AddDirtyRect)(CONST RECT* pDirtyRect) PURE;
};

struct IDirect3DCubeTexture8 : public IDirect3DBaseTexture8 {
    STDMETHOD(GetLevelDesc)(UINT Level, D3DSURFACE_DESC* pDesc) PURE;
    STDMETHOD(GetCubeMapSurface)(D3DCUBEMAP_FACES FaceType, UINT Level, IDirect3DSurface8** ppCubeMapSurface) PURE;
    STDMETHOD(LockRect)(D3DCUBEMAP_FACES FaceType, UINT Level, D3DLOCKED_RECT* pLockedRect, CONST RECT* pRect, DWORD Flags) PURE;
    STDMETHOD(UnlockRect)(D3DCUBEMAP_FACES FaceType, UINT Level) PURE;
    STDMETHOD(AddDirtyRect)(D3DCUBEMAP_FACES FaceType, CONST RECT* pDirtyRect) PURE;
};

struct IDirect3DVolumeTexture8 : public IDirect3DBaseTexture8 {
    STDMETHOD(GetLevelDesc)(UINT Level, D3DVOLUME_DESC* pDesc) PURE;
    STDMETHOD(GetVolumeLevel)(UINT Level, IDirect3DVolume8** ppVolumeLevel) PURE;
    STDMETHOD(LockBox)(UINT Level, D3DLOCKED_BOX* pLockedVolume, CONST D3DBOX* pBox, DWORD Flags) PURE;
    STDMETHOD(UnlockBox)(UINT Level) PURE;
    STDMETHOD(AddDirtyBox)(CONST D3DBOX* pDirtyBox) PURE;
};

struct IDirect3DVertexBuffer8 : public IDirect3DResource8 {
    STDMETHOD(Lock)(UINT OffsetToLock, UINT SizeToLock, BYTE** ppbData, DWORD Flags) PURE;
    STDMETHOD(Unlock)() PURE;
    STDMETHOD(GetDesc)(D3DVERTEXBUFFER_DESC* pDesc) PURE;
};

struct IDirect3DIndexBuffer8 : public IDirect3DResource8 {
    STDMETHOD(Lock)(UINT OffsetToLock, UINT SizeToLock, BYTE** ppbData, DWORD Flags) PURE;
    STDMETHOD(Unlock)() PURE;
    STDMETHOD(GetDesc)(D3DINDEXBUFFER_DESC* pDesc) PURE;
};

struct IDirect3DSwapChain8 : public IUnknown {
    STDMETHOD(Present)(CONST RECT* pSourceRect, CONST RECT* pDestRect, HWND hDestWindowOverride, CONST RGNDATA* pDirtyRegion) PURE;
    STDMETHOD(GetBackBuffer)(UINT BackBuffer, D3DBACKBUFFER_TYPE Type, IDirect3DSurface8** ppBackBuffer) PURE;
};

struct IDirect3DDevice8 : public IUnknown {
    STDMETHOD(TestCooperativeLevel)() PURE;
    STDMETHOD_(UINT, GetAvailableTextureMem)() PURE;
    STDMETHOD(ResourceManagerDiscardBytes)(DWORD Bytes) PURE;
    STDMETHOD(GetDirect3D)(IDirect3D8** ppD3D8) PURE;
    STDMETHOD(GetDeviceCaps)(D3DCAPS8* pCaps) PURE;
    STDMETHOD(GetDisplayMode)(D3DDISPLAYMODE* pMode) PURE;
    STDMETHOD(GetCreationParameters)(D3DDEVICE_CREATION_PARAMETERS* pParameters) PURE;
    STDMETHOD(SetCursorProperties)(UINT XHotSpot, UINT YHotSpot, IDirect3DSurface8* pCursorBitmap) PURE;
    STDMETHOD_(void, SetCursorPosition)(INT X, INT Y, DWORD Flags) PURE;
    STDMETHOD_(BOOL, ShowCursor)(BOOL bShow) PURE;
    STDMETHOD(CreateAdditionalSwapChain)(D3DPRESENT_PARAMETERS* pPresentationParameters, IDirect3DSwapChain8** pSwapChain) PURE;
    STDMETHOD(Reset)(D3DPRESENT_PARAMETERS* pPresentationParameters) PURE;
    STDMETHOD(Present)(CONST RECT* pSourceRect, CONST RECT* pDestRect, HWND hDestWindowOverride, CONST RGNDATA* pDirtyRegion) PURE;
    STDMETHOD(GetBackBuffer)(UINT BackBuffer, D3DBACKBUFFER_TYPE Type, IDirect3DSurface8** ppBackBuffer) PURE;
    STDMETHOD(GetRasterStatus)(D3DRASTER_STATUS* pRasterStatus) PURE;
    STDMETHOD_(void, SetGammaRamp)(DWORD Flags, CONST D3DGAMMARAMP* pRamp) PURE;
    STDMETHOD_(void, GetGammaRamp)(D3DGAMMARAMP* pRamp) PURE;
    STDMETHOD(CreateTexture)(UINT Width, UINT Height, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DTexture8** ppTexture) PURE;
    STDMETHOD(CreateVolumeTexture)(UINT Width, UINT Height, UINT Depth, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DVolumeTexture8** ppVolumeTexture) PURE;
    STDMETHOD(CreateCubeTexture)(UINT EdgeLength, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DCubeTexture8** ppCubeTexture) PURE;
    STDMETHOD(CreateVertexBuffer)(UINT Length, DWORD Usage, DWORD FVF, D3DPOOL Pool, IDirect3DVertexBuffer8** ppVertexBuffer) PURE;
    STDMETHOD(CreateIndexBuffer)(UINT Length, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DIndexBuffer8** ppIndexBuffer) PURE;
    STDMETHOD(CreateRenderTarget)(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE MultiSample, BOOL Lockable, IDirect3DSurface8** ppSurface) PURE;
    STDMETHOD(CreateDepthStencilSurface)(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE MultiSample, IDirect3DSurface8** ppSurface) PURE;
    STDMETHOD(CreateImageSurface)(UINT Width, UINT Height, D3DFORMAT Format, IDirect3DSurface8** ppSurface) PURE;
    STDMETHOD(CopyRects)(IDirect3DSurface8* pSourceSurface, CONST RECT* pSourceRectsArray, UINT cRects, IDirect3DSurface8* pDestinationSurface, CONST POINT* pDestPointsArray) PURE;
    STDMETHOD(UpdateTexture)(IDirect3DBaseTexture8* pSourceTexture, IDirect3DBaseTexture8* pDestinationTexture) PURE;
    STDMETHOD(GetFrontBuffer)(IDirect3DSurface8* pDestSurface) PURE;
    STDMETHOD(SetRenderTarget)(IDirect3DSurface8* pRenderTarget, IDirect3DSurface8* pNewZStencil) PURE;
    STDMETHOD(GetRenderTarget)(IDirect3DSurface8** ppRenderTarget) PURE;
    STDMETHOD(GetDepthStencilSurface)(IDirect3DSurface8** ppZStencilSurface) PURE;
    STDMETHOD(BeginScene)() PURE;
    STDMETHOD(EndScene)() PURE;
    STDMETHOD(Clear)(DWORD Count, CONST D3DRECT* pRects, DWORD Flags, D3DCOLOR Color, float Z, DWORD Stencil) PURE;
    STDMETHOD(SetTransform)(D3DTRANSFORMSTATETYPE State, CONST D3DMATRIX* pMatrix) PURE;
    STDMETHOD(GetTransform)(D3DTRANSFORMSTATETYPE State, D3DMATRIX* pMatrix) PURE;
    STDMETHOD(MultiplyTransform)(D3DTRANSFORMSTATETYPE State, CONST D3DMATRIX* pMatrix) PURE;
    STDMETHOD(SetViewport)(CONST D3DVIEWPORT8* pViewport) PURE;
    STDMETHOD(GetViewport)(D3DVIEWPORT8* pViewport) PURE;
    STDMETHOD(SetMaterial)(CONST D3DMATERIAL8* pMaterial) PURE;
    STDMETHOD(GetMaterial)(D3DMATERIAL8* pMaterial) PURE;
    STDMETHOD(SetLight)(DWORD Index, CONST D3DLIGHT8* pLight) PURE;
    STDMETHOD(GetLight)(DWORD Index, D3DLIGHT8* pLight) PURE;
    STDMETHOD(LightEnable)(DWORD Index, BOOL Enable) PURE;
    STDMETHOD(GetLightEnable)(DWORD Index, BOOL* pEnable) PURE;
    STDMETHOD(SetClipPlane)(DWORD Index, CONST float* pPlane) PURE;
    STDMETHOD(GetClipPlane)(DWORD Index, float* pPlane) PURE;
    STDMETHOD(SetRenderState)(D3DRENDERSTATETYPE State, DWORD Value) PURE;
    STDMETHOD(GetRenderState)(D3DRENDERSTATETYPE State, DWORD* pValue) PURE;
    STDMETHOD(BeginStateBlock)() PURE;
    STDMETHOD(EndStateBlock)(DWORD* pToken) PURE;
    STDMETHOD(ApplyStateBlock)(DWORD Token) PURE;
    STDMETHOD(CaptureStateBlock)(DWORD Token) PURE;
    STDMETHOD(DeleteStateBlock)(DWORD Token) PURE;
    STDMETHOD(CreateStateBlock)(D3DSTATEBLOCKTYPE Type, DWORD* pToken) PURE;
    STDMETHOD(SetClipStatus)(CONST D3DCLIPSTATUS8* pClipStatus) PURE;
    STDMETHOD(GetClipStatus)(D3DCLIPSTATUS8* pClipStatus) PURE;
    STDMETHOD(GetTexture)(DWORD Stage, IDirect3DBaseTexture8** ppTexture) PURE;
    STDMETHOD(SetTexture)(DWORD Stage, IDirect3DBaseTexture8* pTexture) PURE;
    STDMETHOD(GetTextureStageState)(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD* pValue) PURE;
    STDMETHOD(SetTextureStageState)(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD Value) PURE;
    STDMETHOD(ValidateDevice)(DWORD* pNumPasses) PURE;
    STDMETHOD(GetInfo)(DWORD DevInfoID, void* pDevInfoStruct, DWORD DevInfoStructSize) PURE;
    STDMETHOD(SetPaletteEntries)(UINT PaletteNumber, CONST PALETTEENTRY* pEntries) PURE;
    STDMETHOD(GetPaletteEntries)(UINT PaletteNumber, PALETTEENTRY* pEntries) PURE;
    STDMETHOD(SetCurrentTexturePalette)(UINT PaletteNumber) PURE;
    STDMETHOD(GetCurrentTexturePalette)(UINT* PaletteNumber) PURE;
    STDMETHOD(DrawPrimitive)(D3DPRIMITIVETYPE PrimitiveType, UINT StartVertex, UINT PrimitiveCount) PURE;
    STDMETHOD(DrawIndexedPrimitive)(D3DPRIMITIVETYPE Type, UINT minIndex, UINT NumVertices, UINT startIndex, UINT primCount) PURE;
    STDMETHOD(DrawPrimitiveUP)(D3DPRIMITIVETYPE PrimitiveType, UINT PrimitiveCount, CONST void* pVertexStreamZeroData, UINT VertexStreamZeroStride) PURE;
    STDMETHOD(DrawIndexedPrimitiveUP)(D3DPRIMITIVETYPE PrimitiveType, UINT MinVertexIndex, UINT NumVertexIndices, UINT PrimitiveCount, CONST void* pIndexData, D3DFORMAT IndexDataFormat, CONST void* pVertexStreamZeroData, UINT VertexStreamZeroStride) PURE;
    STDMETHOD(ProcessVertices)(UINT SrcStartIndex, UINT DestIndex, UINT VertexCount, IDirect3DVertexBuffer8* pDestBuffer, DWORD Flags) PURE;
    STDMETHOD(CreateVertexShader)(CONST DWORD* pDeclaration, CONST DWORD* pFunction, DWORD* pHandle, DWORD Usage) PURE;
    STDMETHOD(SetVertexShader)(DWORD Handle) PURE;
    STDMETHOD(GetVertexShader)(DWORD* pHandle) PURE;
    STDMETHOD(DeleteVertexShader)(DWORD Handle) PURE;
    STDMETHOD(SetVertexShaderConstant)(DWORD Register, CONST void* pConstantData, DWORD ConstantCount) PURE;
    STDMETHOD(GetVertexShaderConstant)(DWORD Register, void* pConstantData, DWORD ConstantCount) PURE;
    STDMETHOD(GetVertexShaderDeclaration)(DWORD Handle, void* pData, DWORD* pSizeOfData) PURE;
    STDMETHOD(GetVertexShaderFunction)(DWORD Handle, void* pData, DWORD* pSizeOfData) PURE;
    STDMETHOD(SetStreamSource)(UINT StreamNumber, IDirect3DVertexBuffer8* pStreamData, UINT Stride) PURE;
    STDMETHOD(GetStreamSource)(UINT StreamNumber, IDirect3DVertexBuffer8** ppStreamData, UINT* pStride) PURE;
    STDMETHOD(SetIndices)(IDirect3DIndexBuffer8* pIndexData, UINT BaseVertexIndex) PURE;
    STDMETHOD(GetIndices)(IDirect3DIndexBuffer8** ppIndexData, UINT* pBaseVertexIndex) PURE;
    STDMETHOD(CreatePixelShader)(CONST DWORD* pFunction, DWORD* pHandle) PURE;
    STDMETHOD(SetPixelShader)(DWORD Handle) PURE;
    STDMETHOD(GetPixelShader)(DWORD* pHandle) PURE;
    STDMETHOD(DeletePixelShader)(DWORD Handle) PURE;
    STDMETHOD(SetPixelShaderConstant)(DWORD Register, CONST void* pConstantData, DWORD ConstantCount) PURE;
    STDMETHOD(GetPixelShaderConstant)(DWORD Register, void* pConstantData, DWORD ConstantCount) PURE;
    STDMETHOD(GetPixelShaderFunction)(DWORD Handle, void* pData, DWORD* pSizeOfData) PURE;
    STDMETHOD(DrawRectPatch)(UINT Handle, CONST float* pNumSegs, CONST void* pRectPatchInfo) PURE;
    STDMETHOD(DrawTriPatch)(UINT Handle, CONST float* pNumSegs, CONST void* pTriPatchInfo) PURE;
    STDMETHOD(DeletePatch)(UINT Handle) PURE;
};

struct IDirect3D8 : public IUnknown {
    STDMETHOD(RegisterSoftwareDevice)(void* pInitializeFunction) PURE;
    STDMETHOD_(UINT, GetAdapterCount)() PURE;
    STDMETHOD(GetAdapterIdentifier)(UINT Adapter, DWORD Flags, D3DADAPTER_IDENTIFIER8* pIdentifier) PURE;
    STDMETHOD_(UINT, GetAdapterModeCount)(UINT Adapter) PURE;
    STDMETHOD(EnumAdapterModes)(UINT Adapter, UINT Mode, D3DDISPLAYMODE* pMode) PURE;
    STDMETHOD(GetAdapterDisplayMode)(UINT Adapter, D3DDISPLAYMODE* pMode) PURE;
    STDMETHOD(CheckDeviceType)(UINT Adapter, D3DDEVTYPE CheckType, D3DFORMAT DisplayFormat, D3DFORMAT BackBufferFormat, BOOL Windowed) PURE;
    STDMETHOD(CheckDeviceFormat)(UINT Adapter, D3DDEVTYPE DeviceType, D3DFORMAT AdapterFormat, DWORD Usage, D3DRESOURCETYPE RType, D3DFORMAT CheckFormat) PURE;
    STDMETHOD(CheckDeviceMultiSampleType)(UINT Adapter, D3DDEVTYPE DeviceType, D3DFORMAT SurfaceFormat, BOOL Windowed, D3DMULTISAMPLE_TYPE MultiSampleType) PURE;
    STDMETHOD(CheckDepthStencilMatch)(UINT Adapter, D3DDEVTYPE DeviceType, D3DFORMAT AdapterFormat, D3DFORMAT RenderTargetFormat, D3DFORMAT DepthStencilFormat) PURE;
    STDMETHOD(GetDeviceCaps)(UINT Adapter, D3DDEVTYPE DeviceType, D3DCAPS8* pCaps) PURE;
    STDMETHOD_(HANDLE, GetAdapterMonitor)(UINT Adapter) PURE;
    STDMETHOD(CreateDevice)(UINT Adapter, D3DDEVTYPE DeviceType, HWND hFocusWindow, DWORD BehaviorFlags, D3DPRESENT_PARAMETERS* pPresentationParameters, IDirect3DDevice8** ppReturnedDeviceInterface) PURE;
};

// =============================================================================
// Direct3D 8 Entry Point & D3DX8 Helper Functions
// =============================================================================

extern "C" {
IDirect3D8* WINAPI Direct3DCreate8(UINT SDKVersion);
}

// D3DX8 Math Functions
D3DXMATRIX* WINAPI D3DXMatrixIdentity(D3DXMATRIX* pOut);
D3DXMATRIX* WINAPI D3DXMatrixMultiply(D3DXMATRIX* pOut, CONST D3DXMATRIX* pM1, CONST D3DXMATRIX* pM2);
D3DXMATRIX* WINAPI D3DXMatrixInverse(D3DXMATRIX* pOut, float* pDeterminant, CONST D3DXMATRIX* pM);
D3DXMATRIX* WINAPI D3DXMatrixTranspose(D3DXMATRIX* pOut, CONST D3DXMATRIX* pM);
D3DXMATRIX* WINAPI D3DXMatrixTranslation(D3DXMATRIX* pOut, float x, float y, float z);
D3DXMATRIX* WINAPI D3DXMatrixScaling(D3DXMATRIX* pOut, float sx, float sy, float sz);
D3DXMATRIX* WINAPI D3DXMatrixRotationX(D3DXMATRIX* pOut, float Angle);
D3DXMATRIX* WINAPI D3DXMatrixRotationY(D3DXMATRIX* pOut, float Angle);
D3DXMATRIX* WINAPI D3DXMatrixRotationZ(D3DXMATRIX* pOut, float Angle);
D3DXMATRIX* WINAPI D3DXMatrixLookAtLH(D3DXMATRIX* pOut, CONST D3DXVECTOR3* pEye, CONST D3DXVECTOR3* pAt, CONST D3DXVECTOR3* pUp);
D3DXMATRIX* WINAPI D3DXMatrixPerspectiveFovLH(D3DXMATRIX* pOut, float fovy, float Aspect, float zn, float zf);
D3DXMATRIX* WINAPI D3DXMatrixOrthoLH(D3DXMATRIX* pOut, float w, float h, float zn, float zf);
D3DXVECTOR4* WINAPI D3DXVec3Transform(D3DXVECTOR4* pOut, CONST D3DXVECTOR3* pV, CONST D3DXMATRIX* pM);
D3DXVECTOR3* WINAPI D3DXVec3TransformCoord(D3DXVECTOR3* pOut, CONST D3DXVECTOR3* pV, CONST D3DXMATRIX* pM);
D3DXVECTOR3* WINAPI D3DXVec3TransformNormal(D3DXVECTOR3* pOut, CONST D3DXVECTOR3* pV, CONST D3DXMATRIX* pM);
D3DXVECTOR3* WINAPI D3DXVec3Normalize(D3DXVECTOR3* pOut, CONST D3DXVECTOR3* pV);
float WINAPI D3DXVec3Dot(CONST D3DXVECTOR3* pV1, CONST D3DXVECTOR3* pV2);
D3DXVECTOR3* WINAPI D3DXVec3Cross(D3DXVECTOR3* pOut, CONST D3DXVECTOR3* pV1, CONST D3DXVECTOR3* pV2);
float WINAPI D3DXVec3Length(CONST D3DXVECTOR3* pV);

// D3DX8 Core / Vertex / Error Functions
UINT WINAPI D3DXGetFVFVertexSize(DWORD FVF);
HRESULT WINAPI D3DXGetErrorStringA(HRESULT hr, LPSTR pBuffer, UINT BufferLen);
#define D3DXGetErrorString D3DXGetErrorStringA

// D3DX8 Texture & Surface Functions
HRESULT WINAPI D3DXCreateTexture(
    LPDIRECT3DDEVICE8 pDevice,
    UINT Width,
    UINT Height,
    UINT MipLevels,
    DWORD Usage,
    D3DFORMAT Format,
    D3DPOOL Pool,
    LPDIRECT3DTEXTURE8* ppTexture);

HRESULT WINAPI D3DXCreateCubeTexture(
    LPDIRECT3DDEVICE8 pDevice,
    UINT Size,
    UINT MipLevels,
    DWORD Usage,
    D3DFORMAT Format,
    D3DPOOL Pool,
    LPDIRECT3DCUBETEXTURE8* ppCubeTexture);

HRESULT WINAPI D3DXCreateVolumeTexture(
    LPDIRECT3DDEVICE8 pDevice,
    UINT Width,
    UINT Height,
    UINT Depth,
    UINT MipLevels,
    DWORD Usage,
    D3DFORMAT Format,
    D3DPOOL Pool,
    LPDIRECT3DVOLUMETEXTURE8* ppVolumeTexture);

HRESULT WINAPI D3DXCreateTextureFromFileExA(
    LPDIRECT3DDEVICE8 pDevice,
    LPCSTR pSrcFile,
    UINT Width,
    UINT Height,
    UINT MipLevels,
    DWORD Usage,
    D3DFORMAT Format,
    D3DPOOL Pool,
    DWORD Filter,
    DWORD MipFilter,
    D3DCOLOR ColorKey,
    D3DXIMAGE_INFO* pSrcInfo,
    PALETTEENTRY* pPalette,
    LPDIRECT3DTEXTURE8* ppTexture);
#define D3DXCreateTextureFromFileEx D3DXCreateTextureFromFileExA

HRESULT WINAPI D3DXCreateSurfaceFromFileA(
    LPDIRECT3DDEVICE8 pDevice,
    LPCSTR pSrcFile,
    D3DFORMAT Format,
    LPDIRECT3DSURFACE8* ppSurface,
    D3DXIMAGE_INFO* pSrcInfo = nullptr);
#define D3DXCreateSurfaceFromFile D3DXCreateSurfaceFromFileA

HRESULT WINAPI D3DXLoadSurfaceFromFileA(
    LPDIRECT3DSURFACE8 pDestSurface,
    CONST PALETTEENTRY* pDestPalette,
    CONST RECT* pDestRect,
    LPCSTR pSrcFile,
    CONST RECT* pSrcRect,
    DWORD Filter,
    D3DCOLOR ColorKey,
    D3DXIMAGE_INFO* pSrcInfo);
#define D3DXLoadSurfaceFromFile D3DXLoadSurfaceFromFileA

HRESULT WINAPI D3DXLoadSurfaceFromSurface(
    LPDIRECT3DSURFACE8 pDestSurface,
    CONST PALETTEENTRY* pDestPalette,
    CONST RECT* pDestRect,
    LPDIRECT3DSURFACE8 pSrcSurface,
    CONST PALETTEENTRY* pSrcPalette,
    CONST RECT* pSrcRect,
    DWORD Filter,
    D3DCOLOR ColorKey);

HRESULT WINAPI D3DXFilterTexture(
    LPDIRECT3DBASETEXTURE8 pBaseTexture,
    CONST PALETTEENTRY* pPalette,
    UINT SrcLevel,
    DWORD Filter);

// D3DX8 Shader Assembly Functions
HRESULT WINAPI D3DXAssembleShader(
    LPCVOID pSrcData,
    UINT SrcDataLen,
    DWORD Flags,
    LPD3DXBUFFER* ppConstants,
    LPD3DXBUFFER* ppCompiledShader,
    LPD3DXBUFFER* ppCompilationErrors);

HRESULT WINAPI D3DXAssembleShaderFromFileA(
    LPCSTR pSrcFile,
    DWORD Flags,
    LPD3DXBUFFER* ppConstants,
    LPD3DXBUFFER* ppCompiledShader,
    LPD3DXBUFFER* ppCompilationErrors);
#define D3DXAssembleShaderFromFile D3DXAssembleShaderFromFileA

#endif // __cplusplus

#endif // Linux / non-Windows
#endif // CNC_PLATFORM_D3D8COMPAT_H
