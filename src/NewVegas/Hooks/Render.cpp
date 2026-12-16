#pragma once
#include "../../core/GpuProfiler.h"
#include "../../core/HiddenObjectCulling.h"
#include "../../core/DevDiagnostics.h"
#include "../../core/ConstantFilter.h"
#include "../../core/OptCounters.h"
#ifdef NVR_DEV
#include "../../core/BenchFrame.h"
#include "../../core/TestRunner.h"	// dev build only
#include "../../core/ShaderCoverage.h"
#endif
#include "../../core/MaterialRules.h"
#include "../../core/ScopeCamera.h"
#include <fstream>
#include <sstream>
#include <unordered_set>
#include <intrin.h>	// _ReturnAddress (ScopeScene)

// WaterReflectionSkip: set when a WATER pixel shader is bound in the main view, cleared at each reflection render
static bool WaterDrawnSinceReflection = true;
static int WaterQuietFrames = 0;
static unsigned WaterSkipped = 0, WaterRan = 0;
// Water pixels of the main view: one occlusion query per run of consecutive WATER binds, read at the next reflection render.
static const int WaterQueryMax = 8;
static IDirect3DQuery9* WaterQueries[WaterQueryMax] = {};
static int WaterQueriesIssued = 0;		// issued (ended) since the last read
static bool WaterQueryOpen = false;
static unsigned WaterScreenPixels = 0;
static unsigned long long WaterPixelsLast = 0;	// water pixels of the last finished frame
static bool WaterPixelsKnown = false;
static unsigned WaterHalfToggle = 0, WaterHalfSkipped = 0;
static unsigned WaterBindsFrame = 0, WaterDiagFrames = 0;
static DWORD WaterDiagLast = 0;
static void WaterQueryEnd() {
	if (!WaterQueryOpen) return;
	WaterQueries[WaterQueriesIssued++]->Issue(D3DISSUE_END);
	WaterQueryOpen = false;
}
static void WaterQueryBegin(IDirect3DDevice9* device) {
	if (WaterQueryOpen || WaterQueriesIssued >= WaterQueryMax) return;
	IDirect3DQuery9*& q = WaterQueries[WaterQueriesIssued];
	if (!q && FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, &q))) { q = nullptr; return; }
	if (!WaterScreenPixels) { D3DVIEWPORT9 vp; if (SUCCEEDED(device->GetViewport(&vp))) WaterScreenPixels = vp.Width * vp.Height; }
	q->Issue(D3DISSUE_BEGIN);
	WaterQueryOpen = true;
}
// Called at the reflection render (once a frame, before the main view's water): sums last frame's queries.
static void WaterQueriesRead() {
	WaterQueryEnd();
	unsigned long long sum = 0; bool ok = WaterQueriesIssued > 0 || WaterPixelsKnown;
	for (int i = 0; i < WaterQueriesIssued; i++) {
		DWORD px = 0;
		if (WaterQueries[i]->GetData(&px, sizeof(px), 0) != S_OK) { ok = false; break; }	// not ready: no stall, keep the old count
		sum += px;
	}
	if (WaterQueriesIssued > 0 && ok) { WaterPixelsLast = sum; WaterPixelsKnown = true; }
	WaterQueriesIssued = 0;
}

// A plugin's extra camera drawing the world (B42 Optics' picture-in-picture scope; core/ScopeCamera.h). Adapted from Vegas
// Shaders' Render.cpp namespace ScopeScene. Both functions are cdecl. The game calls them itself too (world scene, screen
// splatter, menus' 3D views, cube maps): those calls come from inside FalloutNV.exe and pass straight through. A call from a
// plugin, with a camera that is not the world's, over the world's own scene graph, is noted at AccumulateScene; the
// RenderScene that follows with the same camera is the picture.
// A shader gets its constants only when its D3D handle changes (ShaderRecord::SetCT). Set before and after an extra
// camera's scene, whose camera constants differ from the frame's: the next bind of each type uploads whatever was bound.
static bool ForceVertexConstants = false;
static bool ForcePixelConstants = false;

namespace ScopeScene {
	typedef void(__cdecl* AccumulateSceneFn)(NiCamera*, NiAVObject*, void*, UInt32);
	typedef void(__cdecl* RenderSceneFn)(NiCamera*, void*, UInt32);
	static AccumulateSceneFn AccumulateSceneNext = (AccumulateSceneFn)Hooks::AccumulateScene;
	static RenderSceneFn RenderSceneNext = (RenderSceneFn)Hooks::RenderScene;

	enum Kind { Scope, NonScope, Other };

	static bool InExe(UInt32 address) {
		static UInt32 begin = 0, end = 0;
		if (!end) {
			const UInt8* image = (const UInt8*)GetModuleHandleA(NULL);
			const IMAGE_NT_HEADERS* headers = (const IMAGE_NT_HEADERS*)(image + ((const IMAGE_DOS_HEADER*)image)->e_lfanew);
			begin = (UInt32)image;
			end = begin + headers->OptionalHeader.SizeOfImage;
		}
		return address >= begin && address < end;
	}

