#include "Rain.h"
#include "../core/GpuProfiler.h"

void RainEffect::UpdateWeatherState() {
	const double now = TheFrameRateManager->Time;
	if (now == lastWeatherUpdate) return;
	lastWeatherUpdate = now;
	if (TheShaderManager->GameState.isRainy && Constants.RainAnimator.switched == false) {
		// it just started raining
		Constants.RainAnimator.switched = true;
		Constants.RainAnimator.Start(0.05f, 1);
	}
	else if (!TheShaderManager->GameState.isRainy && Constants.RainAnimator.switched) {
		// it just stopped raining
		Constants.RainAnimator.switched = false;
		Constants.RainAnimator.Start(0.07f, 0);
	}

	Constants.Data.x = Constants.RainAnimator.GetValue();
}

void RainEffect::UpdateSettings() {
	Constants.Data.y = TheSettingManager->GetSettingF("Shaders.Precipitations.Main", "VerticalScale");
	Constants.Data.z = TheSettingManager->GetSettingF("Shaders.Precipitations.Main", "Speed");
	Constants.Data.w = TheSettingManager->GetSettingF("Shaders.Precipitations.Main", "Opacity");

	Constants.Aspect.x = TheSettingManager->GetSettingF("Shaders.Precipitations.Main", "Refraction");
	Constants.Aspect.y = TheSettingManager->GetSettingF("Shaders.Precipitations.Main", "Coloring");
	Constants.Aspect.z = TheSettingManager->GetSettingF("Shaders.Precipitations.Main", "Bloom");
	hideDrops = TheSettingManager->GetSettingI("Shaders.Precipitations.Main", "HideDrops") != 0;	// testing switch
	mistLight = min(1.0f, max(0.0f, TheSettingManager->GetSettingF("Shaders.Precipitations.Main", "MistLight")));
}

void RainEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_RainData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_RainAspect", &Constants.Aspect);
}

// ---- Mist light. The rain of Honest Hearts (and of the mods that use it everywhere, such as 3D Rain with Climate Control) is two
// activators the game moves along with the player. Their models hold large mist sprites with an unlit shader: as bright at midnight
// as at noon, so at night the whole picture jumped each time one passed. The unlit shader multiplies by the material's emissive
// colour (black = white), so that colour is set to the light outside. Data only, no hook. Without a controller the material is shared
// by every copy of the model, so a copy made when the rain is moved has the colour from its first frame.
static const UInt32 MistRefs[] = { 0x0000EDE2, 0x0000EDDE };	// NVDLC02refRain2, NVDLC02refRain3 in HonestHearts.esm

struct MistMaterial {
	NiMaterialProperty*	material;
	NiColor				base;		// the model's own colour
	NiColor				written;	// ours; another value in the material means a new material at the same address
};
static MistMaterial MistMaterials[8] = {};
static int MistNext = 0;

