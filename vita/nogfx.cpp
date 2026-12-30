// Direct3D for the test without a picture: no device. The dedicated server never asks for one.
#include "bo1_web_prelude.h"
#include <windows.h>
#include <d3d9.h>
#include <d3dx9.h>
#include <dxerr.h>
#define NONE { return (HRESULT)0x8876086A; }
extern "C" {
IDirect3D9 *WINAPI Direct3DCreate9(UINT) { return nullptr; }
HRESULT WINAPI Direct3DCreate9Ex(UINT, IDirect3D9Ex **out) { if (out) *out = nullptr; return (HRESULT)0x8876086A; }
int WINAPI D3DPERF_BeginEvent(D3DCOLOR, LPCWSTR) { return 0; }
int WINAPI D3DPERF_EndEvent(void) { return 0; }
HRESULT WINAPI D3DXCreateBuffer(DWORD, LPD3DXBUFFER *) NONE
HRESULT WINAPI D3DXCompileShader(LPCSTR, UINT, const D3DXMACRO *, LPD3DXINCLUDE, LPCSTR, LPCSTR, DWORD, LPD3DXBUFFER *, LPD3DXBUFFER *, LPD3DXCONSTANTTABLE *) NONE
HRESULT WINAPI D3DXGetShaderConstantTable(const DWORD *, LPD3DXCONSTANTTABLE *) NONE
HRESULT WINAPI D3DXGetShaderInputSemantics(const DWORD *, D3DXSEMANTIC *, UINT *) NONE
HRESULT WINAPI D3DXGetShaderOutputSemantics(const DWORD *, D3DXSEMANTIC *, UINT *) NONE
HRESULT WINAPI D3DXSaveSurfaceToFileA(LPCSTR, D3DXIMAGE_FILEFORMAT, IDirect3DSurface9 *, const struct tagPALETTEENTRY *, const RECT *) NONE
const char *WINAPI DXGetErrorDescriptionA(HRESULT) { return "no picture in this build"; }
const char *WINAPI DXGetErrorStringA(HRESULT) { return "no picture"; }
extern const GUID IID_IDirectDraw7; const GUID IID_IDirectDraw7 = {};
}
