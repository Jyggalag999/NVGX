#include "FantasySky.h"

void FantasySkyEffect::RegisterTextures() {
	TheTextureManager->InitTexture("TESR_FantasyBuffer", &Textures.BufferTexture, &Textures.BufferSurface, TheRenderManager->width / 2, TheRenderManager->height / 2, D3DFMT_A16B16G16R16F);
}

void FantasySkyEffect::UpdateSettings() {
	const char* s = "Shaders.FantasySky.Main";
	auto value = [&](const char* key, float low, float high) { return std::clamp(TheSettingManager->GetSettingF(s, key), low, high); };
	Settings.Brightness = value("Brightness", 0.0f, 4.0f);
	Settings.Nebula = value("Nebula", 0.0f, 3.0f);
	Settings.Stars = value("Stars", 0.0f, 3.0f);
	Settings.Galaxy = value("Galaxy", 0.0f, 3.0f);
	Settings.HorizonBlend = value("HorizonBlend", 0.0f, 0.5f);
	Settings.Rotation = value("Rotation", 0.0f, 20.0f);
	Settings.MoonSize = value("MoonSize", 0.2f, 3.0f);
	Settings.Moons = TheSettingManager->GetSettingI(s, "Moons") != 0;
	Settings.ShootingStars = TheSettingManager->GetSettingI(s, "ShootingStars") != 0;
	Settings.KeepMoon = TheSettingManager->GetSettingI(s, "KeepMoon") != 0;
	Settings.WaterReflection = TheSettingManager->GetSettingI(s, "WaterReflection") != 0;
	Settings.Style = std::clamp(TheSettingManager->GetSettingI(s, "Style"), 0, 5);
	Settings.Speed = value("Speed", 0.0f, 10.0f);
	Settings.ColorA = D3DXVECTOR3(value("ColorAR", 0.0f, 255.0f), value("ColorAG", 0.0f, 255.0f), value("ColorAB", 0.0f, 255.0f)) / 255.0f;
	Settings.ColorB = D3DXVECTOR3(value("ColorBR", 0.0f, 255.0f), value("ColorBG", 0.0f, 255.0f), value("ColorBB", 0.0f, 255.0f)) / 255.0f;
}

void FantasySkyEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_FantasyData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_FantasyStyleA", &Constants.StyleA);
	TheShaderManager->RegisterConstant("TESR_FantasyStyleB", &Constants.StyleB);
	TheShaderManager->RegisterConstant("TESR_FantasySkyLow", &Constants.SkyLow);
	TheShaderManager->RegisterConstant("TESR_FantasySkyHigh", &Constants.SkyHigh);
	TheShaderManager->RegisterConstant("TESR_FantasyShape", &Constants.Shape);
	TheShaderManager->RegisterConstant("TESR_FantasyLook", &Constants.Look);
	TheShaderManager->RegisterConstant("TESR_FantasyRot0", &Constants.Rot[0]);
	TheShaderManager->RegisterConstant("TESR_FantasyRot1", &Constants.Rot[1]);
	TheShaderManager->RegisterConstant("TESR_FantasyRot2", &Constants.Rot[2]);
	TheShaderManager->RegisterConstant("TESR_FantasyColorA", &Constants.ColorA);
	TheShaderManager->RegisterConstant("TESR_FantasyColorB", &Constants.ColorB);
	TheShaderManager->RegisterConstant("TESR_FantasyMasser", &Constants.Masser);
	TheShaderManager->RegisterConstant("TESR_FantasySecunda", &Constants.Secunda);
	TheShaderManager->RegisterConstant("TESR_FantasyMoonLight", &Constants.MoonLight);
	TheShaderManager->RegisterConstant("TESR_FantasyStockMoon", &Constants.StockMoon);
	TheShaderManager->RegisterConstant("TESR_FantasyStockMoonB", &Constants.StockMoonB);
}

static float FantasyLinear(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }

