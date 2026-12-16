#include "PBR.h"

void PBRShaders::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_PBRData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_PBRExtraData", &Constants.ExtraData);
	TheShaderManager->RegisterConstant("TESR_PBRAmbientData", &Constants.AmbientData);
	TheShaderManager->RegisterConstant("TESR_PBRMetal", &Constants.Metal);
	TheShaderManager->RegisterConstant("TESR_PBRMetalLook", &Constants.MetalLook);
	TheShaderManager->RegisterConstant("TESR_Foliage", &Foliage);
	TheShaderManager->RegisterConstant("TESR_HairData", &HairData);
	TheShaderManager->RegisterConstant("TESR_HairData2", &HairData2);
	// per-object material rules (c197-c199): MaterialRulesDraw uploads them after each bind; these are the "no rule" values a bind starts from
	TheShaderManager->RegisterConstant("TESR_MaterialRule", &MaterialRule);
	TheShaderManager->RegisterConstant("TESR_MaterialRough", &MaterialRough);
	TheShaderManager->RegisterConstant("TESR_MaterialTint", &MaterialTint);
}


void PBRShaders::UpdateSettings() {
	{
		// Metal and material rules (p84 port). MetalOn turns the colour/mask metal guess on for every textured object; the rules decide per texture.
		const bool mode2 = !TheSettingManager->Original() && TheSettingManager->GetSettingI("Shaders.PBR.Main", "Mode") == 2;	// mode 2 forces MetalOn + MaterialRules on
		const bool metalOn = !TheSettingManager->Original() && (mode2 || TheSettingManager->GetSettingI("Shaders.PBR.Metal", "MetalOn") != 0);	// Compat.OriginalBehaviour forces the p84 ports off
		Constants.Metal.x = metalOn ? std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Metal", "World"), 0.0f, 1.0f) : 0.0f;
		Constants.Metal.y = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Metal", "GreyMetal"), 0.0f, 1.0f);
		Constants.Metal.z = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Metal", "ColourStart"), 0.0f, 1.0f);
		Constants.Metal.w = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Metal", "ColourEnd"), 0.0f, 1.0f);
		Constants.MetalLook.x = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Metal", "Roughness"), 0.05f, 1.0f);
		Constants.MetalLook.y = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Metal", "PolishedRoughness"), 0.05f, 1.0f);
		Constants.MetalLook.z = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Metal", "Reflections"), 0.0f, 4.0f);
		MaterialRulesSettings.Enabled = !TheSettingManager->Original() && (mode2 || TheSettingManager->GetSettingI("Shaders.PBR.MaterialRules", "Enabled") != 0);
		MaterialRulesSettings.DebugView = TheSettingManager->GetSettingI("Shaders.PBR.MaterialRules", "DebugView") != 0;
		MaterialRulesSettings.LogMatches = TheSettingManager->GetSettingI("Shaders.PBR.MaterialRules", "LogMatches") != 0;
		MaterialRulesSettings.MetalOn = metalOn;
		MaterialRough.z = MaterialRulesSettings.Enabled && MaterialRulesSettings.DebugView ? 1.0f : 0.0f;
	}
	{
		HairData.x = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Hair", "PrimaryShift"), -1.0f, 1.0f);
		HairData.y = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Hair", "SecondaryShift"), -1.0f, 1.0f);
		HairData.z = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Hair", "PrimaryGloss"), 1.0f, 500.0f);
		HairData.w = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Hair", "SecondaryGloss"), 1.0f, 500.0f);
		HairData2.x = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Hair", "PrimaryStrength"), 0.0f, 4.0f);
		HairData2.y = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Hair", "SecondaryStrength"), 0.0f, 4.0f);
		HairData2.z = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Hair", "Softness"), 0.0f, 1.0f);
		const bool hairOn = !TheSettingManager->Original() && TheSettingManager->GetSettingI("Shaders.PBR.Hair", "Enabled") != 0;
		const float axis = TheSettingManager->GetSettingI("Shaders.PBR.Hair", "StrandAxis") == 1 ? 2.0f : 1.0f;
		HairData2.w = !hairOn ? 0.0f : (TheSettingManager->GetSettingI("Shaders.PBR.Hair", "DebugView") != 0 ? -axis : axis);
	}
	Foliage.x = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Foliage", "MipScale"), 0.0f, 2.0f);
	Foliage.y = std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Foliage", "TexSizeGuess"), 64.0f, 8192.0f);
	Foliage.z = TheSettingManager->Original() ? 0.0f : (float)std::clamp(TheSettingManager->GetSettingI("Shaders.PBR.Foliage", "Mode"), 0, 2);
	SkinRoughness = TheSettingManager->Original() ? 0.0f : std::clamp(TheSettingManager->GetSettingF("Shaders.PBR.Main", "SkinRoughness"), 0.0f, 1.0f);
	Settings.Default.Saturation = TheSettingManager->GetSettingF("Shaders.PBR.Main", "Saturation");
	Settings.Default.Metallicness = TheSettingManager->GetSettingF("Shaders.PBR.Main", "Metallicness");
	Settings.Default.Roughness = TheSettingManager->GetSettingF("Shaders.PBR.Main", "Roughness");
	Settings.Default.LightScale = TheSettingManager->GetSettingF("Shaders.PBR.Main", "LightingScale");
	Settings.Default.AmbientScale = TheSettingManager->GetSettingF("Shaders.PBR.Main", "AmbientScale");
	Settings.Default.HemisphereStrength = TheSettingManager->GetSettingF("Shaders.PBR.Main", "HemisphereStrength");
	Settings.Default.AmbientSpecular = TheSettingManager->GetSettingF("Shaders.PBR.Main", "AmbientSpecular");
	Settings.LinearLighting = TheSettingManager->GetSettingI("Shaders.PBR.Main", "LinearLighting") != 0;
	Settings.DebugView = TheSettingManager->GetSettingI("Shaders.PBR.Main", "DebugView");
	Settings.SpecularLevel = TheSettingManager->GetSettingF("Shaders.PBR.Main", "SpecularLevel");
	Settings.GlossInfluence = TheSettingManager->GetSettingF("Shaders.PBR.Main", "GlossInfluence");

	Settings.Rain.Saturation = TheSettingManager->GetSettingF("Shaders.PBR.Rain", "Saturation");
	Settings.Rain.Metallicness = TheSettingManager->GetSettingF("Shaders.PBR.Rain", "Metallicness");
	Settings.Rain.Roughness = TheSettingManager->GetSettingF("Shaders.PBR.Rain", "Roughness");
	Settings.Rain.LightScale = TheSettingManager->GetSettingF("Shaders.PBR.Rain", "LightingScale");
	Settings.Rain.AmbientScale = TheSettingManager->GetSettingF("Shaders.PBR.Rain", "AmbientScale");
	Settings.Rain.HemisphereStrength = TheSettingManager->GetSettingF("Shaders.PBR.Rain", "HemisphereStrength");
	Settings.Rain.AmbientSpecular = TheSettingManager->GetSettingF("Shaders.PBR.Rain", "AmbientSpecular");

	Settings.Night.Saturation = TheSettingManager->GetSettingF("Shaders.PBR.Night", "Saturation");
	Settings.Night.Metallicness = TheSettingManager->GetSettingF("Shaders.PBR.Night", "Metallicness");
	Settings.Night.Roughness = TheSettingManager->GetSettingF("Shaders.PBR.Night", "Roughness");
	Settings.Night.LightScale = TheSettingManager->GetSettingF("Shaders.PBR.Night", "LightingScale");
	Settings.Night.AmbientScale = TheSettingManager->GetSettingF("Shaders.PBR.Night", "AmbientScale");
	Settings.Night.HemisphereStrength = TheSettingManager->GetSettingF("Shaders.PBR.Night", "HemisphereStrength");
	Settings.Night.AmbientSpecular = TheSettingManager->GetSettingF("Shaders.PBR.Night", "AmbientSpecular");

	Settings.NightRain.Saturation = TheSettingManager->GetSettingF("Shaders.PBR.NightRain", "Saturation");
	Settings.NightRain.Metallicness = TheSettingManager->GetSettingF("Shaders.PBR.NightRain", "Metallicness");
	Settings.NightRain.Roughness = TheSettingManager->GetSettingF("Shaders.PBR.NightRain", "Roughness");
	Settings.NightRain.LightScale = TheSettingManager->GetSettingF("Shaders.PBR.NightRain", "LightingScale");
	Settings.NightRain.AmbientScale = TheSettingManager->GetSettingF("Shaders.PBR.NightRain", "AmbientScale");
	Settings.NightRain.HemisphereStrength = TheSettingManager->GetSettingF("Shaders.PBR.NightRain", "HemisphereStrength");
	Settings.NightRain.AmbientSpecular = TheSettingManager->GetSettingF("Shaders.PBR.NightRain", "AmbientSpecular");

	Settings.Interiors.Saturation = TheSettingManager->GetSettingF("Shaders.PBR.Interiors", "Saturation");
	Settings.Interiors.Metallicness = TheSettingManager->GetSettingF("Shaders.PBR.Interiors", "Metallicness");
	Settings.Interiors.Roughness = TheSettingManager->GetSettingF("Shaders.PBR.Interiors", "Roughness");
	Settings.Interiors.LightScale = TheSettingManager->GetSettingF("Shaders.PBR.Interiors", "LightingScale");
	Settings.Interiors.AmbientScale = TheSettingManager->GetSettingF("Shaders.PBR.Interiors", "AmbientScale");
	Settings.Interiors.HemisphereStrength = TheSettingManager->GetSettingF("Shaders.PBR.Interiors", "HemisphereStrength");
	Settings.Interiors.AmbientSpecular = TheSettingManager->GetSettingF("Shaders.PBR.Interiors", "AmbientSpecular");
}

