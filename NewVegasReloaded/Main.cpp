#define WaitForDebugger 0

#include "../src/NewVegas/Hooks/Hooks.h"
#include "../src/core/Occlusion/Occlusion.h"
#include "../src/core/Menu/MenuInput.h"
#include "../src/core/StormAudio.h"
#include "../src/base/NVGXVersion.h"

// NVGX's compatibility stub carries the old plugin file name.
#define OldPluginDll "Data\\NVSE\\Plugins\\NewVegasReloaded.dll"

// True for NVGX's own compatibility stub (same file name as the old plugin), told apart by its version resource.
static bool IsCompatStub(const char* path) {
	char full[MAX_PATH];
	if (!GetFullPathNameA(path, MAX_PATH, full, nullptr)) return false;
	DWORD handle = 0;
	const DWORD size = GetFileVersionInfoSizeA(full, &handle);
	if (!size) return false;
	std::vector<char> data(size);
	void* text = nullptr;
	UINT length = 0;
	return GetFileVersionInfoA(full, 0, size, data.data())
		&& VerQueryValueA(data.data(), "\\StringFileInfo\\040904b0\\FileDescription", &text, &length)
		&& length && !strcmp((const char*)text, NVGX_STUB_DESCRIPTION);
}

// A real NVR next to NVGX would patch the same game code and crash, so stop with a clear message.
static void CheckOldDllName() {
	if (GetFileAttributesA(OldPluginDll) == INVALID_FILE_ATTRIBUTES) {
		Logger::Log("[Startup] NVGX's compatibility file %s is missing: mods that look for New Vegas Reloaded won't see NVGX", OldPluginDll);
		return;
	}
	if (IsCompatStub(OldPluginDll)) return;
	Logger::Log("[Startup] ERROR: %s is a real New Vegas Reloaded, exiting", OldPluginDll);
	MessageBoxA(NULL,
		"Data\\NVSE\\Plugins\\NewVegasReloaded.dll is New Vegas Reloaded (or an older version of this fork), "
		"not NVGX's small compatibility file of the same name.\n\n"
		"The game would crash with both. Remove or disable the old one, and let NVGX's NewVegasReloaded.dll win "
		"(install NVGX over it, or put NVGX after it in your mod manager). Then start the game again.\n\n"
		"Keep your NewVegasReloaded.dll.toml: NVGX uses the same settings file.",
		"NVGX", MB_OK | MB_ICONERROR);
	ExitProcess(0);
}

// A plugin's FileDescription from its version resource, or "" when it has none.
static std::string FileDescription(const char* path) {
	DWORD handle = 0;
	const DWORD size = GetFileVersionInfoSizeA(path, &handle);
	if (!size) return "";
	std::vector<char> data(size);
	void* text = nullptr;
	UINT length = 0;
	if (!GetFileVersionInfoA(path, 0, size, data.data())
		|| !VerQueryValueA(data.data(), "\\StringFileInfo\\040904b0\\FileDescription", &text, &length) || !length) return "";
	return std::string((const char*)text);
}

static bool ContainsNoCase(std::string text, std::string part) {
	for (char& c : text) c = (char)tolower((unsigned char)c);
	for (char& c : part) c = (char)tolower((unsigned char)c);
	return text.find(part) != std::string::npos;
}

// Vegas Shaders (VegasShaders.dll) and other New Vegas Reloaded builds under another file name patch the same game
// code as NVGX and crash next to it. NewVegasReloaded.dll itself is handled by CheckOldDllName. Matches by file name
// or by the FileDescription those builds keep, so unrelated plugins are never caught.
static void CheckOtherExtenders() {
	std::string found;
	WIN32_FIND_DATAA f;
	HANDLE h = FindFirstFileA("Data\\NVSE\\Plugins\\*.dll", &f);
	if (h == INVALID_HANDLE_VALUE) return;
	do {
		if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
		const std::string name = f.cFileName;
		if (!_stricmp(name.c_str(), "NVGX.dll") || !_stricmp(name.c_str(), "NewVegasReloaded.dll")) continue;
		const std::string desc = FileDescription(("Data\\NVSE\\Plugins\\" + name).c_str());
		if (ContainsNoCase(desc, "NVGX")) continue;	// a renamed NVGX copy or stub
		if (!_stricmp(name.c_str(), "VegasShaders.dll") || ContainsNoCase(desc, "Vegas Shaders") || ContainsNoCase(desc, "New Vegas Reloaded")) {
			Logger::Log("[Startup] ERROR: another graphics extender is installed: %s (%s), exiting", name.c_str(), desc.c_str());
			found += "    Data\\NVSE\\Plugins\\" + name + (desc.empty() ? "" : "  (" + desc + ")") + "\n";
		}
	} while (FindNextFileA(h, &f));
	FindClose(h);
	if (found.empty()) return;
	const std::string text = "Another graphics extender is installed next to NVGX:\n\n" + found +
		"\nNew Vegas Reloaded, Vegas Shaders and NVGX patch the same game code, and the game crashes with more than one. "
		"Disable either NVGX or the other one in your mod manager (or delete its DLL), then start the game again.\n\n"
		"Your presets made for New Vegas Reloaded or Vegas Shaders keep working in NVGX.";
	MessageBoxA(NULL, text.c_str(), "NVGX", MB_OK | MB_ICONERROR);
	ExitProcess(0);
}

