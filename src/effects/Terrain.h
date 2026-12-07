#pragma once

class TerrainShaders : public ShaderCollection
{
public:
	TerrainShaders() : ShaderCollection("Terrain") {};

	std::map<std::string_view, ShaderTemplate> Templates() {
		return std::map<std::string_view, ShaderTemplate>{
			{ "SLS2100.vso", ShaderTemplate{ "TerrainTemplate", {{"VS", ""}} } },
			{ "SLS2092.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "1"}}} },
			{ "SLS2094.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "1"}, {"NUM_PT_LIGHTS", "6"}}} },
			{ "SLS2096.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "1"}, {"NUM_PT_LIGHTS", "12"}}} },
			{ "SLS2098.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "1"}, {"NUM_PT_LIGHTS", "24"}}} },
			{ "SLS2100.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "2"}}} },
			{ "SLS2102.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "2"}, {"NUM_PT_LIGHTS", "6"}}} },
			{ "SLS2104.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "2"}, {"NUM_PT_LIGHTS", "12"}}} },
			{ "SLS2106.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "2"}, {"NUM_PT_LIGHTS", "24"}}} },
			{ "SLS2108.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "3"}}} },
			{ "SLS2110.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "3"}, {"NUM_PT_LIGHTS", "6"}}} },
			{ "SLS2112.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "3"}, {"NUM_PT_LIGHTS", "12"}}} },
			{ "SLS2114.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "3"}, {"NUM_PT_LIGHTS", "24"}}} },
			{ "SLS2116.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "4"}}} },
			{ "SLS2118.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "4"}, {"NUM_PT_LIGHTS", "6"}}} },
			{ "SLS2120.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "4"}, {"NUM_PT_LIGHTS", "12"}}} },
			{ "SLS2122.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "4"}, {"NUM_PT_LIGHTS", "24"}}} },
			{ "SLS2124.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "5"}}} },
			{ "SLS2126.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "5"}, {"NUM_PT_LIGHTS", "6"}}} },
			{ "SLS2128.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "5"}, {"NUM_PT_LIGHTS", "12"}}} },
			{ "SLS2130.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "5"}, {"NUM_PT_LIGHTS", "24"}}} },
			{ "SLS2132.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "6"}}} },
			{ "SLS2134.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "6"}, {"NUM_PT_LIGHTS", "6"}}} },
			{ "SLS2136.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "6"}, {"NUM_PT_LIGHTS", "12"}}} },
			{ "SLS2138.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "6"}, {"NUM_PT_LIGHTS", "24"}}} },
			{ "SLS2140.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "7"}}} },
			{ "SLS2142.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "7"}, {"NUM_PT_LIGHTS", "6"}}} },
			{ "SLS2144.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "7"}, {"NUM_PT_LIGHTS", "12"}}} },
			{ "SLS2146.pso", ShaderTemplate{"TerrainTemplate", {{"PS", ""}, {"TEX_COUNT", "7"}, {"NUM_PT_LIGHTS", "24"}}} },
			{ "SLS2002.vso", ShaderTemplate{"TerrainLODTemplate", {{"VS", ""}}} },
			{ "SLS2003.pso", ShaderTemplate{"TerrainLODTemplate", {{"PS", ""}}} },
			{ "SLS2080.vso", ShaderTemplate{"TerrainFadeTemplate", {{"VS", ""}}} },
			{ "SLS2082.pso", ShaderTemplate{"TerrainFadeTemplate", {{"PS", ""}}} },
		};
	};

	struct TerrainSettings {
		float LightScale;
		float AmbientScale;
		float Roughness;
		float Metallicness;
		float Saturation;
	};
	struct ParallaxSettingsStruct {
		bool Enabled;
		bool HighQuality;
		bool Shadows;
		bool ShadowsAtNight;	// p84 key: false = no parallax self-shadow while dayLight is 0
		bool HeightBlend;
		float MaxDistance;
		float Height;
		float ShadowsIntensity;
		bool IsoHeightTaps;		// [_Main.Main.Performance] (Vegas Shaders port): isotropic gradients for the height taps
		bool SkipEmptyLayers;	// same: skip land layers whose weight is exactly 0
		bool Lite;				// same: ParallaxLite
	};
	struct LODSettingsStruct {
		float NoiseScale;
		float NoiseTile;
	};
	struct TerrainSettingsStruct {
		TerrainSettings Default;
		TerrainSettings Rain;
		TerrainSettings Night;
		TerrainSettings NightRain;
	};
	TerrainSettingsStruct Settings;
	ParallaxSettingsStruct ParallaxSettings;
	LODSettingsStruct LODSettings;

	struct TerrainStruct {
		D3DXVECTOR4		Data;
		D3DXVECTOR4		ExtraData;
	};
	TerrainStruct	Constants;
	D3DXVECTOR4		VariationData;	// TESR_TerrainVariationData (c95): x Scale, y HeightInfluence, z StartDistance, w StartFade
	D3DXVECTOR4		VariationExtra;	// TESR_TerrainVariationExtra (c96): x NormalMaps

	struct ParallaxStruct {
		D3DXVECTOR4     Data;
		D3DXVECTOR4     ExtraData;
	};
	ParallaxStruct  ParallaxConstants;
	D3DXVECTOR4		ParallaxIso;	// TESR_TerrainParallaxIso: x IsoHeightTaps, y SkipEmptyLayers

	bool			usePBR;

	// Terrain Blending (p84 port, lean: HeightEdge 0 only, no debug views). Off by default, restart to turn on.
	struct BlendingSettingsStruct {
		bool	Enabled;
		float	BlendDistance;
		float	ShadowDrop;
	};
	BlendingSettingsStruct BlendingSettings = {};
	D3DXVECTOR4		BlendData;		// TESR_TerrainBlendData (c176): x active this draw, y 1/BlendDistance, z MaxDistance
	D3DXVECTOR4		BlendExtra;		// TESR_TerrainBlendExtra (c177): x,y 1/width,1/height, z TAA jitter index, w Smooth
	D3DXVECTOR4		BlendShape;		// TESR_TerrainBlendShape (c178): x GroundWidth, y HeightBlend, z SlopeBlend, w MinPixels
	D3DXVECTOR4		BlendProj;		// TESR_TerrainBlendProj (c179): x projection _33, y _43 (view depth = _43 / (depth - _33))

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();

	static void	BeginWorldScene();	// called at the start / end of the game's world scene render (Render.cpp)
	static void	EndWorldScene();
	void	PrepareBlending();			// from ShaderRecord::SetCT of a land shader that reads TESR_TerrainBlendDepth
	static void	NoteWorldBind() { if (BlendDepthState == 1) BindsBeforeCopy++; }
#ifdef NVR_DEV
	static void	DevNoteBind(const char* name, bool land);	// dev log: shader binds before / after the blend depth copy (Nexus bug: blend lost up close in first person)
	static inline bool					DevFirstPerson = false;
#endif

private:
	bool	CopySceneDepth();
	static inline int					BlendDepthState = 0;	// 0 off, 1 waiting for the first land draw, 2 copied, 3 nothing to blend this frame
	static inline IDirect3DSurface9*	BlendWorldDepth = nullptr;
	static inline unsigned				BindsBeforeCopy = 0;
#ifdef NVR_DEV
	static void	DevEndFrame();
	static inline const char*			DevBefore[32] = {};
	static inline const char*			DevAfter[32] = {};
	static inline unsigned				DevBeforeN = 0, DevAfterN = 0, DevBindsAfter = 0, DevLandDraws = 0, DevLandDrawsLate = 0;
	static inline float					DevProjCopy[2] = {}, DevProjLate[2] = {};
#endif
};