#include <algorithm>

#include "GrassLighting.h"

void GrassLightingShaders::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_GrassLight", &Light);
	TheShaderManager->RegisterConstant("TESR_GrassFoliage", &Foliage);
}

void GrassLightingShaders::UpdateSettings() {
	const char* main = "Shaders.GrassLighting.Main";
	Light.x = std::clamp(TheSettingManager->GetSettingF(main, "Translucency"), 0.0f, 2.0f);
	Light.y = std::clamp(TheSettingManager->GetSettingF(main, "TransmissionBalance"), 0.0f, 1.0f);
	Light.z = std::clamp(TheSettingManager->GetSettingF(main, "CanopyOcclusion"), 0.0f, 1.0f);
	Light.w = 0.0f;

	const char* foliage = "Shaders.GrassLighting.Foliage";
	Foliage.x = std::clamp(TheSettingManager->GetSettingF(foliage, "MipScale"), 0.0f, 2.0f);
	Foliage.y = std::clamp(TheSettingManager->GetSettingF(foliage, "TexSizeGuess"), 64.0f, 8192.0f);
	Foliage.z = TheSettingManager->Original() ? 0.0f : (float)std::clamp(TheSettingManager->GetSettingI(foliage, "Mode"), 0, 2);
}

void GrassLightingShaders::UpdateConstants() {
	Foliage.w = TheShaderManager->Effects.TAA ? (float)TheShaderManager->Effects.TAA->FrameIndex() : 0.0f;
}
