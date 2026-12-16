#include "Sky.h"

void SkyShaders::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_SkyData", &Constants.SkyData);
	TheShaderManager->RegisterConstant("TESR_CloudData", &Constants.CloudData);
	TheShaderManager->RegisterConstant("TESR_SunsetColor", &Constants.SunsetColor);
	TheShaderManager->RegisterConstant("TESR_SunDiskTint", &Constants.SunDiskTint);
	TheShaderManager->RegisterConstant("TESR_SunDiskForce", &Constants.SunDiskForce);
	TheShaderManager->RegisterConstant("TESR_PhysSky", &Constants.PhysSky);
	TheShaderManager->RegisterConstant("TESR_PhysSkySun", &Constants.PhysSkySun);
	TheShaderManager->RegisterConstant("TESR_SkyTint", &Constants.SkyTint);
}

// ---- physical sky (p84 port): the CPU side only matches the physical sky's brightness to the game's sky ----
namespace PhysAtmosphere {
	static const float Ground = 6360000.0f, Top = 6460000.0f;
	static const D3DXVECTOR3 Rayleigh(5.802e-6f, 13.558e-6f, 33.1e-6f);
	static const float RayleighH = 8000.0f, MieScatter = 3.996e-6f, MieExtinct = 4.44e-6f, MieH = 1200.0f, MieG = 0.8f;
	static const D3DXVECTOR3 Ozone(0.650e-6f, 1.881e-6f, 0.085e-6f);
	static const float OzoneColumn = 15000.0f, Pi = 3.14159265f;

	static float Chapman(float X, float h, float cosChi) {
		const float c = sqrtf(X + h);
		if (cosChi >= 0.0f) return c / (c * cosChi + 1.0f) * exp2f(-h);
		const float x0 = sqrtf(1.0f - cosChi * cosChi) * (X + h);
		return 2.0f * sqrtf(x0) * exp2f((std::min)(X - x0, 120.0f)) - c / (1.0f - c * cosChi) * exp2f(-h);
	}

	static D3DXVECTOR3 Exp(const D3DXVECTOR3& v) { return D3DXVECTOR3(expf(v.x), expf(v.y), expf(v.z)); }
	static D3DXVECTOR3 Mul(const D3DXVECTOR3& a, const D3DXVECTOR3& b) { return D3DXVECTOR3(a.x * b.x, a.y * b.y, a.z * b.z); }

	static D3DXVECTOR3 SunDepth(float r, float cosChi, float haze) {
		const float alt = r - Ground, hR = RayleighH * 0.693147f, hM = MieH * 0.693147f;
		const float chR = Chapman(Ground / hR, alt / hR, cosChi), chM = Chapman(Ground / hM, alt / hM, cosChi);
		const float airmass = chR / (std::max)(expf(-alt / RayleighH), 1e-6f);
		const float mie = MieExtinct * haze * MieH * chM;
		return Rayleigh * (RayleighH * chR) + D3DXVECTOR3(mie, mie, mie) + Ozone * (OzoneColumn * airmass);
	}

