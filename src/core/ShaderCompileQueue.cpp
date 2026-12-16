#include "ShaderCompileQueue.h"
#include "ShaderCompiler.h"
#include <process.h>
#include <atomic>
#include <condition_variable>
#include <sstream>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>

namespace {
	const char* HeaderNew = "// compiler: d3dcompiler_47\n";	// first line of every cached preprocessed text: caches from another compiler recompile once
	const char* HeaderLegacy = "// compiler: d3dx9\n";

	bool FileExistsA(const std::string& path) {
		DWORD a = GetFileAttributesA(path.c_str());
		return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
	}

	std::string Lower(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }

	// ---- cache key (<bin>.key) ----
	struct KeyFile {
		struct F { unsigned long long Size = 0, Time = 0; std::string Path; };
		std::string Compiler, Profile;
		unsigned Ms = 0;
		std::vector<std::pair<std::string, std::string>> Defines;
		std::vector<F> Files;
	};

	bool StatFile(const std::string& p, unsigned long long& size, unsigned long long& time) {
		WIN32_FILE_ATTRIBUTE_DATA a;
		if (!GetFileAttributesExA(p.c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
		size = ((unsigned long long)a.nFileSizeHigh << 32) | a.nFileSizeLow;
		time = ((unsigned long long)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
		return true;
	}

	bool ReadKey(const std::string& path, KeyFile& k) {
		std::vector<char> raw;
		if (!ShaderWork::ReadAll(path, raw)) return false;
		std::istringstream in(std::string(raw.begin(), raw.end()));
		std::string line;
		if (!std::getline(in, line) || line != "NVGXKEY 1") return false;
		while (std::getline(in, line)) {
			if (!line.empty() && line.back() == '\r') line.pop_back();
			size_t t1 = line.find('\t');
			if (t1 == std::string::npos) continue;
			const std::string tag = line.substr(0, t1);
			const std::string rest = line.substr(t1 + 1);
			if (tag == "compiler") k.Compiler = rest;
			else if (tag == "profile") k.Profile = rest;
			else if (tag == "ms") k.Ms = (unsigned)strtoul(rest.c_str(), NULL, 10);
			else if (tag == "def") { size_t t2 = rest.find('\t'); if (t2 == std::string::npos) return false; k.Defines.push_back({ rest.substr(0, t2), rest.substr(t2 + 1) }); }
			else if (tag == "file") {
				size_t t2 = rest.find('\t'); if (t2 == std::string::npos) return false;
				size_t t3 = rest.find('\t', t2 + 1); if (t3 == std::string::npos) return false;
				KeyFile::F f;
				f.Size = strtoull(rest.substr(0, t2).c_str(), NULL, 10);
				f.Time = strtoull(rest.substr(t2 + 1, t3 - t2 - 1).c_str(), NULL, 10);
				f.Path = rest.substr(t3 + 1);
				k.Files.push_back(f);
			}
		}
		return !k.Files.empty();
	}

	// Same compiler, profile and defines, and every file read last time has the same size and write time.
	bool KeyMatches(const ShaderJob& job, const KeyFile& k) {
		if (k.Compiler != "d3dcompiler_47" || k.Profile != job.Profile || k.Defines != job.Defines) return false;
		if (k.Files.empty() || _stricmp(k.Files[0].Path.c_str(), job.SrcPath.c_str())) return false;
		for (const KeyFile::F& f : k.Files) {
			unsigned long long size, time;
			if (!StatFile(f.Path, size, time) || size != f.Size || time != f.Time) return false;
		}
		return true;
	}

	void WriteKey(const ShaderJob& job, const std::vector<std::string>& files, unsigned ms) {
		std::string out = "NVGXKEY 1\ncompiler\td3dcompiler_47\nprofile\t" + std::string(job.Profile) + "\nms\t" + std::to_string(ms) + "\n";
		for (auto& d : job.Defines) out += "def\t" + d.first + "\t" + d.second + "\n";
		for (const std::string& f : files) {
			unsigned long long size, time;
			if (!StatFile(f, size, time)) return;	// vanished: no key, the next launch takes the full path
			out += "file\t" + std::to_string(size) + "\t" + std::to_string(time) + "\t" + f + "\n";
		}
		std::ofstream key(job.KeyPath, std::ios::out | std::ios::binary);
		if (key.is_open()) { key.write(out.data(), out.size()); key.flush(); }
	}

	// What the walk found: the arguments the loader will call LoadShader with.
	struct Entry { std::string Sub, Name; ShaderTemplate Template; };

	std::vector<Entry>& Walked() {
		static std::vector<Entry> entries;
		static bool done = false;
		if (done) return entries;
		done = true;

		std::map<std::string, Entry> found;	// key: sub + name
		auto add = [&](const std::string& sub, const std::string& name, const ShaderTemplate& t) { found.emplace(Lower(sub + name), Entry{ sub, name, t }); };
		const char* subs[3] = { "", "Exteriors\\", "Interiors\\" };
		// Effects load before the shader collections are registered, so walk with a temporary set of our own
		// (constructing one only reads its menu switch) and the loader's own matching rule.
		WaterShaders water; TonemappingShaders tonemapping; POMShaders pom; PBRShaders pbr; SkyShaders sky;
		SkinShaders skin; GrassShaders grass; TerrainShaders terrain;
		ShaderManager::ShadersStruct s{ &water, &tonemapping, &pom, &pbr, NULL, &sky, &skin, &grass, &terrain };
		GrassLightingShaders grassLighting; s.GrassLighting = &grassLighting;
		ShaderCollection* collections[] = { s.Water, s.Tonemapping, s.POM, s.PBR, s.Sky, s.Skin, s.Grass, s.Terrain, s.GrassLighting };

		for (ShaderCollection* c : collections) {
			for (auto& [name, temp] : c->Templates()) {
				std::string n(name);
				if (!temp.Name || ShaderManager::MatchShaderCollection(s, n.c_str()) != c) continue;
				for (const char* sub : subs)
					if (FileExistsA(std::string(ShadersPath) + sub + temp.Name + ".hlsl")) add(sub, n, temp);
			}
		}
		for (const char* sub : subs) {
			WIN32_FIND_DATAA f;
			HANDLE h = FindFirstFileA((std::string(ShadersPath) + sub + "*.hlsl").c_str(), &f);
			if (h == INVALID_HANDLE_VALUE) continue;
			do {
				std::string n(f.cFileName);
				n.resize(n.size() - 5);	// drop ".hlsl"
				if (n.find(".vso") == std::string::npos && n.find(".pso") == std::string::npos) continue;	// templates
				ShaderCollection* c = ShaderManager::MatchShaderCollection(s, n.c_str());
				if (c && c->GetTemplate(n.c_str()).Name == NULL) add(sub, n, ShaderTemplate{});
			} while (FindNextFileA(h, &f));
			FindClose(h);
		}

		// Shaders our own code loads by name from a subfolder (Shadows\, Bink\...): every .hlsl in a folder that is not
		// Includes, Cache or the Exteriors/Interiors variants above.
		{
			WIN32_FIND_DATAA d;
			HANDLE hd = FindFirstFileA((std::string(ShadersPath) + "*").c_str(), &d);
			if (hd != INVALID_HANDLE_VALUE) {
				do {
					if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || d.cFileName[0] == '.') continue;
					const std::string dir(d.cFileName);
					if (!_stricmp(dir.c_str(), "Includes") || !_strnicmp(dir.c_str(), "Cache", 5) || !_stricmp(dir.c_str(), "Exteriors") || !_stricmp(dir.c_str(), "Interiors")) continue;	// Cache*: also renamed cache copies
					WIN32_FIND_DATAA f;
					HANDLE h = FindFirstFileA((std::string(ShadersPath) + dir + "\\*.hlsl").c_str(), &f);
					if (h == INVALID_HANDLE_VALUE) continue;
					do {
						std::string n(f.cFileName);
						n.resize(n.size() - 5);
						add(dir + "\\", n, ShaderTemplate{});
					} while (FindNextFileA(h, &f));
					FindClose(h);
				} while (FindNextFileA(hd, &d));
				FindClose(hd);
			}
		}
		for (auto& kv : found) entries.push_back(kv.second);
		return entries;
	}

	// ---- worker pool ----
	struct Slot {
		ShaderJob Job;
		std::string Signature;
		unsigned long long Size = 0;
		double Cost = 0;				// sort key: last compile ms, else a size guess
		std::atomic<int> State{ 0 };	// 0 waiting, 1 running, 2 done, 3 taken by the loader
		ShaderWorkResult Result;
	};
	std::vector<std::unique_ptr<Slot>> Slots;
	std::unordered_map<std::string, size_t> Index;
	std::vector<HANDLE> Threads;
	std::mutex Lock;
	std::condition_variable Done;
	std::atomic<size_t> Next{ 0 };
	std::atomic<bool> Cancel{ false };
	std::atomic<bool> Active{ false };
	std::atomic<unsigned> Computed{ 0 };	// finished by a worker
	unsigned Taken = 0, Mismatched = 0, MainRan = 0;
	ULONGLONG StartTick = 0;
	std::atomic<int> Running{ 0 };			// jobs being worked on right now (workers and the main thread)
	std::atomic<unsigned> KeyHits{ 0 }, Compiled{ 0 }, GuardWaits{ 0 };
	std::atomic<SIZE_T> MinFreeVirtual{ (SIZE_T)-1 };	// lowest free address space seen when a job started
	unsigned ThreadCount = 0;
	unsigned EffectSlots = 0;
	const SIZE_T FreeVirtualFloor = 512u * 1024 * 1024;	// below this a worker waits for another job to finish
	const unsigned StackBytes = 1024u * 1024;	// offline: 16 threads compile all 49 effects + 232 shaders even with 128 KB; 1 MB leaves 8x headroom

	void Execute(Slot& slot, bool onMain) {
		Running++;
		ShaderWorkResult r = ShaderWork::Run(slot.Job, false, false);
		Running--;
		if (r.KeyHit) KeyHits++;
		if (r.CompileMs) Compiled++;
		{
			std::lock_guard<std::mutex> g(Lock);
			slot.Result = std::move(r);
			slot.State.store(2);
		}
		if (!onMain) Computed++;
		Done.notify_all();
	}

	// Free address space before a job starts (32-bit process: the real limit on threads). Waits while it is under the
	// floor and some other job is running that will give memory back; never blocks when nothing else is running.
	void MemoryGuard() {
		for (;;) {
			MEMORYSTATUSEX m = { sizeof(m) };
			if (!GlobalMemoryStatusEx(&m)) return;
			SIZE_T cur = MinFreeVirtual.load();
			const SIZE_T avail = (SIZE_T)(std::min<unsigned long long>)(m.ullAvailVirtual, (SIZE_T)-1);
			while (avail < cur && !MinFreeVirtual.compare_exchange_weak(cur, avail)) {}
			if (avail >= FreeVirtualFloor || Running.load() == 0 || Cancel.load()) return;
			GuardWaits++;	// reported by Finish (the Logger is not for worker threads)
			std::unique_lock<std::mutex> g(Lock);
			Done.wait_for(g, std::chrono::milliseconds(50));
		}
	}

	unsigned __stdcall WorkerMain(void*) {
		for (;;) {
			if (Cancel.load()) break;
			MemoryGuard();
			if (Cancel.load()) break;
			size_t i = Next.fetch_add(1);
			if (i >= Slots.size()) break;
			Slot& slot = *Slots[i];
			int expected = 0;
			if (!slot.State.compare_exchange_strong(expected, 1)) continue;	// the main thread took it
			Execute(slot, false);
		}
		return 0;
	}
}

std::string ShaderJob::Signature() const {
	std::string s = SrcPath + "|" + Profile;
	for (auto& d : Defines) s += "|" + d.first + "=" + d.second;
	return s;
}

bool ShaderWork::ReadAll(const std::string& Path, std::vector<char>& Out) {
	std::ifstream f(Path, std::ios::in | std::ios::binary | std::ios::ate);
	if (!f.is_open()) return false;
	std::streamoff size = f.tellg();
	if (size <= 0) return false;
	Out.resize((size_t)size);
	f.seekg(0, std::ios::beg);
	f.read(Out.data(), size);
	return !f.fail();
}

bool ShaderWork::WriteCache(const ShaderJob& Job, const std::vector<char>& Source, const std::vector<char>& Code) {
	bool ok = true;
	{
		std::ofstream bin(Job.BinPath, std::ios::out | std::ios::binary);
		if (!bin.is_open()) ok = false;
		else { bin.write(Code.data(), Code.size()); bin.flush(); ok = ok && !bin.fail(); }
	}
	{
		std::ofstream pre(Job.PreprocPath, std::ios::out | std::ios::binary);
		if (!pre.is_open()) ok = false;
		else { pre.write(Source.data(), Source.size()); pre.flush(); ok = ok && !pre.fail(); }
	}
	return ok;
}

bool ShaderWork::MakeJob(const char* Name, const char* SubPath, ShaderTemplate Template, ShaderJob& Job) {
	std::string baseDir = ShadersPath, cacheDir = std::string(ShadersPath) + "Cache\\";
	if (SubPath) { baseDir += SubPath; cacheDir += SubPath; }
	Job.Root = ShadersPath;
	Job.Name = Name;
	Job.SubPath = SubPath ? SubPath : "";
	Job.TemplateName = Template.Name ? Template.Name : "";
	Job.SrcPath = baseDir + (Template.Name ? Template.Name : Name) + ".hlsl";
	if (!FileExistsA(Job.SrcPath)) return false;
	Job.PreprocPath = cacheDir + Name + ".hlsl";
	Job.BinPath = cacheDir + Name;
	Job.KeyPath = Job.BinPath + ".key";

	// profile
	const char* profile = "ps_3_0";
	if (strstr(Name, ".vso")) profile = "vs_3_0";
	else if (strstr(Name, ".pso")) profile = "ps_3_0";
	// the game draws skin with vs_2_0 vertex shaders, which a ps_3_0 pixel shader cannot pair with
	if (!memcmp(Name, "SKIN", 4) && strstr(Name, ".pso")) profile = "ps_2_a";
	// the same for GRASS20xx (vs_2_0); GRASS23x are vs_3_0 and take ps_3_0
	if (!strncmp(Name, "GRASS2", 6) && strncmp(Name, "GRASS23", 7) && strstr(Name, ".pso")) profile = "ps_2_a";
	strcpy_s(Job.Profile, profile);

	// defines: the template's, then the ones from settings
	Job.Defines.clear();
	for (int i = 0; i < 30 && Template.Defines[i].Name; i++) Job.Defines.push_back({ Template.Defines[i].Name, Template.Defines[i].Definition ? Template.Defines[i].Definition : "" });
	auto appendDefine = [&](const char* name, const char* value) {
		if (Job.Defines.size() >= 28) return;
		Job.Defines.push_back({ name, value });
	};
	if (TheRenderManager->IsReversedDepth()) appendDefine("REVERSED_DEPTH", "");
	// Settings that change the object shaders' code (restart to apply): metal and per-texture material rules (p84 port).
	// Compat.OriginalBehaviour = true: none of these (stock shader code)
	if (!TheSettingManager->Original()) {
		if (TheSettingManager->GetSettingI("Shaders.PBR.Main", "Mode") == 1) {	// PBR mode 1 = ours (0 = original NVR, 2 = p84 metal look); mode 0 adds no define = today's shader text
			appendDefine("PBR_MODE", "1");
			static bool pbrModeLogged = false;
			if (!pbrModeLogged) { pbrModeLogged = true; Logger::Log("[PBR] Mode 1 (ours): define added to the object shaders"); }
		}
		const bool pbrMode2 = TheSettingManager->GetSettingI("Shaders.PBR.Main", "Mode") == 2;	// PBR mode 2 = p84's metal look: mode 0 shaders with MetalOn + MaterialRules forced on
		if (pbrMode2) { static bool m2Logged = false; if (!m2Logged) { m2Logged = true; Logger::Log("[PBR] Mode 2 (metal look): original shaders, MetalOn + MaterialRules forced on"); } }
		if (pbrMode2 || TheSettingManager->GetSettingI("Shaders.PBR.Metal", "MetalOn") || TheSettingManager->GetSettingI("Shaders.PBR.MaterialRules", "Enabled")) appendDefine("PBR_METAL", "1");
		if (pbrMode2 || TheSettingManager->GetSettingI("Shaders.PBR.MaterialRules", "Enabled")) appendDefine("MATERIAL_RULES", "1");
		// water: screen-space reflections (restart to apply), only the shaders that draw outdoor reflections
		if (TheSettingManager->GetSettingI("Shaders.Water.ScreenReflections", "Mode") == 1 && strstr(Name, ".pso") &&
			(!strncmp(Name, "WATER000", 8) || !strncmp(Name, "WATER017", 8) || !strncmp(Name, "WATER033", 8))) {
			appendDefine("SSPR_MODE", "1");
			static bool ssprLogged = false;
			if (!ssprLogged) { ssprLogged = true; Logger::Log("[WaterSSPR] Mode 1: define added to WATER000/017/033"); }
		}
		if (HandBloodShaders::CompiledIn()) appendDefine("HAND_BLOOD", "1");	// blood on the first-person weapon and gloves (Vegas Shaders port)
		if (ActorWetnessShaders::CompiledIn()) appendDefine("ACTOR_WET", "1");	// rain wetness on people and creatures
		if (TheSettingManager->GetSettingI("Shaders.Sky.Physical", "Enabled")) appendDefine("PHYSICAL_SKY_ON", "1");
		if (TheSettingManager->GetSettingI("Shaders.Terrain.Blending", "Enabled")) {	// land shaders: blend into objects
			appendDefine("TERRAIN_BLEND", "1");
			static bool blendLogged = false;
			if (!blendLogged) { blendLogged = true; Logger::Log("[Terrain] Blending ON (define added to the land shaders)"); }
		}
		if (TheSettingManager->GetSettingI("Shaders.Terrain.Variation", "Enabled")) {	// land shaders: stochastic 2-tap variation
			appendDefine("TERRAIN_VARIATION", "1");
			static bool variationLogged = false;
			if (!variationLogged) { variationLogged = true; Logger::Log("[Terrain] Variation ON (define added to the land shaders), layers %d", TheSettingManager->GetSettingI("Shaders.Terrain.Variation", "Layers")); }
			static char layerDefine[2] = { '2', 0 };
			layerDefine[0] = (char)('0' + std::clamp(TheSettingManager->GetSettingI("Shaders.Terrain.Variation", "Layers"), 1, 7));
			appendDefine("TERRAIN_VARIATION_LAYERS", layerDefine);
		}
	}
	return true;
}

bool ShaderWork::MakeEffectJob(const char* Name, ShaderJob& Job) {
	const std::string base = EffectsPath, cache = base + "Cache\\";
	Job.Root = base;
	Job.Name = Name;
	Job.SubPath = "<fx>";	// queue key only
	Job.Effect = true;
	Job.SrcPath = base + Name + ".fx.hlsl";
	if (!FileExistsA(Job.SrcPath)) return false;
	Job.PreprocPath = cache + Name + ".fx.hlsl";
	Job.BinPath = cache + Name + ".fx";
	Job.KeyPath = Job.BinPath + ".key";
	strcpy_s(Job.Profile, "fx_2_0");
	Job.Defines.clear();
	return true;
}

ShaderWorkResult ShaderWork::Run(const ShaderJob& Job, bool Legacy, bool KeepSource) {
	ShaderWorkResult r;
	std::vector<char> text;

	// Warm launch: the key says nothing it was built from has changed, so the cached binary and text are good as they are.
	KeyFile oldKey;
	bool haveKey = false;
	if (!Legacy && !Job.KeyPath.empty() && ReadKey(Job.KeyPath, oldKey)) {
		haveKey = true;
		if (KeyMatches(Job, oldKey) && ReadAll(Job.BinPath, r.Code)) {
			if (KeepSource ? ReadAll(Job.PreprocPath, r.Source) : FileExistsA(Job.PreprocPath)) { r.PreprocessOk = true; r.KeyHit = true; return r; }
			r.Source.clear();
		}
		r.Code.clear();
	}

	// preprocess
	std::string errors;
	std::vector<std::string> readFiles;	// every file the preprocess read, for the key
	if (Legacy) {
		std::vector<D3DXMACRO> macros;
		for (auto& d : Job.Defines) macros.push_back({ d.first.c_str(), d.second.c_str() });
		macros.push_back({ NULL, NULL });
		ID3DXBuffer* src = NULL; ID3DXBuffer* err = NULL;
		HRESULT hr = D3DXPreprocessShaderFromFileA(Job.SrcPath.c_str(), macros.data(), NULL, &src, &err);
		if (err) { errors.assign((const char*)err->GetBufferPointer(), err->GetBufferSize()); err->Release(); }
		if (hr != D3D_OK || !src) { if (src) src->Release(); r.PreprocessErrors = errors; return r; }
		const char* p = (const char*)src->GetBufferPointer();
		text.assign(HeaderLegacy, HeaderLegacy + strlen(HeaderLegacy));
		text.insert(text.end(), p, p + src->GetBufferSize());
		src->Release();
	}
	else {
		ShaderCompiler::Output pre = ShaderCompiler::Preprocess(Job.SrcPath, Job.Root, Job.Defines);
		if (!pre.Ok) { r.PreprocessErrors = pre.Errors; return r; }
		readFiles = pre.Files;
		text.assign(HeaderNew, HeaderNew + strlen(HeaderNew));
		text.insert(text.end(), pre.Data.begin(), pre.Data.end());
	}
	if (text.empty() || text.back() != '\0') text.push_back('\0');
	r.PreprocessOk = true;

	// cache check
	std::vector<char> cached;
	bool match = ReadAll(Job.PreprocPath, cached) && cached.size() == text.size() && !memcmp(cached.data(), text.data(), text.size());
	if (match) {
		if (!ReadAll(Job.BinPath, r.Code)) {
			r.Code.clear();
			r.Logs.push_back("ERROR: Shader binary " + Job.BinPath + " not found.");
		}
	}
	r.CompileNeeded = r.Code.empty();

	if (r.CompileNeeded) {
		if (Legacy) {
			ID3DXBuffer* code = NULL; ID3DXBuffer* err = NULL;
			D3DXCompileShader(text.data(), (UINT)text.size(), NULL, NULL, "main", Job.Profile, NULL, &code, &err, NULL);
			if (err) { r.CompileErrors.assign((const char*)err->GetBufferPointer(), err->GetBufferSize()); err->Release(); }
			if (code) { const char* p = (const char*)code->GetBufferPointer(); r.Code.assign(p, p + code->GetBufferSize()); code->Release(); }
		}
		else {
			const ULONGLONG t0 = GetTickCount64();
			ShaderCompiler::Output out = ShaderCompiler::Compile(text, Job.Profile, Job.SrcPath);
			r.CompileMs = (unsigned)(std::max<ULONGLONG>)(1, GetTickCount64() - t0);
			r.CompileErrors = out.Errors;
			if (out.Ok) r.Code = std::move(out.Data);
		}
		if (r.Code.empty()) r.CompileFailed = true;
		else r.CacheWritten = WriteCache(Job, text, r.Code);
	}
	if (!Legacy && !Job.KeyPath.empty()) {
		if (r.CompileFailed) DeleteFileA(Job.KeyPath.c_str());	// a key must never describe a binary that was not built from this text
		else if (!readFiles.empty() && (!r.CompileNeeded || r.CacheWritten)) WriteKey(Job, readFiles, r.CompileMs ? r.CompileMs : (haveKey ? oldKey.Ms : 0));
	}
	if (KeepSource || r.CompileFailed || (r.CompileNeeded && !r.CacheWritten)) r.Source = std::move(text);
	return r;
}

// ---- queue ----

unsigned ShaderCompileQueue::CountJobs() {
	return (unsigned)Walked().size();
}

void ShaderCompileQueue::Start() {
	if (Active.load() || !TheSettingManager) return;
	int setting = TheSettingManager->GetSettingI("Main.Main.Performance", "ShaderCompileThreads");
	if (setting == 1) { Logger::Log("[ShaderCompile] ShaderCompileThreads = 1: compiling on the main thread, no worker pool"); return; }
	if (!ShaderCompiler::Available()) { Logger::Log("[ShaderCompile] d3dcompiler_47.dll not found: compiling with D3DX on the main thread"); return; }
	// Auto = every logical processor: the main thread only waits and draws the splash while this runs. The limit that
	// matters in a 32-bit process is address space, which MemoryGuard watches.
	const unsigned cpus = (std::max)(1u, (unsigned)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
	unsigned threads;
	if (setting <= 0) threads = cpus;
	else threads = (unsigned)std::clamp(setting, 2, (int)(std::max)(2u, cpus));

	StartTick = GetTickCount64();
	auto addSlot = [&](std::unique_ptr<Slot> slot) {
		slot->Signature = slot->Job.Signature();
		WIN32_FILE_ATTRIBUTE_DATA a;
		if (GetFileAttributesExA(slot->Job.SrcPath.c_str(), GetFileExInfoStandard, &a)) slot->Size = ((unsigned long long)a.nFileSizeHigh << 32) | a.nFileSizeLow;
		// longest first: the last compile time from the key file, else a guess (an effect nobody has timed goes to the front)
		KeyFile k;
		if (ReadKey(slot->Job.KeyPath, k) && k.Ms) slot->Cost = k.Ms;
		else slot->Cost = slot->Job.Effect ? 1e9 : slot->Size / 1000.0;
		Slots.push_back(std::move(slot));
	};
	{
		WIN32_FIND_DATAA f;
		HANDLE h = FindFirstFileA((std::string(EffectsPath) + "*.fx.hlsl").c_str(), &f);
		if (h != INVALID_HANDLE_VALUE) {
			do {
				std::string n(f.cFileName);
				n.resize(n.size() - 8);	// drop ".fx.hlsl"
				auto slot = std::make_unique<Slot>();
				if (ShaderWork::MakeEffectJob(n.c_str(), slot->Job)) { addSlot(std::move(slot)); EffectSlots++; }
			} while (FindNextFileA(h, &f));
			FindClose(h);
		}
	}
	for (const Entry& e : Walked()) {
		auto slot = std::make_unique<Slot>();
		if (!ShaderWork::MakeJob(e.Name.c_str(), e.Sub.empty() ? NULL : e.Sub.c_str(), e.Template, slot->Job)) continue;
		if (!strstr(e.Name.c_str(), ".vso") && !strstr(e.Name.c_str(), ".pso")) continue;
		addSlot(std::move(slot));
	}
	std::stable_sort(Slots.begin(), Slots.end(), [](const std::unique_ptr<Slot>& a, const std::unique_ptr<Slot>& b) { return a->Cost > b->Cost; });
	for (size_t i = 0; i < Slots.size(); i++) Index[Lower(Slots[i]->Job.SubPath + Slots[i]->Job.Name)] = i;

	Active.store(true);
	ThreadCount = threads;
	for (unsigned t = 0; t < threads; t++) {
		HANDLE h = (HANDLE)_beginthreadex(NULL, StackBytes, WorkerMain, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);	// the compiler recurses deeply
		if (h) Threads.push_back(h);
	}
	Logger::Log("[ShaderCompile] %u shaders + %u effects queued on %u worker threads (%u logical processors, d3dcompiler_47)", (unsigned)Slots.size() - EffectSlots, EffectSlots, (unsigned)Threads.size(), cpus);
	if (Threads.empty()) { Active.store(false); Slots.clear(); Index.clear(); }
}

bool ShaderCompileQueue::Take(const ShaderJob& Job, ShaderWorkResult& Out) {
	if (!Active.load()) return false;
	auto it = Index.find(Lower(Job.SubPath + Job.Name));
	if (it == Index.end()) return false;
	Slot& slot = *Slots[it->second];
	if (slot.Signature != Job.Signature()) { Mismatched++; return false; }

	int expected = 0;
	if (slot.State.compare_exchange_strong(expected, 1)) { Execute(slot, true); MainRan++; }	// no worker got to it yet: do it here
	else if (slot.State.load() == 3) return false;
	if (slot.State.load() != 2) {
		std::unique_lock<std::mutex> g(Lock);
		while (slot.State.load() != 2) {
			if (!Done.wait_for(g, std::chrono::milliseconds(100), [&] { return slot.State.load() == 2; })) {
				g.unlock();
				CompileSplash::Pump();
				g.lock();
			}
		}
	}
	{
		std::lock_guard<std::mutex> g(Lock);
		Out = std::move(slot.Result);
		slot.State.store(3);
	}
	Taken++;
	return true;
}

void ShaderCompileQueue::Finish() {
	if (!Active.exchange(false)) return;
	Cancel.store(true);
	for (HANDLE h : Threads) { WaitForSingleObject(h, INFINITE); CloseHandle(h); }
	Threads.clear();
	unsigned unused = 0, notRun = 0;
	for (auto& s : Slots) { if (s->State.load() != 3) unused++; if (s->State.load() == 0) notRun++; }
	Logger::Log("[ShaderCompile] %u queued: %u used by the game (%u run by the main thread), %u signature mismatches, %u never asked for (%u of them never started); %.1f s since start",
		(unsigned)Slots.size(), Taken, MainRan, Mismatched, unused, notRun, (GetTickCount64() - StartTick) / 1000.0);
	Logger::Log("[ShaderCompile] %u compiled, %u warm (key matched, no preprocess); %u threads, lowest free address space %u MB, memory guard waited %u times",
		Compiled.load(), KeyHits.load(), ThreadCount, (unsigned)(MinFreeVirtual.load() >> 20), GuardWaits.load());
	Slots.clear();
	Index.clear();
}
