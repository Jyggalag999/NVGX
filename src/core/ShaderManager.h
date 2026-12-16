#pragma once
#define FrameFVF D3DFVF_XYZ | D3DFVF_TEX1

#include "../Effects/Animator.h"
#include "ShaderRecord.h"
#include "EffectRecord.h"
#include "ShaderCollection.h"
#include "../Effects/Effects.h"

struct ShaderConstants {
	
	struct OcclusionMapStruct {
		D3DXMATRIX		OcclusionWorldViewProj;
	};

	D3DXMATRIXA16			ShadowWorld;
	D3DXVECTOR4				ReciprocalResolution;
	D3DXVECTOR4				SunDir;
	D3DXVECTOR4				SunPosition;
	D3DXVECTOR4				SunTiming;
	D3DXVECTOR4				SunAmount;
	D3DXVECTOR4				ViewSpaceLightDir;
	D3DXVECTOR4				ScreenSpaceLightDir;
	D3DXVECTOR4				GameTime;
	D3DXVECTOR4				FrameTime;
	TESWeather*				pWeather;
	float					sunGlare;
	float					windSpeed;
	D3DXVECTOR4				fogColor;
	D3DXVECTOR4				horizonColor;
	D3DXVECTOR4				skyLowColor;
	float					skyObjectID;
	D3DXVECTOR4				sunDiskColor;
	D3DXVECTOR4				sunColor;
	D3DXVECTOR4				sunAmbient;
	D3DXVECTOR4				skyColor;
	D3DXVECTOR4				fogData;
	D3DXVECTOR4				fogDistance;
	float					fogStart;
	float					fogEnd;
	float					fogPower;
	OcclusionMapStruct		OcclusionMap;
};


typedef std::map<std::string, EffectRecord**> EffectsList;
typedef std::map<std::string, ShaderCollection**> ShaderList;
typedef std::map<std::string, D3DXVECTOR4> CustomConstants;

struct		FrameVS { float x, y, z, u, v; };

#include "SceneHistory.h"

class FrameChain {
public:
	bool					Begin(IDirect3DSurface9* gameTarget);
	void					End();
	bool					IsActive() const { return Active; }
	bool					Owns(IDirect3DSurface9* renderTarget, IDirect3DSurface9* renderedSurface);
	IDirect3DSurface9*		Output() const { return Surf[Current ^ 1]; }
	void					Commit();
	void					Sync();

	void					SetFinalEffect(const void* effect) { FinalEffect = effect; }
	bool					IsDirectFinal(const void* effect) const { return Active && !GameTexture && GameTarget && FinalEffect == effect; }
	IDirect3DSurface9*		FinalSurface() const { return GameTarget; }
	void					CommitFinal() { FinalWritten = true; }

private:
	void					ReclaimFinal();
	struct Pair {
		D3DFORMAT			Format = D3DFMT_UNKNOWN;
		UINT				Width = 0, Height = 0;
		IDirect3DTexture9*	Texture[2] = {};
		IDirect3DSurface9*	Surface[2] = {};
	};
	bool					EnsureTexture(Pair& pair, int slot);
	void					Publish();

	Pair					Pairs[2];
	IDirect3DTexture9*		Tex[2] = {};
	IDirect3DSurface9*		Surf[2] = {};
	IDirect3DTexture9*		GameTexture = nullptr;
	int						Current = 0;
	bool					Active = false;
	IDirect3DSurface9*		GameTarget = nullptr;
	IDirect3DTexture9*		SavedTexture = nullptr;
	IDirect3DSurface9*		SavedSurface = nullptr;
	const void*				FinalEffect = nullptr;
	bool					FinalWritten = false;
};

