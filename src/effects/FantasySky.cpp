#include "FantasySky.h"
#include "NightSkyPhoto.h"

// texels square, one tile a frame: the styles from 6 cost more per texel
static int BakeTile(int style) { return style < 6 ? 256 : 128; }

void FantasySkyEffect::RegisterTextures() {
	// the textures themselves are made when the sky is first drawn (22 MB each at 2048x1024, off by default)
	TheTextureManager->RegisterTexture("TESR_FantasyBake", (IDirect3DBaseTexture9**)&Textures.BakeTexture);
	TheTextureManager->RegisterTexture("TESR_FantasyBakeNext", (IDirect3DBaseTexture9**)&Textures.NextTexture);

	// styles 7-9's traced data: small, kept for the whole game
	IDirect3DDevice9* Device = TheRenderManager->device;
	IDirect3DTexture9* staging = nullptr;
	D3DLOCKED_RECT locked;
	if (SUCCEEDED(Device->CreateTexture(256, NIGHT_SKY_PHOTO_ROWS, 1, 0, D3DFMT_A32B32G32R32F, D3DPOOL_SYSTEMMEM, &staging, NULL))
		&& SUCCEEDED(staging->LockRect(0, &locked, NULL, 0))) {
		for (int y = 0; y < NIGHT_SKY_PHOTO_ROWS; y++)
			memcpy((char*)locked.pBits + y * locked.Pitch, NightSkyPhoto + y * 256 * 4, 256 * 4 * sizeof(float));
		staging->UnlockRect(0);
		if (FAILED(Device->CreateTexture(256, NIGHT_SKY_PHOTO_ROWS, 1, 0, D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, &Textures.PhotoTexture, NULL))
			|| FAILED(Device->UpdateTexture(staging, Textures.PhotoTexture)))
			Logger::Log("[ERROR] FantasySky: the data texture of styles 7-9 could not be created");
	}
	if (staging) staging->Release();
	TheTextureManager->RegisterTexture("TESR_FantasyPhoto", (IDirect3DBaseTexture9**)&Textures.PhotoTexture);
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
	Settings.Style = std::clamp(TheSettingManager->GetSettingI(s, "Style"), 0, 11);
	Settings.Speed = value("Speed", 0.0f, 10.0f);
	Settings.ColorA = D3DXVECTOR3(value("ColorAR", 0.0f, 255.0f), value("ColorAG", 0.0f, 255.0f), value("ColorAB", 0.0f, 255.0f)) / 255.0f;
	Settings.ColorB = D3DXVECTOR3(value("ColorBR", 0.0f, 255.0f), value("ColorBG", 0.0f, 255.0f), value("ColorBB", 0.0f, 255.0f)) / 255.0f;
	Settings.BakeSize = std::clamp(TheSettingManager->GetSettingI(s, "BakeSize"), 1, 2);
	Settings.FadeSeconds = value("FadeSeconds", 0.0f, 600.0f);
	Settings.Latitude = value("Latitude", -90.0f, 90.0f);
	Settings.RealDate = TheSettingManager->GetSettingI(s, "RealDate") != 0;
	Settings.CityGlow = value("CityGlow", 0.0f, 3.0f);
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
	TheShaderManager->RegisterConstant("TESR_FantasyBakeData", &Constants.BakeData);
	TheShaderManager->RegisterConstant("TESR_FantasyNextRot0", &Constants.NextRot[0]);
	TheShaderManager->RegisterConstant("TESR_FantasyNextRot1", &Constants.NextRot[1]);
	TheShaderManager->RegisterConstant("TESR_FantasyNextRot2", &Constants.NextRot[2]);
	TheShaderManager->RegisterConstant("TESR_FantasyStarMix", &Constants.StarMix);
	TheShaderManager->RegisterConstant("TESR_FantasyLocal", &Constants.Local);
	TheShaderManager->RegisterConstant("TESR_FantasySun", &Constants.Sun);
	TheShaderManager->RegisterConstant("TESR_FantasyEcliptic", &Constants.Ecliptic);
}