// NVAC (New Vegas Anti-Crash, nvac.dll): NVGX does not work with it. Matched by file name only.
static void CheckNvac() {
	if (GetFileAttributesA("Data\\NVSE\\Plugins\\nvac.dll") == INVALID_FILE_ATTRIBUTES) return;
	Logger::Log("[Startup] ERROR: NVAC (Data\\NVSE\\Plugins\\nvac.dll) is installed, exiting");
	MessageBoxA(NULL,
		"NVAC (New Vegas Anti-Crash) is installed:\n\n    Data\\NVSE\\Plugins\\nvac.dll\n\n"
		"NVGX does not work with NVAC. Disable NVAC in your mod manager (or delete nvac.dll), then start the game again.",
		"NVGX", MB_OK | MB_ICONERROR);
	ExitProcess(0);
}

// Clears the compiled shader/effect cache when the DLL version changes, so users don't have to delete the
// Cache folders by hand after an update. version.txt in Shaders\Cache holds the version that built the cache.
// Files only (folders stay; ShaderManager creates missing ones). Locked files are logged and skipped.
static void ClearShaderCacheOnVersionChange() {
	const char* versionFile = ShadersPath "Cache\\version.txt";
	const std::string current = PluginVersion::VersionString;

	std::string stored;
	bool hadFile = false;
	{
		std::ifstream in(versionFile, std::ios::in | std::ios::binary);
		if (in) {
			hadFile = true;
			std::getline(in, stored);
			while (!stored.empty() && (stored.back() == '\r' || stored.back() == '\n')) stored.pop_back();
		}
	}
	if (hadFile && stored == current) {
		Logger::Log("[Cache] Shader cache version matches, cache kept");
		return;
	}

	int deleted = 0, failed = 0;
	for (const char* dir : { ShadersPath "Cache", EffectsPath "Cache" }) {
		std::error_code ec;
		if (!std::filesystem::exists(dir, ec)) continue;
		for (auto it = std::filesystem::recursive_directory_iterator(dir, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
			std::error_code fileEc;
			if (!it->is_regular_file(fileEc)) continue;
			if (std::filesystem::remove(it->path(), fileEc)) deleted++;
			else if (fileEc) { failed++; Logger::Log("[Cache] Could not delete %s: %s", it->path().string().c_str(), fileEc.message().c_str()); }
		}
		if (ec) Logger::Log("[Cache] Could not list %s: %s", dir, ec.message().c_str());
	}

	std::error_code ec;
	std::filesystem::create_directories(ShadersPath "Cache", ec);
	std::ofstream out(versionFile, std::ios::out | std::ios::binary | std::ios::trunc);
	if (out) out << current << "\r\n";
	Logger::Log("[Cache] %s, cleared shader cache: %d files deleted, %d failed%s",
		hadFile ? "DLL version changed" : "No cache version file", deleted, failed, out ? "" : " (could not write version.txt)");
}

extern "C" {

	static void MessageHandler(NVSEMessagingInterface::Message* msg) {
		switch (msg->type) {
		case NVSEMessagingInterface::kMessage_PostLoad:
			StartupTrace::Stage("PostLoad (all NVSE plugins loaded)");
			StartupTrace::DumpModules("PostLoad");
			if (!GetModuleHandle(L"LODFlickerFix.dll")) {
				Logger::Log("[Startup] ERROR: LODFlickerFix.dll not loaded, exiting");
				MessageBox(NULL, L"LOD Flicker Fix not found.\nNVGX cannot be used without it, please install it.", L"NVGX", MB_OK | MB_ICONERROR);
				ExitProcess(0);
			}

			if (!GetModuleHandle(L"VanillaPlusTerrain.dll")) {
				Logger::Log("[Startup] ERROR: VanillaPlusTerrain.dll not loaded, exiting");
				MessageBox(NULL, L"Vanilla Plus Terrain not found.\nNVGX cannot be used without it, please install it.", L"NVGX", MB_OK | MB_ICONERROR);
				ExitProcess(0);
			}

			break;
		case NVSEMessagingInterface::kMessage_PreLoadGame:
			TheSettingManager->GameLoading = true;
			StormAudio::Reset("loading a save");
			break;
		case NVSEMessagingInterface::kMessage_PostLoadGame:
			StartupTrace::Stage("PostLoadGame (save loaded)");
			TheSettingManager->GameLoading = false;
			TheShaderManager->InitializeConstants();
			break;
		case NVSEMessagingInterface::kMessage_ExitToMainMenu:
			StormAudio::Reset("exit to main menu");
			break;
		case NVSEMessagingInterface::kMessage_NewGame:
			StormAudio::Reset("new game");
			break;
		case NVSEMessagingInterface::kMessage_DeferredInit:
			StartupTrace::Stage("DeferredInit (game data loaded, main menu next)");
			CombineDepthEffect* depthEffect = TheShaderManager->Effects.CombineDepth;

			if (!depthEffect->johnnyguitar) {
				depthEffect->johnnyguitar = GetModuleHandle(L"johnnyguitar.dll");
			}

			if (depthEffect->johnnyguitar) {
				Logger::Log("JG found, initializing functions");
				depthEffect->JG_SetClipDist = (bool(__cdecl*)(float))GetProcAddress(depthEffect->johnnyguitar, "JGSetViewmodelClipDistance");
				depthEffect->JG_GetClipDist = (float(__cdecl*)())GetProcAddress(depthEffect->johnnyguitar, "JGGetViewmodelClipDistance");
			}
			else {
				Logger::Log("JG not found");
			}

			if (GetModuleHandle(L"VanillaPlusAO.dll")) {
				TheShaderManager->Effects.AmbientOcclusion->bNVAOLoaded = true;
			}			

			HMODULE hRTM = GetModuleHandle(L"RealTimeMenus.dll");
			if (hRTM) {
				Logger::Log("Real Time Menus found, initializing functions");
				TheGameMenuManager->IsLiveMenu = (GameMenuManager::MenuPauseState(__cdecl*)(uint32_t, bool, bool))GetProcAddress(hRTM, "IsLiveMenu");
			}

			// Make sure all SLS vertex shaders pass and update EyePosition.
			ShadowLightShader::EnableEyePositionForAllPasses();

			// Built-in occlusion culling (Conor's plugin, integrated). Here, after every plugin's load-time patches, so its call and
			// vtable patches chain to whatever those left at the patched sites.
			OcclusionBridge::InstallFromSettings();
			InstallRenderPassDetours();	// Vegas Shaders port culling + per-object material rules, only when on at start

			break;
		}
	}

	static void ShaderLoaderHandler(NVSEMessagingInterface::Message* msg) {
		if (msg->type == 0) {
			// Make sure all SLS vertex shaders pass and update EyePosition.
			ShadowLightShader::EnableEyePositionForAllPasses();

			// Reload all effects.
			TheShaderManager->EffectReloadQueued = true;
		}
	}

	bool NVSEPlugin_Query(const PluginInterface* Interface, PluginInfo* Info) {
		
		Info->InfoVersion = PluginInfo::kInfoVersion;
		Info->Name = "NVGX";
		Info->Version = NVGX_PLUGIN_VERSION;
		return true;

	}

	bool NVSEPlugin_Load(const PluginInterface* Interface) {

#if _DEBUG
	#if WaitForDebugger
		while (!IsDebuggerPresent()) Sleep(10);
	#endif
#endif

		Logger::Initialize("NVGX.log");

		PluginVersion::CreateVersionString();
		Logger::Log(PluginVersion::VersionString);
		StartupTrace::Begin();

		CommandManager::Initialize(Interface);

		if (!Interface->IsEditor) {
			((NVSEMessagingInterface*)Interface->QueryInterface(kInterface_Messaging))->RegisterListener(Interface->GetPluginHandle(), "NVSE", MessageHandler);
			((NVSEMessagingInterface*)Interface->QueryInterface(kInterface_Messaging))->RegisterListener(Interface->GetPluginHandle(), "Shader Loader", ShaderLoaderHandler);
			
			LocationManager::SetConsoleInterface((NVSEConsoleInterface*)Interface->QueryInterface(kInterface_Console));
			MenuInput::SetNvseDataInterface(Interface->QueryInterface(kInterface_Data));

			CheckOldDllName();
			CheckOtherExtenders();
			CheckNvac();

			StartupTrace::Stage("Loading settings (toml)");
			SettingManager::Initialize();
			TheSettingManager->LoadSettings();
			StartupTrace::SetEnabled(TheSettingManager->SettingsMain.Profiler.StartupLog);

			// Shaders are compiled from Data\Shaders\NewVegasReloaded at startup; without them the renderer
			// crashes later with a null shader. Stop here with a clear message instead.
			if (GetFileAttributesA(ShadersPath "Shadows\\ShadowMap.vso.hlsl") == INVALID_FILE_ATTRIBUTES
				|| GetFileAttributesA(EffectsPath) == INVALID_FILE_ATTRIBUTES) {
				Logger::Log("[Startup] ERROR: %s or %s missing, exiting", ShadersPath, EffectsPath);
				MessageBoxA(NULL,
					"The NVGX shader files are missing.\n\n"
					"Expected: Data\\Shaders\\NewVegasReloaded\\Shaders and Data\\Shaders\\NewVegasReloaded\\Effects\n\n"
					"Install the full NVGX zip, not only the DLL: "
					"for a manual install, everything in the zip (nvse, Shaders, Textures) goes inside the Data folder.",
					"NVGX", MB_OK | MB_ICONERROR);
				ExitProcess(0);
			}

			ClearShaderCacheOnVersionChange();

			StartupTrace::Stage("Attaching hooks");
			AttachHooks();
			StartupTrace::Stage("Hooks attached, waiting for the game");
		}
		return true;

	}

};

