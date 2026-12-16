// NightSky look-dev: renders nightsky.fx (night sky styles 6-11) to a PNG. Not part of the DLL.
// Usage: nightsky.exe <SkyPreview dir> <out.png> style=N [key=value ...]
//   view=0 equirect (w x h), view=1 lake view, view=2 the traced picture flat (styles 7-9; height=its degrees). yaw/pitch/fov (deg), exposure, waves, month, day, hour, airglow, city, zodiac
#include <windows.h>
#include <d3d9.h>
#include <d3dx9.h>
#include <math.h>
#include <stdio.h>
#include <string>
#include <map>

static std::map<std::string, float> opt;
static float O(const char* k, float d) { return opt.count(k) ? opt[k] : d; }
#define CHECK(x) do { HRESULT h = (x); if (FAILED(h)) { printf("failed %08lx: %s\n", h, #x); return 1; } } while (0)

static const float DEG = 0.01745329f;
struct Vtx { float x, y, z, u, v; };

// equatorial direction -> local (east, north, up) at latitude lat and local sidereal angle lst
static D3DXVECTOR3 ToLocal(D3DXVECTOR3 q, float lat, float lst) {
	const D3DXVECTOR3 up(cosf(lat) * cosf(lst), cosf(lat) * sinf(lst), sinf(lat)), east(-sinf(lst), cosf(lst), 0.0f),
		north(-sinf(lat) * cosf(lst), -sinf(lat) * sinf(lst), cosf(lat));
	return D3DXVECTOR3(D3DXVec3Dot(&q, &east), D3DXVec3Dot(&q, &north), D3DXVec3Dot(&q, &up));
}