// The sky styles. The menu's names are in MenuUI.cpp (DrawNamedChoices). Style 0 takes its two colours from the Color keys;
// the deep sky colours are linear light.
struct FantasyStyle {
	float cover, gas, filaments, warp;		// how much of the sky holds gas, its brightness, its bright threads, swirl
	float dust, galaxy, tight, stars;		// dark dust, galaxy brightness, band tightness (low = wide), star count
	float a[3], b[3];						// the two gas colours, 0-255
	float low[3], high[3];
};
static const FantasyStyle FantasyStyles[6] = {
	// 0 nebulae
	{  0.00f, 1.0f, 1.0f, 0.90f,   0.75f, 1.0f, 1.0f, 1.0f,   {  60, 150, 235 }, { 175,  80, 215 },   { 0.0075f, 0.0125f, 0.030f }, { 0.0016f, 0.0028f, 0.011f } },
	// 1 galaxy core: little gas, a wide bright band, crowded stars
	{ -0.14f, 0.6f, 0.5f, 0.70f,   0.85f, 2.6f, 0.45f, 1.8f,  { 255, 170, 100 }, {  90, 130, 255 },   { 0.0090f, 0.0090f, 0.018f }, { 0.0014f, 0.0018f, 0.007f } },
	// 2 violet void: sparse great swirls on a near black sky
	{ -0.06f, 1.3f, 0.7f, 1.70f,   0.60f, 0.4f, 1.0f, 0.7f,   { 150,  40, 220 }, { 255,  50, 140 },   { 0.0100f, 0.0030f, 0.022f }, { 0.0018f, 0.0006f, 0.006f } },
	// 3 ember storm: thick turbulent red and orange cloud with heavy dark dust
	{  0.16f, 1.2f, 1.4f, 1.40f,   0.92f, 0.5f, 1.2f, 0.8f,   { 255,  80,  30 }, { 255, 170,  40 },   { 0.0300f, 0.0070f, 0.004f }, { 0.0060f, 0.0012f, 0.002f } },
	// 4 frozen light: thin pale threads in teal
	{  0.06f, 0.8f, 2.4f, 1.10f,   0.40f, 0.8f, 1.0f, 1.2f,   {  60, 230, 210 }, { 190, 230, 255 },   { 0.0050f, 0.0200f, 0.028f }, { 0.0008f, 0.0050f, 0.012f } },
	// 5 radiation: sickly green and yellow, banded and dusty
	{  0.10f, 1.1f, 1.7f, 0.50f,   0.88f, 0.6f, 1.6f, 0.8f,   { 120, 255,  40 }, { 230, 220,  50 },   { 0.0100f, 0.0220f, 0.006f }, { 0.0015f, 0.0045f, 0.002f } },
};

// Where a moon stands: up in the east at 19:00, over the south, down in the west by 06:00. x = east, y = north.
static D3DXVECTOR4 MoonAt(float hour, float late, float highest, float radius) {
	const float night = fmodf(hour - 19.0f - late + 48.0f, 24.0f) / 11.0f;	// 0 rise .. 1 set; above 1 = day
	const float azimuth = (90.0f + 180.0f * night) * 0.01745329f;
	const float elevation = night <= 1.0f ? highest * 0.01745329f * sinf(night * 3.14159265f) : -0.5f;
	return D3DXVECTOR4(sinf(azimuth) * cosf(elevation), cosf(azimuth) * cosf(elevation), sinf(elevation), night <= 1.0f ? radius : 0.0f);
}

// Where the game's moon is drawn, for KeepMoon: xyz = direction from the sky's centre, w = radius of its disc (rad).
// Read only. w = 0 when there is no moon mesh.
static D3DXVECTOR4 StockMoon(Moon* moon) {
	const D3DXVECTOR4 none(0.0f, 0.0f, 1.0f, 0.0f);
	if (!moon || !moon->RootNode || !moon->MoonMesh) return none;
	const NiBound* bound = reinterpret_cast<NiAVObject*>(moon->MoonMesh)->m_kWorldBound;	// a NiTriShape (only declared here)
	if (!bound || bound->Radius <= 0.0f) return none;
	const NiPoint3& centre = moon->RootNode->m_worldTransform.pos;
	D3DXVECTOR3 to(bound->Center.x - centre.x, bound->Center.y - centre.y, bound->Center.z - centre.z);
	const float distance = D3DXVec3Length(&to);
	if (distance <= bound->Radius) return none;
	to /= distance;
	// the mesh is a square: its bound reaches the corners, the disc about 0.7 of that (a little more to be safe)
	return D3DXVECTOR4(to.x, to.y, to.z, 0.75f * bound->Radius / distance);
}

bool FantasySkyEffect::ShouldRender() {
	if (TheSettingManager->Original() || Settings.Brightness <= 0.0f) return false;
	if (!TheShaderManager->GameState.isExterior || !Textures.BufferSurface) return false;
	if (!TheShaderManager->Effects.Aurora || !TheShaderManager->Effects.Aurora->Textures.NoiseTexture) return false;
	return AuroraEffect::NightSky() > 0.001f;
}

