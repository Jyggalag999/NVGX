#include "SunGlare.h"
#include "CloudCommon.h"
#include "HorizonClouds.h"

void SunGlareEffect::RegisterTextures() {
	TheTextureManager->InitTexture("TESR_SunGlareVisibility", &Textures.VisibilityTexture, &Textures.VisibilitySurface, 1, 1, D3DFMT_A16B16G16R16F);
	fresh = true;
}

void SunGlareEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_SunGlareData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_SunGlareLens", &Constants.Lens);
	TheShaderManager->RegisterConstant("TESR_SunGlareColor", &Constants.Color);
}

void SunGlareEffect::UpdateSettings() {
	const char* s = "Shaders.SunGlare.Main";
	auto value = [&](const char* key, float low, float high) { return std::clamp(TheSettingManager->GetSettingF(s, key), low, high); };
	Settings.Intensity = value("Intensity", 0.0f, 4.0f);
	Settings.Glow = value("Glow", 0.0f, 4.0f);
	Settings.Starburst = value("Starburst", 0.0f, 4.0f);
	Settings.Spikes = std::clamp(TheSettingManager->GetSettingI(s, "Spikes"), 4, 16);
	Settings.Ghosts = value("Ghosts", 0.0f, 4.0f);
	Settings.Ring = value("Ring", 0.0f, 4.0f);
	Settings.Streak = value("Streak", 0.0f, 4.0f);
	Settings.WeatherGlare = TheSettingManager->GetSettingI(s, "WeatherGlare") != 0;
}

static float SunGlareLinear(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }

bool SunGlareEffect::ShouldRender() {
	if (TheSettingManager->Original() || Settings.Intensity <= 0.0f || !Textures.VisibilitySurface) return false;
	if (!TheShaderManager->GameState.isExterior || TheShaderManager->GameState.isUnderwater) return false;
	return TheShaderManager->ShaderConst.SunAmount.x > 0.01f && TheShaderManager->ShaderConst.SunDir.z > -0.02f;	// the sun is up
}

void SunGlareEffect::UpdateConstants() {
	const float height = std::clamp(TheShaderManager->ShaderConst.SunDir.z / 0.06f, 0.0f, 1.0f);	// fades at the horizon
	const float day = std::clamp(TheShaderManager->ShaderConst.SunAmount.x, 0.0f, 1.0f);
	// the weather's sun glare is low in overcast, rain and dust
	const float weather = Settings.WeatherGlare ? std::clamp(TheShaderManager->ShaderConst.sunGlare * 1.6f, 0.0f, 1.0f) : 1.0f;
	Constants.Data = D3DXVECTOR4(Settings.Intensity * height * day * weather, Settings.Glow, Settings.Starburst, (float)Settings.Spikes);

	const float ease = 1.0f - expf(-TheFrameRateManager->ElapsedTime * 9.0f);
	Constants.Lens = D3DXVECTOR4(Settings.Ghosts, Settings.Ring, Settings.Streak, std::clamp(ease, 0.02f, 1.0f));

	const D3DXVECTOR4 forced = TheShaderManager->Shaders.Sky->Constants.SunDiskForce;	// the Sky page's forced disc colour
	const D3DXVECTOR4& sun = forced.w > 0.5f ? forced : TheShaderManager->ShaderConst.sunColor;
	// the colour's own brightness is the weather's business; keep its tint
	const float peak = (std::max)((std::max)(sun.x, sun.y), (std::max)(sun.z, 0.05f));
	Constants.Color = D3DXVECTOR4(SunGlareLinear((std::min)(sun.x / peak, 1.0f)), SunGlareLinear((std::min)(sun.y / peak, 1.0f)),
		SunGlareLinear((std::min)(sun.z / peak, 1.0f)), 0.0f);
	// the cloud buffer is only current while the volumetric clouds are drawn
	VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds;
	const HorizonCloudsEffect* horizon = TheShaderManager->Effects.HorizonClouds;	// its buffer stands in while it is the renderer
	Constants.Color.w = (CloudCommon::HorizonActive ? horizon->RecentlyDrawn() : clouds && clouds->Enabled && clouds->Effect && clouds->ShouldRender()) ? 1.0f : 0.0f;
}

// technique 0: how much of the sun shows, eased into the 1x1 target; technique 1: the glare onto the picture
void SunGlareEffect::RenderGlare(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface) {
	if (!Enabled || !Effect || !ShouldRender()) { renderTime = 0.0f; fresh = true; return; }
	if (fresh) {
		Device->SetRenderTarget(0, Textures.VisibilitySurface);
		Device->Clear(0L, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(0, 0, 0, 0), 1.0f, 0L);
		fresh = false;
	}
	TheShaderManager->RenderEffectToRT(Textures.VisibilitySurface, this, false, 0);
	Device->SetRenderTarget(0, RenderTarget);
	Render(Device, RenderTarget, RenderedSurface, 1, false, SourceSurface);
}
