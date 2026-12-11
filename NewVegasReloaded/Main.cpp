#define WaitForDebugger 0

#include "../src/NewVegas/Hooks/Hooks.h"
#include "../src/core/Occlusion/Occlusion.h"
#include "../src/core/Menu/MenuInput.h"
#include "../src/core/StormAudio.h"
#include "../src/core/MemoryLog.h"
#include "../src/base/NVGXVersion.h"
#include <tlhelp32.h>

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

// One string from a DLL's version resource ("FileDescription", "OriginalFilename"...), or "" when it has none.
// Tries the DLL's own language first, then the usual English ones.
static std::string VersionString(const char* path, const char* key) {
	DWORD handle = 0;
	const DWORD size = GetFileVersionInfoSizeA(path, &handle);
	if (!size) return "";
	std::vector<char> data(size);
	if (!GetFileVersionInfoA(path, 0, size, data.data())) return "";
	char sub[96];
	struct LangCp { WORD lang, cp; }* tr = nullptr;
	UINT trLen = 0;
	std::vector<std::string> blocks;
	if (VerQueryValueA(data.data(), "\\VarFileInfo\\Translation", (void**)&tr, &trLen) && trLen >= sizeof(LangCp)) {
		sprintf_s(sub, "%04x%04x", tr->lang, tr->cp);
		blocks.push_back(sub);
	}
	blocks.push_back("040904b0");
	blocks.push_back("040904e4");
	for (const std::string& b : blocks) {
		void* text = nullptr;
		UINT length = 0;
		sprintf_s(sub, "\\StringFileInfo\\%s\\%s", b.c_str(), key);
		if (VerQueryValueA(data.data(), sub, &text, &length) && length) return std::string((const char*)text);
	}
	return "";
}

// NVAC keeps "NVAC - New Vegas Anti Crash", OriginalFilename nvac.dll and InternalName nvac in its version resource,
// so a renamed copy is still recognised.
static bool IsNvac(const char* path) {
	const std::string desc = VersionString(path, "FileDescription");
	return ContainsNoCase(desc, "Vegas Anti Crash") || ContainsNoCase(desc, "Vegas Anti-Crash")
		|| !_stricmp(VersionString(path, "OriginalFilename").c_str(), "nvac.dll")
		|| !_stricmp(VersionString(path, "InternalName").c_str(), "nvac");
}

// NVAC (New Vegas Anti-Crash): NVGX does not work with it. Finds it under any file name: every DLL in the NVSE
// plugin folder, and every DLL already loaded into the game, is checked by name and by version resource.
static void CheckNvac() {
	std::string found;
	WIN32_FIND_DATAA f;
	HANDLE h = FindFirstFileA("Data\\NVSE\\Plugins\\*.dll", &f);
	if (h != INVALID_HANDLE_VALUE) {
		do {
			if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
			const std::string path = std::string("Data\\NVSE\\Plugins\\") + f.cFileName;
			if (!_stricmp(f.cFileName, "nvac.dll") || IsNvac(path.c_str())) { found = path; break; }
		} while (FindNextFileA(h, &f));
		FindClose(h);
	}
	if (found.empty()) {
		HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
		if (snap != INVALID_HANDLE_VALUE) {
			MODULEENTRY32W m = { sizeof(m) };
			for (BOOL ok = Module32FirstW(snap, &m); ok; ok = Module32NextW(snap, &m)) {
				char path[MAX_PATH] = {};
				WideCharToMultiByte(CP_ACP, 0, m.szExePath, -1, path, MAX_PATH, NULL, NULL);
				if (!_wcsicmp(m.szModule, L"nvac.dll") || IsNvac(path)) { found = path; break; }
			}
			CloseHandle(snap);
		}
	}
	if (found.empty()) return;
	Logger::Log("[Startup] ERROR: NVAC (%s) is installed, exiting", found.c_str());
	const std::string text = "NVAC (New Vegas Anti-Crash) is installed:\n\n    " + found + "\n\n"
		"NVGX does not work with NVAC. Disable NVAC in your mod manager (or delete that file), then start the game again.";
	MessageBoxA(NULL, text.c_str(), "NVGX", MB_OK | MB_ICONERROR);
	ExitProcess(0);
}

// True when the file holds one of the texts (any case, as 8-bit or UTF-16 text). Reads at most 16 MB.
static bool FileHasText(const char* path, const char* const* texts, int count) {
	FILE* f = nullptr;
	if (fopen_s(&f, path, "rb") || !f) return false;
	std::string data;
	char buf[65536];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0 && data.size() < (16u << 20)) data.append(buf, n);
	fclose(f);
	for (char& c : data) c = (char)tolower((unsigned char)c);
	for (int i = 0; i < count; i++) {
		std::string t = texts[i];
		for (char& c : t) c = (char)tolower((unsigned char)c);
		if (data.find(t) != std::string::npos) return true;
		std::string wide;
		for (char c : t) { wide += c; wide += '\0'; }
		if (data.find(wide) != std::string::npos) return true;
	}
	return false;
}

// NVHR (New Vegas Heap Replacer) installs as d3dx9_38.dll next to FalloutNV.exe (d3dx9_38.tmp only adds a console).
// It made NVGX crash. Other mods can ship a d3dx9_38.dll too, and Microsoft's own is in System32, so the DLL has to
// name NVHR or the heap replacer inside it. Checks the loaded d3dx9_38.dll and the one in the game folder.
static void CheckNvhr() {
	static const char* const kNames[] = { "NVHR", "Heap Replacer", "heap_replacer", "HeapReplacer" };
	std::string paths[2];
	if (HMODULE m = GetModuleHandleA("d3dx9_38.dll")) {
		char p[MAX_PATH] = {};
		if (GetModuleFileNameA(m, p, MAX_PATH)) paths[0] = p;
	}
	if (GetFileAttributesA("d3dx9_38.dll") != INVALID_FILE_ATTRIBUTES) paths[1] = "d3dx9_38.dll";
	std::string hit;
	for (const std::string& p : paths)
		if (!p.empty() && FileHasText(p.c_str(), kNames, 4)) { hit = p; break; }
	if (hit.empty()) return;
	Logger::Log("[Startup] ERROR: NVHR (New Vegas Heap Replacer, %s) is installed, exiting", hit.c_str());
	MessageBoxA(NULL,
		"NVHR (New Vegas Heap Replacer) is installed:\n\n    d3dx9_38.dll in the game folder\n\n"
		"NVGX does not work with NVHR, and the game crashes with both. Disable NVHR in your mod manager, or delete "
		"d3dx9_38.dll (and d3dx9_38.tmp, if it's there) from the folder with FalloutNV.exe, then start the game again.",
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
			MemoryLog::OnSaveLoaded();
			break;
		case NVSEMessagingInterface::kMessage_ExitToMainMenu:
			StormAudio::Reset("exit to main menu");
			break;
		case NVSEMessagingInterface::kMessage_NewGame:
			StormAudio::Reset("new game");
			break;
		case NVSEMessagingInterface::kMessage_DeferredInit:
			StartupTrace::Stage("DeferredInit (game data loaded, main menu next)");
			MemoryLog::Mark("game data loaded (main menu next)");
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
			CheckNvhr();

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

