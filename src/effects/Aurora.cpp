#include "Aurora.h"
#include "../core/GpuProfiler.h"

// 256x256 random values for Includes/SkyNoise.hlsl: G and A hold R and B of the texel (37, 17) further on, for the 3D lookup.
// tools/SkyPreview makes the same texture.
static IDirect3DTexture9* CreateSkyNoise(IDirect3DDevice9* Device) {
	static UInt8 r[256][256], b[256][256];
	UInt32 seed = 0x9E3779B9u;
	for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
		seed = seed * 1664525u + 1013904223u; r[y][x] = (seed >> 16) & 255;
		seed = seed * 1664525u + 1013904223u; b[y][x] = (seed >> 16) & 255;
	}
	IDirect3DTexture9* texture = nullptr;
	D3DLOCKED_RECT lr;
	if (FAILED(Device->CreateTexture(256, 256, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &texture, NULL))) return nullptr;
	if (FAILED(texture->LockRect(0, &lr, NULL, D3DLOCK_DISCARD))) { texture->Release(); return nullptr; }
	for (int y = 0; y < 256; y++) {
		DWORD* row = (DWORD*)((BYTE*)lr.pBits + y * lr.Pitch);
		for (int x = 0; x < 256; x++) {
			const int X = (x + 37) & 255, Y = (y + 17) & 255;
			row[x] = D3DCOLOR_ARGB(b[Y][X], r[y][x], r[Y][X], b[y][x]);
		}
	}
	texture->UnlockRect(0);
	return texture;
}

void AuroraEffect::RegisterTextures() {
	Textures.NoiseTexture = CreateSkyNoise(TheRenderManager->device);
	if (!Textures.NoiseTexture) Logger::Log("[ERROR] Aurora: the sky noise texture could not be created");
	TheTextureManager->RegisterTexture("TESR_SkyNoise", (IDirect3DBaseTexture9**)&Textures.NoiseTexture);
	TheTextureManager->InitTexture("TESR_AuroraBuffer", &Textures.BufferTexture, &Textures.BufferSurface, TheRenderManager->width / 2, TheRenderManager->height / 2, D3DFMT_A16B16G16R16F);
	TheTextureManager->InitTexture("TESR_SkyDome", &Textures.DomeTexture, &Textures.DomeSurface, 512, 192, D3DFMT_A16B16G16R16F);
}

void AuroraEffect::UpdateSettings() {
	const char* s = "Shaders.Aurora.Main";
	auto value = [&](const char* key, float low, float high) { return std::clamp(TheSettingManager->GetSettingF(s, key), low, high); };
	Settings.Intensity = value("Intensity", 0.0f, 8.0f);
	Settings.Speed = value("Speed", 0.0f, 10.0f);
	Settings.Activity = value("Activity", 0.0f, 1.0f);
	Settings.Substorm = value("Substorm", 0.0f, 1.0f);
	Settings.Height = value("Height", 0.05f, 1.0f);
	Settings.Thickness = value("Thickness", 0.2f, 3.0f);
	Settings.BandScale = value("BandScale", 0.2f, 4.0f);
	Settings.HorizonFade = value("HorizonFade", 0.0f, 0.5f);
	Settings.CloudFade = value("CloudFade", 0.0f, 1.0f);
	Settings.GroundLight = value("GroundLight", 0.0f, 4.0f);
	Settings.Steps = std::clamp(TheSettingManager->GetSettingI(s, "Steps"), 8, 48);
	Settings.Colors = std::clamp(TheSettingManager->GetSettingI(s, "Colors"), 0, 6);
	Settings.WaterReflection = TheSettingManager->GetSettingI(s, "WaterReflection") != 0;
	auto colour = [&](const char* red, const char* green, const char* blue) {
		return D3DXVECTOR3(value(red, 0.0f, 255.0f), value(green, 0.0f, 255.0f), value(blue, 0.0f, 255.0f)) / 255.0f;
	};
	Settings.ColorLow = colour("ColorLowR", "ColorLowG", "ColorLowB");
	Settings.ColorHigh = colour("ColorHighR", "ColorHighG", "ColorHighB");
	Settings.ColorFringe = colour("ColorFringeR", "ColorFringeG", "ColorFringeB");
}

void AuroraEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_SkyDomeData", &Constants.Dome);
	TheShaderManager->RegisterConstant("TESR_AuroraData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_AuroraShape", &Constants.Shape);
	TheShaderManager->RegisterConstant("TESR_AuroraActivity", &Constants.Activity);
	TheShaderManager->RegisterConstant("TESR_AuroraColorLow", &Constants.ColorLow);
	TheShaderManager->RegisterConstant("TESR_AuroraColorHigh", &Constants.ColorHigh);
	TheShaderManager->RegisterConstant("TESR_AuroraColorFringe", &Constants.ColorFringe);
}

