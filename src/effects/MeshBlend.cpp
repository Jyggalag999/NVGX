#include "MeshBlend.h"

void MeshBlendEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_MeshBlendData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_MeshBlendDebug", &Constants.Debug);
}

void MeshBlendEffect::UpdateSettings() {
	const char* s = "Shaders.MeshBlend.Main";
	Constants.Data.x = std::clamp(TheSettingManager->GetSettingF(s, "Radius"), 1.0f, 60.0f);
	Constants.Data.y = std::clamp(TheSettingManager->GetSettingF(s, "Strength"), 0.0f, 4.0f);
	Constants.Data.z = cosf(std::clamp(TheSettingManager->GetSettingF(s, "NormalThreshold"), 5.0f, 85.0f) * 3.14159265f / 180.0f);
	Constants.Data.w = std::clamp(TheSettingManager->GetSettingF(s, "MaxDistance"), 200.0f, 20000.0f);
	Constants.Debug = D3DXVECTOR4((float)std::clamp(TheSettingManager->GetSettingI(s, "DebugView"), 0, 1), 0.0f, 0.0f, 0.0f);
}

bool MeshBlendEffect::ShouldRender() {
	return !TheSettingManager->Original() && Constants.Data.y > 0.0f && !TheShaderManager->GameState.isUnderwater;
}