int main(int argc, char** argv) {
	if (argc < 3) { puts("nightsky <dir> <out.png> [k=v]"); return 1; }
	for (int i = 3; i < argc; i++) { std::string a = argv[i]; size_t e = a.find('='); if (e != std::string::npos) opt[a.substr(0, e)] = (float)atof(a.c_str() + e + 1); }
	const int view = (int)O("view", 1), style = (int)O("style", 6);
	const int W = (int)O("w", view ? 1600 : 2048), H = (int)O("h", view ? 900 : 1024);
	CHECK(SetCurrentDirectoryA(argv[1]) ? S_OK : E_FAIL);

	HWND wnd = CreateWindowA("STATIC", "p", WS_OVERLAPPED, 0, 0, 64, 64, 0, 0, 0, 0);
	IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
	D3DPRESENT_PARAMETERS pp = {}; pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = wnd;
	IDirect3DDevice9* dev;
	CHECK(d3d->CreateDevice(0, D3DDEVTYPE_HAL, wnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev));

	// the noise texture, as AuroraEffect makes it
	IDirect3DTexture9* noise;
	CHECK(dev->CreateTexture(256, 256, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &noise, 0));
	{
		static unsigned char r[256][256], b[256][256]; unsigned s = 0x9E3779B9u;
		for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) { s = s * 1664525u + 1013904223u; r[y][x] = (s >> 16) & 255; s = s * 1664525u + 1013904223u; b[y][x] = (s >> 16) & 255; }
		D3DLOCKED_RECT lr; CHECK(noise->LockRect(0, &lr, 0, D3DLOCK_DISCARD));
		for (int y = 0; y < 256; y++) { DWORD* row = (DWORD*)((BYTE*)lr.pBits + y * lr.Pitch);
			for (int x = 0; x < 256; x++) { int X = (x + 37) & 255, Y = (y + 17) & 255; row[x] = D3DCOLOR_ARGB(b[Y][X], r[y][x], r[Y][X], b[y][x]); } }
		noise->UnlockRect(0);
	}

	// the traced reference data: 256 float4 a row
	IDirect3DTexture9* photo = 0;
	{
		FILE* f = 0; fopen_s(&f, "nightsky_photo.bin", "rb");
		if (!f) { puts("nightsky_photo.bin missing: run trace.py"); return 1; }
		fseek(f, 0, SEEK_END); const int rows = ftell(f) / (256 * 16); fseek(f, 0, SEEK_SET);
		CHECK(dev->CreateTexture(256, rows, 1, D3DUSAGE_DYNAMIC, D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, &photo, 0));
		D3DLOCKED_RECT lr; CHECK(photo->LockRect(0, &lr, 0, D3DLOCK_DISCARD));
		for (int y = 0; y < rows; y++) fread((BYTE*)lr.pBits + y * lr.Pitch, 16, 256, f);
		photo->UnlockRect(0); fclose(f);
	}

	ID3DXEffect* fx = 0; ID3DXBuffer* err = 0;
	if (FAILED(D3DXCreateEffectFromFileA(dev, "nightsky.fx", 0, 0, 0, 0, &fx, &err))) { printf("%s\n", err ? (char*)err->GetBufferPointer() : "load failed"); return 1; }

	auto vec = [&](const char* n, D3DXVECTOR4 v) { fx->SetVector(n, &v); };
	const float yaw = O("yaw", 0) * DEG, pitch = O("pitch", 12) * DEG, fov = O("fov", 90) * DEG;
	const D3DXVECTOR3 f(sinf(yaw) * cosf(pitch), cosf(yaw) * cosf(pitch), sinf(pitch)), r(cosf(yaw), -sinf(yaw), 0.0f);
	D3DXVECTOR3 u; D3DXVec3Cross(&u, &r, &f);
	const float t = tanf(fov * 0.5f);
	vec("CamF", D3DXVECTOR4(f.x, f.y, f.z, 0));
	vec("CamR", D3DXVECTOR4(r.x * t, r.y * t, r.z * t, 0));
	vec("CamU", D3DXVECTOR4(u.x * t * H / W, u.y * t * H / W, u.z * t * H / W, 0));
	vec("View", D3DXVECTOR4((float)view, view == 2 ? O("height", 60) * DEG / H : view ? 2.0f * t / W : 6.2831853f / W, O("exposure", 1), O("waves", 0.05f)));
	vec("Res", D3DXVECTOR4((float)W, (float)H, 0, 0));

	// the real sky: date and local solar time at 36 degrees north
	static const int before[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
	const float day = before[(int)O("month", 7) - 1] + O("day", 15);
	const float hour = O("hour", 22), lat = O("lat", 36) * DEG, obl = 23.44f * DEG;
	const float sunLon = (280.46f + 0.98565f * (day - 0.5f)) * DEG;		// mean longitude is close enough
	const D3DXVECTOR3 sunEq(cosf(sunLon), sinf(sunLon) * cosf(obl), sinf(sunLon) * sinf(obl));
	const float lst = atan2f(sunEq.y, sunEq.x) + (hour - 12.0f) * 15.0f * DEG;
	static const float A[3][3] = { { -0.054875560f, -0.873437090f, -0.483835015f }, { 0.494109428f, -0.444829630f, 0.746982244f }, { -0.867666149f, -0.198076373f, 0.455983776f } };
	// rows of local -> galactic: each galactic axis (a row of A, equatorial) seen in the local frame
	const D3DXVECTOR3 pole = ToLocal(D3DXVECTOR3(0.0f, -sinf(obl), cosf(obl)), lat, lst);
	const char* names[3] = { "Gal0", "Gal1", "Gal2" };
	const float poleW[3] = { pole.z, pole.y, pole.x };
	for (int i = 0; i < 3; i++) {
		const D3DXVECTOR3 g = ToLocal(D3DXVECTOR3(A[i][0], A[i][1], A[i][2]), lat, lst);
		vec(names[i], D3DXVECTOR4(g.x, g.y, g.z, poleW[i]));
	}
	const D3DXVECTOR3 sun = ToLocal(sunEq, lat, lst);
	// zodiacal light only in the first and last hours of night (sun 15 to 40 degrees down)
	const float depth = -asinf(sun.z) / DEG;
	const float zod = O("zodiac", 1) * max(0.0f, min(1.0f, (depth - 10.0f) / 6.0f)) * max(0.0f, min(1.0f, (45.0f - depth) / 15.0f));
	vec("SunDir", D3DXVECTOR4(sun.x, sun.y, sun.z, zod));
	vec("Extra", D3DXVECTOR4(O("airglow", 1), O("city", 0), 0, 0));

	IDirect3DSurface9 *rt, *sys;
	CHECK(dev->CreateRenderTarget(W, H, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &rt, 0));
	CHECK(dev->SetRenderTarget(0, rt));
	dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	dev->SetRenderState(D3DRS_ZENABLE, FALSE);
	dev->SetFVF(D3DFVF_XYZ | D3DFVF_TEX1);
	char tech[8]; sprintf_s(tech, "t%d", style);
	CHECK(fx->SetTechnique(tech));
	const float ox = 1.0f / W, oy = 1.0f / H;
	Vtx q[4] = { { -1 - ox, 1 + oy, 0, 0, 0 }, { 1 - ox, 1 + oy, 0, 1, 0 }, { -1 - ox, -1 + oy, 0, 0, 1 }, { 1 - ox, -1 + oy, 0, 1, 1 } };
	UINT passes; fx->Begin(&passes, 0); fx->BeginPass(0);
	dev->SetTexture(0, noise);
	dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP); dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
	dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	dev->SetTexture(3, photo);
	dev->SetSamplerState(3, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(3, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	dev->SetSamplerState(3, D3DSAMP_MAGFILTER, D3DTEXF_POINT); dev->SetSamplerState(3, D3DSAMP_MINFILTER, D3DTEXF_POINT);
	// drawn in strips so a slow style does not trip the driver's watchdog
	IDirect3DQuery9* done; dev->CreateQuery(D3DQUERYTYPE_EVENT, &done);
	dev->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
	for (int y = 0; y < H; y += 64) {
		RECT s = { 0, y, W, min(y + 64, H) };
		dev->SetScissorRect(&s);
		dev->BeginScene(); dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vtx)); dev->EndScene();
		done->Issue(D3DISSUE_END); while (done->GetData(0, 0, D3DGETDATA_FLUSH) == S_FALSE) {}
	}
	fx->EndPass(); fx->End();

	CHECK(dev->CreateOffscreenPlainSurface(W, H, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, 0));
	CHECK(dev->GetRenderTargetData(rt, sys));
	CHECK(D3DXSaveSurfaceToFileA(argv[2], D3DXIFF_PNG, sys, 0, 0));
	return 0;
}