	static D3DXVECTOR3 Radiance(const D3DXVECTOR3& dir, const D3DXVECTOR3& sunDir, float camAlt, float haze) {
		const float r0 = Ground + camAlt, mu = dir.z;
		float tMax = -r0 * mu + sqrtf((std::max)(r0 * r0 * (mu * mu - 1.0f) + Top * Top, 0.0f));
		const float discGround = r0 * r0 * (mu * mu - 1.0f) + Ground * Ground;
		if (mu < 0.0f && discGround >= 0.0f) tMax = -r0 * mu - sqrtf(discGround);
		const float nu = D3DXVec3Dot(&dir, &sunDir);
		const float phaseR = 3.0f / (16.0f * Pi) * (1.0f + nu * nu);
		const float g2 = MieG * MieG;
		const float phaseM = 3.0f / (8.0f * Pi) * ((1.0f - g2) * (1.0f + nu * nu)) / ((2.0f + g2) * powf((std::max)(1.0f + g2 - 2.0f * MieG * nu, 1e-4f), 1.5f));
		D3DXVECTOR3 depth(0.0f, 0.0f, 0.0f), sumR(0.0f, 0.0f, 0.0f), sumM(0.0f, 0.0f, 0.0f);
		for (int i = 0; i < 12; i++) {
			const float s0 = i / 12.0f, s1 = (i + 1) / 12.0f, t0 = tMax * s0 * s0, t1 = tMax * s1 * s1, dt = t1 - t0;
			const D3DXVECTOR3 p = D3DXVECTOR3(0.0f, 0.0f, r0) + dir * (0.5f * (t0 + t1));
			const float r = D3DXVec3Length(&p), alt = r - Ground;
			const float dR = expf(-alt / RayleighH), dM = expf(-alt / MieH), dO = (std::max)(0.0f, 1.0f - fabsf(alt - 25000.0f) / 15000.0f);
			const float mie = MieExtinct * haze * dM;
			const D3DXVECTOR3 ext = Rayleigh * dR + D3DXVECTOR3(mie, mie, mie) + Ozone * dO;
			const D3DXVECTOR3 T = Exp(-(depth + ext * (0.5f * dt) + SunDepth(r, D3DXVec3Dot(&p, &sunDir) / r, haze)));
			sumR += T * (dR * dt);
			sumM += T * (dM * dt);
			depth += ext * dt;
		}
		return Mul(sumR, Rayleigh) * phaseR + sumM * (MieScatter * haze * phaseM);
	}

	static float Luma(const D3DXVECTOR3& c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }
}

// The piecewise sRGB transfer function, as linearize() in Shaders/Includes/Helpers.hlsl.
static float SkySrgbToLinear(float c) {
	c = (std::max)(c, 0.0f);
	return (c <= 0.04045f) ? (c / 12.92f) : powf((c + 0.055f) / 1.055f, 2.4f);
}
static D3DXVECTOR3 SkyLinearize(const D3DXVECTOR4& c) { return D3DXVECTOR3(SkySrgbToLinear(c.x), SkySrgbToLinear(c.y), SkySrgbToLinear(c.z)); }

// Mirrors GetSunColor / GetSkyColor in Shaders/Includes/Sky.hlsl (kept in step by hand).
static D3DXVECTOR3 EvalGameSky(const D3DXVECTOR3& dir, const D3DXVECTOR4& sunPos, const D3DXVECTOR4& skyData,
	const D3DXVECTOR3& skyC, const D3DXVECTOR3& skyLowC, const D3DXVECTOR3& horizonC,
	const D3DXVECTOR3& sunColor, float sunHeight, float isDayTime) {
	float verticality = powf(fabsf(dir.z * 0.5f + 0.5f), 3.0f);
	float athmosphere = powf(fabsf(1.0f - verticality), 8.0f) * skyData.x;
	float sunDot = (dir.x * sunPos.x + dir.y * sunPos.y + dir.z * sunPos.z) * 0.5f + 0.5f;
	float sunInfluence = powf(fabsf(sunDot), 1.0f / skyData.y);
	D3DXVECTOR3 c = skyLowC + (skyC - skyLowC) * verticality;
	float hz = std::clamp(athmosphere * (0.5f + sunInfluence * 0.5f), 0.0f, 1.0f);
	c = c + (horizonC - c) * hz;
	c += sunColor * (sunInfluence * (1.0f - sunHeight) * athmosphere * skyData.z * isDayTime);
	return c;
}

