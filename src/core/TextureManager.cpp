#include <algorithm>
#ifdef NVR_DEV
#include "ShaderCoverage.h"
#endif


void TextureManager::Initialize() {

	Logger::Log("Starting the textures manager...");
	auto timer = TimeLogger();
	
	TheTextureManager = new TextureManager();

	IDirect3DDevice9* Device = TheRenderManager->device;
	UInt32 Width = TheRenderManager->width;
	UInt32 Height = TheRenderManager->height;
	
	// create textures used by NVR and bind them to surfaces
	TheTextureManager->InitTexture("TESR_SourceBuffer", &TheTextureManager->SourceTexture, &TheTextureManager->SourceSurface, Width, Height, D3DFMT_A16B16G16R16F);
	TheTextureManager->InitTexture("TESR_RenderedBuffer", &TheTextureManager->RenderedTexture, &TheTextureManager->RenderedSurface, Width, Height, D3DFMT_A16B16G16R16F);

	Device->CreateTexture(Width, Height, 1, D3DUSAGE_DEPTHSTENCIL, (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z'), D3DPOOL_DEFAULT, &TheTextureManager->DepthTexture, NULL);
	TheTextureManager->RegisterTexture("TESR_DepthBufferWorld",(IDirect3DBaseTexture9**)&TheTextureManager->DepthTexture);
	Device->CreateTexture(Width, Height, 1, D3DUSAGE_DEPTHSTENCIL, (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z'), D3DPOOL_DEFAULT, &TheTextureManager->DepthTextureViewModel, NULL);
	TheTextureManager->RegisterTexture("TESR_DepthBufferViewModel",(IDirect3DBaseTexture9**)&TheTextureManager->DepthTextureViewModel);

	NvAPI_D3D9_RegisterResource(TheTextureManager->DepthTexture);
	NvAPI_D3D9_RegisterResource(TheTextureManager->DepthTextureViewModel);

	if (!TheSettingManager->Original() && TheSettingManager->GetSettingI("Shaders.Terrain.Blending", "Enabled")) {
		if (SUCCEEDED(Device->CreateTexture(Width, Height, 1, D3DUSAGE_DEPTHSTENCIL, (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z'), D3DPOOL_DEFAULT, &TheTextureManager->TerrainBlendDepthTexture, NULL))) {
			TheTextureManager->RegisterTexture("TESR_TerrainBlendDepth", (IDirect3DBaseTexture9**)&TheTextureManager->TerrainBlendDepthTexture);
			NvAPI_D3D9_RegisterResource(TheTextureManager->TerrainBlendDepthTexture);
		}
		else {
			TheTextureManager->TerrainBlendDepthTexture = nullptr;
			Logger::Log("[ERROR] Terrain blending: could not create its depth texture; blending stays off");
		}
	}

	TheTextureManager->RegisterTexture(WordWaterHeightMapBuffer, &TheTextureManager->WaterHeightMapB);
	TheTextureManager->RegisterTexture(WordWaterReflectionMapBuffer, &TheTextureManager->WaterReflectionMapB);

	timer.LogTime("TextureManager::Initialize");
}

/*
* Creates a texture of the given size and format and binds a surface to it, so it can be used as render target.
*/
void TextureManager::InitTexture(const char* Name, IDirect3DTexture9** Texture, IDirect3DSurface9** Surface, int Width, int Height, D3DFORMAT Format, bool mipmaps) {
	IDirect3DDevice9* Device = TheRenderManager->device;
	// create a texture to receive the surface contents
	HRESULT create;
	if (!mipmaps)
		create = Device->CreateTexture(Width, Height, 1, D3DUSAGE_RENDERTARGET, Format, D3DPOOL_DEFAULT, Texture, NULL);
	else
		create = Device->CreateTexture(Width, Height, 0, D3DUSAGE_RENDERTARGET | D3DUSAGE_AUTOGENMIPMAP, Format, D3DPOOL_DEFAULT, Texture, NULL);

	if (FAILED(create)) {
		Logger::Log("[ERROR] : Failed to init texture %s", Name);
#ifdef NVR_DEV
		ShaderCov::Error("texture-init", Name, "");
#endif
		return;
	}

	// set the surface level to the texture.
	(*Texture)->GetSurfaceLevel(0, Surface);
	RegisterTexture(Name, (IDirect3DBaseTexture9**)Texture);
}


/*
* Adds a texture to the list of sampler names recognized in shaders
*/
void TextureManager::RegisterTexture(const char* Name, IDirect3DBaseTexture9** Texture) {
	Logger::Log("Registering Texture %s", Name);
	TextureNames[Name] = Texture;
}

/*
* Gets a texture from the cache based on texture path
*/
IDirect3DBaseTexture9* TextureManager::GetCachedTexture(std::string& pathS) {
	TextureList::iterator t = TextureCache.find(pathS);
	if (t == TextureCache.end()) return nullptr;
	return t->second;
}


IDirect3DBaseTexture9** TextureManager::GetTextureSlotByName(std::string& Name) {
	TexturePointersList::iterator t = TextureNames.find(Name);
	if (t == TextureNames.end()) {
		Logger::Log("[ERROR] Texture %s not found.", Name.c_str());
#ifdef NVR_DEV
		ShaderCov::Error("texture-name", Name.c_str(), "no texture registered under this name");
#endif
		return nullptr;
	}
	return t->second;
}

/*
* Gets a game dynamic texture by the sampler name
*/
IDirect3DBaseTexture9* TextureManager::GetTextureByName(std::string& Name) {
	TexturePointersList::iterator t = TextureNames.find(Name);
	if (t == TextureNames.end()) {
		Logger::Log("[ERROR] Texture %s not found.", Name.c_str());
#ifdef NVR_DEV
		ShaderCov::Error("texture-name", Name.c_str(), "no texture registered under this name");
#endif
		return nullptr;
	}
	return *(t->second);
}


/*
* Creates a file texture in D3DPOOL_DEFAULT (VRAM, no RAM copy: the NVTF bUseDefaultPoolForTextures way).
* Size, mips and format come from the file. Not lockable: anything the CPU reads needs its own SYSTEMMEM/SCRATCH load.
*/
static IDirect3DBaseTexture9* LoadFileTextureDefaultPool(const std::string& Path, TextureRecord::TextureRecordType Type) {
	IDirect3DBaseTexture9* Texture = nullptr;
	IDirect3DDevice9* Device = TheRenderManager->device;
	switch (Type) {
	case TextureRecord::TextureRecordType::PlanarBuffer:
		D3DXCreateTextureFromFileExA(Device, Path.c_str(), D3DX_DEFAULT, D3DX_DEFAULT, D3DX_DEFAULT, 0, D3DFMT_UNKNOWN, D3DPOOL_DEFAULT,
			D3DX_DEFAULT, D3DX_DEFAULT, 0, NULL, NULL, (IDirect3DTexture9**)&Texture);
		break;
	case TextureRecord::TextureRecordType::VolumeBuffer:
		D3DXCreateVolumeTextureFromFileExA(Device, Path.c_str(), D3DX_DEFAULT, D3DX_DEFAULT, D3DX_DEFAULT, D3DX_DEFAULT, 0, D3DFMT_UNKNOWN, D3DPOOL_DEFAULT,
			D3DX_DEFAULT, D3DX_DEFAULT, 0, NULL, NULL, (IDirect3DVolumeTexture9**)&Texture);
		break;
	case TextureRecord::TextureRecordType::CubeBuffer:
		D3DXCreateCubeTextureFromFileExA(Device, Path.c_str(), D3DX_DEFAULT, D3DX_DEFAULT, 0, D3DFMT_UNKNOWN, D3DPOOL_DEFAULT,
			D3DX_DEFAULT, D3DX_DEFAULT, 0, NULL, NULL, (IDirect3DCubeTexture9**)&Texture);
		break;
	default:
		Logger::Log("[ERROR] : Invalid texture type %i for %s", (int)Type, Path.c_str());
#ifdef NVR_DEV
		ShaderCov::Error("texture-type", Path.c_str(), "");
#endif
	}
	return Texture;
}

/*
* Loads the actual texture file or get it from cache based on type/Name
*/
IDirect3DBaseTexture9* TextureManager::GetFileTexture(std::string TexturePath, TextureRecord::TextureRecordType Type) {

	IDirect3DBaseTexture9* Texture = GetCachedTexture(TexturePath);
	if (Texture) return Texture;

	Texture = LoadFileTextureDefaultPool(TexturePath, Type);

#ifdef NVR_DEV
	if (!Texture) ShaderCov::Error("texture-file", TexturePath.c_str(), "could not load");
#endif
	if (!Texture) Logger::Log("[ERROR] : Couldn't load texture file %s", TexturePath.c_str());
	else {
		DefaultPoolFileTextures++;
		Logger::Log("Loaded texture file %s (D3DPOOL_DEFAULT, %u total)", TexturePath.c_str(), DefaultPoolFileTextures);
	}

	// add texture to cache
	TextureCache[TexturePath] = Texture;
	return Texture;
}

void TextureManager::SetWaterHeightMap(IDirect3DBaseTexture9* WaterHeightMap) {
    if (WaterHeightMapB == WaterHeightMap) return;
    WaterHeightMapB = WaterHeightMap;  //This may cause crashes on certain conditions
//    Logger::Log("Binding %0X", WaterHeightMap);
	for (WaterMapList::iterator it = TheTextureManager->WaterHeightMapTextures.begin(); it != TheTextureManager->WaterHeightMapTextures.end(); it++){
		 (*it)->Texture = WaterHeightMap;
	}
}


void TextureManager::SetWaterReflectionMap(IDirect3DBaseTexture9* WaterReflectionMap) {
    if (WaterReflectionMapB == WaterReflectionMap) return;
    WaterReflectionMapB = WaterReflectionMap;
//    Logger::Log("Binding %0X", WaterReflectionMap);
	for (WaterMapList::iterator it = TheTextureManager->WaterReflectionMapTextures.begin(); it != TheTextureManager->WaterReflectionMapTextures.end(); it++){
		 (*it)->Texture = WaterReflectionMap;
	}
}



/*
* Debug function to save the texture from the sampler into a "Test" folder
*/
void TextureManager::DumpToFile (IDirect3DTexture9* Texture, const char*  Name) {
	IDirect3DSurface9* Surface = nullptr;
	Texture->GetSurfaceLevel(0, &Surface);
	char path[32] = ".\\Test\\";
	strcat(path, Name);
	strcat(path, ".jpg");
	if (Surface) {
		D3DXSaveSurfaceToFileA(path, D3DXIFF_JPG, Surface, NULL, NULL);
		Surface->Release();
		Surface = nullptr;
	}
	else {
		Logger::Log("Surface is null for %s", Name);
	}
}