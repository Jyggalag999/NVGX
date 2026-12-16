#include "Specular.h"
#include "../core/GpuProfiler.h"
#include "../core/DxvkExt.h"

void SpecularEffect::RegisterTextures() {
	TheTextureManager->RegisterTexture("TESR_SpecularBlurred", (IDirect3DBaseTexture9**)&Blurred);
}

void SpecularEffect::ReleaseBlur() {
	if (BlurTemp) { BlurTemp->Release(); BlurTemp = nullptr; }
	if (Blurred) { Blurred->Release(); Blurred = nullptr; }
	blurWidth = blurHeight = 0;
}

bool SpecularEffect::PrepareBlur() {
	ComputeBlur = false;
	INvgxDxvkExt* ext = DxvkExt::Get();
	if (!BlurSetting || !ext || blurFailed || !Enabled || !Effect || !ShouldRender() ||
		Constants.Data.y < 0.0f || Constants.Data.y > DxvkExt::MaxDepthBlurRadius || !Effect->GetTechnique(1)) {
		if (BlurSetting && ext) DxvkExt::ReportPath("BlurCompute", "Specular", blurFailed ? DxvkExt::Path::Failed : DxvkExt::Path::Pixel);
		return false;
	}

	const UInt32 width = TheRenderManager->width, height = TheRenderManager->height;
	if (!Blurred || blurWidth != width || blurHeight != height) {
		ReleaseBlur();
		if (!DxvkExt::CreateDepthBlur() ||
			FAILED(ext->CreateStorageTexture(width, height, 1, D3DFMT_A16B16G16R16F, &BlurTemp)) ||
			FAILED(ext->CreateStorageTexture(width, height, 1, D3DFMT_A16B16G16R16F, &Blurred))) {
			Logger::Log("[ERROR] : Specular could not set up the compute blur, using the pixel shader");
			ReleaseBlur();
			blurFailed = true;
			return false;
		}
		blurWidth = width;
		blurHeight = height;
		Logger::Log("Specular: blurred in compute, %u x %u", width, height);
	}
	ComputeBlur = true;
	return true;
}

// Between technique 1's highlight and composite: the highlight is the last pass's result (TESR_RenderedBuffer, in the frame
// chain and outside it), the composite reads Blurred.
void SpecularEffect::BeforePass(IDirect3DDevice9* Device, UINT Pass) {
	if (!ComputeBlur || Pass != 1) return;
	GpuScope scope(Device, "Specular.Blur");
	// depth drop 1 and end fade 1000000 as Specular.fx passes them to DepthBlur
	if (!DxvkExt::DepthBlur(TheTextureManager->RenderedTexture, TheShaderManager->Effects.CombineDepth->Textures.CombinedDepthTexture,
		BlurTemp, Blurred, blurWidth, blurHeight, Constants.Data.y, 1.0f, 1000000.0f, TheRenderManager->CameraData.y)) {
		Logger::Log("[ERROR] : Specular compute blur failed, using the pixel shader");
		blurFailed = true;
		DxvkExt::ReportPath("BlurCompute", "Specular", DxvkExt::Path::Failed);
	}
	else DxvkExt::ReportPath("BlurCompute", "Specular", DxvkExt::Path::Compute);
}

void SpecularEffect::UpdateConstants() {

	float rainyPercent = TheShaderManager->Effects.Rain->Constants.Data.x;


	// handle transition by interpolating previous and current weather settings
	Constants.Data.x = std::lerp(Settings.Exterior.SpecLumaTreshold, Settings.Rain.SpecLumaTreshold, rainyPercent);
	Constants.Data.y = std::lerp(Settings.Exterior.BlurMultiplier, Settings.Rain.BlurMultiplier, rainyPercent);
	Constants.Data.z = std::lerp(Settings.Exterior.Glossiness, Settings.Rain.Glossiness, rainyPercent);
	Constants.Data.w = std::lerp(Settings.Exterior.DistanceFade, Settings.Rain.DistanceFade, rainyPercent);
	Constants.EffectStrength.x = std::lerp(Settings.Exterior.SpecularStrength, Settings.Rain.SpecularStrength, rainyPercent);
	Constants.EffectStrength.y = std::lerp(Settings.Exterior.SkyTintStrength, Settings.Rain.SkyTintStrength, rainyPercent);
	Constants.EffectStrength.z = std::lerp(Settings.Exterior.FresnelStrength, Settings.Rain.FresnelStrength, rainyPercent);
	Constants.EffectStrength.w = std::lerp(Settings.Exterior.SkyTintSaturation, Settings.Rain.SkyTintSaturation, rainyPercent);


}

void SpecularEffect::UpdateSettings() {
	BlurSetting = !TheSettingManager->Original() && TheSettingManager->GetSettingI("Shaders.Specular.Main", "BlurCompute") != 0;

	Settings.Exterior.SpecLumaTreshold = TheSettingManager->GetSettingF("Shaders.Specular.Exterior", "SpecLumaTreshold");
	Settings.Exterior.BlurMultiplier = TheSettingManager->GetSettingF("Shaders.Specular.Exterior", "BlurMultiplier");
	Settings.Exterior.Glossiness = TheSettingManager->GetSettingF("Shaders.Specular.Exterior", "Glossiness");
	Settings.Exterior.DistanceFade = TheSettingManager->GetSettingF("Shaders.Specular.Exterior", "DistanceFade");
	Settings.Exterior.SpecularStrength = TheSettingManager->GetSettingF("Shaders.Specular.Exterior", "SpecularStrength");
	Settings.Exterior.SkyTintStrength = TheSettingManager->GetSettingF("Shaders.Specular.Exterior", "SkyTintStrength");
	Settings.Exterior.FresnelStrength = TheSettingManager->GetSettingF("Shaders.Specular.Exterior", "FresnelStrength");
	Settings.Exterior.SkyTintSaturation = TheSettingManager->GetSettingF("Shaders.Specular.Exterior", "SkyTintSaturation");

	Settings.Rain.SpecLumaTreshold = TheSettingManager->GetSettingF("Shaders.Specular.Rain", "SpecLumaTreshold");
	Settings.Rain.BlurMultiplier = TheSettingManager->GetSettingF("Shaders.Specular.Rain", "BlurMultiplier");
	Settings.Rain.Glossiness = TheSettingManager->GetSettingF("Shaders.Specular.Rain", "Glossiness");
	Settings.Rain.DistanceFade = TheSettingManager->GetSettingF("Shaders.Specular.Rain", "DistanceFade");
	Settings.Rain.SpecularStrength = TheSettingManager->GetSettingF("Shaders.Specular.Rain", "SpecularStrength");
	Settings.Rain.SkyTintStrength = TheSettingManager->GetSettingF("Shaders.Specular.Rain", "SkyTintStrength");
	Settings.Rain.FresnelStrength = TheSettingManager->GetSettingF("Shaders.Specular.Rain", "FresnelStrength");
	Settings.Rain.SkyTintSaturation = TheSettingManager->GetSettingF("Shaders.Specular.Rain", "SkyTintSaturation");
}

void SpecularEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_SpecularData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_SpecularEffects", &Constants.EffectStrength);
}

bool SpecularEffect::ShouldRender() { 
	return TheShaderManager->GameState.isExterior && !TheShaderManager->GameState.isUnderwater; 
};