	static HMODULE ModuleOf(const void* address) {
		HMODULE module = nullptr;
		GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)address, &module);
		return module;
	}

	static void ModuleName(UInt32 address, char* name, size_t size) {
		char path[MAX_PATH] = {};
		HMODULE module = ModuleOf((const void*)address);
		const char* file = nullptr;
		if (module && GetModuleFileNameA(module, path, MAX_PATH)) file = strrchr(path, '\\');
		strncpy_s(name, size, file ? file + 1 : "unknown", _TRUNCATE);
	}

	static bool Contains(const char* text, const char* part) {
		if (!text) return false;
		const size_t length = strlen(part);
		for (; *text; text++) if (!_strnicmp(text, part, length)) return true;
		return false;
	}

	// The scene a plugin walks is the world's: the world's ShadowSceneNode itself, a node above it or one below it.
	static bool WorldRooted(const NiAVObject* scene) {
		const NiAVObject* world = (const NiAVObject*)BSShaderManager::GetShadowSceneNode(BSShaderManager::BSSM_SSN_WORLD);
		if (!scene || !world) return false;
		const NiAVObject* node = world;
		for (int depth = 0; node && depth < 8; depth++, node = node->m_parent) if (node == scene) return true;
		node = scene->m_parent;
		for (int depth = 0; node && depth < 16; depth++, node = node->m_parent) if (node == world) return true;
		return false;
	}

	static float FovDegrees(float low, float high) { return D3DXToDegree(2.0f * atanf(0.5f * (high - low))); }

	// A scope: a square target, a perspective field of view under 85 degrees. Cube map faces and reflection cameras are
	// NonScope. Anything else (VATS Extender's picture, orthographic or screen shaped cameras) is left alone.
	static Kind Classify(const NiCamera* camera, UINT width, UINT height, const char* module) {
		const NiFrustum& frustum = camera->Frustum;
		const float fovX = FovDegrees(frustum.Left, frustum.Right), fovY = FovDegrees(frustum.Bottom, frustum.Top);
		const char* name = camera->m_pcName;
		if (Contains(module, "dynamicreflection") || Contains(name, "reflect") || Contains(name, "cubemap") || Contains(name, "envmap")) return NonScope;
		if (Contains(module, "itr-nvse") || !width || width != height || frustum.Ortho) return Other;
		if (fovX >= 85.0f && fovY >= 85.0f) return NonScope;
		return fovX < 85.0f && fovY < 85.0f ? Scope : Other;
	}

	// One line for each different caller / camera / picture (at most 16 a session).
	static void LogScene(const NiCamera* camera, const char* module, UINT width, UINT height, D3DFORMAT format, Kind kind) {
		static std::unordered_set<std::string> seen;
		const NiFrustum& frustum = camera->Frustum;
		const float fovX = FovDegrees(frustum.Left, frustum.Right), fovY = FovDegrees(frustum.Bottom, frustum.Top);
		char key[256];
		_snprintf_s(key, _TRUNCATE, "%s|%s|%ux%u|%d|%d|%d", module, camera->m_pcName ? camera->m_pcName : "?", width, height, (int)format, (int)fovX, (int)kind);
		if (seen.size() >= 16 || !seen.insert(key).second) return;
		Logger::Log("[Scope] extra camera scene of the world: camera '%s', drawn by %s into a %ux%u target (format %d), field of view %.2f x %.2f degrees, near %.2f, far %.0f%s: %s.",
			camera->m_pcName ? camera->m_pcName : "?", module, width, height, (int)format, fovX, fovY, frustum.Near, frustum.Far, frustum.Ortho ? ", orthographic" : "",
			kind == Scope ? "a scope" : kind == NonScope ? "a cube map or reflection camera, not a scope" : "not a scope, left alone");
	}

	// Shaders 1: terrain and object parallax off in the picture (depth scale 0), put back when the scene ends.
	struct CheapScope {
		float* terrain = nullptr;
		float* objects = nullptr;
		float savedTerrain = 0.0f, savedObjects = 0.0f;
		explicit CheapScope(bool on) {
			if (!on) return;
			if (TerrainShaders* shaders = TheShaderManager->Shaders.Terrain) {
				terrain = &shaders->ParallaxConstants.Data.x;
				savedTerrain = *terrain;
				*terrain = 0.0f;
			}
			if (POMShaders* shaders = TheShaderManager->Shaders.POM) {
				objects = &shaders->Constants.Data.x;
				savedObjects = *objects;
				*objects = 0.0f;
			}
		}
		~CheapScope() {
			if (terrain) *terrain = savedTerrain;
			if (objects) *objects = savedObjects;
		}
	};

	static void Draw(NiCamera* camera, void* accumulator, UInt32 flag) {
		UINT width = 0, height = 0;
		D3DFORMAT format = D3DFMT_UNKNOWN;
		IDirect3DSurface9* target = nullptr;
		if (SUCCEEDED(TheRenderManager->device->GetRenderTarget(0, &target)) && target) {
			D3DSURFACE_DESC desc = {};
			if (SUCCEEDED(target->GetDesc(&desc))) { width = desc.Width; height = desc.Height; format = desc.Format; }
			target->Release();
		}
		char module[MAX_PATH];
		ModuleName(ScopeCamera::PendingCaller, module, sizeof(module));
		const Kind kind = Classify(camera, width, height, module);
		LogScene(camera, module, width, height, format, kind);
		if (kind == Other) { RenderSceneNext(camera, accumulator, flag); return; }

		// The scope picture with its own camera's constants (without them: the main camera's of the last frame). Not for a
		// picture drawn with the game's shaders, which read none of them.
		const bool scope = kind == Scope;
		const D3DXVECTOR4 mainCamera = TheRenderManager->CameraPosition;	// the last frame's, replaced by BeginExtraCamera
		const bool gameShaders = !scope || ScopeCamera::Shaders == 2;
		const bool own = scope && !gameShaders && ScopeCamera::OwnCamera && TheShaderManager->BeginExtraCamera(camera, width, height);
		if (scope && !gameShaders) {
			static int logged = -1;
			if (logged != (int)own) {
				logged = (int)own;
				if (own) {
					const NiPoint3& at = camera->m_worldTransform.pos;
					Logger::Log("[Scope] OwnCamera: the picture is drawn with its own camera's constants (camera at %.0f %.0f %.0f, 1/%u x 1/%u).", at.x, at.y, at.z, width, height);
				}
				else Logger::Log("[Scope] OwnCamera not in effect (%s): the picture is drawn with the main camera's constants.", ScopeCamera::OwnCamera ? "the camera's frustum cannot be used" : "off");
			}
		}
		{
			CheapScope cheap(scope && ScopeCamera::Shaders == 1);
			if (scope) ForceVertexConstants = ForcePixelConstants = true;
			ScopeCamera::InScene = true;
			ScopeCamera::NonScope = !scope;
			ScopeCamera::GameShaders = gameShaders;
			ScopeCamera::GameWater = !scope || ScopeCamera::Water == 1;
			RenderSceneNext(camera, accumulator, flag);
			ScopeCamera::InScene = ScopeCamera::NonScope = ScopeCamera::GameShaders = ScopeCamera::GameWater = false;
		}
		// The sun's shadows over the finished picture: NVGX draws them as a screen pass, which only the main view gets. They need
		// the scope camera's constants even where the picture itself was drawn without them (Shaders 2, OwnCamera off).
		ScopeShadowsEffect* shadows = TheShaderManager->Effects.ScopeShadows;
		const bool drawShadows = scope && ScopeCamera::Shadows && shadows;
		const bool forShadows = drawShadows && !own && TheShaderManager->BeginExtraCamera(camera, width, height);
		if (drawShadows && (own || forShadows)) shadows->Draw(TheRenderManager->device, camera, mainCamera);
		if (own || forShadows) TheShaderManager->EndExtraCamera();
		if (scope) ForceVertexConstants = ForcePixelConstants = true;	// the frame's first bind uploads the main values again
		if (scope) ScopeCamera::ScenesDrawn++;
		else ScopeCamera::OtherScenesDrawn++;
	}

	static void __cdecl AccumulateSceneHook(NiCamera* camera, NiAVObject* scene, void* culler, UInt32 flag) {
		// The game's own walk of the world ends at the camera compare, its other walks at the address test.
		if (ScopeCamera::Active() && camera && WorldSceneGraph && camera != WorldSceneGraph->camera) {
			const UInt32 caller = (UInt32)_ReturnAddress();
			if (!InExe(caller) && ModuleOf((const void*)caller) != ModuleOf(&ScopeCamera::Pending) && WorldRooted(scene)) {
				ScopeCamera::Pending = camera;
				ScopeCamera::PendingCaller = caller;
			}
		}
		AccumulateSceneNext(camera, scene, culler, flag);
	}

	static void __cdecl RenderSceneHook(NiCamera* camera, void* accumulator, UInt32 flag) {
		// The game's own calls end here: no plugin walked the world for this camera just before.
		if (!camera || camera != ScopeCamera::Pending) { RenderSceneNext(camera, accumulator, flag); return; }
		ScopeCamera::Pending = nullptr;
		if (!ScopeCamera::Active() || ScopeCamera::InScene || InExe((UInt32)_ReturnAddress())) { RenderSceneNext(camera, accumulator, flag); return; }
		Draw(camera, accumulator, flag);
	}

	// Once a frame (RenderHook).
	static void FrameTick() {
		ScopeCamera::Frame++;
		ScopeCamera::ReadSettings();
#ifdef NVR_DEV
		// Dev build: what was drawn in the last 5 seconds, with the weapon holstered, drawn or aimed (viewmodel clip distance set).
		if (!ScopeCamera::HooksIn) return;
		static DWORD start = GetTickCount();
		static unsigned frames = 0, weaponOut = 0, aiming = 0, scopes = 0, others = 0, clouds = 0;
		static int lastState = -1;
		CombineDepthEffect* depth = TheShaderManager->Effects.CombineDepth;
		frames++;
		if (Player && Player->process && Player->process->IsWeaponOut()) weaponOut++;
		if (depth && depth->johnnyguitar && depth->JG_GetClipDist && depth->JG_GetClipDist()) aiming++;
		const DWORD elapsed = GetTickCount() - start;
		if (elapsed < 5000) return;
		const unsigned drawn = ScopeCamera::ScenesDrawn - scopes, other = ScopeCamera::OtherScenesDrawn - others;
		const int state = (drawn ? 1 : 0) | (weaponOut ? 2 : 0) | (aiming ? 4 : 0);
		if (drawn || aiming || state != lastState)
			Logger::Log("[Scope] last %.1f s: %u frames, %u scope scenes, %u other plugin scenes; weapon out in %u frames, viewmodel clip distance set (aiming) in %u frames; cloud layer binds in scope scenes %u.",
				elapsed / 1000.0f, frames, drawn, other, weaponOut, aiming, ScopeCamera::CloudBinds - clouds);
		lastState = state;
		start += elapsed;
		frames = weaponOut = aiming = 0;
		scopes = ScopeCamera::ScenesDrawn;
		others = ScopeCamera::OtherScenesDrawn;
		clouds = ScopeCamera::CloudBinds;
#endif
	}
}

// Each function is hooked only where its first bytes are the game's, or a jump another plugin put there (Detours then chains
// through that plugin's hook).
void AttachScopeCameraHooks() {
	ScopeCamera::ReadSettings(true);
	if (!ScopeCamera::Detect) {
		Logger::Log("[Scope] Detect off at startup: the extra camera hooks are not installed (restart to change).");
		return;
	}
	const UInt8* accumulate = (const UInt8*)Hooks::AccumulateScene;
	const UInt8* render = (const UInt8*)Hooks::RenderScene;
	const bool accumulateKnown = (accumulate[0] == 0x6A && accumulate[1] == 0xFF && accumulate[2] == 0x68) || accumulate[0] == 0xE9;	// PUSH -1; PUSH handler
	const bool renderKnown = (render[0] == 0x8B && render[1] == 0x0D && render[6] == 0x56) || render[0] == 0xE9;	// MOV ECX,[renderer]; PUSH ESI
	if (!accumulateKnown || !renderKnown) {
		Logger::Log("[Scope] the code at %08X / %08X is not the game's (first bytes %02X %02X / %02X %02X): not hooked.",
			Hooks::AccumulateScene, Hooks::RenderScene, accumulate[0], accumulate[1], render[0], render[1]);
		return;
	}
	const bool chained = accumulate[0] == 0xE9 || render[0] == 0xE9;
	DetourTransactionBegin();
	DetourUpdateThread(GetCurrentThread());
	DetourAttach(&(PVOID&)ScopeScene::AccumulateSceneNext, &ScopeScene::AccumulateSceneHook);
	DetourAttach(&(PVOID&)ScopeScene::RenderSceneNext, &ScopeScene::RenderSceneHook);
	const LONG result = DetourTransactionCommit();
	ScopeCamera::HooksIn = result == NO_ERROR;
	Logger::Log("[Scope] BSShaderUtil::AccumulateScene / RenderScene %s (error %ld)%s.", ScopeCamera::HooksIn ? "hooked" : "NOT hooked", result,
		chained ? ", through another plugin's hook" : "");
}

void (__thiscall* Render)(Main*, BSRenderedTexture*, int, int) = (void (__thiscall*)(Main*, BSRenderedTexture*, int, int))Hooks::Render;
void __fastcall RenderHook(Main* This, UInt32 edx, BSRenderedTexture* RenderedTexture, int Arg2, int Arg3) {
	
	SettingsMainStruct* SettingsMain = &TheSettingManager->SettingsMain;

	GpuProfiler::FrameStart(TheRenderManager->device);
	ConstantFilter::BeginFrame(TheRenderManager->device);
	HiddenObjectCulling::BeginFrame(TheRenderManager->device);	// Vegas Shaders port, off unless installed
#ifdef NVR_DEV
	Bench::OnFrame();
	OptCounters::OnFrame();
	D3DThreads::Frame(TheRenderManager->device);
#endif
	TheFrameRateManager->UpdatePerformance();
	TheCameraManager->SetSceneGraph();
	if (TheShaderManager->Effects.CombineDepth) TheShaderManager->Effects.CombineDepth->BeginFrame();
	ScopeScene::FrameTick();
	TheRenderManager->UpdateSceneCameraData();
	TheRenderManager->SetupSceneCamera();

	TheShaderManager->UpdateConstants();
	//if (SettingsMain->Develop.TraceShaders && InterfaceManager->IsActive(Menu::MenuType::kMenuType_None) && Global->OnKeyDown(SettingsMain->Develop.TraceShaders) && DWNode::Get() == NULL) DWNode::Create();
	// Another mod's SKYTEX without TESR_CloudsHide wins: hide the game's flat clouds by culling their layers instead
	VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds;
	if (clouds) clouds->CullGameClouds();
	(*Render)(This, RenderedTexture, Arg2, Arg3);
	if (clouds) clouds->RestoreGameClouds();

}