void SkyShaders::UpdatePhysical() {
	const auto& sc = TheShaderManager->ShaderConst;
	const bool exterior = TheShaderManager->GameState.isExterior;
	D3DXVECTOR3 realSun(sc.SunPosition.x, sc.SunPosition.y, sc.SunPosition.z);
	if (!(exterior && TheShaderManager->GameState.dayLight > 0.5f)) realSun.z = -realSun.z;
	float share = std::clamp((realSun.z + 0.05f) / 0.1f, 0.0f, 1.0f);
	share = share * share * (3.0f - 2.0f * share);
	if (!PhysicalSettings.Enabled || !exterior) share = 0.0f;
	Constants.PhysSky.x = share;
	Constants.PhysSky.z = PhysicalSettings.WeatherTint;
	Constants.PhysSky.w = PhysicalSettings.Haze;
	Constants.PhysSkySun = D3DXVECTOR4(realSun.x, realSun.y, realSun.z, 0.0f);
	if (share <= 0.0f) { lastPhysicalValid = false; return; }

	// Brightness match: the table's radiance is scaled so the dome has the same average luminance as the game's own sky colours.
	// Recomputed only when its inputs change (the sun moves slowly: a tiny move keeps the last result).
	PhysicalInputs inputs = { sc.SunPosition, sc.skyColor, sc.skyLowColor, sc.horizonColor, Constants.SkyData, sc.sunDiskColor, Constants.SunsetColor,
		D3DXVECTOR4(1.0f, PhysicalSettings.Brightness, PhysicalSettings.WeatherTint, PhysicalSettings.Haze), sc.SunAmount.x };
	inputs.sunsetColor.w = 0.0f;
	const bool sunStill = lastPhysicalValid &&
		inputs.sunPos.x * lastPhysical.sunPos.x + inputs.sunPos.y * lastPhysical.sunPos.y + inputs.sunPos.z * lastPhysical.sunPos.z >= 0.9999985f;
	if (sunStill) inputs.sunPos = lastPhysical.sunPos;
	if (lastPhysicalValid && memcmp(&inputs, &lastPhysical, sizeof(inputs)) == 0) return;
	lastPhysical = inputs;
	lastPhysicalValid = true;

	const D3DXVECTOR4& sunPos = sc.SunPosition;
	const D3DXVECTOR3 skyC = SkyLinearize(sc.skyColor), skyLowC = SkyLinearize(sc.skyLowColor), horizonC = SkyLinearize(sc.horizonColor);
	const float sunHeight = (std::max)(sunPos.z, 0.0f);
	const float dayTime = sc.SunAmount.x;
	float isDayTime = std::clamp(dayTime / 0.5f, 0.0f, 1.0f);
	isDayTime = isDayTime * isDayTime * (3.0f - 2.0f * isDayTime);
	const D3DXVECTOR3 sunDisk = SkyLinearize(sc.sunDiskColor), sunsetC = SkyLinearize(Constants.SunsetColor);
	const float sunSet = std::clamp(powf(1.0f - sunHeight, 8.0f), 0.0f, 1.0f) * dayTime;
	const D3DXVECTOR3 sunColor = (1.0f + sunHeight) * sunDisk + sunsetC * (sunSet * Constants.SkyData.x);

	const int STEPS_T = 16, STEPS_P = 32;
	const float dTheta = (D3DX_PI * 0.5f) / STEPS_T, dPhi = (2.0f * D3DX_PI) / STEPS_P;
	static D3DXVECTOR3 physSamples[(16 / 2) * (32 / 2)];
	for (int i = 0; i < STEPS_T / 2; i++) {
		const float theta = (2 * i + 1) * dTheta, st = sinf(theta), ct = cosf(theta);
		for (int j = 0; j < STEPS_P / 2; j++) {
			const float phi = (2 * j + 1) * dPhi;
			D3DXVECTOR3 physDir(st * cosf(phi), st * sinf(phi), (std::max)(ct, 0.002f));
			D3DXVec3Normalize(&physDir, &physDir);
			physSamples[i * (STEPS_P / 2) + j] = PhysAtmosphere::Radiance(physDir, realSun, 300.0f, PhysicalSettings.Haze);
		}
	}
	float gameSum = 0.0f, physSum = 0.0f;
	for (int i = 0; i < STEPS_T; i++) {
		const float theta = (i + 0.5f) * dTheta, st = sinf(theta), ct = cosf(theta), dOmega = st * dTheta * dPhi;
		for (int j = 0; j < STEPS_P; j++) {
			const float phi = (j + 0.5f) * dPhi;
			const D3DXVECTOR3 d(st * cosf(phi), st * sinf(phi), ct);
			physSum += PhysAtmosphere::Luma(physSamples[(i / 2) * (STEPS_P / 2) + j / 2]) * dOmega;
			gameSum += PhysAtmosphere::Luma(EvalGameSky(d, sunPos, Constants.SkyData, skyC, skyLowC, horizonC, sunColor, sunHeight, isDayTime)) * dOmega;
		}
	}
	Constants.PhysSky.y = physSum > 1e-12f ? PhysicalSettings.Brightness * gameSum / physSum : 0.0f;
}

