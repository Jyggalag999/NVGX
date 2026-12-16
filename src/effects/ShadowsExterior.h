#pragma once

typedef struct frustum {
	enum PLANE {
		PLANENEAR = 0,
		PLANEFAR = 1,
		PLANELEFT = 2,
		PLANERIGHT = 3,
		PLANETOP = 4,
		PLANEBOTTOM = 5,
	};
	PLANE PLANE;
	D3DXPLANE plane[6];
} frustum;

class ShadowsExteriorEffect : public EffectRecord
{
public:
	ShadowsExteriorEffect() : EffectRecord("ShadowsExteriors") {};

	static const int Modes = 3;
	static const int FormatBits = 2;

	D3DFORMAT Formats[Modes][FormatBits] = {
		{D3DFMT_G16R16, D3DFMT_G32R32F},
		{D3DFMT_G16R16F, D3DFMT_G32R32F},
		{D3DFMT_A16B16G16R16F, D3DFMT_A32B32G32R32F},
	};
	
	enum ShadowMapTypeEnum {
		MapNear = 0,
		MapMiddle = 1,
		MapFar = 2,
		MapLod = 3,
		MapOrtho = 4,
	};

	//Constants
	struct ShadowStruct {
		D3DXVECTOR4		SmoothedSunDir;
		D3DXVECTOR4		Data;
		D3DXVECTOR4		FormatData;
		D3DXVECTOR4		ScreenSpaceData;
		D3DXVECTOR4		ContactData;	// x = 1: Bend contact march, y = samples, z = ray length, w = surface thickness (of depth)
		D3DXVECTOR4		ContactData2;	// x = hard samples, y = fade samples, z = TAA frame index, w = debug view
		D3DXVECTOR4		OrthoData;
		D3DXVECTOR4		ShadowFade;
		D3DXVECTOR4		ForwardData;	// x: lit shaders read the maps (main view only), y: the forward mark is valid this frame
		D3DXVECTOR4		ForwardMark;	// x: 1 (scales the mark the forward shaders write)
		D3DXMATRIXA16	ShadowWorld;
		D3DXMATRIX		ShadowViewProj;
		D3DXMATRIX		ShadowSpotlightCameraToLight[SpotLightsMax];
		D3DXVECTOR4		ShadowCubeMapLightPosition;
		D3DXVECTOR4		ShadowLightPosition[ShadowCubeMapsMax];
		D3DXVECTOR4		ShadowMapRadius;
		D3DXVECTOR4		ShadowBlur;
	};

	// Settings
	struct FormsStruct {
		bool				AlphaEnabled;
		bool				Activators;
		bool				Actors;
		bool				Apparatus;
		bool				Books;
		bool				Containers;
		bool				Doors;
		bool				Furniture;
		bool				Misc;
		bool				Statics;
		bool				Terrain;
		bool				Trees;
		bool				Lod;
		float				MinRadius;
		float				OrigMinRadius;
	};

	struct ShadowMapSettings {
		D3DXMATRIX				ShadowCameraToLight;
		D3DVIEWPORT9			ShadowMapViewPort;
		frustum					ShadowMapFrustum;
		NiFrustumPlanes			ShadowMapFrustumPlanes;
		D3DXVECTOR4				ShadowMapCascadeCenterRadius;
		D3DXVECTOR3				CameraTranslation;  // Camera translation at the moment the shadow matrix was calculated.
		D3DXVECTOR4				ClearColor;
		FormsStruct				Forms;
		float					ShadowMapResolution;
		float					ShadowMapInverseResolution;
		float					ShadowMapRadius;
		float					ShadowMapNear;
		bool					CustomClearRequired;
	};

	struct ShadowMapStruct {
		int					Mode;
		int					FormatBits;
		D3DFORMAT			Format;
		int					CascadeResolution;
		bool                Prefilter;
		bool				MSAA;
		bool				Mipmaps;
		bool				LimitFrequency;
		bool				SpreadLod;
		bool				LodOnDemand;		// keep the finished LOD cascade; build a new one only when the sun, the camera, the cell or a timer asks
		float				LodRedrawMove;		// share of Distance the camera may move before a rebuild
		float				LodMovingSeconds;	// LodOnDemand with moving forms in the LOD cascade: rebuild at least this often
		float				LodRedrawSeconds;	// rebuild at least this often (real seconds)
		int					Anisotropy;
		float				Distance;
		float				CascadeLambda;
		float				ThinCasterTexels;	// wires thinner than this many texels get a wireframe outline (0 = off)
		float				ThinCasterWidth;	// extra outline width, in texels
		int					ThinCasterDebug;	// 0 off, 1 thin casters only, 2 outline without shifted copies, 3 no outline
	};

	struct OrthoStruct {
		int					Resolution;
		float				Distance;
		int					LimitFrequency;	// 0 every frame, 1 one in four, 2 when the camera moved or after a number of frames
	};

	struct ExteriorsStruct {
		bool				Enabled;
		bool				UsePointShadowsDay;
		bool				UsePointShadowsNight;
		int					Quality;
		float				Darkness;
		float				NightMinDarkness;
	};

	struct InteriorsStruct {
		bool				Enabled;
		bool				TorchesCastShadows;
		FormsStruct			Forms;
		int					LightPoints;
		int					Quality;
		int					ShadowCubeMapSize;
		int					DrawDistance;
		float				Darkness;
		float				LightRadiusMult;
		bool				UseCastShadowFlag;
		bool				PlayerShadowThirdPerson;
		bool				PlayerShadowFirstPerson;
	};