// World breakdown (GpuProfiler WorldBreakdown): pixel shader -> category, cached per shader. Reuses SetShaders, no new hook.
static int ClassifyWorldPass(NiD3DPixelShaderEx* Shader) {
	using namespace GpuProfiler;
	if (!Shader || !Shader->Name) return WC_Other;
	if (HiddenObjectCulling::BoundLamp) return WC_Lamp;
	static std::unordered_map<const void*, int> sCache;
	auto it = sCache.find(Shader);
	if (it != sCache.end()) return it->second;
	int cat = WC_Other;
	const char* n = Shader->Name;
	if (!strncmp(n, "SKIN", 4)) cat = WC_Skin;
	else if (ShaderCollection* c = TheShaderManager->GetShaderCollection(n)) {
		const auto& S = TheShaderManager->Shaders;
		if (c == S.Terrain) cat = WC_Terrain;
		else if (c == S.PBR) cat = WC_Objects;
		else if (c == S.POM) cat = WC_POM;
		else if (c == S.Grass) cat = WC_Grass;
		else if (c == S.Water) cat = WC_Water;
		else if (c == S.Sky) cat = WC_Sky;
	}
	sCache[Shader] = cat;
	return cat;
}

static int PreShaderId(NiD3DPixelShaderEx* Pixel, NiD3DVertexShaderEx* Vertex) {
	static std::unordered_map<const void*, int> sCache;
	const void* key = Pixel ? (const void*)Pixel : (const void*)Vertex;
	if (!key) return -1;
	auto it = sCache.find(key);
	if (it != sCache.end()) return it->second;
	const char* name = Pixel && Pixel->Name ? Pixel->Name : (Vertex ? Vertex->Name : nullptr);
	const int id = GpuProfiler::PreId(name);
	sCache[key] = id;
	return id;
}

// Material rules (core/MaterialRules.h, from NVR Unofficial Optimized p84, GPL): per object, the diffuse texture's path picks a class from
// NewVegasReloaded.dll.materials.txt; its values go to pixel shader constants c197-c199 for the object shaders. Called per object from the
// RenderPassImmediately_Standard/_Skinned detours (BeginPass, so SetShadersHook, runs only when the shader or pass changes: later objects of a
// batch would keep the first one's values and blink), and from SetShadersHook as a fallback for draws that skip those entries.
// Does nothing unless [Shaders.PBR.MaterialRules] Enabled and PBR on.
namespace MaterialRulesDraw {
	static MaterialRules::Table Table;
	static bool Loaded = false;
	struct Entry { std::string Path; int Rule; const char* Seen; UInt32 Cell; };	// Seen: the path buffer last compared
	static std::unordered_map<const NiSourceTexture*, Entry> ByTexture;
	// A path pointer is only trusted until the player changes cell: textures unload there and addresses get reused.
	static TESObjectCELL* LastCell = nullptr;
	static UInt32 CellCount = 1;
	static const NiSourceTexture* LastDiffuse = nullptr;	// the previous object's answer (same object asked twice, shared textures)
	static const char* LastPath = nullptr;
	static int LastRule = 0;
	static float Current[12] = {};
	static bool Active = false;
	static bool PerObject = false;	// the RenderPassImmediately detours call ForObject for every object

	static void Load() {
		Loaded = true;
		char path[MAX_PATH] = {};
		HMODULE module = nullptr;
		GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&Load, &module);
		GetModuleFileNameA(module, path, MAX_PATH);
		char* name = strrchr(path, '\\');	// next to the DLL, under NVR's file name (see NewVegas/Defines.h)
		if (name) strcpy_s(name + 1, path + MAX_PATH - name - 1, "NewVegasReloaded.dll.materials.txt");
		std::ifstream file(path, std::ios::binary);
		if (!file) { Logger::Log("MaterialRules: %s not found, no rules.", path); return; }
		std::stringstream text;
		text << file.rdbuf();
		std::string errors;
		if (!Table.Load(text.str(), errors)) Logger::Log("MaterialRules: lines skipped in %s: %s", path, errors.c_str());
		Logger::Log("MaterialRules: %d classes read from %s.", Table.Count() - 1, path);
	}

	static int RuleFor(NiGeometry* geometry, bool log) {
		BSShaderProperty* property = (BSShaderProperty*)geometry->GetProperty(NiProperty::PropertyType::kType_Shade);
		if (!property) return 0;
		const UInt32 vtable = *(UInt32*)property;
		if (vtable != 0x10AE0D0 && vtable != 0x10B9910) return 0;	// BSShaderPPLightingProperty and its subclass
		if (property->ulFlags[0] & BSShaderProperty::Landscape) return 0;
		BSShaderPPLightingProperty* lighting = (BSShaderPPLightingProperty*)property;
		const NiSourceTexture* diffuse = lighting->ppTextures[0] ? lighting->ppTextures[0][0] : nullptr;
		if (!diffuse || !diffuse->ddsPath1 || !diffuse->ddsPath1[0]) return 0;
		const char* path = diffuse->ddsPath1;
		if (Player->parentCell != LastCell) {
			LastCell = Player->parentCell;
			CellCount++;
			LastDiffuse = nullptr;
		}
		if (diffuse == LastDiffuse && path == LastPath) return LastRule;
		int rule;
		auto known = ByTexture.find(diffuse);
		// same buffer as last time: no string compare per draw
		if (known != ByTexture.end() && ((known->second.Seen == path && known->second.Cell == CellCount) || known->second.Path == path)) {
			known->second.Seen = path;
			known->second.Cell = CellCount;
			rule = known->second.Rule;
		}
		else {
			rule = Table.Match(MaterialRules::Normalize(path));
			ByTexture[diffuse] = { std::string(path), rule, path, CellCount };
			if (log && rule) Logger::Log("[MaterialRules] %s -> %s", path, Table.Get(rule).Name.c_str());
		}
		LastDiffuse = diffuse;
		LastPath = path;
		LastRule = rule;
		return rule;
	}

	// Character skin: hands and bodies are drawn by the object shaders, which read their highlight mask as a glossy
	// surface (they looked wet). Told apart by the diffuse texture's folder; hair, eyes and teeth are not skin.
	static bool IsSkin(NiGeometry* geometry) {
		BSShaderProperty* property = (BSShaderProperty*)geometry->GetProperty(NiProperty::PropertyType::kType_Shade);
		if (!property) return false;
		const UInt32 vtable = *(UInt32*)property;
		if (vtable != 0x10AE0D0 && vtable != 0x10B9910) return false;
		BSShaderPPLightingProperty* lighting = (BSShaderPPLightingProperty*)property;
		const NiSourceTexture* diffuse = lighting->ppTextures[0] ? lighting->ppTextures[0][0] : nullptr;
		if (!diffuse || !diffuse->ddsPath1) return false;
		char path[MAX_PATH];
		size_t n = 0;
		for (const char* c = diffuse->ddsPath1; *c && n < MAX_PATH - 1; ++c) path[n++] = *c == '/' ? '\\' : (char)tolower((unsigned char)*c);
		path[n] = 0;
		const char* folder = strstr(path, "characters\\");
		if (!folder) return false;
		for (const char* other : { "hair", "eye", "beard", "brow", "lash", "teeth", "mouth" })
			if (strstr(folder, other)) return false;
		return true;
	}

	static float Skin = 0.0f;	// what c196 holds
	static void SkinForObject(PBRShaders* pbr, NiGeometry* geometry) {
		const float value = (pbr && pbr->Enabled && pbr->SkinRoughness > 0.0f && geometry && IsSkin(geometry)) ? pbr->SkinRoughness : 0.0f;
		if (value == Skin) return;
		Skin = value;
		const float constant[4] = { value, 0.0f, 0.0f, 0.0f };
		TheRenderManager->device->SetPixelShaderConstantF(196, constant, 1);
	}

	// PBR ambient sky/ground split: world up in this mesh's own axes (VS c150, NVR_ObjectUp). The object shaders light in the
	// mesh's axes, and (0,0,1) there is world up only for meshes that are not tilted: LOD meshes are built upright, placed rocks
	// and decals often are not, so a rock changed colour when it swapped to its LOD. Skinned draws don't read it.
	static void UpForObject(PBRShaders* pbr, NiGeometry* geometry) {
		if (!pbr || !pbr->Enabled || !geometry) return;
		const NiMatrix33& rot = geometry->m_worldTransform.rot;	// world = rot * model, so model-space up = third row
		float up[4] = { rot.data[2][0], rot.data[2][1], rot.data[2][2], 0.0f };
		const float length = sqrtf(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
		if (length < 0.0001f) { up[0] = 0.0f; up[1] = 0.0f; up[2] = 1.0f; }
		else { up[0] /= length; up[1] /= length; up[2] /= length; }
		TheRenderManager->device->SetVertexShaderConstantF(150, up, 1);
	}

	// Stable alpha-tested foliage (Includes/Foliage.hlsl): tells the object shaders (c195) whether this mesh is alpha
	// tested and not blended. Only with the per-object detours: a per-bind answer would stick to later objects of a batch.
	static float AlphaTested = 0.0f;	// what c195 holds
	static void AlphaForObject(PBRShaders* pbr, NiGeometry* geometry) {
		// the object shaders test the mode themselves: nothing to upload while they are not in use or foliage is off
		if (!pbr || !pbr->Enabled || pbr->Foliage.z <= 0.0f) return;
		float value = 0.0f;
		if (PerObject && geometry) {
			const NiAlphaProperty* alpha = (const NiAlphaProperty*)geometry->GetProperty(NiProperty::PropertyType::kType_Alpha);
			if (alpha && (alpha->flags & NiAlphaProperty::TEST_ENABLE_MASK) && !(alpha->flags & NiAlphaProperty::ALPHA_BLEND_MASK)) value = 1.0f;
		}
		if (value == AlphaTested) return;
		AlphaTested = value;
		const float constant[4] = { value, 0.0f, 0.0f, 0.0f };
		TheRenderManager->device->SetPixelShaderConstantF(195, constant, 1);
	}

	static void ForObject(NiGeometry* geometry) {
		PBRShaders* pbr = TheShaderManager->Shaders.PBR;
		AlphaForObject(pbr, geometry);
		SkinForObject(pbr, geometry);
		UpForObject(pbr, geometry);
		if (!pbr || !pbr->Enabled || !pbr->MaterialRulesSettings.Enabled) {
			if (Active && pbr) {
				TheRenderManager->device->SetPixelShaderConstantF(197, (const float*)&pbr->MaterialRule, 1);
				TheRenderManager->device->SetPixelShaderConstantF(198, (const float*)&pbr->MaterialRough, 1);
			}
			Active = false;
			return;
		}
		if (!Loaded) Load();
		const int index = geometry ? RuleFor(geometry, pbr->MaterialRulesSettings.LogMatches) : 0;
		float values[12] = {
			0.0f, 0.0f, 0.0f, 1.0f,
			-1.0f, -1.0f, pbr->MaterialRough.z, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f };
		if (index) {
			const MaterialRules::Rule& rule = Table.Get(index);
			const bool metal = pbr->MaterialRulesSettings.MetalOn && rule.Metal != MaterialRules::MetalOff;
			values[0] = 1.0f;
			values[1] = metal ? rule.Strength : 0.0f;
			values[2] = rule.Metal == MaterialRules::MetalFull ? 2.0f : 0.0f;
			values[3] = rule.Reflections;
			values[4] = rule.RoughMin;
			values[5] = rule.RoughMax;
			values[8] = rule.Tint[0];
			values[9] = rule.Tint[1];
			values[10] = rule.Tint[2];
		}
		if (Active && !memcmp(values, Current, sizeof(values))) return;
		memcpy(Current, values, sizeof(values));
		Active = true;
		TheRenderManager->device->SetPixelShaderConstantF(197, Current, 3);
	}
}