bool SkyShaders::PhysicalLight(D3DXVECTOR4& top, D3DXVECTOR4& horizon) {
	const float share = Constants.PhysSky.x;
	if (!Enabled || !PhysicalSettings.Enabled || share <= 0.0f) return false;
	const auto& sc = TheShaderManager->ShaderConst;
	const D3DXVECTOR3 sun(Constants.PhysSkySun.x, Constants.PhysSkySun.y, Constants.PhysSkySun.z);
	// the horizon is sampled toward the sun, across and away (a quarter, a half, a quarter), a little above it (0.05 rad)
	float sx = sun.x, sy = sun.y;
	const float len = sqrtf(sx * sx + sy * sy);
	if (len > 1e-4f) { sx /= len; sy /= len; }
	else { sx = 1.0f; sy = 0.0f; }
	const float ce = cosf(0.05f), se = sinf(0.05f), haze = PhysicalSettings.Haze;
	const D3DXVECTOR3 zenith = PhysAtmosphere::Radiance(D3DXVECTOR3(0.0f, 0.0f, 1.0f), sun, 300.0f, haze);
	const D3DXVECTOR3 low = PhysAtmosphere::Radiance(D3DXVECTOR3(sx * ce, sy * ce, se), sun, 300.0f, haze) * 0.25f
		+ PhysAtmosphere::Radiance(D3DXVECTOR3(-sy * ce, sx * ce, se), sun, 300.0f, haze) * 0.5f
		+ PhysAtmosphere::Radiance(D3DXVECTOR3(-sx * ce, -sy * ce, se), sun, 300.0f, haze) * 0.25f;
	// the weather's hue, the sky tint and the sky strength, as on the drawn sky
	auto drawn = [&](const D3DXVECTOR3& radiance, const D3DXVECTOR4& weatherColour, D3DXVECTOR4& out) {
		const D3DXVECTOR3 sky = radiance * Constants.PhysSky.y, weather = SkyLinearize(weatherColour);
		const D3DXVECTOR3 hue = weather / (std::max)(PhysAtmosphere::Luma(weather), 1e-6f);
		const D3DXVECTOR3 mixed = sky + (hue * PhysAtmosphere::Luma(sky) - sky) * Constants.PhysSky.z;
		out = D3DXVECTOR4(mixed.x * Constants.SkyTint.x, mixed.y * Constants.SkyTint.y, mixed.z * Constants.SkyTint.z, share);
		out.x *= Constants.SunsetColor.w; out.y *= Constants.SunsetColor.w; out.z *= Constants.SunsetColor.w;
	};
	drawn(zenith, sc.skyColor, top);
	drawn(low, sc.horizonColor, horizon);
	return true;
}

void SkyShaders::UpdateConstants() {
	if (TheShaderManager->Shaders.Tonemapping->Enabled)
		Constants.SunsetColor.w = TheShaderManager->GetTransitionValue(Settings.SkyMultiplierDay, Settings.SkyMultiplierNight, 1.0);
	else
		Constants.SunsetColor.w = 1.0;
	// p84 sky tint (off with OriginalBehaviour); a neutral tint multiplies by 1 = the stock picture
	for (int i = 0; i < 3; i++)
		(&Constants.SkyTint.x)[i] = TheShaderManager->GetTransitionValue((&Settings.TintDay.x)[i], (&Settings.TintNight.x)[i], 1.0f);
	if (Settings.TintKeepsBrightness) {
		const float l = 0.2126f * Constants.SkyTint.x + 0.7152f * Constants.SkyTint.y + 0.0722f * Constants.SkyTint.z;
		if (l > 1e-4f) { Constants.SkyTint.x /= l; Constants.SkyTint.y /= l; Constants.SkyTint.z /= l; }
	}
	UpdatePhysical();
}