	struct ScreenSpaceStruct {
		bool				Enabled;
		float				BlurRadius;
		float				RenderDistance;
	};

	struct SunSmoothingStruct {
		bool				SmoothSun;
		bool				QuantizeSun;
		float				SmoothingTime;
		float				SmoothingFactor;
		float				YawStepSize;
		float				PitchStepSize;
		float				MaxJumpAngle;
	};

	struct SettingsShadowStruct {
		ShadowMapStruct     ShadowMaps;
		OrthoStruct			OrthoMap;
		ScreenSpaceStruct	ScreenSpace;
		ExteriorsStruct		Exteriors;
		InteriorsStruct		Interiors;
		SunSmoothingStruct  SunSmoothing;
	};
	SettingsShadowStruct	Settings;
	ShadowStruct			Constants;
	ShadowMapSettings		ShadowMaps[5];

	struct ShadowTextures {
		IDirect3DTexture9* ShadowPassTexture;
		IDirect3DSurface9* ShadowPassSurface;
		IDirect3DCubeTexture9* ShadowCubeMapTexture[ShadowCubeMapsMax];
		IDirect3DSurface9* ShadowCubeMapSurface[ShadowCubeMapsMax][6];
		IDirect3DTexture9* ShadowSpotlightTexture[SpotLightsMax];
		IDirect3DSurface9* ShadowSpotlightSurface[SpotLightsMax];
		IDirect3DSurface9* ShadowCubeMapDepthSurface;
		IDirect3DTexture9* ForwardMarkTexture;	// G16R16F camera distance and sun share written by the forward shaders (Includes/ForwardShadow.hlsl)
		IDirect3DSurface9* ForwardMarkSurface;
	};
	ShadowTextures	Textures;

	// Main shadow atlas, used for cascades.
	IDirect3DTexture9* ShadowAtlasTexture;
	IDirect3DSurface9* ShadowAtlasSurface;
	IDirect3DSurface9* ShadowAtlasSurfaceMSAA;
	IDirect3DSurface9* ShadowAtlasDepthSurface;

	IDirect3DVertexBuffer9* ShadowAtlasVertexBuffer;

	// Ortho shadows for various effects.
	IDirect3DTexture9* ShadowMapOrthoTexture;
	IDirect3DSurface9* ShadowMapOrthoSurface;
	IDirect3DSurface9* ShadowMapOrthoDepthSurface;

	void		clearShadowsBuffer();
	void		UpdateConstants();
	void		UpdateSettings();
	void		RegisterConstants();
	void		RegisterTextures();

	// Forward sun shadows ([_Shaders.ShadowsExteriors.Main] ForwardShadows): the lit shaders mark their pixels with distance and sun share (Includes/ForwardShadow.hlsl)
	bool		ForwardEnabled = false;		// setting and shadow maps on, exterior (UpdateConstants)
	bool		ContactTemporal = false;	// contact march with TAA jitter this frame (UpdateConstants)
	bool		ForwardInWorld = false;		// inside the main view's world pass
	bool		ForwardMarkBound = false;	// RT1 is our mark
	IDirect3DSurface9* ForwardWorldTarget = nullptr;	// RT0 of the main world pass (not referenced)
	D3DXMATRIX ForwardProj, ForwardInvView;	// the main camera at world begin (only draws with it mark)
	D3DXVECTOR4 ForwardCamera;	// its projection [0][0], [1][1] (TESR_ForwardCamera, PS c165)
	IDirect3DSurface9* ForwardMarkTarget = nullptr;	// surface bound as RT1 this pass: the mark texture, or ForwardMarkMSAA
	IDirect3DSurface9* ForwardMarkMSAA = nullptr;	// multisampled G16R16F twin for an MSAA world target, resolved into the mark at world end
	D3DMULTISAMPLE_TYPE ForwardMsType = D3DMULTISAMPLE_NONE;
	DWORD		ForwardMsQuality = 0;
	void		ForwardReleaseMSAA();
	bool		ForwardBeginWorld(IDirect3DDevice9* Device, bool FirstPerson);	// true: constants changed
	void		ForwardOnBind(IDirect3DDevice9* Device, NiD3DPixelShader* Pixel, NiD3DVertexShader* Vertex);
#ifdef NVR_DEV
	void		ForwardProbe(IDirect3DDevice9* Device);
	void		ForwardReadback(IDirect3DDevice9* Device);	// after SunShadows: mark vs depth distance on a 16x16 grid, logged every 300 frames
#endif
	bool		ForwardEndWorld(IDirect3DDevice9* Device);	// true: constants changed
	void		RecreateTextures(bool cascades, bool ortho, bool cubemaps);

	D3DXVECTOR3	CalculateSmoothedSunDir();
	D3DXVECTOR3	SteppedSunDir = D3DXVECTOR3(0.0f, 0.0f, 1.0f);	// quantized sun of the last CalculateSmoothedSunDir (LOD cascade)

	void		GetCascadeDepths();
	D3DXMATRIX	GetCascadeViewProj(ShadowMapSettings* ShadowMap, D3DXVECTOR3* SunDir);

private:
	bool		texturesInitialized;

	bool		UpdateSettingsFromQuality(int quality);
};