void (__thiscall* SetShaders)(BSShader*, UInt32) = (void (__thiscall*)(BSShader*, UInt32))Hooks::SetShaders;
void __fastcall SetShadersHook(BSShader* This, UInt32 edx, UInt32 PassIndex) {
	
	NiGeometry* Geometry = *(NiGeometry**)(*(void**)0x011F91E0);
	NiD3DPass* Pass = *(NiD3DPass**)0x0126F74C;
	NiD3DVertexShaderEx* VertexShader = (NiD3DVertexShaderEx*)Pass->VertexShader;
	NiD3DPixelShaderEx* PixelShader = (NiD3DPixelShaderEx*)Pass->PixelShader;
	IDirect3DVertexShader9* VertexShader2 = TheRenderManager->renderState->GetVertexShader();
	IDirect3DPixelShader9* PixelShader2 = TheRenderManager->renderState->GetPixelShader();
#ifdef NVR_DEV
	if (ShadowsExteriorEffect* fs = TheShaderManager->Effects.ShadowsExteriors) fs->ForwardProbe(TheRenderManager->device);
#endif

	// Volumetric clouds: the game's cloud layers (SKYTEX.pso TESR_CloudsHide) are hidden in the main view while the clouds
	// draw; set before the shader's constants are uploaded below. Reflections and other plugins' cubemaps keep them.
	if (VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds) {
		clouds->Constants.Hide.x = clouds->HideForCurrentDraw(PixelShader);
		if (VolumetricCloudsEffect::InReflections > 0) clouds->CaptureReflection(TheRenderManager->device);	// first bind of the reflection pass
	}

	// In an extra camera's picture every draw (Shaders 2, cube map cameras) or the water's alone (Water 1: NVGX's water reads the
	// main view's depth and reflection by screen position) takes the game's own pair. The next bind picks NVGX's again.
	bool gamePair = false;
	if (ScopeCamera::InScene) {
		const char* name = PixelShader ? PixelShader->Name : nullptr;
		gamePair = ScopeCamera::GameShaders || (ScopeCamera::GameWater && name && !strncmp(name, "WATER", 5));
		if (!ScopeCamera::NonScope && name && !_stricmp(name, "SKYTEX.pso")) ScopeCamera::CloudBinds++;
	}

	if (VertexShader) {
		if (gamePair && VertexShader->ShaderHandleBackup) VertexShader->ShaderHandle = (IDirect3DVertexShader9*)VertexShader->ShaderHandleBackup;
		else {
			VertexShader->SetupShader(ForceVertexConstants ? nullptr : VertexShader2);
			ForceVertexConstants = false;
		}
	}
	else {
		Logger::Log("Error getting vertex shader for pass %s", Pointers::Functions::GetPassDescription(PassIndex));
	}
	if (PixelShader) {
		if (gamePair && PixelShader->ShaderHandleBackup) PixelShader->ShaderHandle = (IDirect3DPixelShader9*)PixelShader->ShaderHandleBackup;
		else {
			PixelShader->SetupShader(ForcePixelConstants ? nullptr : PixelShader2);
			ForcePixelConstants = false;
		}
	}
	else {
		Logger::Log("Error getting pixel shader for pass %s", Pointers::Functions::GetPassDescription(PassIndex));
	}
	// Forward sun shadows: RT1 (the mark) is bound only while a mark-writing NVGX shader draws in the main world pass
	if (ShadowsExteriorEffect* shadows = TheShaderManager->Effects.ShadowsExteriors)
		if (shadows->ForwardInWorld || shadows->ForwardMarkBound) shadows->ForwardOnBind(TheRenderManager->device, PixelShader, VertexShader);

#ifdef NVR_DEV
	// skin shader inventory: which of the game's skin shaders draw what (each pair logged once)
	if (PixelShader && PixelShader->Name && !strncmp(PixelShader->Name, "SKIN", 4)) {
		static std::unordered_set<std::string> seen;
		const char* vs = VertexShader && VertexShader->Name ? VertexShader->Name : "?";
		if (seen.size() < 64 && seen.insert(std::string(PixelShader->Name) + vs).second)
			Logger::Log("[Skin] first bind: %s + %s, geometry '%s', %s", PixelShader->Name, vs, Geometry && Geometry->m_pcName ? Geometry->m_pcName : "?",
				PixelShader->ShaderHandle == PixelShader->ShaderHandleBackup ? "game's pixel shader" : "ours");
	}
#endif

	// trace pipeline active shaders
	if (TheSettingManager->SettingsMain.Develop.DebugMode && !InterfaceManager->IsActive(Menu::MenuType::kMenuType_Console) && Global->OnKeyDown(TheSettingManager->SettingsMain.Develop.TraceShaders)) {
		char Name[256];
		sprintf(Name, "Pass %i %s, %s (%s %s)", PassIndex, Pointers::Functions::GetPassDescription(PassIndex), Geometry->m_pcName, VertexShader->Name, PixelShader->Name);
		if (VertexShader->ShaderHandle == VertexShader->ShaderHandleBackup) strcat(Name, " - Vertex: vanilla");
		if (PixelShader->ShaderHandle == PixelShader->ShaderHandleBackup) strcat(Name, " - Pixel: vanilla");
		Logger::Log("%s", Name);
		InterfaceManager->ShowMessage("Shaders Traced");
		//DWNode::AddNode(Name, Geometry->m_parent, Geometry);
	}
#ifdef NVR_DEV
	ShaderCov::Bound(
		VertexShader, VertexShader ? VertexShader->Name : nullptr, VertexShader && VertexShader->ShaderHandle != VertexShader->ShaderHandleBackup,
		PixelShader, PixelShader ? PixelShader->Name : nullptr, PixelShader && PixelShader->ShaderHandle != PixelShader->ShaderHandleBackup,
		gamePair || !TheSettingManager->SettingsMain.Main.RenderEffects);
#endif
	(*SetShaders)(This, PassIndex);
	if (!VolumetricCloudsEffect::InReflections) {
		const bool waterPass = PixelShader && PixelShader->Name && !strncmp(PixelShader->Name, "WATER", 5);
		if (waterPass) {
			WaterDrawnSinceReflection = true;
			WaterBindsFrame++;
			if (TheSettingManager->SettingsMain.Main.WaterReflectionHalfRate) WaterQueryBegin(TheRenderManager->device);
		} else WaterQueryEnd();
	}
	// Volumetric clouds in an MSAA water reflection: the game binds a pass's textures after this point, so the water's
	// textures are read at the bind that follows a water pass (CopyReflectionToWater).
	if (VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds) {
		static bool afterWater = false;
		if (afterWater) clouds->CopyReflectionToWater(TheRenderManager->device);
		afterWater = clouds->ReflectionCopyPending() && !VolumetricCloudsEffect::InReflections && PixelShader && PixelShader->Name && !strncmp(PixelShader->Name, "WATER", 5);
		if (afterWater) clouds->CopyReflectionBeforeWater(TheRenderManager->device);
	}
	HiddenObjectCulling::OnBind(PixelShader);	// Vegas Shaders port: only lamp-only passes may be skipped
	if (TheShaderManager->Shaders.HandBlood)	// first-person draws only (does nothing otherwise)
		TheShaderManager->Shaders.HandBlood->OnBind(TheRenderManager->device, PixelShader ? PixelShader->Name : nullptr,
			VertexShader ? VertexShader->Name : nullptr, Geometry ? Geometry->m_pcName : nullptr);
	if (GpuProfiler::PreOn) GpuProfiler::PreStack(PixelShader ? PixelShader->Name : (VertexShader ? VertexShader->Name : NULL));
	if (GpuProfiler::PreOn) GpuProfiler::PreBind(TheRenderManager->device, PreShaderId(PixelShader, VertexShader));
	MaterialRulesDraw::Skin = -1.0f;
	MaterialRulesDraw::AlphaTested = -1.0f;
	MaterialRulesDraw::Current[0] = -1.0f;	// new pass: NVR's SetupShader or another plugin may have written c197-c199, upload again
	MaterialRulesDraw::ForObject(Geometry);
	if (TheShaderManager->Shaders.ActorWetness)	// this draw's wetness (zero for anything that is not a wet actor)
		TheShaderManager->Shaders.ActorWetness->OnBind(TheRenderManager->device, PixelShader ? PixelShader->Name : nullptr, Geometry);
	if (GpuProfiler::WorldOn) GpuProfiler::WorldBind(TheRenderManager->device, ClassifyWorldPass(PixelShader));

}

