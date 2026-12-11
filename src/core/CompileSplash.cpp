#include "CompileSplash.h"
#include "Menu/RyeFont.h"
#include "ShaderCompileQueue.h"
#include <d3dx9core.h>
#include <set>
#include <algorithm>
#include <vector>
#include <cmath>

namespace {
	bool Finished = false;
	unsigned Processed = 0;	// shaders + effects handled (compiled or from the cache)
	unsigned Compiled = 0;
	unsigned Total = 0;		// 0 until counted
	ULONGLONG LastDraw = 0;
	ID3DXFont* TitleFont = NULL;
	ID3DXFont* TextFont = NULL;
	bool FontFailed = false;

	bool Exists(const std::string& Path) {
		DWORD a = GetFileAttributesA(Path.c_str());
		return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
	}

	// The shaders counted are the ones the prewarm queue walks (ShaderCompileQueue::CountJobs: same rules as
	// ShaderManager::LoadShader / ShaderRecord::LoadShader). Effects: one per <name>.fx.hlsl.
	unsigned CountTotal() {
		const unsigned shaders = ShaderCompileQueue::CountJobs();
		unsigned effects = 0;
		WIN32_FIND_DATAA f;
		HANDLE h = FindFirstFileA((std::string(EffectsPath) + "*.fx.hlsl").c_str(), &f);
		if (h != INVALID_HANDLE_VALUE) {
			do effects++; while (FindNextFileA(h, &f));
			FindClose(h);
		}
		Logger::Log("CompileSplash: %u shaders + %u effects to load", shaders, effects);
		return shaders + effects;
	}

	// The menu's five colors (Main.Menu.Style) and the shades derived from them, as MenuTheme does.
	D3DCOLOR Rgb(const UInt8 c[3]) { return D3DCOLOR_XRGB(c[0], c[1], c[2]); }
	D3DCOLOR Mix(D3DCOLOR a, D3DCOLOR b, float t) {
		auto channel = [&](int shift) { const int x = (a >> shift) & 0xFF, y = (b >> shift) & 0xFF; return (DWORD)(x + (y - x) * t) << shift; };
		return 0xFF000000 | channel(16) | channel(8) | channel(0);
	}

	// Flat fills are Clear calls: no render states to set or restore.
	void Fill(IDirect3DDevice9* device, LONG x0, LONG y0, LONG x1, LONG y1, D3DCOLOR color) {
		if (x1 <= x0 || y1 <= y0) return;
		D3DRECT r = { x0, y0, x1, y1 };
		device->Clear(1, &r, D3DCLEAR_TARGET, color, 1.0f, 0);
	}

	void Frame(IDirect3DDevice9* device, LONG x0, LONG y0, LONG x1, LONG y1, LONG t, D3DCOLOR color) {
		Fill(device, x0, y0, x1, y0 + t, color);
		Fill(device, x0, y1 - t, x1, y1, color);
		Fill(device, x0, y0, x0 + t, y1, color);
		Fill(device, x1 - t, y0, x1, y1, color);
	}

	void Star(IDirect3DDevice9* device, float cx, float cy, float radius, D3DCOLOR color) {
		float px[10], py[10];
		for (int i = 0; i < 10; i++) {
			const float k = (i % 2) ? radius * 0.42f : radius;
			const float a = -1.5708f + i * 0.628319f;
			px[i] = cx + k * cosf(a);
			py[i] = cy + k * sinf(a);
		}
		for (LONG y = (LONG)(cy - radius); y <= (LONG)(cy + radius); y++) {	// one pixel row at a time
			std::vector<float> hits;
			const float row = y + 0.5f;
			for (int i = 0, j = 9; i < 10; j = i++)
				if ((py[i] > row) != (py[j] > row)) hits.push_back(px[i] + (row - py[i]) * (px[j] - px[i]) / (py[j] - py[i]));
			std::sort(hits.begin(), hits.end());
			for (size_t i = 0; i + 1 < hits.size(); i += 2) Fill(device, (LONG)(hits[i] + 0.5f), y, (LONG)(hits[i + 1] + 0.5f), y + 1, color);
		}
	}

