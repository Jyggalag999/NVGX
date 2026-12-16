#include "OurFeatures.h"
#include <cstring>

namespace OurFeatures {

namespace {
	constexpr const char* kPerf = "Main.Main.Performance";
	constexpr KeyRef kNone = { nullptr, nullptr };
	constexpr bool kKey = false, kEffect = true;

	// Same order as enum Id (Get() indexes with it).
	const Feature kTable[Count] = {
		// ---- Look
		{ SkyTint,		"Sky tint",						Group::Look, Origin::P84, kKey, { { "OurFeatures.Main.Toggles", "SkyTint" }, kNone }, false, false, "Shaders.Sky", "~0 (Outpost 75.8 vs 76.9 FPS, noise)" },
		{ SkyPhysical,	"Physical sky",					Group::Look, Origin::P84, kKey, { { "Shaders.Sky.Physical", "Enabled" }, kNone }, false, true, "Shaders.Sky", "~0 (sky table redrawn only when the sun moves)" },
		{ SkyDither,	"Sky dither",					Group::Look, Origin::P84, kEffect, { { "Shaders.SkyDither.Status", "Enabled" }, kNone }, false, false, "Shaders.SkyDither", "about 0.2 ms" },
		{ LutSlots,		"LUT night/interior slots, HDR compat, alternate names", Group::Look, Origin::P84, kKey, { { "OurFeatures.Main.Toggles", "LutSlots" }, kNone }, false, false, "Shaders.Lut", "~0 (extra samples only when a slot is set)" },
		{ BloomLook,	"Bloom look (spread, glow boost, linear light)", Group::Look, Origin::P84, kKey, { { "OurFeatures.Main.Toggles", "BloomLook" }, kNone }, false, false, "Shaders.Bloom", "+0.07 ms with GlowBoost 4, Spread 0.5" },
		{ HueSafeClip,	"Hue-safe clip",				Group::Look, Origin::P84, kKey, { { "Shaders.Tonemapping.Main", "HueSafeClip" }, { "Shaders.Tonemapping.Interiors", "HueSafeClip" } }, false, false, "Shaders.Tonemapping", "~0 (inside the tone-map blend)" },
		{ FogModern,	"Modern fog model",				Group::Look, Origin::P84, kKey, { { "Shaders.VolumetricFog.Main", "Modern" }, { "Shaders.VolumetricFog.Interiors", "Modern" } }, false, false, "Shaders.VolumetricFog", "+0.15 ms" },
		{ FogAliases,	"Fog: read alternate preset names",	Group::Look, Origin::P84, kKey, { { "OurFeatures.Main.Toggles", "FogAliases" }, kNone }, false, false, "Shaders.VolumetricFog", "none (constants only)" },
		{ PresetSkyColors, "Sky colours (presets own the weather's colours)", Group::Look, Origin::Ours, kKey, { { "Shaders.SkyColors.Main", "UseWeatherColours" }, kNone }, true, false, "@SkyColors", "~0 (one small colour blend per frame, exteriors)" },
		// ---- Effects
		{ AmbientLight,	"Ambient light (replaces AO)",	Group::Effects, Origin::P84, kEffect, { { "Shaders.AmbientLight.Status", "Enabled" }, kNone }, false, false, "Shaders.AmbientLight", "-0.03 to -0.09 ms (cheaper than the AO it replaces)" },
		{ VolumetricLight, "Volumetric light",			Group::Effects, Origin::P84, kEffect, { { "Shaders.VolumetricLight.Status", "Enabled" }, kNone }, false, false, "Shaders.VolumetricLight", "+0.26 ms (exteriors)" },
		{ HeatHaze,		"Heat haze",					Group::Effects, Origin::P84, kEffect, { { "Shaders.HeatHaze.Status", "Enabled" }, kNone }, false, false, "Shaders.HeatHaze", "0.08 ms (exteriors, hot hours)" },
		{ Clouds,		"Clouds (classic)",			Group::Effects, Origin::Ours, kEffect, { { "Shaders.VolumetricClouds.Status", "Enabled" }, kNone }, false, false, "Shaders.VolumetricClouds", "experimental; A/B at the Outpost pending" },
		{ HorizonClouds,	"Clouds",	Group::Effects, Origin::Ours, kEffect, { { "Shaders.HorizonClouds.Status", "Enabled" }, kNone }, false, false, "Shaders.HorizonClouds", "not measured"  },
		{ Sandstorm,	"Sandstorm",					Group::Effects, Origin::P84, kEffect, { { "Shaders.Sandstorm.Status", "Enabled" }, kNone }, false, false, "Shaders.Sandstorm", "only during a storm; not measured since the redesign (old look: +2.1 to 2.4 ms)" },
		{ Lightning,	"Lightning (our strikes, in colours)", Group::Effects, Origin::Ours, kEffect, { { "Shaders.Lightning.Status", "Enabled" }, kNone }, false, false, "Shaders.Lightning", "not measured; only while a strike shows" },
		{ Aurora,		"Aurora (northern lights)",		Group::Effects, Origin::Ours, kEffect, { { "Shaders.Aurora.Status", "Enabled" }, kNone }, false, false, "Shaders.Aurora", "about 0.8 ms at 1440p with the sky in view (preview tool, not in game); nights outdoors only" },
		{ FantasySky,	"Fantasy night sky",			Group::Effects, Origin::Ours, kEffect, { { "Shaders.FantasySky.Status", "Enabled" }, kNone }, false, false, "Shaders.FantasySky", "about 0.15 ms at 1440p with the sky in view (preview tool, not in game); nights outdoors only" },
		{ SunGlare,		"Sun glare (spikes, ghosts)",	Group::Effects, Origin::Ours, kEffect, { { "Shaders.SunGlare.Status", "Enabled" }, kNone }, false, false, "Shaders.SunGlare", "not measured in game; only while the sun is up and outdoors" },
		{ MeshBlend,	"Mesh edge blending",				Group::Effects, Origin::Ours, kEffect, { { "Shaders.MeshBlend.Status", "Enabled" }, kNone }, false, false, "Shaders.MeshBlend", "not measured yet" },
		{ StormSounds,	"Storm wind sounds",			Group::Effects, Origin::Ours, kKey, { { "Shaders.StormAudio.Main", "Enabled" }, kNone }, false, false, "Shaders.StormAudio", "not measured; sound only, during storms" },
		{ SnowSteps,	"Snow footstep sounds",			Group::Effects, Origin::Ours, kKey, { { "Shaders.StormAudio.Main", "SnowSteps" }, kNone }, false, false, "Shaders.StormAudio", "not measured; sound only, outdoors on snow" },
		{ BloodStains,	"Blood in snow and puddles",	Group::Effects, Origin::Ours, kEffect, { { "Shaders.BloodStains.Status", "Enabled" }, kNone }, false, false, "Shaders.BloodStains", "not measured; a small map update while stains change" },
		{ HandBlood,	"Blood on your weapon and hands",	Group::Effects, Origin::P84, kKey, { { "Shaders.HandBlood.Status", "Enabled" }, kNone }, false, true, "Shaders.HandBlood", "not measured; compiled into the object shaders (needs PBR)" },
		{ ActorWetness,	"Rain wetness on people",			Group::Effects, Origin::Ours, kKey, { { "Shaders.ActorWetness.Status", "Enabled" }, kNone }, false, true, "Shaders.ActorWetness", "not measured; compiled into the object and skin shaders (needs PBR)" },
		{ Skin,			"Skin shader",						Group::Effects, Origin::Ours, kKey, { { "Shaders.Skin.Status", "Enabled" }, kNone }, false, true, "Shaders.Skin", "not measured; replaces the game's skin pixel shaders" },
		{ GrassLighting,"Sunlight through grass",		Group::Look, Origin::Ours, kKey, { { "Shaders.GrassLighting.Status", "Enabled" }, kNone }, false, true, "Shaders.GrassLighting", "not measured; replaces the grass pixel shaders" },
		{ SandPile,		"Sand piles up in sandstorms",	Group::Effects, Origin::Ours, kKey, { { "Shaders.SandAccumulation.Main", "Enabled" }, kNone }, false, false, "Shaders.SandAccumulation", "not measured; the snow overlay's passes while sand lies" },
		{ SnowDetection, "Snow detection (snow particle model counts as snow)", Group::Effects, Origin::Ours, kKey, { { "OurFeatures.Main.Toggles", "SnowDetection" }, kNone }, false, false, "Shaders.Snow", "none (one string check per weather change)" },
		{ SnowLens,		"Snow lens (flakes and frost on the screen)", Group::Effects, Origin::Ours, kEffect, { { "Shaders.SnowLens.Status", "Enabled" }, kNone }, false, false, "Shaders.SnowLens", "not measured yet; only while it snows or melts" },
		{ SnowDepth,	"Snow depth (snow builds up place to place)", Group::Effects, Origin::Ours, kKey, { { "Shaders.SnowAccumulation.Depth", "Enabled" }, kNone }, false, false, "Shaders.SnowAccumulation", "not measured yet; one small pass while snow lies" },
		{ TAA,			"Temporal anti-aliasing",		Group::Effects, Origin::P84, kEffect, { { "Shaders.TAA.Status", "Enabled" }, kNone }, false, false, "Shaders.TAA", "0.17 ms (native D3D9)" },
		{ TerrainVariation, "Terrain variation (less repeating ground)", Group::Effects, Origin::P84, kKey, { { "Shaders.Terrain.Variation", "Enabled" }, kNone }, false, true, "Shaders.Terrain", "+0.03 ms terrain" },
		{ TerrainBlending, "Terrain blending (objects sink into the ground)", Group::Effects, Origin::P84, kKey, { { "Shaders.Terrain.Blending", "Enabled" }, kNone }, false, true, "Shaders.Terrain", "+0.2 to 0.3 ms, +14.7 MB VRAM at 1440p" },
		// ---- Performance
		{ ParallaxNight, "No parallax shadows at night", Group::Performance, Origin::P84Perf, kKey, { { "Shaders.Terrain.Parallax", "ShadowsAtNight" }, kNone }, true, false, "Shaders.Terrain", "about -1 ms at night (picture: no parallax self-shadow in the dark)" },
		{ FrameChain,	"Frame chain",					Group::Performance, Origin::Ours, kKey, { { kPerf, "FrameChain" }, kNone }, false, false, "@Performance", "no full-frame copy after each effect (Boutique: casino 24.7 -> 15.8 ms with all inherited items)" },
		{ ChainUsesGameTexture, "Chain uses the game's HDR image", Group::Performance, Origin::Ours, kKey, { { kPerf, "ChainUsesGameTexture" }, kNone }, false, false, "@Performance", "saves one full-frame copy" },
		{ SlimDepthBuffer, "Slim depth buffer",			Group::Performance, Origin::Ours, kKey, { { kPerf, "SlimDepthBuffer" }, kNone }, false, true, "@Performance", "halves depth reads" },
		{ DedicatedAO,	"Dedicated AO buffers",			Group::Performance, Origin::Ours, kKey, { { kPerf, "DedicatedAO" }, kNone }, false, false, "@Performance", "small AO targets, both passes in one" },
		{ CompositeFog,	"Composite fog",				Group::Performance, Origin::Ours, kKey, { { kPerf, "CompositeFog" }, kNone }, false, false, "@Performance", "sun-shadow and AO blends inside the fog pass: two passes fewer" },
		{ MergedPointShadows, "Merged point shadows",	Group::Performance, Origin::Ours, kKey, { { kPerf, "MergedPointShadows" }, kNone }, false, false, "@Performance", "all twelve lamp shadows in one pass" },
		{ CubeMapFaceCulling, "Lamp shadow face culling", Group::Performance, Origin::Ours, kKey, { { kPerf, "CubeMapFaceCulling" }, kNone }, false, false, "@Performance", "skips objects that cannot reach a cube face" },
		{ SkipUnusedCubeMap, "Skip unused lamp shadow map", Group::Performance, Origin::Ours, kKey, { { kPerf, "SkipUnusedCubeMap" }, kNone }, false, false, "@Performance", "the 12th lamp map is never drawn" },
		{ CubeMapCameraCulling, "Lamp shadow camera culling", Group::Performance, Origin::Ours, kKey, { { kPerf, "CubeMapCameraCulling" }, kNone }, false, false, "@Performance", "faces no pixel can read are not drawn" },
		{ LampShadowSplit, "Lamp shadow static/moving split", Group::Performance, Origin::Ours, kKey, { { kPerf, "LampShadowSplit" }, kNone }, false, false, "@Performance", "not measured yet" },
		{ PartialShadowAtlasUpdate, "Partial shadow atlas update", Group::Performance, Origin::Ours, kKey, { { kPerf, "PartialShadowAtlasUpdate" }, kNone }, false, false, "@Performance", "no measurable gain (desert 13.21 vs 13.24 ms)" },
		{ SharedShadowWalk, "Shared shadow walk",		Group::Performance, Origin::Ours, kKey, { { kPerf, "SharedShadowWalk" }, kNone }, false, false, "@Performance", "sun maps CPU -0.05 to -0.09 ms" },
		{ BatchScriptSettings, "Batched script settings", Group::Performance, Origin::Ours, kKey, { { kPerf, "BatchScriptSettings" }, kNone }, false, false, "@Performance", "door load: 95 reloads (1.1 s) -> 1 (12 ms)" },
		{ DedicatedGodRays, "Dedicated god ray buffers", Group::Performance, Origin::Ours, kKey, { { kPerf, "DedicatedGodRays" }, kNone }, false, false, "@Performance", "half-resolution buffers of their own, no copies" },
		{ SkipEmptyLayers, "Skip empty terrain layers", Group::Performance, Origin::Ours, kKey, { { kPerf, "SkipEmptyLayers" }, kNone }, false, false, "@Performance", "about -0.17 ms/frame" },
		{ IsoHeightTaps, "Isotropic parallax height taps", Group::Performance, Origin::Ours, kKey, { { kPerf, "IsoHeightTaps" }, kNone }, false, false, "@Performance", "no measurable gain; a little more flicker" },
		{ ParallaxLite,	"Parallax lite",				Group::Performance, Origin::Ours, kKey, { { kPerf, "ParallaxLite" }, kNone }, false, false, "@Performance", "fewer parallax steps and shadow taps; lossy" },
		{ PortalLightPriority, "Portal light priority",	Group::Performance, Origin::Ours, kKey, { { kPerf, "PortalLightPriority" }, kNone }, false, false, "@Performance", "interiors: shadow slots go to lamps in visible rooms" },
		{ PortalCullUnshadowed, "Portal cull for unshadowed lamps", Group::Performance, Origin::Ours, kKey, { { kPerf, "PortalCullUnshadowed" }, kNone }, false, false, "@Performance", "needs Portal light priority" },
		{ HiddenObjectCulling, "Hidden object culling",	Group::Performance, Origin::Ours, kKey, { { kPerf, "HiddenObjectCulling" }, kNone }, false, true, "@Performance", "no measurable difference" },
		{ SkipRedundantConstants, "Skip redundant shader constants", Group::Performance, Origin::P84Perf, kKey, { { kPerf, "SkipRedundantConstants" }, kNone }, false, false, "@Performance", "+3 FPS Outpost, +8 Strip, +6 TOPS (native D3D9, 2026-12-03)" },
		{ StaggeredSunShadows, "Staggered sun shadows", Group::Performance, Origin::P84Perf, kKey, { { kPerf, "StaggeredSunShadows" }, kNone }, false, false, "@Performance", "not measured yet; CHANGES THE PICTURE (distant shadows can lag); needs the MSAA shadow atlas" },
		// ---- PBR
		{ PbrMode,		"PBR mode (0 original, 1 ours, 2 metal)", Group::PBR, Origin::Ours, kKey, { { "Shaders.PBR.Main", "Mode" }, kNone }, false, true, "Shaders.PBR", "mode 1: within +-0.3 ms of mode 0; mode 2: like the metal look" },
		{ PbrMetal,		"PBR metal look",				Group::PBR, Origin::P84, kKey, { { "Shaders.PBR.Metal", "MetalOn" }, kNone }, false, true, "Shaders.PBR", "~0 desert, +0.13 ms Strip" },
		{ PbrMaterialRules, "PBR material rules",		Group::PBR, Origin::P84, kKey, { { "Shaders.PBR.MaterialRules", "Enabled" }, kNone }, false, true, "Shaders.PBR", "like the metal look" },
	};