static bool SameColor(const NiColor& a, const NiColor& b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

// A sprite sheet of mist and not of drops: by the name of its texture.
static bool IsMistTexture(const UInt32* texture) {
	if (!texture || *texture != 0x0109B9EC) return false;	// NiSourceTexture
	const char* path = ((const NiSourceTexture*)texture)->ddsPath1;
	if (!path) return false;
	const char* name = strrchr(path, '\\');
	char lower[64];
	strncpy_s(lower, name ? name + 1 : path, _TRUNCATE);
	_strlwr_s(lower);
	return strstr(lower, "wisp") || strstr(lower, "mist") || strstr(lower, "fog") || strstr(lower, "cloud") || strstr(lower, "smoke");
}

static void TintMist(NiAVObject* object, const NiColor& light, int depth) {
	if (!object || depth > 16) return;
	if (object->IsGeometry()) {
		NiGeometry* geometry = static_cast<NiGeometry*>(object);
		const UInt8* shade = (const UInt8*)geometry->GetProperty(NiProperty::PropertyType::kType_Shade);
		if (!shade || shade[0x1C] != 0x15) return;	// BSShaderNoLightingProperty
		if (!IsMistTexture(*(const UInt32* const*)(shade + 0x60))) return;
		NiMaterialProperty* material = (NiMaterialProperty*)geometry->GetProperty(NiProperty::PropertyType::kType_Material);
		if (!material) return;

		MistMaterial* known = nullptr;
		for (MistMaterial& m : MistMaterials) if (m.material == material) known = &m;
		if (!known) {
			known = &MistMaterials[MistNext++ % _countof(MistMaterials)];
			known->material = material;
			known->base = known->written = material->emit;
			Logger::Log("Rain mist: '%s' follows the light outside (own colour %.2f %.2f %.2f).", object->m_pcName ? object->m_pcName : "", material->emit.r, material->emit.g, material->emit.b);
		}
		else if (!SameColor(material->emit, known->written)) known->base = material->emit;

		const NiColor& base = known->base;
		if (light.r >= 1.0f && light.g >= 1.0f && light.b >= 1.0f) known->written = base;
		else {
			const bool white = base.r == 0.0f && base.g == 0.0f && base.b == 0.0f;	// the shader reads black as white
			known->written.r = max(0.002f, (white ? 1.0f : base.r) * light.r);
			known->written.g = max(0.002f, (white ? 1.0f : base.g) * light.g);
			known->written.b = max(0.002f, (white ? 1.0f : base.b) * light.b);
		}
		material->emit = known->written;
		return;
	}
	if (NiNode* node = object->IsNiNode()) {
		for (UInt32 i = 0; i < node->m_children.end; i++) TintMist(node->m_children.data[i], light, depth + 1);
	}
}

void RainEffect::UpdateMistLight(bool enabled) {
	static int modIndex = -2;	// -2: not looked up yet, -1: Honest Hearts is not loaded
	if (modIndex == -1 || !DataHandler || !Tes || !Tes->sky) return;
	if (modIndex == -2) {
		modIndex = -1;
		for (TList<ModInfo>::Iterator Itr = DataHandler->modList.modInfoList.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
			if (Itr.Get()->modIndex != 0xFF && !_stricmp(Itr.Get()->name, "HonestHearts.esm")) { modIndex = Itr.Get()->modIndex; break; }
		}
		if (modIndex == -1) return;
	}
	struct MistTimer { LONGLONG start = GpuProfiler::Tick(); ~MistTimer() { if (start) GpuProfiler::AddCpu("MistLight (CPU)", start); } } mistTimer;

	// Mist scatters light from all sides: the ambient colour plus half the sun's or moon's. MistFull is the light at which the model
	// keeps its own brightness (an overcast day reaches it), so days look as before. Lightning flashes are in both colours.
	static const float MistFull = 0.5f;
	const Sky* sky = Tes->sky;
	const float strength = enabled ? mistLight : 0.0f;
	NiColor light;
	light.r = 1.0f + (min(1.0f, (sky->sunAmbient.r + 0.5f * sky->sunDirectional.r) / MistFull) - 1.0f) * strength;
	light.g = 1.0f + (min(1.0f, (sky->sunAmbient.g + 0.5f * sky->sunDirectional.g) / MistFull) - 1.0f) * strength;
	light.b = 1.0f + (min(1.0f, (sky->sunAmbient.b + 0.5f * sky->sunDirectional.b) / MistFull) - 1.0f) * strength;

	for (UInt32 id : MistRefs) {
		TESObjectREFR* ref = (TESObjectREFR*)((TESForm* (__cdecl*)(UInt32))0x004839C0)(((UInt32)modIndex << 24) | id);	// TESForm::GetFormByNumericID
		if (!ref || ref->formType != TESForm::FormType::kFormType_REFR) continue;
		if (NiNode* node = ref->GetNode()) TintMist(node, light, 0);
	}

#ifdef NVR_DEV
	static DWORD last = 0;
	if (GetTickCount() - last > 10000) {
		last = GetTickCount();
		Logger::Log("[Mist] ambient %.3f %.3f %.3f, sun %.3f %.3f %.3f, light %.3f %.3f %.3f", sky->sunAmbient.r, sky->sunAmbient.g, sky->sunAmbient.b,
			sky->sunDirectional.r, sky->sunDirectional.g, sky->sunDirectional.b, light.r, light.g, light.b);
	}
#endif
}

bool RainEffect::ShouldRender() {
	return !hideDrops && Constants.Data.x > 0.0f &&
		TheShaderManager->GameState.isExterior &&
		!TheShaderManager->GameState.isUnderwater;
};