	void Text(ID3DXFont* font, const char* text, LONG w, LONG top, LONG bottom, D3DCOLOR color, LONG dx = 0, LONG dy = 0) {
		RECT r = { dx, top + dy, w + dx, bottom + dy };
		font->DrawTextA(NULL, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP, color);
	}

	void Draw(IDirect3DDevice9* device) {
		if (FontFailed) return;

		// Draw to the back buffer, then put back whatever render target and viewport were bound.
		IDirect3DSurface9* backBuffer = NULL;
		IDirect3DSurface9* oldTarget = NULL;
		D3DVIEWPORT9 oldViewport;
		if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer))) return;
		D3DSURFACE_DESC desc;
		backBuffer->GetDesc(&desc);
		const LONG w = (LONG)desc.Width, mid = (LONG)desc.Height / 2;
		float scale = desc.Height / 1080.0f;
		if (scale < 0.7f) scale = 0.7f;
		if (scale > 3.0f) scale = 3.0f;
		auto px = [scale](int v) { return (LONG)(v * scale + 0.5f); };

		const auto& menu = TheSettingManager->SettingsMain.Menu;
		if (!TitleFont || !TextFont) {
			// Rye straight from the DLL; the registration lasts as long as the game.
			static HANDLE rye = NULL;
			DWORD fonts = 0;
			if (!rye) rye = AddFontMemResourceEx((void*)RyeTtf, RyeTtfSize, NULL, &fonts);
			const char* body = menu.PlainFont ? "Segoe UI" : "Rye";
			if (FAILED(D3DXCreateFontA(device, px(52), 0, FW_NORMAL, 1, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Rye", &TitleFont)) ||
				FAILED(D3DXCreateFontA(device, px(29), 0, FW_NORMAL, 1, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, body, &TextFont))) {
				Logger::Log("CompileSplash: could not create the font, no compile screen");
				FontFailed = true;
				backBuffer->Release();
				return;
			}
		}

		const D3DCOLOR accent = Rgb(menu.AccentColor), background = Rgb(menu.BackgroundColor), panel = Rgb(menu.PanelColor),
			frame = Rgb(menu.FrameColor), text = Rgb(menu.TextColor);
		const D3DCOLOR saddle = Mix(frame, accent, 0.18f), outline = Mix(frame, 0xFF000000, 0.35f), amber = Mix(accent, frame, 0.18f),
			muted = Mix(text, background, 0.42f);

		device->GetRenderTarget(0, &oldTarget);
		device->GetViewport(&oldViewport);
		device->SetRenderTarget(0, backBuffer);

		const unsigned total = Total > Processed ? Total : Processed;
		const float done = total ? (float)Processed / total : 0.0f;
		device->Clear(0, NULL, D3DCLEAR_TARGET, background, 1.0f, 0);

		// Title board with a gold inner line and a star under the title.
		const LONG boardW = min(px(1180), w - px(40)), bx0 = (w - boardW) / 2, by0 = mid - px(230), by1 = mid - px(30);
		Fill(device, bx0, by0, bx0 + boardW, by1, panel);
		Frame(device, bx0, by0, bx0 + boardW, by1, px(4), saddle);
		Frame(device, bx0 + px(10), by0 + px(10), bx0 + boardW - px(10), by1 - px(10), max(1L, px(2)), accent);
		const LONG ruleY = by0 + px(140), cx = w / 2;
		Fill(device, cx - px(190), ruleY, cx - px(20), ruleY + max(1L, px(2)), accent);
		Fill(device, cx + px(20), ruleY, cx + px(190), ruleY + max(1L, px(2)), accent);
		Star(device, (float)cx, (float)ruleY, 12.0f * scale, accent);

		// Progress bar: gold frame, panel inside, gradient fill.
		const LONG barW = w / 2, barH = px(40), x0 = (w - barW) / 2, y0 = mid + px(55), inset = px(5);
		Fill(device, x0, y0, x0 + barW, y0 + barH, panel);
		Frame(device, x0, y0, x0 + barW, y0 + barH, max(1L, px(2)), accent);
		const LONG fx0 = x0 + inset, fx1 = fx0 + (LONG)((barW - inset * 2) * done), fy0 = y0 + inset, fh = barH - inset * 2;
		for (LONG band = 0; band < 8; band++)
			Fill(device, fx0, fy0 + fh * band / 8, fx1, fy0 + fh * (band + 1) / 8, Mix(accent, saddle, band / 8.0f));

		if (SUCCEEDED(device->BeginScene())) {
			char status[160];
			sprintf_s(status, "Compiling shaders...  %u / %u  (%d%%)", Processed, total, (int)(done * 100.0f));
			const char* name = PluginVersion::NameWithVersion();
			const LONG o = max(1L, px(3));
			for (LONG x = -1; x <= 1; x++)
				for (LONG y = -1; y <= 1; y++)
					if (x || y) Text(TitleFont, name, w, by0 + px(40), by0 + px(110), outline, x * o, y * o);
			Text(TitleFont, name, w, by0 + px(40), by0 + px(110), Mix(text, amber, 0.5f));
			Text(TextFont, status, w, mid, mid + px(44), text);
			Text(TextFont, "Only on the first start or after an update or settings change. The game has not frozen.", w, y0 + barH + px(18), y0 + barH + px(62), muted);
			device->EndScene();
		}
		device->Present(NULL, NULL, NULL, NULL);

		device->SetRenderTarget(0, oldTarget ? oldTarget : backBuffer);
		device->SetViewport(&oldViewport);
		if (oldTarget) oldTarget->Release();
		backBuffer->Release();
	}
}