HRESULT (__thiscall* SetSamplerState)(NiDX9RenderState*, UInt32, D3DSAMPLERSTATETYPE, UInt32, UInt8) = (HRESULT (__thiscall*)(NiDX9RenderState*, UInt32, D3DSAMPLERSTATETYPE, UInt32, UInt8))Hooks::SetSamplerState;
HRESULT __fastcall SetSamplerStateHook(NiDX9RenderState* This, UInt32 edx, UInt32 Sampler, D3DSAMPLERSTATETYPE Type, UInt32 Value, UInt8 Save) {

	UInt16* TypeMap = (UInt16*)0x126F92C;
	HRESULT r = D3D_OK;

	if (TypeMap[Type] < 5)
		r = (*SetSamplerState)(This, Sampler, Type, Value, Save);
	else {
		OPT_COUNT(SamplerSent);
		r = TheRenderManager->device->SetSamplerState(Sampler, Type, Value);
	}
	return r;

}

void (__thiscall* RenderWorldSceneGraph)(Main*, Sun*, UInt8, UInt8, UInt8) = (void (__thiscall*)(Main*, Sun*, UInt8, UInt8, UInt8))Hooks::RenderWorldSceneGraph;
void __fastcall RenderWorldSceneGraphHook(Main* This, UInt32 edx, Sun* SkySun, UInt8 IsFirstPerson, UInt8 WireFrame, UInt8 Arg4) {
	TAAEffect* TAA = TheShaderManager->Effects.TAA;
	if (TAA) TAA->BeginJitter(true);
	HiddenObjectCulling::BeginWorld();
	GpuProfiler::WorldBegin(TheRenderManager->device, IsFirstPerson != 0);
#ifdef NVR_DEV
	Overdraw::BeginWorld(TheRenderManager->device);
#endif
#ifdef NVR_DEV
	TerrainShaders::DevFirstPerson = IsFirstPerson != 0;
#endif
	TerrainShaders::BeginWorldScene();
	// forward sun shadows. IsFirstPerson is really abRenderHands (true for the normal world render); the hands are drawn
	// outside this call (player 1st-person node is culled here), so every call is the main view. The RT0 check filters the rest.
	ShadowsExteriorEffect* shadows = TheShaderManager->Effects.ShadowsExteriors;
	if (shadows && shadows->ForwardBeginWorld(TheRenderManager->device, false)) ForceVertexConstants = ForcePixelConstants = true;
	(*RenderWorldSceneGraph)(This, SkySun, IsFirstPerson, WireFrame, Arg4);
	if (shadows && shadows->ForwardEndWorld(TheRenderManager->device)) ForceVertexConstants = ForcePixelConstants = true;
	TerrainShaders::EndWorldScene();
	GpuProfiler::WorldEnd(TheRenderManager->device);
#ifdef NVR_DEV
	Overdraw::EndWorld();
#endif
	HiddenObjectCulling::EndWorld();
	if (TAA) TAA->EndJitter();

	const bool bPipBoyOpen = InterfaceManager->IsPipBoyOpen();
	const bool bPipBoyLive = (TheGameMenuManager->IsLiveMenu && TheGameMenuManager->IsLiveMenu(Menu::kMenuType_BigFour, false, false) == GameMenuManager::MenuPauseState::MENU_LIVE);

	if (!bPipBoyOpen || bPipBoyLive)
		TheRenderManager->ResolveDepthBuffer(TheTextureManager->DepthTexture); // disable updating the world buffer when pipboy is out

	if (!IsFirstPerson) {
		// clear the viewmodel depth buffer
		TheRenderManager->Clear(NULL, NiRenderer::kClear_ZBUFFER);
		TheRenderManager->ResolveDepthBuffer(TheTextureManager->DepthTextureViewModel);
	}
}

void (__thiscall* RenderFirstPerson)(Main*, NiDX9Renderer*, NiGeometry*, Sun*, BSRenderedTexture*) = (void (__thiscall*)(Main*, NiDX9Renderer*, NiGeometry*, Sun*, BSRenderedTexture*))Hooks::RenderFirstPerson;
void __fastcall RenderFirstPersonHook(Main* This, UInt32 edx, NiDX9Renderer* Renderer, NiGeometry* Geo, Sun* SkySun, BSRenderedTexture* RenderedTexture) {
	// Clear the depth buffer before rendering first person model to prevent clipping with world objects & other artefacts
	TheRenderManager->Clear(NULL, NiRenderer::kClear_ZBUFFER);
	//ThisCall(0x00874C10, Global);
	HandBloodShaders* hands = TheShaderManager->Shaders.HandBlood;
	if (hands) hands->BeginFirstPerson(TheRenderManager->device);	// c218-c219: blood on the weapon and gloves
	{
		HiddenObjectCulling::Suspend notWorld;	// the weapon is not the world view
		(*RenderFirstPerson)(This, Renderer, Geo, SkySun, RenderedTexture);
	}
	if (hands) hands->EndFirstPerson(TheRenderManager->device);
	TheRenderManager->ResolveDepthBuffer(TheTextureManager->DepthTextureViewModel);
	// 0xA0: TESMain::sp1stPersonAdjustedCamera, the camera whose frustum the call at 0x8752F2 (JohnnyGuitar's hook) sets
	if (CombineDepthEffect* depth = TheShaderManager->Effects.CombineDepth) depth->OnFirstPersonRendered(*(NiCamera**)((UInt8*)This + 0xA0));
}

// HiddenObjectCulling (Vegas Shaders port, core/HiddenObjectCulling.h): detours on the entries of BSBatchRenderer::RenderPassImmediately_Standard
// (0xB98E80) and _Skinned (0xB99110). Before() may skip a later lamp-only pass of an object judged hidden; otherwise the original runs and After()
// ends the occlusion query. The same detours upload the material rules per object (MaterialRulesDraw). Installed at deferred init, only when
// culling or material rules/metal is on at start.
static bool ActorWetPerObject = false;	// actor wetness: the detours also set each draw's wetness
static void(__cdecl* RenderPassStandard)(void*, UInt32, UInt32, UInt32) = (void(__cdecl*)(void*, UInt32, UInt32, UInt32))0x00B98E80;
static void(__cdecl* RenderPassSkinned)(void*, UInt32, UInt32, UInt32) = (void(__cdecl*)(void*, UInt32, UInt32, UInt32))0x00B99110;

static void __cdecl RenderPassStandardHook(void* Pass, UInt32 Arg2, UInt32 Arg3, UInt32 Arg4) {
	if (HiddenObjectCulling::Before(Pass, true)) return;
	if (MaterialRulesDraw::PerObject && Pass) MaterialRulesDraw::ForObject(*(NiGeometry**)Pass);
	if (ActorWetPerObject && Pass) TheShaderManager->Shaders.ActorWetness->ForObject(TheRenderManager->device, *(NiGeometry**)Pass);
#ifdef NVR_DEV
	Overdraw::BeforeDraw(TheRenderManager->device);
	RenderPassStandard(Pass, Arg2, Arg3, Arg4);
	Overdraw::AfterDraw();
	ShaderCov::Drawn();
#else
	RenderPassStandard(Pass, Arg2, Arg3, Arg4);
#endif
	HiddenObjectCulling::After();
}

static void __cdecl RenderPassSkinnedHook(void* Pass, UInt32 Arg2, UInt32 Arg3, UInt32 Arg4) {
	if (HiddenObjectCulling::Before(Pass, true)) return;
	if (MaterialRulesDraw::PerObject && Pass) MaterialRulesDraw::ForObject(*(NiGeometry**)Pass);
	if (ActorWetPerObject && Pass) TheShaderManager->Shaders.ActorWetness->ForObject(TheRenderManager->device, *(NiGeometry**)Pass);
#ifdef NVR_DEV
	Overdraw::BeforeDraw(TheRenderManager->device);
	RenderPassSkinned(Pass, Arg2, Arg3, Arg4);
	Overdraw::AfterDraw();
	ShaderCov::Drawn();
#else
	RenderPassSkinned(Pass, Arg2, Arg3, Arg4);
#endif
	HiddenObjectCulling::After();
}

