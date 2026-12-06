// SkyPreview: runs Aurora.fx / FantasySky.fx on a made-up night scene and saves a PNG, to judge the look without the game.
// Usage: preview.exe <Effects dir> <out.png> [key=value ...]   (w h yaw pitch fov time act bright aurora fantasy ...)
// Not part of the DLL. The noise texture and constants mirror src/effects/Aurora.cpp and FantasySky.cpp.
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

static float Lin(float c) { c /= 255.0f; return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static D3DXVECTOR4 Rgb(float r, float g, float b) { return D3DXVECTOR4(Lin(r), Lin(g), Lin(b), 0); }

struct Vtx { float x, y, z, u, v; };

// FantasyStyles of src/effects/FantasySky.cpp: keep equal
struct FantasyStyle { float cover, gas, filaments, warp, dust, galaxy, tight, stars, a[3], b[3], low[3], high[3]; };
static const FantasyStyle Styles[6] = {
	{  0.00f, 1.0f, 1.0f, 0.90f, 0.75f, 1.0f, 1.0f, 1.0f,  {  60, 150, 235 }, { 175,  80, 215 }, { 0.0075f, 0.0125f, 0.030f }, { 0.0016f, 0.0028f, 0.011f } },
	{ -0.14f, 0.6f, 0.5f, 0.70f, 0.85f, 2.6f, 0.45f, 1.8f, { 255, 170, 100 }, {  90, 130, 255 }, { 0.0090f, 0.0090f, 0.018f }, { 0.0014f, 0.0018f, 0.007f } },
	{ -0.06f, 1.3f, 0.7f, 1.70f, 0.60f, 0.4f, 1.0f, 0.7f,  { 150,  40, 220 }, { 255,  50, 140 }, { 0.0100f, 0.0030f, 0.022f }, { 0.0018f, 0.0006f, 0.006f } },
	{  0.16f, 1.2f, 1.4f, 1.40f, 0.92f, 0.5f, 1.2f, 0.8f,  { 255,  80,  30 }, { 255, 170,  40 }, { 0.0300f, 0.0070f, 0.004f }, { 0.0060f, 0.0012f, 0.002f } },
	{  0.06f, 0.8f, 2.4f, 1.10f, 0.40f, 0.8f, 1.0f, 1.2f,  {  60, 230, 210 }, { 190, 230, 255 }, { 0.0050f, 0.0200f, 0.028f }, { 0.0008f, 0.0050f, 0.012f } },
	{  0.10f, 1.1f, 1.7f, 0.50f, 0.88f, 0.6f, 1.6f, 0.8f,  { 120, 255,  40 }, { 230, 220,  50 }, { 0.0100f, 0.0220f, 0.006f }, { 0.0015f, 0.0045f, 0.002f } },
};

int main(int argc, char** argv) {
	if (argc < 3) { puts("preview <effects dir> <out.png> [k=v]"); return 1; }
	for (int i = 3; i < argc; i++) { std::string a = argv[i]; size_t e = a.find('='); if (e != std::string::npos) opt[a.substr(0, e)] = (float)atof(a.c_str() + e + 1); }
	const int W = (int)O("w", 1280), H = (int)O("h", 720);
	CHECK(SetCurrentDirectoryA(argv[1]) ? S_OK : E_FAIL);

	HWND wnd = CreateWindowA("STATIC", "p", WS_OVERLAPPED, 0, 0, 64, 64, 0, 0, 0, 0);
	IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
	D3DPRESENT_PARAMETERS pp = {}; pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = wnd; pp.BackBufferFormat = D3DFMT_UNKNOWN;
	IDirect3DDevice9* dev;
	CHECK(d3d->CreateDevice(0, D3DDEVTYPE_HAL, wnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev));

	auto target = [&](int w, int h, D3DFORMAT f) { IDirect3DTexture9* t = 0; dev->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, f, D3DPOOL_DEFAULT, &t, 0); return t; };
	auto surface = [](IDirect3DTexture9* t) { IDirect3DSurface9* s = 0; t->GetSurfaceLevel(0, &s); return s; };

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

	// camera: yaw 0 = north (+Y), pitch up positive
	const float yaw = O("yaw", 0) * 0.0174533f, pitch = O("pitch", 18) * 0.0174533f, fov = O("fov", 90) * 0.0174533f;
	D3DXVECTOR3 fwd(sinf(yaw) * cosf(pitch), cosf(yaw) * cosf(pitch), sinf(pitch)), right(cosf(yaw), -sinf(yaw), 0), up;
	D3DXVec3Cross(&up, &right, &fwd);
	D3DXMATRIX view, proj; D3DXMatrixIdentity(&view); D3DXMatrixIdentity(&proj);
	view._11 = right.x; view._12 = up.x; view._13 = fwd.x;
	view._21 = right.y; view._22 = up.y; view._23 = fwd.y;
	view._31 = right.z; view._32 = up.z; view._33 = fwd.z;
	proj._11 = 1.0f / tanf(fov * 0.5f); proj._22 = proj._11 * W / H;

	// scene: dim night sky, a bright "stock moon" if asked, and a ridge line with ground below
	IDirect3DTexture9 *sceneSys, *scene, *depthSys, *depth;
	CHECK(dev->CreateTexture(W, H, 1, 0, D3DFMT_A16B16G16R16F, D3DPOOL_SYSTEMMEM, &sceneSys, 0));
	CHECK(dev->CreateTexture(W, H, 1, 0, D3DFMT_R32F, D3DPOOL_SYSTEMMEM, &depthSys, 0));
	CHECK(dev->CreateTexture(W, H, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &scene, 0));
	CHECK(dev->CreateTexture(W, H, 1, 0, D3DFMT_R32F, D3DPOOL_DEFAULT, &depth, 0));
	{
		D3DLOCKED_RECT a, z; sceneSys->LockRect(0, &a, 0, 0); depthSys->LockRect(0, &z, 0, 0);
		for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
			float u = (x + 0.5f) / W, v = (y + 0.5f) / H;
			D3DXVECTOR3 d = fwd + right * ((2 * u - 1) / proj._11) - up * ((2 * v - 1) / proj._22);
			D3DXVec3Normalize(&d, &d);
			float az = atan2f(d.x, d.y);
			float ridge = 0.035f + 0.030f * sinf(az * 5.0f) + 0.018f * sinf(az * 13.0f + 1.7f) + 0.006f * sinf(az * 47.0f);
			bool ground = d.z < ridge;
			float up01 = d.z > 0 ? d.z : 0;
			float c[3] = { 0.075f - 0.045f * up01, 0.095f - 0.055f * up01, 0.15f - 0.08f * up01 };
			if (ground) { float g = d.z < 0 ? 0.045f : 0.022f; c[0] = g * 1.1f; c[1] = g; c[2] = g * 1.05f; }
			if (O("day", 0)) { const float sky[3] = { 0.72f - 0.38f * up01, 0.80f - 0.28f * up01, 0.90f - 0.12f * up01 }; for (int k = 0; k < 3; k++) c[k] = ground ? c[k] * 5.0f : sky[k]; }
			D3DXFLOAT16* p = (D3DXFLOAT16*)((BYTE*)a.pBits + y * a.Pitch) + x * 4;
			float px[4] = { c[0], c[1], c[2], 1 }; D3DXFloat32To16Array(p, px, 4);
			((float*)((BYTE*)z.pBits + y * z.Pitch))[x] = ground ? 0.2f : 1.0f;
		}
		sceneSys->UnlockRect(0); depthSys->UnlockRect(0);
		CHECK(dev->UpdateSurface(surface(sceneSys), 0, surface(scene), 0));
		CHECK(dev->UpdateTexture(depthSys, depth));
	}

	IDirect3DTexture9* half = target(W / 2, H / 2, D3DFMT_A16B16G16R16F);
	IDirect3DTexture9* out = target(W, H, D3DFMT_A16B16G16R16F);
	dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	dev->SetRenderState(D3DRS_ZENABLE, FALSE);
	dev->SetFVF(D3DFVF_XYZ | D3DFVF_TEX1);

	const float night = O("night", 1), time = O("time", 40), act = O("act", 0.6f);

	// water=1: both skies also go onto the dome (technique 2), then water.fx reflects it below the horizon
	IDirect3DTexture9* dome = target(512, 192, D3DFMT_A16B16G16R16F);
	dev->SetRenderTarget(0, surface(dome));
	dev->Clear(0, 0, D3DCLEAR_TARGET, 0, 1.0f, 0);

	auto run = [&](const char* file) -> int {
		ID3DXEffect* fx = 0; ID3DXBuffer* err = 0;
		if (FAILED(D3DXCreateEffectFromFileA(dev, file, 0, 0, 0, 0, &fx, &err))) { printf("%s\n", err ? (char*)err->GetBufferPointer() : "load failed"); return 1; }
		auto vec = [&](const char* n, D3DXVECTOR4 v) { fx->SetVector(n, &v); };
		fx->SetMatrix("TESR_ViewTransform", &view);
		fx->SetMatrix("TESR_ProjectionTransform", &proj);
		vec("TESR_CameraPosition", D3DXVECTOR4(0, 0, 0, 0));
		const float tx = 1.0f / (W / 2), ty = 1.0f / (H / 2);
		vec("TESR_AuroraData", D3DXVECTOR4(O("bright", 1) * night, time, O("steps", 40), O("scale", 1)));
		vec("TESR_AuroraShape", D3DXVECTOR4(O("height", 0.35f), O("thick", 1.2f), O("hfade", 0.06f), O("fantasy", 0) ? 0.0f : 1.0f));
		vec("TESR_AuroraActivity", D3DXVECTOR4(act, O("ground", 0.25f) * night * (0.4f + act), tx, ty));
		vec("TESR_AuroraColorLow", Rgb(70, 255, 150));
		vec("TESR_AuroraColorHigh", Rgb(150, 50, 190));
		vec("TESR_AuroraColorFringe", Rgb(255, 70, 150));
		const FantasyStyle& st = Styles[(int)O("style", 0)];
		vec("TESR_FantasyStyleA", D3DXVECTOR4(st.cover, st.gas, st.filaments, st.warp));
		vec("TESR_FantasyStyleB", D3DXVECTOR4(st.dust, st.galaxy, st.tight, O("flow", 0)));
		vec("TESR_FantasySkyLow", D3DXVECTOR4(st.low[0], st.low[1], st.low[2], 0));
		vec("TESR_FantasySkyHigh", D3DXVECTOR4(st.high[0], st.high[1], st.high[2], 0));
		vec("TESR_FantasyData", D3DXVECTOR4(night, time, O("nebula", 1), O("stars", 1) * st.stars));
		vec("TESR_FantasyShape", D3DXVECTOR4(O("galaxy", 1), 0.12f, 2.0f / (proj._11 * W), 1));
		vec("TESR_FantasyLook", D3DXVECTOR4(O("fbright", 1), 1, tx, ty));
		const float ang = O("rot", 0);
		D3DXVECTOR3 pole(0, 0.809f, 0.588f); D3DXMATRIX rm; D3DXMatrixRotationAxis(&rm, &pole, ang);
		vec("TESR_FantasyRot0", D3DXVECTOR4(rm._11, rm._12, rm._13, 0));
		vec("TESR_FantasyRot1", D3DXVECTOR4(rm._21, rm._22, rm._23, 0));
		vec("TESR_FantasyRot2", D3DXVECTOR4(rm._31, rm._32, rm._33, 0));
		vec("TESR_FantasyColorA", Rgb(st.a[0], st.a[1], st.a[2]));
		vec("TESR_FantasyColorB", Rgb(st.b[0], st.b[1], st.b[2]));
		D3DXVECTOR3 m1(-0.45f, 0.80f, 0.40f), m2(-0.22f, 0.86f, 0.46f); D3DXVec3Normalize(&m1, &m1); D3DXVec3Normalize(&m2, &m2);
		vec("TESR_FantasyMasser", D3DXVECTOR4(m1.x, m1.y, m1.z, O("moons", 1) * 0.085f));
		vec("TESR_FantasySecunda", D3DXVECTOR4(m2.x, m2.y, m2.z, O("moons", 1) * 0.034f));
		vec("TESR_FantasyMoonLight", D3DXVECTOR4(0.65f, 0.35f, 0.65f, 0));
		for (UINT t = 0; t < 2; t++) {
			IDirect3DTexture9* rt = t == 0 ? half : out;
			dev->SetRenderTarget(0, surface(rt));
			fx->SetTechnique(fx->GetTechnique(t));
			const float w = (float)(t == 0 ? W / 2 : W), h = (float)(t == 0 ? H / 2 : H);
			const float ox = 1.0f / w, oy = 1.0f / h;
			Vtx q[4] = { { -1 - ox, 1 + oy, 0, 0, 0 }, { 1 - ox, 1 + oy, 0, 1, 0 }, { -1 - ox, -1 + oy, 0, 0, 1 }, { 1 - ox, -1 + oy, 0, 1, 1 } };
			UINT passes; fx->Begin(&passes, 0); dev->BeginScene();
			fx->BeginPass(0);
			// textures by the sampler registers the shader declares
			dev->SetTexture(0, scene); dev->SetTexture(1, depth); dev->SetTexture(2, noise); dev->SetTexture(3, t == 0 ? 0 : half);
			dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vtx));
			if (O("bench", 0)) {	// GPU time of this pass: 100 draws, then wait for the GPU
				IDirect3DQuery9* done; dev->CreateQuery(D3DQUERYTYPE_EVENT, &done);
				auto wait = [&] { done->Issue(D3DISSUE_END); while (done->GetData(0, 0, D3DGETDATA_FLUSH) == S_FALSE) {} };
				LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f);
				for (int k = 0; k < 20; k++) dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vtx));
				wait(); QueryPerformanceCounter(&a);
				for (int k = 0; k < 100; k++) dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vtx));
				wait(); QueryPerformanceCounter(&b);
				printf("%s technique %u: %.2f ms\n", file, t, 1000.0 * (b.QuadPart - a.QuadPart) / f.QuadPart / 100.0);
				done->Release();
			}
			fx->EndPass(); dev->EndScene(); fx->End();
			dev->SetTexture(3, 0);
		}
		dev->StretchRect(surface(out), 0, surface(scene), 0, D3DTEXF_NONE);
		if (O("water", 0)) {	// the pass sets the aurora's additive blend itself
			dev->SetRenderTarget(0, surface(dome));
			fx->SetTechnique(fx->GetTechnique(2));
			Vtx q[4] = { { -1, 1, 0, 0, 0 }, { 1, 1, 0, 1, 0 }, { -1, -1, 0, 0, 1 }, { 1, -1, 0, 1, 1 } };
			UINT passes; fx->Begin(&passes, 0); dev->BeginScene(); fx->BeginPass(0);
			dev->SetTexture(2, noise);
			dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vtx));
			fx->EndPass(); dev->EndScene(); fx->End();
		}
		fx->Release();
		return 0;
	};
	if (O("fantasy", 0) && run("FantasySky.fx.hlsl")) return 1;
	if (O("aurora", 1) && run("Aurora.fx.hlsl")) return 1;

	if (O("water", 0)) {
		ID3DXEffect* fx = 0; ID3DXBuffer* err = 0;
		if (FAILED(D3DXCreateEffectFromFileA(dev, "../../../../tools/SkyPreview/water.fx", 0, 0, 0, 0, &fx, &err))) { printf("%s\n", err ? (char*)err->GetBufferPointer() : "water.fx failed"); return 1; }
		fx->SetMatrix("TESR_ViewTransform", &view);
		fx->SetMatrix("TESR_ProjectionTransform", &proj);
		D3DXVECTOR4 data(1, 0, 0, 0), waves(O("waves", 0.04f), time, 0, 0);
		fx->SetVector("TESR_SkyDomeData", &data);
		fx->SetVector("WaterData", &waves);
		dev->SetRenderTarget(0, surface(out));
		Vtx q[4] = { { -1, 1, 0, 0, 0 }, { 1, 1, 0, 1, 0 }, { -1, -1, 0, 0, 1 }, { 1, -1, 0, 1, 1 } };
		UINT passes; fx->Begin(&passes, 0); dev->BeginScene(); fx->BeginPass(0);
		dev->SetTexture(0, scene); dev->SetTexture(7, dome);
		dev->SetSamplerState(7, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP); dev->SetSamplerState(7, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(7, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(7, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vtx));
		fx->EndPass(); dev->EndScene(); fx->End();
		dev->StretchRect(surface(out), 0, surface(scene), 0, D3DTEXF_NONE);
		fx->Release();
	}

	if (O("glare", 0)) {
		ID3DXEffect* fx = 0; ID3DXBuffer* err = 0;
		if (FAILED(D3DXCreateEffectFromFileA(dev, "SunGlare.fx.hlsl", 0, 0, 0, 0, &fx, &err))) { puts(err ? (char*)err->GetBufferPointer() : "SunGlare failed"); return 1; }
		const float sy = O("sunyaw", 20) * 0.0174533f, se = O("sunel", 25) * 0.0174533f;
		D3DXVECTOR4 sun(sinf(sy) * cosf(se), cosf(sy) * cosf(se), sinf(se), 1);
		D3DXVECTOR4 data(O("gi", 1), O("glow", 1), O("burst", 1), O("spikes", 6)), lens(O("ghosts", 0.5f), O("ring", 0.3f), O("streak", 0), 1), col(1.0f, 0.86f, 0.66f, 0);
		fx->SetMatrix("TESR_ViewTransform", &view); fx->SetMatrix("TESR_ProjectionTransform", &proj);
		fx->SetVector("TESR_SunDirection", &sun); fx->SetVector("TESR_SunGlareData", &data); fx->SetVector("TESR_SunGlareLens", &lens); fx->SetVector("TESR_SunGlareColor", &col);
		IDirect3DTexture9* vis = target(1, 1, D3DFMT_A16B16G16R16F);
		Vtx q[4] = { { -1, 1, 0, 0, 0 }, { 1, 1, 0, 1, 0 }, { -1, -1, 0, 0, 1 }, { 1, -1, 0, 1, 1 } };
		for (UINT t = 0; t < 2; t++) {
			dev->SetRenderTarget(0, surface(t == 0 ? vis : out));
			fx->SetTechnique(fx->GetTechnique(t));
			UINT passes; fx->Begin(&passes, 0); dev->BeginScene(); fx->BeginPass(0);
			dev->SetTexture(0, scene); dev->SetTexture(1, depth); dev->SetTexture(3, t == 0 ? 0 : vis);
			dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vtx));
			fx->EndPass(); dev->EndScene(); fx->End();
		}
		dev->SetTexture(3, 0);
		dev->StretchRect(surface(out), 0, surface(scene), 0, D3DTEXF_NONE);
		fx->Release();
	}

	IDirect3DSurface9* ldr; CHECK(dev->CreateRenderTarget(W, H, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &ldr, 0));
	CHECK(dev->StretchRect(surface(scene), 0, ldr, 0, D3DTEXF_NONE));
	IDirect3DSurface9* sys; CHECK(dev->CreateOffscreenPlainSurface(W, H, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, 0));
	CHECK(dev->GetRenderTargetData(ldr, sys));
	D3DLOCKED_RECT lr; sys->LockRect(&lr, 0, 0);
	for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) ((DWORD*)((BYTE*)lr.pBits + y * lr.Pitch))[x] |= 0xFF000000u;
	sys->UnlockRect();
	CHECK(SetCurrentDirectoryA(argv[1]) ? S_OK : E_FAIL);
	CHECK(D3DXSaveSurfaceToFileA(argv[2], D3DXIFF_PNG, sys, 0, 0));
	return 0;
}