__declspec(align(16)) class ShaderManager : public ShaderManagerBase { // Never disposed
public:
	SceneHistory			History;	// last frame's lit picture, for wet reflections and bounced light
	static void Initialize();

	void* operator new(size_t i) { return _mm_malloc(i, 16); }

	template <typename T> void RegisterEffect(T** Pointer);
	template <typename T> void RegisterShaderCollection(T** Pointer);
	EffectRecord*			GetEffectByName(const char* Name);
	ShaderCollection*		GetShaderCollectionByName(const char* Name);
	void					RegisterConstant(const char* Name, D3DXVECTOR4* FloatValue);
	void					CreateFrameVertex(UInt32 Width, UInt32 Height, IDirect3DVertexBuffer9** FrameVertex);
	void					InitializeConstants();
	void					UpdateConstants();
	// Round another camera's scene (a picture-in-picture scope, core/ScopeCamera.h): the constants NVGX's shaders read
	// become that camera's, then the main camera's again. Strictly paired.
	bool					BeginExtraCamera(NiCamera* camera, UINT width, UINT height);
	void					EndExtraCamera();
	void					GetNearbyLights(ShadowSceneLight* ShadowLightsList[], NiPointLight* LightsList[], NiSpotLight* SpotLightList[]);
	bool					LoadShader(NiD3DVertexShader* VertexShader);
	bool					LoadShader(NiD3DPixelShader* PixelShader);
	void					ReloadEffects();
	ShaderCollection*		GetShaderCollection(const char* Name);
	struct ShadersStruct;
	static ShaderCollection* MatchShaderCollection(const ShadersStruct& s, const char* Name);
	float					GetTransitionValue(float Day, float Night, float Interior);
	bool					ShouldRenderShadowMaps();
	void					RenderEffects(IDirect3DSurface9* RenderTarget);
	void					RenderEffectsPreTonemapping(IDirect3DSurface9* RenderTarget);
	void					RenderEffectToRT(IDirect3DSurface9* RenderTarget, EffectRecord* Effect, bool clearRenderTarget, UINT techniqueIndex = 0);
	void					SwitchShaderStatus(const char* Name);
	void					SetCustomConstant(const char* Name, D3DXVECTOR4 Value);
		
	struct	EffectsStruct {
		AmbientOcclusionEffect*	AmbientOcclusion;
		AmbientLightEffect*		AmbientLight;
		SkyViewEffect*			SkyView;
		VolumetricLightEffect*	VolumetricLight;
		SandstormEffect*		Sandstorm;
		SnowLensEffect*			SnowLens;
		LightningEffect*		Lightning;
		AuroraEffect*			Aurora;
		FantasySkyEffect*		FantasySky;
		SunGlareEffect*			SunGlare;
		MeshBlendEffect*		MeshBlend;
		AvgLumaEffect*			AvgLuma;
		BloodLensEffect*		BloodLens;
		BloodStainsEffect*		BloodStains;
		BloomEffect*			Bloom;
		BloomLegacyEffect*		BloomLegacy;
		ColoringEffect*			Coloring;
		CinemaEffect*			Cinema;
		ExposureEffect*			Exposure;
		FlashlightEffect*		Flashlight;
		CombineDepthEffect*		CombineDepth;
		DepthOfFieldEffect*		DepthOfField;
		DebugEffect*			Debug;
		GodRaysEffect*			GodRays;
		ImageAdjustEffect*		ImageAdjust;
		LensEffect*				Lens;
		LowHFEffect*			LowHF;
		LutEffect*				Lut;
		MotionBlurEffect*		MotionBlur;
		NormalsEffect*			Normals;
		RainEffect*				Rain;
		SharpeningEffect*		Sharpening;
		HeatHazeEffect*			HeatHaze;
		TAAEffect*				TAA;
		SkyDitherEffect*		SkyDither;
		SpecularEffect*			Specular;
		SnowEffect*				Snow;
		SnowAccumulationEffect*	SnowAccumulation;
		MaterialFootprintsEffect* MaterialFootprints;
		ShadowsExteriorEffect*	ShadowsExteriors;
		ShadowsInteriorsEffect*	ShadowsInteriors;
		PointShadowsEffect*		PointShadows;
		PointShadows2Effect*	PointShadows2;
		SunShadowsEffect*		SunShadows;
		ScopeShadowsEffect*		ScopeShadows;
		UnderwaterEffect*		Underwater;
		VolumetricFogEffect*	VolumetricFog;
		VolumetricCloudsEffect*	VolumetricClouds;
		HorizonCloudsEffect*	HorizonClouds;
		WaterLensEffect*		WaterLens;
		WetWorldEffect*			WetWorld;
		SMAAEffect*				SMAA;
	};

	struct ShadersStruct{
		WaterShaders*			Water;
		TonemappingShaders*		Tonemapping;
		POMShaders*				POM;
		PBRShaders*				PBR;
		ShaderCollection*		Blood;
		SkyShaders*				Sky;
		SkinShaders*			Skin;
		GrassShaders*			Grass;
		TerrainShaders*			Terrain;
		HandBloodShaders*		HandBlood;
		ActorWetnessShaders*		ActorWetness;
		GrassLightingShaders*		GrassLighting;
	};

	struct GameStateStruct {
		float					isDayTime;
		bool					isDayTimeChanged;
		float					transitionCurve;
		float					dayLight;
		bool					isExterior;
		bool					isUnderwater;
		bool					isDialog;
		bool					isPersuasion;
		bool					isCellChanged;
		bool					VATSIsOn;
		bool					PipBoyIsOn;
		bool					OverlayIsOn;
		bool					isRainy;
		bool					isSnow;
	};

	EffectsStruct			Effects;
	ShadersStruct			Shaders;
	EffectsList				EffectsNames;
	ShaderList				ShaderNames;
	GameStateStruct			GameState;
	ShaderConstants			ShaderConst;
	CustomConstants			CustomConst;
	std::map<std::string, D3DXVECTOR4*>	ConstantsTable;
	IDirect3DVertexBuffer9*	FrameVertex;
	FrameChain				Chain;
	NiD3DVertexShader*		WaterVertexShaders[51];
	NiD3DPixelShader*		WaterPixelShaders[51];
    TESObjectCELL*          PreviousCell;
    bool                    IsMenuSwitch;
    bool                    orthoRequired;
    bool                    avglumaRequired;
	bool					EffectReloadQueued;
	D3DXVECTOR4				SpotLightPosition[SpotLightsMax];
	D3DXVECTOR4				SpotLightColor[SpotLightsMax];
	D3DXVECTOR4				SpotLightDirection[SpotLightsMax];
	D3DXMATRIX				SpotLightWorldToLightMatrix[SpotLightsMax];
	D3DXVECTOR4				LightPosition[TrackedLightsMax];
	D3DXVECTOR4				LightColor[TrackedLightsMax + ShadowCubeMapsMax];
	D3DXVECTOR4				LightAttenuation[TrackedLightsMax];
};

