#pragma once
/*
* Registry of every feature that is not stock NVR: our own work, the ports from the p84 fork and our performance ports.
* One row per feature: its on/off key, where its other settings live, whether it needs a restart, what it costs.
* The menu uses it for the switches shown on their effect pages, the restart badges and the search. std only (the menu preview uses it too).
*
* Rule: a feature is active when !Compat.OriginalBehaviour && its key. A stock NVR toml loads unchanged: every key here
* is new, with a default that keeps today's picture. OurFeaturesGame.cpp has Active() (engine side).
*/

namespace OurFeatures {

	enum class Origin { Ours, P84, P84Perf };
	enum class Group { Look, Effects, Performance, PBR };

	enum Id {
		// Look
		SkyTint, SkyPhysical, SkyDither, LutSlots, BloomLook, HueSafeClip, FogModern, FogAliases, PresetSkyColors,
		// Effects
		AmbientLight, VolumetricLight, HeatHaze, Clouds, HorizonClouds, Sandstorm, Lightning, StormSounds, SnowSteps, BloodStains, HandBlood, ActorWetness, Skin, GrassLighting, SandPile, SnowDetection, SnowLens, SnowDepth, TAA, TerrainVariation, TerrainBlending, Aurora, FantasySky, SunGlare, MeshBlend,
		// Performance
		ParallaxNight, FrameChain, ChainUsesGameTexture, SlimDepthBuffer, DedicatedAO, CompositeFog, MergedPointShadows,
		CubeMapFaceCulling, SkipUnusedCubeMap, CubeMapCameraCulling, LampShadowSplit, PartialShadowAtlasUpdate, SharedShadowWalk, BatchScriptSettings,
		DedicatedGodRays, SkipEmptyLayers, IsoHeightTaps, ParallaxLite, PortalLightPriority, PortalCullUnshadowed,
		HiddenObjectCulling, SkipRedundantConstants, StaggeredSunShadows,
		// PBR
		PbrMode, PbrMetal, PbrMaterialRules,
		Count
	};

	struct KeyRef { const char* section; const char* key; };

	struct Feature {
		Id				id;
		const char*		name;		// menu name
		Group			group;
		Origin			origin;
		bool			isEffect;	// true: keys[0] is the effect's Status Enabled (switched through the effect, not the key)
		KeyRef			keys[2];	// on/off key(s); keys[1].section null = one key. All keys are written together, keys[0] is read
		bool			invert;		// the feature is ON when the key is false (ParallaxNight: key ShadowsAtNight)
		bool			restart;	// needs a restart to switch on or off
		const char*		page;		// where its other settings are: a menu page path ("Shaders.Sky", "@Performance")
		const char*		cost;		// measured cost / saving (from OPTIMIZATIONS.md)
	};

	// All rows, in menu order (grouped by Group).
	const Feature*	Table(int& count);
	const Feature&	Get(Id id);

	// The feature a setting belongs to: its on/off key or one of its other settings in a stock section (for the origin
	// badge in the normal pages). Null for stock settings.
	const Feature*	FindByKey(const char* section, const char* key);

	const char*		OriginName(Origin o);	// "ours", "port", "perf port" (menu badges)
	const char*		GroupName(Group g);

	// Engine side (OurFeaturesGame.cpp): !Compat.OriginalBehaviour && the feature's key (inverted for invert rows).
	bool			Active(Id id);
}