	// Settings of a feature that live in a stock section (origin badge in the normal pages): section prefix + key prefix.
	struct Owned { Id id; const char* section; const char* key; };
	const Owned kOwned[] = {
		{ SkyTint,			"Shaders.Sky.Main",			"Tint" },
		{ SkyPhysical,		"Shaders.Sky.Physical",		"" },
		{ LutSlots,			"Shaders.Lut.Main",			"NightFile" },
		{ LutSlots,			"Shaders.Lut.Main",			"InteriorFile" },
		{ LutSlots,			"Shaders.Lut.Main",			"HDRCompat" },
		{ BloomLook,		"Shaders.Bloom.",			"Spread" },
		{ BloomLook,		"Shaders.Bloom.",			"GlowBoost" },
		{ BloomLook,		"Shaders.Bloom.",			"GlowLightLevel" },
		{ BloomLook,		"Shaders.Bloom.",			"LinearLight" },
		{ BloomLook,		"Shaders.Bloom.",			"AntiFlicker" },
		{ HueSafeClip,		"Shaders.Tonemapping.",		"HueSafeClip" },
		{ FogModern,		"Shaders.VolumetricFog.",	"Modern" },
		{ TerrainVariation,	"Shaders.Terrain.Variation", "" },
		{ TerrainBlending,	"Shaders.Terrain.Blending",	"" },
		{ PbrMode,			"Shaders.PBR.Main",		"Mode" },
		{ PbrMetal,			"Shaders.PBR.Metal",		"" },
		{ PbrMaterialRules,	"Shaders.PBR.MaterialRules", "" },
		{ PresetSkyColors,	"Shaders.SkyColors.",		"" },
	};

	bool StartsWith(const char* s, const char* prefix) { return !strncmp(s, prefix, strlen(prefix)); }
}

const Feature* Table(int& count) { count = Count; return kTable; }

const Feature& Get(Id id) { return kTable[id]; }

const Feature* FindByKey(const char* section, const char* key) {
	if (!section || !key) return nullptr;
	for (const Feature& f : kTable)
		for (const KeyRef& k : f.keys)
			if (k.section && !strcmp(k.section, section) && !strcmp(k.key, key)) return &f;
	for (const Owned& o : kOwned)
		if (StartsWith(section, o.section) && StartsWith(key, o.key)) return &kTable[o.id];
	return nullptr;
}

const char* OriginName(Origin o) {
	switch (o) {
	case Origin::P84: return "port";
	case Origin::P84Perf: return "perf port";
	default: return "ours";
	}
}

const char* GroupName(Group g) {
	switch (g) {
	case Group::Look: return "Look";
	case Group::Effects: return "Effects";
	case Group::Performance: return "Performance";
	default: return "PBR";
	}
}

}