void InstallRenderPassDetours() {
	if (HiddenObjectCulling::Installed || MaterialRulesDraw::PerObject || ActorWetPerObject) return;
	const bool culling = TheSettingManager->SettingsMain.Main.HiddenObjectCulling;
	const bool materials = !TheSettingManager->Original() && (TheSettingManager->GetSettingI("Shaders.PBR.Main", "Mode") == 2
		|| TheSettingManager->GetSettingI("Shaders.PBR.MaterialRules", "Enabled") != 0 || TheSettingManager->GetSettingI("Shaders.PBR.Metal", "MetalOn") != 0);
	if (!culling) Logger::Log("[HiddenObjectCulling] off (switch it on in the Performance page or the toml and restart)");
	const bool wetness = TheShaderManager->Shaders.ActorWetness && ActorWetnessShaders::CompiledIn();
	const bool skin = !TheSettingManager->Original() && TheSettingManager->GetSettingF("Shaders.PBR.Main", "SkinRoughness") > 0.0f;
	const bool pbrUp = TheSettingManager->GetSettingI("Shaders.PBR.Status", "Enabled") != 0;	// per-object world up for the ambient split
	if (!culling && !materials && !wetness && !skin && !pbrUp) {
		Logger::Log("[HiddenObjectCulling] no RenderPassImmediately detours installed (culling, material rules/metal and actor wetness off at start)");
		return;
	}
	// Each entry: a jump there already means another plugin detoured it (Detours stacks on top; its code still runs through the trampoline).
	for (UInt32 entry : { 0x00B98E80u, 0x00B99110u }) {
		const UInt8 first = *(const UInt8*)entry;
		Logger::Log("[HiddenObjectCulling] 0x%08X first byte 0x%02X (%s)", entry, first, (first == 0xE9 || first == 0xEB || first == 0xFF) ? "already detoured by another plugin, stacked" : "vanilla");
	}
	DetourTransactionBegin();
	DetourUpdateThread(GetCurrentThread());
	DetourAttach(&(PVOID&)RenderPassStandard, &RenderPassStandardHook);
	DetourAttach(&(PVOID&)RenderPassSkinned, &RenderPassSkinnedHook);
	const LONG result = DetourTransactionCommit();
	HiddenObjectCulling::Installed = culling && result == NO_ERROR;
	MaterialRulesDraw::PerObject = (materials || skin || pbrUp) && result == NO_ERROR;
	ActorWetPerObject = wetness && result == NO_ERROR;
	Logger::Log("[HiddenObjectCulling] RenderPassImmediately_Standard 0xB98E80 and _Skinned 0xB99110 detoured: %s (error %ld)", result == NO_ERROR ? "installed" : "FAILED, nothing changed", result);
	if (MaterialRulesDraw::PerObject) Logger::Log("[PBR] material rules: per-object upload via RenderPassImmediately_Standard/_Skinned");
}

// WaterReflectionSkip: the call to TESWaterSystem::UpdatePlaceableWater (0x4E21B0) at 0x4E1FA1 inside UpdateWaterSystem.
// That function holds all the reflection work (world/sky/selective setup = culling on the render threads, and their renders)
// and the water-depth renders; skipping the whole call keeps the render-thread stage counter consistent (it is reset at the
// top of UpdateWaterSystem), while UpdateWaterSystem still updates underwater state, water height, sun, LOD water, actors in
// water, displacement and sounds. Chains to whatever the call pointed at when installed.
static bool SkipPlaceableWater = false;
static SIZE_T UpdatePlaceableWaterTarget = 0;
static void __fastcall UpdatePlaceableWaterHook(void* This, void* edx, NiCamera* Camera, bool ForceUpdate) {
	if (SkipPlaceableWater) return;
	((void (__thiscall*)(void*, NiCamera*, bool))UpdatePlaceableWaterTarget)(This, Camera, ForceUpdate);
}
// Screen-space water reflections: BSShaderUtil::RenderScene (0xB6C0D0) called at 0x4EB865 inside MTRenderWorldReflectionTexture
// (0x4EB540, whose only caller is UpdatePlaceableWater 0x4E2B9F). Skipping just this call keeps everything else the function does
// (render-thread stage wait, player un-cull, water camera release, offscreen start/stop, blur): the target is cleared, the scene is not drawn.
static bool SkipWorldScene = false;
static SIZE_T WorldSceneCallTarget = 0;
static bool WorldSceneSkipInstalled = false;
static void __cdecl WorldSceneHook(NiCamera* Camera, void* Accumulator, UInt32 Flag) {
	if (SkipWorldScene) return;
	((void(__cdecl*)(NiCamera*, void*, UInt32))WorldSceneCallTarget)(Camera, Accumulator, Flag);
}
// The same for the sky reflection map (MTRenderSkyReflectionTexture 0x4EBBE0, called from 0x4E2BC1): its RenderScene call is at 0x4EBE71.
// The water shaders' screen-space path builds its own sky, so with it active that render is not needed either (the map is cleared only).
static SIZE_T SkySceneCallTarget = 0;
static bool SkipSkyScene = false;
static void __cdecl SkySceneHook(NiCamera* Camera, void* Accumulator, UInt32 Flag) {
	if (SkipSkyScene) return;
	((void(__cdecl*)(NiCamera*, void*, UInt32))SkySceneCallTarget)(Camera, Accumulator, Flag);
}
void AttachWaterWorldSceneSkip() {
	static const SIZE_T CallSite = 0x4EB865;
	if (TheSettingManager->GetSettingI("Shaders.Water.ScreenReflections", "Mode") != 1) return;	// no patch while the feature is off
	if (*(UInt8*)CallSite != 0xE8) { Logger::Log("[WaterSSPR] 0x%X is not a call (0x%02X): screen-space reflections not installed", CallSite, *(UInt8*)CallSite); return; }
	WorldSceneCallTarget = GetRelJumpAddr(CallSite);
	if (WorldSceneCallTarget != 0xB6C0D0 && WorldSceneCallTarget != (SIZE_T)Hooks::RenderScene)
		Logger::Log("[WaterSSPR] the call at 0x%X already goes to 0x%X (not 0xB6C0D0): chaining to it", CallSite, WorldSceneCallTarget);
	WriteRelCall(CallSite, (SIZE_T)WorldSceneHook);
	WorldSceneSkipInstalled = true;
	Logger::Log("[WaterSSPR] RenderScene call at 0x%X hooked (chains to 0x%X)", CallSite, WorldSceneCallTarget);
	static const SIZE_T SkyCallSite = 0x4EBE71;
	if (*(UInt8*)SkyCallSite == 0xE8) {
		SkySceneCallTarget = GetRelJumpAddr(SkyCallSite);
		WriteRelCall(SkyCallSite, (SIZE_T)SkySceneHook);
		Logger::Log("[WaterSSPR] sky reflection RenderScene call at 0x%X hooked (chains to 0x%X)", SkyCallSite, SkySceneCallTarget);
	} else Logger::Log("[WaterSSPR] 0x%X is not a call (0x%02X): the sky reflection render stays", SkyCallSite, *(UInt8*)SkyCallSite);
}
void AttachWaterReflectionSkip() {
	static const SIZE_T CallSite = 0x4E1FA1;
	if (*(UInt8*)CallSite != 0xE8) { Logger::Log("[WaterSkip] 0x%X is not a call (0x%02X): skip not installed", CallSite, *(UInt8*)CallSite); return; }
	UpdatePlaceableWaterTarget = GetRelJumpAddr(CallSite);
	WriteRelCall(CallSite, (SIZE_T)UpdatePlaceableWaterHook);
	Logger::Log("[WaterSkip] UpdatePlaceableWater call at 0x%X hooked (chains to 0x%X)", CallSite, UpdatePlaceableWaterTarget);
}