void CompileSplash::Tick(bool Compiling) {
	if (Finished) return;
	Processed++;
	if (Compiling) Compiled++;
	if (!Compiled || !TheRenderManager || !TheRenderManager->device || !TheShaderManager) return;	// nothing compiles: no screen
	if (!Total) Total = CountTotal();

	// Lets Windows see the game is alive, so it does not swap the window for a "Not responding" ghost.
	MSG msg;
	PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE);

	const ULONGLONG now = GetTickCount64();
	if (Compiled > 1 && now - LastDraw < 100) return;
	LastDraw = now;
	if (TheRenderManager->device->TestCooperativeLevel() != D3D_OK) return;
	Draw(TheRenderManager->device);
}

// Called by the shader loader while it waits on a worker thread. Draws the screen at most every 100 ms; a warm start
// (everything from the cache) waits only briefly, so nothing is drawn until it has waited about half a second.
void CompileSplash::Pump() {
	static unsigned stalls = 0;
	if (Finished) return;
	stalls++;
	if (!Compiled && stalls < 5) return;
	if (!TheRenderManager || !TheRenderManager->device || !TheShaderManager) return;
	if (!Total) Total = CountTotal();
	MSG msg;
	PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE);
	const ULONGLONG now = GetTickCount64();
	if (now - LastDraw < 100) return;
	LastDraw = now;
	if (TheRenderManager->device->TestCooperativeLevel() != D3D_OK) return;
	Draw(TheRenderManager->device);
}

void CompileSplash::Done() {
	ShaderCompileQueue::Finish();	// first game frame: the prewarm workers are done or no longer needed
	if (Finished) return;
	Finished = true;
	if (Compiled) Logger::Log("CompileSplash: %u of %u counted shaders/effects loaded before the first frame, %u compiled", Processed, Total, Compiled);
	if (TitleFont) { TitleFont->Release(); TitleFont = NULL; }
	if (TextFont) { TextFont->Release(); TextFont = NULL; }
}