static float AuroraLinear(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static D3DXVECTOR4 AuroraColour(const D3DXVECTOR3& c) { return D3DXVECTOR4(AuroraLinear(c.x), AuroraLinear(c.y), AuroraLinear(c.z), 0.0f); }

// The named colour sets (Colors 1-5): the curtains' main colour, their tops and the lower edge, 0-255.
// The menu's names are in MenuUI.cpp (DrawNamedChoices).
static const float AuroraSets[5][9] = {
	{  70, 255, 150,   150,  50, 190,   255,  70, 150 },	// 1 classic green
	{ 255,  55,  70,   140,  30, 160,   255, 150,  90 },	// 2 red storm
	{ 160,  90, 255,    70,  60, 220,   255,  90, 220 },	// 3 violet
	{  50, 190, 255,    40,  80, 220,   120, 255, 220 },	// 4 ice blue
	{ 170, 255,  40,    60, 200,  60,   255, 220,  60 },	// 5 radioactive
};

// How much of the night skies shows: gone by the time the sky starts to colour at dawn, and back only once the dusk
// colours are over. The game's day amount alone left them clearly visible in an orange and purple sky.
float AuroraEffect::NightSky() {
	const D3DXVECTOR4& timing = TheShaderManager->ShaderConst.SunTiming;	// x: dawn colours start, w: dusk colours end
	const float hour = TheShaderManager->ShaderConst.GameTime.y;
	auto step = [hour](float from, float to) {
		const float t = std::clamp((hour - from) / (to - from), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	};
	const float clock = hour < 12.0f ? 1.0f - step(timing.x - 1.0f, timing.x) : step(timing.w - 0.5f, timing.w + 0.5f);
	return (std::min)(clock, 1.0f - std::clamp(TheShaderManager->ShaderConst.SunAmount.x, 0.0f, 1.0f));
}

bool AuroraEffect::ShouldRender() {
	if (TheSettingManager->Original() || Settings.Intensity <= 0.0f) return false;
	if (!TheShaderManager->GameState.isExterior || !Textures.NoiseTexture || !Textures.BufferSurface) return false;
	return NightSky() > 0.001f;	// some night left
}

void AuroraEffect::UpdateConstants() {
	const float night = NightSky();
	// the animation clock: real time scaled by Speed, wrapped rarely so the shader's noise keeps its precision
	phase = fmod(phase + (double)TheFrameRateManager->ElapsedTime * Settings.Speed, 25600.0);
	// the display brightens and calms over a few minutes
	const double cycle = 0.65 * sin(phase * (6.2831853 / 240.0)) + 0.35 * sin(phase * (6.2831853 / 97.0) + 2.0);
	const float activity = std::clamp(Settings.Activity + Settings.Substorm * 0.4f * (float)cycle, 0.0f, 1.0f);

	// the stock clouds' fade reads the sky's brightness, which the fantasy sky's nebulae would trip
	FantasySkyEffect* fantasy = TheShaderManager->Effects.FantasySky;
	const bool overFantasy = fantasy && fantasy->Enabled && fantasy->ShouldRender();

	Constants.Data = D3DXVECTOR4(Settings.Intensity * night, (float)phase, (float)Settings.Steps, Settings.BandScale);
	Constants.Shape = D3DXVECTOR4(Settings.Height, Settings.Thickness, Settings.HorizonFade, overFantasy ? 0.0f : Settings.CloudFade);
	Constants.Activity = D3DXVECTOR4(activity, Settings.GroundLight * Settings.Intensity * night * (0.4f + activity),
		2.0f / TheRenderManager->width, 2.0f / TheRenderManager->height);
	D3DXVECTOR3 colour[3] = { Settings.ColorLow, Settings.ColorHigh, Settings.ColorFringe };
	auto set = [](int n, int part) { return D3DXVECTOR3(AuroraSets[n][part * 3], AuroraSets[n][part * 3 + 1], AuroraSets[n][part * 3 + 2]) / 255.0f; };
	if (Settings.Colors >= 1 && Settings.Colors <= 5)
		for (int i = 0; i < 3; i++) colour[i] = set(Settings.Colors - 1, i);
	else if (Settings.Colors == 6) {	// shifting: drifts through the named sets, one every 40 s at Speed 1
		const double at = fmod(phase / 40.0, 5.0);
		const int from = (int)at;
		float t = (float)(at - from);
		t = t * t * (3.0f - 2.0f * t);
		for (int i = 0; i < 3; i++) colour[i] = set(from, i) * (1.0f - t) + set((from + 1) % 5, i) * t;
	}
	Constants.ColorLow = AuroraColour(colour[0]);
	Constants.ColorHigh = AuroraColour(colour[1]);
	Constants.ColorFringe = AuroraColour(colour[2]);
}

// The dome the water reflects (technique 2 of both skies): the fantasy sky first, the aurora added on it. Drawn after the
// water of this frame, so the water shows last frame's sky.
void AuroraEffect::RenderDome(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget) {
	FantasySkyEffect* fantasy = TheShaderManager->Effects.FantasySky;
	const bool sky = fantasy && fantasy->Enabled && fantasy->Effect && fantasy->Settings.WaterReflection && fantasy->HasSky() && fantasy->ShouldRender();
	const bool curtains = Enabled && Effect && Settings.WaterReflection && ShouldRender();
	Constants.Dome = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
	if (!(sky || curtains) || !Textures.DomeSurface) return;
	if (sky) TheShaderManager->RenderEffectToRT(Textures.DomeSurface, fantasy, false, 2);	// writes every texel
	else {
		Device->SetRenderTarget(0, Textures.DomeSurface);
		Device->Clear(0L, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(0, 0, 0, 0), 1.0f, 0L);
	}
	if (curtains) TheShaderManager->RenderEffectToRT(Textures.DomeSurface, this, false, 2);
	Device->SetRenderTarget(0, RenderTarget);
	// the stock clouds' fade reads the engine reflection's brightness; the fantasy sky covers those clouds
	Constants.Dome = D3DXVECTOR4(1.0f, sky ? 0.0f : Settings.CloudFade, 0.0f, 0.0f);
}

// technique 0: the curtains into the half-size buffer; technique 1: added to the picture
void AuroraEffect::RenderSky(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface) {
	if (!Enabled || !Effect || !ShouldRender()) { renderTime = 0.0f; return; }
	TheShaderManager->RenderEffectToRT(Textures.BufferSurface, this, false, 0);
	Device->SetRenderTarget(0, RenderTarget);
	Render(Device, RenderTarget, RenderedSurface, 1, false, SourceSurface);
}