void (__thiscall* RenderReflections)(WaterManager*, NiCamera*, ShadowSceneNode*) = (void (__thiscall*)(WaterManager*, NiCamera*, ShadowSceneNode*))Hooks::RenderReflections;
void __fastcall RenderReflectionsHook(WaterManager* This, UInt32 edx, NiCamera* Camera, ShadowSceneNode* SceneNode) {
	// Screen-space reflections: this frame the water reads its reflection from the screen, so the game's world render is skipped.
	// Needs the cloud sky map (the sky's clouds for rays that leave the screen), an exterior and a view from above the water.
	WaterShaders* waterShaders = TheShaderManager->Shaders.Water;
	const bool ssprWanted = WorldSceneSkipInstalled && waterShaders && waterShaders->Sspr.Mode == 1 && TheShaderManager->GameState.isExterior &&
		!TheShaderManager->GameState.isUnderwater && TheShaderManager->Effects.HorizonClouds && TheShaderManager->Effects.HorizonClouds->HasSkyMap();
	if (waterShaders) waterShaders->SsprActive = ssprWanted;
	if (TheSettingManager->SettingsMain.Main.WaterReflectionHalfRate) WaterQueriesRead();
#ifdef NVR_DEV
	{	// Phase A diagnostic, once a second: what the main view drew of water since the last reflection render
		WaterDiagFrames++;
		const DWORD now = GetTickCount();
		if (now - WaterDiagLast >= 1000) {
			WaterDiagLast = now;
			Logger::Log("[WaterDiag] %u frames: WATER binds last frame %u, water pixels %s%llu of %u (%.2f%%), quiet frames %d, skipSetting %d, half %u skipped %u, runs %u skips %u",
				WaterDiagFrames, WaterBindsFrame, WaterPixelsKnown ? "" : "(unknown) ", WaterPixelsLast, WaterScreenPixels,
				WaterScreenPixels ? 100.0 * WaterPixelsLast / WaterScreenPixels : 0.0, WaterQuietFrames,
				(int)TheSettingManager->SettingsMain.Main.WaterReflectionSkip, WaterHalfToggle, WaterHalfSkipped, WaterRan, WaterSkipped);
			WaterDiagFrames = 0;
		}
		WaterBindsFrame = 0;
	}
#endif
	if (TheSettingManager->SettingsMain.Main.WaterReflectionHalfRate && UpdatePlaceableWaterTarget && WaterPixelsKnown && WaterScreenPixels
		&& (double)WaterPixelsLast < (double)TheSettingManager->SettingsMain.Main.WaterReflectionSmallShare * WaterScreenPixels && WaterPixelsLast > 0) {
		// water is on screen but small: every other frame keeps the last reflection (the water itself still draws every frame)
		if (++WaterHalfToggle & 1) {
			WaterHalfSkipped++;
			SkipPlaceableWater = true;
			(*RenderReflections)(This, Camera, SceneNode);
			SkipPlaceableWater = false;
			return;
		}
	}
	if (TheSettingManager->SettingsMain.Main.WaterReflectionSkip && UpdatePlaceableWaterTarget) {
		// no water drawn for WaterReflectionSkipFrames frames in a row: the game's reflection render (and the clouds drawn into it) is skipped
		// until a water shader is bound again (that frame shows the last reflection once, the next one is drawn fresh).
		// The rest of UpdateWaterSystem still runs (see UpdatePlaceableWaterHook).
		if (WaterDrawnSinceReflection) WaterQuietFrames = 0; else WaterQuietFrames++;
		WaterDrawnSinceReflection = false;
		if (WaterQuietFrames > TheSettingManager->SettingsMain.Main.WaterReflectionSkipFrames) {
			if (!(++WaterSkipped % 600)) Logger::Log("[WaterSkip] reflection render skipped %u times, run %u times", WaterSkipped, WaterRan);
			SkipPlaceableWater = true;
			(*RenderReflections)(This, Camera, SceneNode);
			SkipPlaceableWater = false;
			return;
		}
		WaterRan++;
	}
	
	D3DXVECTOR4* ShadowData = &TheShaderManager->Effects.ShadowsExteriors->Constants.Data;
	float ShadowDataBackup = ShadowData->x;

	D3DXVECTOR4* TerrainParallaxData = &TheShaderManager->Shaders.Terrain->ParallaxConstants.Data;
	float TerrainParallaxBackup = TerrainParallaxData->x;

	if (DWNode::Get()) DWNode::AddNode("BEGIN REFLECTIONS RENDERING", NULL, NULL);
	ShadowData->x = -1.0f; // Disables the shadows rendering for water reflections (the geo is rendered with the same shaders used in the normal scene!)
	TerrainParallaxData->x = 0;
	{
		HiddenObjectCulling::Suspend notWorld;	// reflection passes are not the main view
		struct CloudsReflection { CloudsReflection() { ++VolumetricCloudsEffect::InReflections; } ~CloudsReflection() { --VolumetricCloudsEffect::InReflections; } } cloudsReflection;
		GpuItem reflectionsItem(TheRenderManager->device, "Water reflections");
		VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds;
		// the flat clouds stay in the water's reflection, unless the volumetric ones are drawn into it (then they stay culled)
		if (clouds && !clouds->ReflectionWanted()) clouds->RestoreGameClouds();
		SkipWorldScene = ssprWanted;
		SkipSkyScene = ssprWanted && SkySceneCallTarget;
		VolumetricCloudsEffect::SuppressReflection = ssprWanted;
		(*RenderReflections)(This, Camera, SceneNode);
		SkipWorldScene = false;
		SkipSkyScene = false;
		VolumetricCloudsEffect::SuppressReflection = false;
		if (clouds) clouds->EndReflectionPass(TheRenderManager->device);
		if (clouds) clouds->CullGameClouds();
	}
	ShadowData->x = ShadowDataBackup;
	TerrainParallaxData->x = TerrainParallaxBackup;
	if (DWNode::Get()) DWNode::AddNode("END REFLECTIONS RENDERING", NULL, NULL);
}

void (__thiscall* RenderPipboy)(Main*, NiGeometry*, NiDX9Renderer*) = (void (__thiscall*)(Main*, NiGeometry*, NiDX9Renderer*))Hooks::RenderPipboy;
void __fastcall RenderPipboyHook(Main* This, UInt32 edx, NiGeometry* Geo, NiDX9Renderer* Renderer) {
	WorldSceneGraph->UpdateParticleShaderFoV(Player->firstPersonFoV);
//	Player->SetFoV(Player->firstPersonFoV);
	HiddenObjectCulling::Suspend notWorld;
	(*RenderPipboy)(This, Geo, Renderer);
}

float (__thiscall* GetWaterHeightLOD)(TESWorldSpace*) = (float (__thiscall*)(TESWorldSpace*))Hooks::GetWaterHeightLOD;
float __fastcall GetWaterHeightLODHook(TESWorldSpace* This, UInt32 edx) {
	
	float r = This->waterHeight;
	if (*(void**)This == (void*)0x0103195C) r = TheShaderManager->Shaders.Water->Constants.Default.waterSettings.x;
	return r;

}

bool bSkippedRender_RenderedMenu = false;
bool bDoneRender_LockPickMenu = false;

void(__cdecl* ProcessImageSpaceShaders)(NiDX9Renderer*, BSRenderedTexture*, BSRenderedTexture*) = (void(__cdecl*)(NiDX9Renderer*, BSRenderedTexture*, BSRenderedTexture*))Hooks::ProcessImageSpaceShaders;
void __cdecl ProcessImageSpaceShadersHook(NiDX9Renderer* Renderer, BSRenderedTexture* SourceTarget, BSRenderedTexture* DestinationTarget) {
	bool bLiveRenderedMenu = false; // FORenderedMenu, FOPipBoyManager
	bool bLive3DMenu = false; // Normal menus, but 3D, lockpick etc
	if (TESMain::IsMenuBackgroundReady() && TheGameMenuManager->IsLiveMenu && InterfaceManager->currentMode != 1) {
		const bool bLockPickMenu = LockPickMenu::GetSingleton() && TheGameMenuManager->IsLiveMenu(Menu::kMenuType_LockPick, false, false) == GameMenuManager::MENU_LIVE;
		const bool bPipBoyLive = InterfaceManager->IsPipBoyOpen() && TheGameMenuManager->IsLiveMenu(Menu::kMenuType_BigFour, false, false) == GameMenuManager::MenuPauseState::MENU_LIVE;
		const bool bRenderedMenuLive = InterfaceManager->pRenderedMenu && TheGameMenuManager->IsLiveMenu(InterfaceManager->menuStack[0], false, false) == GameMenuManager::MenuPauseState::MENU_LIVE;
		bLiveRenderedMenu = bPipBoyLive || bRenderedMenuLive;
		bLive3DMenu = bLockPickMenu;
	}

	if (bLive3DMenu) {
		if (bDoneRender_LockPickMenu) {
			bDoneRender_LockPickMenu = false;
			ProcessImageSpaceShaders(Renderer, SourceTarget, DestinationTarget);
			return;
		}
		else {
			bDoneRender_LockPickMenu = true;
		}
	}
	else {
		bDoneRender_LockPickMenu = false;
	}
	
	if (bLiveRenderedMenu) {
		if (!bSkippedRender_RenderedMenu) {
			bSkippedRender_RenderedMenu = true;
			ProcessImageSpaceShaders(Renderer, SourceTarget, DestinationTarget);
			return;
		}
		else {
			bSkippedRender_RenderedMenu = false;
		}
	}
	else {
		bSkippedRender_RenderedMenu = false;
	}

	IDirect3DDevice9* Device = TheRenderManager->device;
	NiDX9RenderState* RenderState = TheRenderManager->renderState;
	IDirect3DSurface9* GameSurface = NULL;
	IDirect3DSurface9* OutputSurface = NULL;
	
	TheRenderManager->UpdateSceneCameraData();
	TheRenderManager->SetupSceneCamera();
	TheShaderManager->UpdateConstants();

	if (SourceTarget && TheSettingManager->SettingsMain.Main.RenderPreTonemapping) {
		SourceTarget->GetD3DTexture(0)->GetSurfaceLevel(0, &GameSurface); // get the surface from the game render target

		// Disable render state settings that create artefacts
		RenderState->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ZWRITEENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILMASK, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILWRITEMASK, 255, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILREF, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_COLORWRITEENABLE, 15, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ALPHATESTENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ALPHABLENDENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ALPHAREF, 0, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_NORMALIZENORMALS, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_POINTSIZE, 810365505, RenderStateArgs); // fix flickering linked to alpha somehow

		TheShaderManager->RenderEffectsPreTonemapping(GameSurface);
	
	}

	ProcessImageSpaceShaders(Renderer, SourceTarget, DestinationTarget);

	if (!DestinationTarget && TheRenderManager->currentRTGroup) {
		OutputSurface = TheRenderManager->currentRTGroup->RenderTargets[0]->data->Surface;
		if (!TheSettingManager->SettingsMain.Main.RenderPreTonemapping) TheShaderManager->RenderEffectsPreTonemapping(OutputSurface);
		TheShaderManager->RenderEffects(OutputSurface);
		TheRenderManager->CheckAndTakeScreenShot(OutputSurface, TheSettingManager->SettingsMain.Main.HDRScreenshot);
#ifdef NVR_DEV
		TestRunner::OnFrameRendered(OutputSurface);
#endif
	}

	if (GameSurface) GameSurface->Release();
}

static void RenderMainMenuMovie() { 

	if (TheSettingManager->SettingsMain.Main.ReplaceIntro && InterfaceManager->IsActive(Menu::MenuType::kMenuType_Main))
		TheBinkManager->Render(MainMenuMovie);
	else
		TheBinkManager->Close();

}