void PBRShaders::UpdateConstants() {
	Foliage.w = TheShaderManager->Effects.TAA ? (float)TheShaderManager->Effects.TAA->FrameIndex() : 0.0f;

	// get max value between rain animator and puddle animator
	float rainFactor = max(TheShaderManager->Effects.WetWorld->Constants.Data.x, TheShaderManager->Effects.WetWorld->Constants.Data.z);

	Constants.ExtraData.x = std::lerp(TheShaderManager->GetTransitionValue(Settings.Default.Saturation, Settings.Night.Saturation, Settings.Interiors.Saturation),
		TheShaderManager->GetTransitionValue(Settings.Rain.Saturation, Settings.NightRain.Saturation, Settings.Interiors.Saturation), rainFactor);

	Constants.ExtraData.y = (float)Settings.DebugView;
	Constants.ExtraData.z = Settings.SpecularLevel;
	Constants.ExtraData.w = Settings.GlossInfluence;

	auto blend = [&](float PBRSettings::* m) {
		return std::lerp(TheShaderManager->GetTransitionValue(Settings.Default.*m, Settings.Night.*m, Settings.Interiors.*m),
			TheShaderManager->GetTransitionValue(Settings.Rain.*m, Settings.NightRain.*m, Settings.Interiors.*m), rainFactor);
	};
	Constants.AmbientData.x = blend(&PBRSettings::HemisphereStrength);
	Constants.AmbientData.y = blend(&PBRSettings::AmbientSpecular);
	Constants.AmbientData.z = Settings.LinearLighting ? 1.0f : 0.0f;
	Constants.AmbientData.w = TheShaderManager->GetTransitionValue(1.0f, 1.0f, 0.0f);

	Constants.Data.x = std::lerp(TheShaderManager->GetTransitionValue(Settings.Default.Metallicness, Settings.Night.Metallicness, Settings.Interiors.Metallicness),
		TheShaderManager->GetTransitionValue(Settings.Rain.Metallicness, Settings.NightRain.Metallicness, Settings.Interiors.Metallicness), rainFactor);
	Constants.Data.y = std::lerp(TheShaderManager->GetTransitionValue(Settings.Default.Roughness, Settings.Night.Roughness, Settings.Interiors.Roughness),
		TheShaderManager->GetTransitionValue(Settings.Rain.Roughness, Settings.NightRain.Roughness, Settings.Interiors.Roughness), rainFactor);

	Constants.Data.z = std::lerp(TheShaderManager->GetTransitionValue(Settings.Default.LightScale, Settings.Night.LightScale, Settings.Interiors.LightScale),
		TheShaderManager->GetTransitionValue(Settings.Rain.LightScale, Settings.NightRain.LightScale, Settings.Interiors.LightScale), rainFactor);
	Constants.Data.w = std::lerp(TheShaderManager->GetTransitionValue(Settings.Default.AmbientScale, Settings.Night.AmbientScale, Settings.Interiors.AmbientScale),
		TheShaderManager->GetTransitionValue(Settings.Rain.AmbientScale, Settings.NightRain.AmbientScale, Settings.Default.AmbientScale), rainFactor);
};