void SkyShaders::UpdateSettings() {

	useSunDiskColor = TheSettingManager->GetSettingF("Shaders.Sky.Main", "UseSunDiskColor");
	sunDiskForce = TheSettingManager->GetSettingF("Shaders.Sky.Main", "SunDiskForce") != 0.0f;
	sunDiskForceColor.x = std::clamp(TheSettingManager->GetSettingF("Shaders.Sky.Main", "SunDiskForceR"), 0.0f, 255.0f) / 255.0f;
	sunDiskForceColor.y = std::clamp(TheSettingManager->GetSettingF("Shaders.Sky.Main", "SunDiskForceG"), 0.0f, 255.0f) / 255.0f;
	sunDiskForceColor.z = std::clamp(TheSettingManager->GetSettingF("Shaders.Sky.Main", "SunDiskForceB"), 0.0f, 255.0f) / 255.0f;
	Constants.SunDiskForce = D3DXVECTOR4(sunDiskForceColor.x, sunDiskForceColor.y, sunDiskForceColor.z, sunDiskForce ? 1.0f : 0.0f);
	// the weather's-colour disk path is also what a forced colour goes through
	Constants.SunDiskTint.w = (TheSettingManager->GetSettingF("Shaders.Sky.Main", "SunDiskWeatherColor") != 0.0f || sunDiskForce) ? 1.0f : 0.0f;

	Settings.SkyMultiplierDay = TheSettingManager->GetSettingF("Shaders.Tonemapping.Main", "SkyMultiplier");
	Settings.SkyMultiplierNight = TheSettingManager->GetSettingF("Shaders.Tonemapping.Night", "SkyMultiplier");

	Constants.SkyData.x = TheSettingManager->GetSettingF("Shaders.Sky.Main", "AthmosphereThickness");
	Constants.SkyData.y = TheSettingManager->GetSettingF("Shaders.Sky.Main", "SunInfluence");
	Constants.SkyData.z = TheSettingManager->GetSettingF("Shaders.Sky.Main", "SunStrength");
	Constants.SkyData.w = TheSettingManager->GetSettingF("Shaders.Sky.Main", "StarStrength");

	{
		const bool original = !OurFeatures::Active(OurFeatures::SkyTint);	// stock NVR or the SkyTint switch: no tint
		auto tint = [&](const char* key) { return original ? 1.0f : std::clamp(TheSettingManager->GetSettingF("Shaders.Sky.Main", key), 0.0f, 4.0f); };
		Settings.TintDay = D3DXVECTOR3(tint("TintDayR"), tint("TintDayG"), tint("TintDayB"));
		Settings.TintNight = D3DXVECTOR3(tint("TintNightR"), tint("TintNightG"), tint("TintNightB"));
		Settings.TintKeepsBrightness = TheSettingManager->GetSettingI("Shaders.Sky.Main", "TintKeepsBrightness") != 0;
	}
	PhysicalSettings.Enabled = !TheSettingManager->Original() && TheSettingManager->GetSettingI("Shaders.Sky.Physical", "Enabled") != 0;
	PhysicalSettings.Brightness = std::clamp(TheSettingManager->GetSettingF("Shaders.Sky.Physical", "Brightness"), 0.0f, 4.0f);
	PhysicalSettings.WeatherTint = std::clamp(TheSettingManager->GetSettingF("Shaders.Sky.Physical", "WeatherTint"), 0.0f, 1.0f);
	PhysicalSettings.Haze = std::clamp(TheSettingManager->GetSettingF("Shaders.Sky.Physical", "Haze"), 0.0f, 10.0f);
	lastPhysicalValid = false;

	Constants.CloudData.x = TheSettingManager->GetSettingF("Shaders.Sky.Clouds", "UseNormals");
	//Constants.CloudData.y = TheSettingManager->GetSettingF("Shaders.Sky.Clouds", "SphericalNormals"); // not used much so it's disabled
	Constants.CloudData.z = TheSettingManager->GetSettingF("Shaders.Sky.Clouds", "Transparency");
	Constants.CloudData.w = TheSettingManager->GetSettingF("Shaders.Sky.Clouds", "Brightness");

	Constants.CloudData.y = TheSettingManager->GetSettingF("Shaders.Sky.Main", "StarTwinkle");

	// only add sunset color boost in exteriors
	if (TheShaderManager->GameState.isExterior) {
		Constants.SunsetColor.x = TheSettingManager->GetSettingF("Shaders.Sky.Main", "SunsetR");
		Constants.SunsetColor.y = TheSettingManager->GetSettingF("Shaders.Sky.Main", "SunsetG");
		Constants.SunsetColor.z = TheSettingManager->GetSettingF("Shaders.Sky.Main", "SunsetB");
	}
	else {
		Constants.SunsetColor.x = 0;
		Constants.SunsetColor.y = 0;
		Constants.SunsetColor.z = 0;
	}

}