CallDetour kRenderInterfaceDetour;
void __fastcall RenderInterfaceHook(void* apThis, void*, void* apCuller, bool abPipboyVisible) {
	RenderMainMenuMovie();
	ThisCall(kRenderInterfaceDetour.GetOverwrittenAddr(), apThis, apCuller, abPipboyVisible);
	TheGameMenuManager->Render();
}

static void SetTileShaderConstants() {
	
	float ViewProj[16];
	NiVector4 TintColor = { 1.0f, 1.0f, 1.0f, 0.0f };

	if (InterfaceManager->IsActive(Menu::MenuType::kMenuType_Main)) {
		TheRenderManager->device->GetVertexShaderConstantF(0, ViewProj, 4);
		if ((int)ViewProj[3] == -1 && (int)ViewProj[7] == 1 && (int)ViewProj[15] == 1) TheRenderManager->device->SetPixelShaderConstantF(0, (const float*)&TintColor, 1);
	}

}

__declspec(naked) void SetTileShaderConstantsHook() {

	__asm {
		pushad
		call	SetTileShaderConstants
		popad
		cmp		byte ptr [esi + 0xAC], 0
		jmp		Jumpers::SetTileShaderConstants::Return
	}

}

void* (__thiscall* ShowDetectorWindow)(DetectorWindow*, HWND, HINSTANCE, NiNode*, char*, int, int, int, int) = (void* (__thiscall*)(DetectorWindow*, HWND, HINSTANCE, NiNode*, char*, int, int, int, int))::Hooks::ShowDetectorWindow;
void* __fastcall ShowDetectorWindowHook(DetectorWindow* This, UInt32 edx, HWND Handle, HINSTANCE Instance, NiNode* RootNode, char* FormCaption, int X, int Y, int Width, int Height) {
	
	NiAVObject* Object = NULL;
	void* r = NULL;

	r = (ShowDetectorWindow)(This, Handle, Instance, RootNode, (char*)"Pipeline detector by Alenet", X, Y, 1280, 1024);
	for (int i = 0; i < RootNode->m_children.end; i++) {
		NiNode* Node = (NiNode*)RootNode->m_children.data[i];
		Node->m_children.data[0] = NULL;
		Node->m_children.data[1] = NULL;
		Node->m_children.end = 0;
		Node->m_children.numObjs = 0;
	}
	return r;

}

void DetectorWindowSetNodeName(char* Buffer, int Size, char* Format, char* ClassName, char* Name, float LPosX, float LPosY, float LPosZ) {

	sprintf(Buffer, "%s", Name);

}

static void DetectorWindowCreateTreeView(HWND TreeView) {

	HFONT Font = CreateFontA(14, 0, 0, 0, FW_DONTCARE, NULL, NULL, NULL, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Consolas");
	SendMessageA(TreeView, WM_SETFONT, (WPARAM)Font, TRUE);
	SendMessageA(TreeView, TVM_SETBKCOLOR, NULL, 0x001E1E1E);
	SendMessageA(TreeView, TVM_SETTEXTCOLOR, NULL, 0x00DCDCDC);

}

__declspec(naked) void DetectorWindowCreateTreeViewHook() {

	__asm {
		pushad
		push	eax
		call	DetectorWindowCreateTreeView
		pop		eax
		popad
		mov     ecx, [ebp - 0x48]
		mov		[ecx + 0x0C], eax
		mov     esp, ebp
		pop     ebp
		jmp		Jumpers::DetectorWindow::CreateTreeViewReturn
	}

}

void DetectorWindowDumpAttributes(HWND TreeView, UInt32 Msg, WPARAM wParam, LPTVINSERTSTRUCTA lParam) {

	TVITEMEXA Item = { NULL };
	char T[260] = { '\0' };

	Item.pszText = T;
	Item.mask = TVIF_TEXT;
	Item.hItem = (HTREEITEM)SendMessageA(TreeView, TVM_GETNEXTITEM, TVGN_PARENT, (LPARAM)lParam->hParent);
	Item.cchTextMax = 260;
	SendMessageA(TreeView, TVM_GETITEMA, 0, (LPARAM)&Item);
	if (!memcmp(Item.pszText, "Pass", 4))
		SendMessageA(TreeView, TVM_DELETEITEM, 0, (LPARAM)lParam->hParent);
	else
		if (strlen(Item.pszText)) SendMessageA(TreeView, Msg, wParam, (LPARAM)lParam);

}

__declspec(naked) void DetectorWindowDumpAttributesHook() {

	__asm {
		call	DetectorWindowDumpAttributes
		add		esp, 16
		jmp		Jumpers::DetectorWindow::DumpAttributesReturn
	}

}

__declspec(naked) void DetectorWindowConsoleCommandHook() {

	__asm {
		call	DWNode::Create
		jmp		Jumpers::DetectorWindow::ConsoleCommandReturn
	}

}

// Enables culling of muzzle flashes so they don't stay after firing
void __fastcall MuzzleLightCullingFix(MuzzleFlash* This) {
	if (This->light) {
		if (!This->bEnabled) {
			This->light->m_flags |= 1;
		}
		else {
			This->light->m_flags &= ~1;
		}
	}
	ThisCall(0x9BB8A0, This);
}

BSFogProperty* __cdecl ShadowSceneNode__GetFogPropertyEx(UInt32 aeType) {
	if (TheShaderManager->Effects.VolumetricFog->Enabled && !TheShaderManager->GameState.isUnderwater) {
		aeType = 1;  // Use UI scene node and thus render no fog.
	}

	return BSShaderManager::GetShadowSceneNode(static_cast<BSShaderManager::SceneGraphType>(aeType))->fogProperty;
}

NiPoint2* __fastcall WaterFogRemover(NiPoint2* point, void*, float x, float y)
{
	point->x = 0.f;
	point->y = 0.f;
	return point;
}

// Compatibility patch for DXVK 16bits buffer upgrade.
typedef bool(__cdecl* DisableFormatUpgradeFunc)();
typedef bool(__cdecl* EnableFormatUpgradeFunc)();

BSRenderedTexture* (__cdecl* CreateBSRenderedTexture)(BSString*, const UInt32, const UInt32, NiTexture::FormatPrefs*, UInt32, bool, NiDepthStencilBuffer*, UInt32, UInt32) = (BSRenderedTexture * (__cdecl*)(BSString*, const UInt32, const UInt32, NiTexture::FormatPrefs*, UInt32, bool, NiDepthStencilBuffer*, UInt32, UInt32))Hooks::CreateRenderedTexture;
BSRenderedTexture* __cdecl CreateSaveTextureHook(BSString* apName, const UInt32 uiWidth, const UInt32 uiHeight, NiTexture::FormatPrefs* kPrefs, 
	UInt32 eMSAAPref, bool bUseDepthStencil, NiDepthStencilBuffer* pkDSBuffer, UInt32 a7, UInt32 uiBackgroundColor) {
	HMODULE hDLL = GetModuleHandle(L"d3d9.dll");

	// If the loaded library is DXVK-HDR (https://github.com/EndlesslyFlowering/dxvk), these will pass
	DisableFormatUpgradeFunc disable = (DisableFormatUpgradeFunc)GetProcAddress(hDLL, "DXVK_D3D9_HDR_DisableRenderTargetUpgrade");
	EnableFormatUpgradeFunc enable = (DisableFormatUpgradeFunc)GetProcAddress(hDLL, "DXVK_D3D9_HDR_EnableRenderTargetUpgrade");

	if (disable)
		disable(); // Temporarily disable the format upgrade for the texture
	BSRenderedTexture* pTexture = CreateBSRenderedTexture(apName, uiWidth, uiHeight, kPrefs, eMSAAPref, bUseDepthStencil, pkDSBuffer, a7, uiBackgroundColor);
	if (enable)
		enable(); // Restore the format upgrade functionality 

	return pTexture;
}

// 0xE69660
bool __fastcall NiDX9Renderer__Do_EndFrame(NiDX9Renderer* apThis, void*) {
	bool bResult = ThisStdCall<bool>(0xE69660, apThis);
	StartupTrace::FirstFrame();
	CompileSplash::Done();

	// Reload effects if queued.
	if (TheShaderManager && TheShaderManager->EffectReloadQueued) {
		TheShaderManager->ReloadEffects();
		TheShaderManager->EffectReloadQueued = false;
	}

	return bResult;
}


// Code to increase all lights strength
//__forceinline NiVector4* GetConstant(int index) {
//	return &((NiVector4*)0x11FA0C0)[index];
//}
//
//__forceinline NiColorAlpha* GetLightConstant(int index) {
//	return reinterpret_cast<NiColorAlpha*>(GetConstant(index));
//}
//
//__forceinline void ScaleColor(NiColorAlpha* Color, float scale) {
//	Color->r *= scale;
//	Color->g *= scale;
//	Color->b *= scale;
//}
//
//void __fastcall ShadowLightShader__UpdateLights(void* apThis, void*, void* apShaderProp, void* apRenderPass, D3DXMATRIX aMatrix, void* apTransform, UInt32 aeRenderPassType, void* apSkinInstance) {
//	ThisCall(0xB78A90, apThis, apShaderProp, apRenderPass, aMatrix, apTransform, aeRenderPassType, apSkinInstance);
	//Logger::Log("scaling light by %f", TheShaderManager->ShaderConst.HDR.PointLightMult);
	//NiColorAlpha* pColor;

	// ambient light is constant 0
	//ScaleColor(GetLightConstant(0), TheShaderManager->ShaderConst.HDR.PointLightMult);

	// pointlight registers go from 0 to 10
	//for (UInt32 i = 0; i < 12; i++) {
	//	ScaleColor(GetLightConstant(i), TheShaderManager->ShaderConst.HDR.PointLightMult);
	//}

	// emittance color is index 27
	//ScaleColor(GetLightConstant(27), TheShaderManager->ShaderConst.HDR.PointLightMult);
//}