void FantasySkyEffect::UpdateConstants() {
	const float night = AuroraEffect::NightSky();
	const float hour = TheShaderManager->ShaderConst.GameTime.y;
	phase = fmod(phase + (double)TheFrameRateManager->ElapsedTime, 3600.0);

	// the sky turns once a game day (times Rotation); summed up so that midnight is no jump
	if (lastHour < 0.0f) turn = hour / 24.0 * 6.283185307;
	else turn += fmodf(hour - lastHour + 24.0f, 24.0f) / 24.0 * 6.283185307 * Settings.Rotation;
	turn = fmod(turn, 6.283185307);
	lastHour = hour;

	const D3DXVECTOR3 pole(0.0f, 0.809f, 0.588f);	// north, 36 degrees up: the Mojave's latitude
	D3DXMATRIX rotation;
	D3DXMatrixRotationAxis(&rotation, &pole, (float)turn);
	Constants.Rot[0] = D3DXVECTOR4(rotation._11, rotation._12, rotation._13, 0.0f);
	Constants.Rot[1] = D3DXVECTOR4(rotation._21, rotation._22, rotation._23, 0.0f);
	Constants.Rot[2] = D3DXVECTOR4(rotation._31, rotation._32, rotation._33, 0.0f);

	const float pixel = 2.0f / (TheRenderManager->projMatrix._11 * TheRenderManager->width);
	const FantasyStyle& style = FantasyStyles[Settings.Style];
	// the animation angle: 0.02 rad/s at Speed 1; wraps at 20 pi, a whole turn of every rate the shader uses
	flow = fmod(flow + (double)TheFrameRateManager->ElapsedTime * 0.02 * Settings.Speed, 62.83185307);
	Constants.StyleA = D3DXVECTOR4(style.cover, style.gas, style.filaments, style.warp);
	Constants.StyleB = D3DXVECTOR4(style.dust, style.galaxy, style.tight, (float)flow);
	Constants.SkyLow = D3DXVECTOR4(style.low[0], style.low[1], style.low[2], 0.0f);
	Constants.SkyHigh = D3DXVECTOR4(style.high[0], style.high[1], style.high[2], 0.0f);
	D3DXVECTOR3 gasA = Settings.ColorA, gasB = Settings.ColorB;
	if (Settings.Style > 0) {
		gasA = D3DXVECTOR3(style.a[0], style.a[1], style.a[2]) / 255.0f;
		gasB = D3DXVECTOR3(style.b[0], style.b[1], style.b[2]) / 255.0f;
	}
	Constants.Data = D3DXVECTOR4(night, (float)phase, Settings.Nebula, Settings.Stars * style.stars);
	Constants.Shape = D3DXVECTOR4(Settings.Galaxy, Settings.HorizonBlend, pixel, Settings.KeepMoon ? 1.0f : 0.0f);
	Constants.Look = D3DXVECTOR4(Settings.Brightness, Settings.ShootingStars ? 1.0f : 0.0f, 2.0f / TheRenderManager->width, 2.0f / TheRenderManager->height);
	Constants.ColorA = D3DXVECTOR4(FantasyLinear(gasA.x), FantasyLinear(gasA.y), FantasyLinear(gasA.z), 0.0f);
	Constants.ColorB = D3DXVECTOR4(FantasyLinear(gasB.x), FantasyLinear(gasB.y), FantasyLinear(gasB.z), 0.0f);
	const float size = Settings.Moons ? Settings.MoonSize : 0.0f;
	Constants.Masser = MoonAt(hour, 0.0f, 38.0f, 0.085f * size);
	Constants.Secunda = MoonAt(hour, 0.7f, 52.0f, 0.034f * size);
	Constants.MoonLight = D3DXVECTOR4(0.65f, 0.35f, 0.65f, 0.0f);
	Sky* sky = Tes->sky;
	Constants.StockMoon = StockMoon(sky ? sky->masserMoon : nullptr);
	Constants.StockMoonB = StockMoon(sky ? sky->secundaMoon : nullptr);
#ifdef NVR_DEV
	static float logged = 0.0f;
	if (Settings.KeepMoon && (logged += TheFrameRateManager->ElapsedTime) > 10.0f) {
		logged = 0.0f;
		const D3DXVECTOR4& a = Constants.StockMoon; const D3DXVECTOR4& b = Constants.StockMoonB;
		Logger::Log("[Test] stock moon dir %.3f %.3f %.3f radius %.4f | second %.3f %.3f %.3f radius %.4f | night %.2f hour %.2f",
			a.x, a.y, a.z, a.w, b.x, b.y, b.z, b.w, night, hour);
	}
#endif
}

// technique 0: nebulae and galaxy into the half-size buffer; technique 1: stars and moons, blended over the sky
void FantasySkyEffect::RenderSky(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface) {
	if (!Enabled || !Effect || !ShouldRender()) { renderTime = 0.0f; return; }
	TheShaderManager->RenderEffectToRT(Textures.BufferSurface, this, false, 0);
	Device->SetRenderTarget(0, RenderTarget);
	Render(Device, RenderTarget, RenderedSurface, 1, false, SourceSurface);
}