static float FantasyLinear(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }

// The sky styles. The menu's names are in MenuUI.cpp (DrawNamedChoices). Style 0 takes its two colours from the Color keys;
// the deep sky colours are linear light.
struct FantasyStyle {
	float cover, gas, filaments, warp;		// how much of the sky holds gas, its brightness, its bright threads, swirl
	float dust, galaxy, tight, stars;		// dark dust, galaxy brightness, band tightness (low = wide), star count
	float a[3], b[3];						// the two gas colours, 0-255
	float low[3], high[3];
	// styles 6+ (their own bake shaders; the gas columns above are unused):
	float crowd, crowdPerLight;				// star crowding: base and per brightness of the baked gas
	float starGain;							// brightness of the stars in front
	float drift;							// how far the lookup drifts (pictures stay nearly still); 0 for 0-5 = 0.06
};
static const FantasyStyle FantasyStyles[12] = {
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
	// 6 Mojave Milky Way: the real sky for the date and hour
	{  0, 0, 0, 0,   0, 0, 0, 1.15f,   {}, {},   {}, {},   0.0f, 20.0f, 0.6f, 0.0f },
	// 7 pillars
	{  0, 0, 0, 0,   0, 0, 0, 1.0f,    {}, {},   {}, {},   0.15f, 0.0f, 0.9f, 0.008f },
	// 8 cosmic cliffs
	{  0, 0, 0, 0,   0, 0, 0, 1.6f,    {}, {},   {}, {},   0.9f, 1.0f, 0.9f, 0.008f },
	// 9 emission nebula
	{  0, 0, 0, 0,   0, 0, 0, 1.0f,    {}, {},   {}, {},   1.0f, 0.0f, 0.9f, 0.010f },
	// 10 neighbour galaxy
	{  0, 0, 0, 0,   0, 0, 0, 1.0f,    {}, {},   {}, {},   0.05f, 6.0f, 0.9f, 0.008f },
	// 11 galactic heart
	{  0, 0, 0, 0,   0, 0, 0, 1.6f,    {}, {},   {}, {},   0.1f, 4.0f, 0.9f, 0.012f },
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
	if (!TheShaderManager->GameState.isExterior) return false;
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
	turnRows[0] = D3DXVECTOR4(rotation._11, rotation._12, rotation._13, 0.0f);
	turnRows[1] = D3DXVECTOR4(rotation._21, rotation._22, rotation._23, 0.0f);
	turnRows[2] = D3DXVECTOR4(rotation._31, rotation._32, rotation._33, 0.0f);
	UpdateRealSky(hour);

	// the animation angle: 0.02 rad/s at Speed 1; wraps at 20 pi, a whole turn of every rate the shader uses
	flow = fmod(flow + (double)TheFrameRateManager->ElapsedTime * 0.02 * Settings.Speed, 62.83185307);
	Constants.Data = D3DXVECTOR4(night, (float)phase, Settings.Nebula, 0.0f);
	const float pixel = 2.0f / (TheRenderManager->projMatrix._11 * TheRenderManager->width);
	Constants.Shape = D3DXVECTOR4(Settings.Galaxy, Settings.HorizonBlend, pixel, Settings.KeepMoon ? 1.0f : 0.0f);
	Constants.Look = D3DXVECTOR4(Settings.Brightness, Settings.ShootingStars ? 1.0f : 0.0f, 2.0f / TheRenderManager->width, 2.0f / TheRenderManager->height);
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

FantasySkyEffect::BakeKey FantasySkyEffect::WantedKey() const {
	BakeKey key;
	memset(&key, 0, sizeof(key));	// compared byte for byte
	key.style = Settings.Style;
	key.width = Settings.BakeSize == 1 ? 1024 : 2048;
	if (Settings.Style >= 6) { key.effect = Effect; return key; }	// nothing of theirs is a setting
	if (Settings.Style == 0) { key.colorA = Settings.ColorA; key.colorB = Settings.ColorB; }
	else {
		const FantasyStyle& style = FantasyStyles[Settings.Style];
		key.colorA = D3DXVECTOR3(style.a[0], style.a[1], style.a[2]) / 255.0f;
		key.colorB = D3DXVECTOR3(style.b[0], style.b[1], style.b[2]) / 255.0f;
	}
	key.nebula = Settings.Nebula;
	key.galaxy = Settings.Galaxy;
	key.effect = Effect;
	return key;
}

void FantasySkyEffect::ReleaseBakeTextures() {
	auto release = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
	release(Textures.BakeSurface); release(Textures.BakeTexture);
	release(Textures.NextSurface); release(Textures.NextTexture);
	haveBake = baking = fading = false;
}

// with mips: the water's dome reads a smaller level
bool FantasySkyEffect::CreateBakeTextures(int width) {
	IDirect3DDevice9* Device = TheRenderManager->device;
	ReleaseBakeTextures();
	auto create = [&](IDirect3DTexture9** texture, IDirect3DSurface9** surface) {
		if (FAILED(Device->CreateTexture(width, width / 2, 0, D3DUSAGE_RENDERTARGET | D3DUSAGE_AUTOGENMIPMAP, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, texture, NULL))) return false;
		return SUCCEEDED((*texture)->GetSurfaceLevel(0, surface));
	};
	if (create(&Textures.BakeTexture, &Textures.BakeSurface) && create(&Textures.NextTexture, &Textures.NextSurface)) return true;
	ReleaseBakeTextures();
	Logger::Log("[ERROR] FantasySky: the %ix%i sky bake textures could not be created", width, width / 2);
	return false;
}

// Technique 0 over tiles [first, first + count) of Surface, with the constants of key.
void FantasySkyEffect::BakeTiles(IDirect3DDevice9* Device, IDirect3DSurface9* Surface, const BakeKey& key, int first, int count) {
	const FantasyStyle& style = FantasyStyles[key.style];
	Constants.StyleA = D3DXVECTOR4(style.cover, style.gas, style.filaments, style.warp);
	Constants.StyleB = D3DXVECTOR4(style.dust, style.galaxy, style.tight, (float)flow);
	Constants.ColorA = D3DXVECTOR4(FantasyLinear(key.colorA.x), FantasyLinear(key.colorA.y), FantasyLinear(key.colorA.z), 0.0f);
	Constants.ColorB = D3DXVECTOR4(FantasyLinear(key.colorB.x), FantasyLinear(key.colorB.y), FantasyLinear(key.colorB.z), 0.0f);
	Constants.Data.z = key.nebula;
	Constants.Shape.x = key.galaxy;
	Constants.BakeData = D3DXVECTOR4(0.0f, (float)key.width, 0.0f, 0.0f);
	const int technique = key.style < 6 ? 0 : 3 + key.style - 6;

	// not RenderEffectToRT: setting the target again would reset the scissor rectangle
	auto draw = [&] { Render(Device, Surface, Surface, technique, false, Surface); };
	Device->SetRenderTarget(0, Surface);
	const int size = BakeTile(key.style);
	const int columns = key.width / size;
	if (first == 0 && count >= columns * columns / 2) draw();		// all of it
	else {
		Device->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
		for (int i = first; i < first + count; i++) {
			const RECT rect = { (i % columns) * size, (i / columns) * size, (i % columns + 1) * size, (i / columns + 1) * size };
			Device->SetScissorRect(&rect);
			draw();
		}
		Device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	}

	Constants.Data.z = Settings.Nebula;
	Constants.Shape.x = Settings.Galaxy;
}

// Keeps a baked sky matching the settings. With nothing to show, or after the sky was not drawn for a while (load
// screen, daytime, indoors), the whole bake is drawn at once; otherwise a tile a frame into the second texture and then a
// cross-fade, FadeSeconds long (one second while the menu is open, so edits show).
void FantasySkyEffect::UpdateBake(IDirect3DDevice9* Device) {
	const BakeKey wanted = WantedKey();
	const ULONGLONG now = GetTickCount64();
	const bool gap = now - lastDrawn > 500;
	lastDrawn = now;

	if (!Textures.BakeTexture || (haveBake && wanted.width != shownKey.width)) {
		if (wanted.width == failedWidth) return;
		if (!CreateBakeTextures(wanted.width)) { failedWidth = wanted.width; return; }
	}
	auto tiles = [](const BakeKey& key) { return (key.width / BakeTile(key.style)) * (key.width / 2 / BakeTile(key.style)); };
	auto same = [](const BakeKey& a, const BakeKey& b) { return !memcmp(&a, &b, sizeof(BakeKey)); };
	auto swap = [&] {
		std::swap(Textures.BakeTexture, Textures.NextTexture);
		std::swap(Textures.BakeSurface, Textures.NextSurface);
		shownKey = nextKey;
		fading = false;
		fade = 0.0f;
	};

	if (gap && fading) swap();
	// another style shows at once, also in the middle of a fade; only colour, seed and the like fade in
	if (!haveBake || wanted.style != shownKey.style || (gap && !same(wanted, shownKey))) {
		BakeTiles(Device, Textures.BakeSurface, wanted, 0, tiles(wanted));
		shownKey = wanted;
		haveBake = true;
		baking = fading = false;
		fade = 0.0f;
	}
	else if (fading) {
		const float seconds = TheGameMenuManager->Enabled ? (std::min)(Settings.FadeSeconds, 1.0f) : Settings.FadeSeconds;
		fade += seconds > 0.0f ? TheFrameRateManager->ElapsedTime / seconds : 1.0f;
		if (fade >= 1.0f) swap();
	}
	else if (baking) {
		BakeTiles(Device, Textures.NextSurface, nextKey, tile, 1);
		if (++tile >= tiles(nextKey)) { baking = false; fading = true; fade = 0.0f; }
	}
	else if (!same(wanted, shownKey)) {
		nextKey = wanted;
		tile = 0;
		baking = true;
	}
}

// what the lookup and the stars take from the style, blended along with the bakes
void FantasySkyEffect::UpdateSkyConstants() {
	const float t = fading ? fade * fade * (3.0f - 2.0f * fade) : 0.0f;
	const FantasyStyle& from = FantasyStyles[shownKey.style];
	const FantasyStyle& to = FantasyStyles[fading ? nextKey.style : shownKey.style];
	auto mix = [t](float a, float b) { return a + (b - a) * t; };
	Constants.SkyLow = D3DXVECTOR4(mix(from.low[0], to.low[0]), mix(from.low[1], to.low[1]), mix(from.low[2], to.low[2]), 0.0f);
	Constants.SkyHigh = D3DXVECTOR4(mix(from.high[0], to.high[0]), mix(from.high[1], to.high[1]), mix(from.high[2], to.high[2]), 0.0f);
	Constants.Data.w = Settings.Stars * mix(from.stars, to.stars);
	Constants.StyleB.w = (float)flow;
	Constants.BakeData = D3DXVECTOR4(t, (float)shownKey.width, 0.0f, 0.0f);

	const int a = shownKey.style, b = fading ? nextKey.style : shownKey.style;
	FrameRows(a, Constants.Rot);
	FrameRows(b, Constants.NextRot);
	// styles 6+ crowd and dim the stars from their bake; blend towards whichever side uses it
	const float fromA = a >= 6 ? 1.0f : 0.0f, fromB = b >= 6 ? 1.0f : 0.0f;
	const float share = mix(fromA, fromB);
	const FantasyStyle& baseA = a >= 6 ? from : to;
	const FantasyStyle& baseB = b >= 6 ? to : from;
	Constants.StarMix = D3DXVECTOR4(mix(baseA.crowd, baseB.crowd), mix(baseA.crowdPerLight, baseB.crowdPerLight), share,
		mix(baseA.starGain, baseB.starGain));
	Constants.Local.x = mix(a == 6 ? 1.0f : 0.0f, b == 6 ? 1.0f : 0.0f);
	Constants.Local.w = mix(a < 6 ? 0.06f : from.drift, b < 6 ? 0.06f : to.drift);
}

void FantasySkyEffect::FrameRows(int style, D3DXVECTOR4* rows) const {
	if (style < 6) memcpy(rows, turnRows, sizeof(turnRows));
	else if (style == 6) memcpy(rows, galacticRows, sizeof(galacticRows));
	else {	// pictures stand level, their feature due north
		rows[0] = D3DXVECTOR4(1.0f, 0.0f, 0.0f, 0.0f);
		rows[1] = D3DXVECTOR4(0.0f, 1.0f, 0.0f, 0.0f);
		rows[2] = D3DXVECTOR4(0.0f, 0.0f, 1.0f, 0.0f);
	}
}

// Style 6: where the galaxy, the sun and the ecliptic stand for the date, local solar time and latitude.
void FantasySkyEffect::UpdateRealSky(float hour) {
	static const int before[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
	int month = 6, date = 15;	// 0-based month: mid July
	if (Settings.RealDate) {
		TimeGlobals* time = TimeGlobals::Get();
		month = std::clamp((int)time->GameMonth->data, 0, 11);
		date = std::clamp((int)time->GameDay->data, 1, 31);
	}
	const float deg = 0.01745329f, obliquity = 23.44f * deg, latitude = Settings.Latitude * deg;
	const float sunLon = (280.46f + 0.98565f * (before[month] + date - 0.5f)) * deg;	// mean longitude is close enough
	const D3DXVECTOR3 sunEq(cosf(sunLon), sinf(sunLon) * cosf(obliquity), sinf(sunLon) * sinf(obliquity));
	const float sidereal = atan2f(sunEq.y, sunEq.x) + (hour - 12.0f) * 15.0f * deg;
	const float cl = cosf(latitude), sl = sinf(latitude), ct = cosf(sidereal), st = sinf(sidereal);
	const D3DXVECTOR3 up(cl * ct, cl * st, sl), east(-st, ct, 0.0f), north(-sl * ct, -sl * st, cl);
	auto local = [&](const D3DXVECTOR3& q) { return D3DXVECTOR4(D3DXVec3Dot(&q, &east), D3DXVec3Dot(&q, &north), D3DXVec3Dot(&q, &up), 0.0f); };
#ifdef NVR_DEV
	static float logged = 0.0f;
	if (Settings.Style == 6 && (logged -= TheFrameRateManager->ElapsedTime) <= 0.0f) {
		logged = 30.0f;
		Logger::Log("[Test] real sky: month %i day %i hour %.2f latitude %.1f", month, date, hour, Settings.Latitude);
	}
#endif
	// the galactic axes in equatorial coordinates (J2000)
	galacticRows[0] = local(D3DXVECTOR3(-0.054875560f, -0.873437090f, -0.483835015f));
	galacticRows[1] = local(D3DXVECTOR3(0.494109428f, -0.444829630f, 0.746982244f));
	galacticRows[2] = local(D3DXVECTOR3(-0.867666149f, -0.198076373f, 0.455983776f));
	Constants.Sun = local(sunEq);
	Constants.Ecliptic = local(D3DXVECTOR3(0.0f, -sinf(obliquity), cosf(obliquity)));
	// zodiacal light only in the first and last hours of night (sun 15 to 40 degrees down)
	const float depth = -asinf(std::clamp(Constants.Sun.z, -1.0f, 1.0f)) / deg;
	Constants.Local.y = std::clamp((depth - 10.0f) / 6.0f, 0.0f, 1.0f) * std::clamp((45.0f - depth) / 15.0f, 0.0f, 1.0f);
	Constants.Local.z = Settings.CityGlow;
}

// technique 0: the sky bake (when needed); technique 1: the sky, stars and moons, blended over the sky pixels
void FantasySkyEffect::RenderSky(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface) {
	if (!Enabled || !Effect || !ShouldRender()) { renderTime = 0.0f; return; }
	UpdateBake(Device);
	Device->SetRenderTarget(0, RenderTarget);
	if (!haveBake) return;
	UpdateSkyConstants();
	Render(Device, RenderTarget, RenderedSurface, 1, false, SourceSurface);
}
