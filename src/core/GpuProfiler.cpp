#include "GpuProfiler.h"
#include "DxvkExt.h"
#include <algorithm>
#include <intrin.h>
#include "Occlusion/Occlusion.h"
#include <string>
#include <unordered_map>
#include <vector>
#include <windows.h>

namespace {
	constexpr int		kFrames = 4;		// results are read kFrames - 1 frames after they were issued
	constexpr size_t	kMaxScopes = 160;	// per frame
	constexpr size_t	kMaxWorldStamps = 2048;	// per frame
	constexpr double	kMaxFrameMs = 250.0;	// longer frames (loading, pauses) are left out of the frame averages

	struct Scope {
		const char*			name = nullptr;
		IDirect3DQuery9*	begin = nullptr;
		IDirect3DQuery9*	end = nullptr;
		int					depth = 0;
		LONGLONG			cpuStart = 0;
	};

	/*
	* GPU timeline of one frame:
	*   start   issued in EndFrame of the previous frame (after its last NVR pass)
	*   work    issued when the next frame's rendering begins (Main::Render hook), or the first scope if earlier
	*   stop    issued in EndFrame of this frame
	* work - start = HUD/menus, Present and the time the GPU waited for the CPU. stop - work = GPU busy on the frame.
	*/
	struct Item { const char* name = nullptr; IDirect3DQuery9* b = nullptr; IDirect3DQuery9* e = nullptr; };
	constexpr size_t kMaxItems = 64;

	struct Frame {
		IDirect3DQuery9*	disjoint = nullptr;
		IDirect3DQuery9*	freq = nullptr;
		IDirect3DQuery9*	start = nullptr;
		IDirect3DQuery9*	work = nullptr;
		IDirect3DQuery9*	stop = nullptr;
		std::vector<Scope>	scopes;		// grows to the most scopes seen in one frame, queries are reused
		size_t				used = 0;
		bool				open = false;
		bool				pending = false;	// issued, not read yet
		bool				workIssued = false;
		std::vector<IDirect3DQuery9*>	wc;		// world-breakdown timestamps (queries reused)
		std::vector<UINT8>				wcCat;	// category each timestamp starts; 255 = end marker
		size_t				wcUsed = 0;
		UInt32				wcBinds[9] = {};
		std::vector<Item>	items;
		size_t				itemsUsed = 0;
		size_t				wcBegin = (size_t)-1;	// index of the WorldBegin stamp (earlier stamps are pre-scene binds, category 16 + id)
		bool				wcStarted = false;
		UInt32				preBinds[256] = {};
		bool				wcDone = false;		// the first world scene of this frame was handled
	};

	struct Stat {
		double	totalMs = 0.0;	// GPU, summed over measured frames
		double	maxMs = 0.0;	// GPU, highest single frame
		UInt32	frames = 0;		// measured frames it ran in
		double	cpuMs = 0.0;	// CPU time spent issuing it, summed over all frames
	};

	Frame		gFrames[kFrames];
	int			gCurrent = 0;
	bool		gBroken = false;	// a query could not be created; everything is rebuilt next frame
	std::vector<int> gStack;		// open scopes of the current frame

	std::unordered_map<std::string, Stat> gStats;
	std::unordered_map<std::string, double> gCpuOnly;	// CPU ms summed over the interval (AddCpu)
	std::unordered_map<std::string, double> gCounts;	// counters summed over the interval (AddCount)
	double		gGpuFrameMs = 0.0;	// start -> stop
	double		gGpuBusyMs = 0.0;	// work -> stop
	UInt32		gGpuFrames = 0;
	double		gNvrMs = 0.0;		// GPU, top-level scopes
	double		gNvrCpuMs = 0.0;	// CPU, top-level scopes
	double		gRenderCpuMs = 0.0;	// CPU, Main::Render start -> last NVR pass
	UInt32		gRenderFrames = 0;
	UInt32		gResolvedFrames = 0;
	UInt32		gDroppedFrames = 0;
	UInt32		gCpuFrames = 0;
	std::vector<float>	gFrameDt;	// frame-to-frame intervals (ms) in this window, for p50/p99/1% low
	LONGLONG	gLastFrameEnd = 0;
	LONGLONG	gIntervalStart = 0;

	// Auto A/B benchmark (Main.Main.Profiler AutoBenchmark): flips PerformancePreset every window.
	bool		gBenchActive = false;
	bool		gBenchOrig = false;		// the user's own PerformancePreset value, put back when the benchmark stops
	bool		gBenchState = false;	// preset state of the current window
	LONGLONG	gBenchSettleUntil = 0;
	std::string	gRenderer = "d3d9";	// "d3d9" or "dxvk <version> (compute ext)", filled once by FillHw
	std::string	gHw;					// "gpu","resolution","renderer" CSV fields, filled once
	std::string	gBenchSpot;				// cell/worldspace when the window started

	// Profile CSV (Main.Main.Profiler Csv): one row per number of each report in NVGX.profile.csv, system info once per session.
	struct CsvLine { std::string section, name, note; double gpu, cpu, value; };	// -1 = empty field
	std::vector<CsvLine>	gCsvRows;			// rows of the report being built
	std::vector<std::pair<std::string, std::string>>	gSys;	// system info, filled once
	bool		gCsvSysDone = false;		// system block written this session
	UInt32		gReport = 0;				// reports written this session
	IDirect3DDevice9*	gDev = nullptr;		// for the free-VRAM row
	UInt32		gHitch[4] = {};				// frames over 33 / 50 / 100 / 250 ms in this window (all frames, loads included)
	double		gWorstAllMs = 0.0;			// worst frame interval in this window, loads included

	void CsvAdd(const char* Section, const char* Name, double Gpu, double Cpu, double Value = -1.0, const char* Note = "") {
		gCsvRows.push_back({ Section, Name, Note ? Note : "", Gpu, Cpu, Value });
	}
	const char*	gTag = "";
	constexpr double kSettleSeconds = 3.0;
	LONGLONG	gRenderStart = 0;
	double		gQpcToMs = 0.0;

	// World breakdown totals (GPU ms, summed over frames that had it)
	double		gWcMs[9] = {};
	double		gWcBinds[9] = {};
	double		gWcStamps = 0.0, gWcSwitches = 0.0;
	double		gWcBeforeMs = 0.0, gWcAfterMs = 0.0, gWcNvrBefore = 0.0, gWcNvrIn = 0.0, gWcNvrAfter = 0.0;
	std::unordered_map<std::string, double> gItemBefore, gItemIn;	// GPU ms summed over frames, per named item
	double		gPreMs[256] = {}, gPreBinds[256] = {};	// pre-scene binds by shader id (GPU ms net of NVR passes, binds)
	double		gPreGap = 0.0, gPreStamps = 0.0;
	std::vector<std::string> gPreNames;
	std::unordered_map<std::string, int> gPreIds;
	bool		gPreCapLogged = false;
	struct StackBucket { UInt32 count = 0; int n = 0; void* addr[12] = {}; std::unordered_map<std::string, UInt32> names; };
	std::unordered_map<UInt32, StackBucket> gPreStacks;	// pre-scene bind call stacks, keyed by hash of the game-module return addresses
	constexpr size_t kMaxPreStamps = 1024;
	double		gWcCpuBefore = 0.0;	// CPU ms, FrameStart -> WorldBegin
	UInt32		gWcCpuFrames = 0;
	UInt32		gWcFrames = 0;
	bool		gWcCapLogged = false;
	bool		gWcCapHit = false;
	UInt32		gDbg[6] = {};	// begin, bind, end, resolve with stamps, read failed, wcUsed of the last resolve
	bool		gWcActive = false;		// between WorldBegin and WorldEnd

	bool WcSetting() {
		return TheSettingManager && TheSettingManager->SettingsMain.Profiler.Enabled && TheSettingManager->SettingsMain.Profiler.WorldBreakdown;
	}

	bool Enabled() {
		return TheSettingManager && TheSettingManager->SettingsMain.Profiler.Enabled;
	}

	LONGLONG Now() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
	double QpcMs(LONGLONG aTicks) {
		if (gQpcToMs == 0.0) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); gQpcToMs = 1000.0 / double(f.QuadPart); }
		return double(aTicks) * gQpcToMs;
	}

	void SafeRelease(IDirect3DQuery9*& q) { if (q) { q->Release(); q = nullptr; } }

	bool Create(IDirect3DDevice9* Device, D3DQUERYTYPE Type, IDirect3DQuery9*& q) {
		if (q) return true;
		if (FAILED(Device->CreateQuery(Type, &q)) || !q) { q = nullptr; gBroken = true; return false; }
		return true;
	}

	// S_OK = read, S_FALSE = not ready yet, anything else = lost or broken.
	template <typename T> HRESULT Read(IDirect3DQuery9* q, T& v) {
		return q->GetData(&v, sizeof(T), 0);
	}

	void ResetStats() {
		gStats.clear();
		gCpuOnly.clear();
		gCounts.clear();
		gGpuFrameMs = gGpuBusyMs = gNvrMs = gNvrCpuMs = gRenderCpuMs = 0.0;
		gGpuFrames = gRenderFrames = gResolvedFrames = gDroppedFrames = gCpuFrames = 0;
		gFrameDt.clear();
		for (int i = 0; i < 4; i++) gHitch[i] = 0;
		gWorstAllMs = 0.0;
		gIntervalStart = Now();
		for (int i = 0; i < 9; i++) { gWcMs[i] = 0.0; gWcBinds[i] = 0.0; }
		gWcStamps = gWcSwitches = 0.0;
		gWcBeforeMs = gWcAfterMs = gWcNvrBefore = gWcNvrIn = gWcNvrAfter = 0.0;
		gWcFrames = 0;
		gWcCpuBefore = 0.0; gWcCpuFrames = 0;
		gItemBefore.clear(); gItemIn.clear();
		for (int i = 0; i < 256; i++) { gPreMs[i] = 0.0; gPreBinds[i] = 0.0; }
		gPreGap = gPreStamps = 0.0;
		gPreStacks.clear();
	}

	// Returns false if the device is lost or the queries broke.
	bool Resolve(Frame& f) {
		f.pending = false;
		BOOL disjoint = TRUE;
		UINT64 freq = 0, start = 0, stop = 0, work = 0;
		HRESULT hr = Read(f.disjoint, disjoint);
		if (hr == S_FALSE) { gDroppedFrames++; return true; }
		if (hr != S_OK) return false;
		if (Read(f.freq, freq) != S_OK || Read(f.start, start) != S_OK || Read(f.stop, stop) != S_OK || disjoint || !freq ||
			(f.workIssued && Read(f.work, work) != S_OK)) {
			gDroppedFrames++;
			return true;
		}
		const double toMs = 1000.0 / double(freq);

		std::unordered_map<std::string, double> frame;	// one frame's time per name
		double nvr = 0.0;
		for (size_t i = 0; i < f.used; i++) {
			Scope& s = f.scopes[i];
			UINT64 b = 0, e = 0;
			if (Read(s.begin, b) != S_OK || Read(s.end, e) != S_OK) { gDroppedFrames++; return true; }
			const double ms = e > b ? double(e - b) * toMs : 0.0;
			frame[s.name] += ms;
			if (s.depth == 0) nvr += ms;
			if (b && (!work || b < work)) work = b;	// a pass that ran before the Main::Render hook
		}

		gDbg[5] = (UInt32)f.wcUsed;
		if (f.wcBegin != (size_t)-1 && f.wcBegin + 1 < f.wcUsed) {
			gDbg[3]++;
			bool ok = true;
			std::vector<UINT64> ts(f.wcUsed);
			for (size_t i = 0; i < f.wcUsed; i++)
				if (Read(f.wc[i], ts[i]) != S_OK) { ok = false; gDbg[4]++; break; }
			if (ok) {
				// Segments: work -> WorldBegin stamp (before), scene, WorldEnd stamp -> stop (after). NVR top-level scopes are measured so they can be taken out.
				const UINT64 t0 = ts[f.wcBegin], t1 = ts[f.wcUsed - 1];
				UINT64 w = work;
				if (!w || w < start || w > stop) w = start;
				auto ov = [](UINT64 a, UINT64 b, UINT64 c, UINT64 d) -> UINT64 { const UINT64 lo = a > c ? a : c, hi = b < d ? b : d; return hi > lo ? hi - lo : 0; };
				std::vector<std::pair<UINT64, UINT64>> nv;	// NVR top-level scopes
				for (size_t i = 0; i < f.used; i++) {
					if (f.scopes[i].depth != 0) continue;
					UINT64 b = 0, e = 0;
					if (Read(f.scopes[i].begin, b) != S_OK || Read(f.scopes[i].end, e) != S_OK) continue;
					nv.emplace_back(b, e);
				}
				auto nvrIn = [&](UINT64 a, UINT64 b) { UINT64 s = 0; for (const auto& p : nv) s += ov(p.first, p.second, a, b); return s; };
				const UINT64 nb = nvrIn(w, t0), ni = nvrIn(t0, t1), na = nvrIn(t1, stop);

				double ms[9] = {};
				double preMs[256] = {};
				for (size_t i = 0; i + 1 < f.wcUsed; i++) {
					if (ts[i + 1] <= ts[i]) continue;
					const UINT8 c = f.wcCat[i];
					const UINT64 dur = ts[i + 1] - ts[i];
					if (c < 9) ms[c] += double(dur) * toMs;
					else if (c >= 16 && c < 250) {
						const UINT64 n = nvrIn(ts[i], ts[i + 1]);
						preMs[c - 16] += double(dur > n ? dur - n : 0) * toMs;
					}
				}
				if (ts[0] > w) { const UINT64 g = ts[0] - w, n = nvrIn(w, ts[0]); gPreGap += double(g > n ? g - n : 0) * toMs; }
				for (int i = 0; i < 256; i++) { gPreMs[i] += preMs[i]; gPreBinds[i] += f.preBinds[i]; }
				gPreStamps += double(f.wcBegin);

				for (size_t i = 0; i < f.itemsUsed; i++) {
					UINT64 b = 0, e = 0;
					if (Read(f.items[i].b, b) != S_OK || Read(f.items[i].e, e) != S_OK || e <= b) continue;
					(e <= t0 ? gItemBefore : gItemIn)[f.items[i].name] += double(e - b) * toMs;
				}
				if (t0 > w) gWcBeforeMs += double(t0 - w) * toMs;
				if (stop > t1) gWcAfterMs += double(stop - t1) * toMs;
				gWcNvrBefore += double(nb) * toMs; gWcNvrIn += double(ni) * toMs; gWcNvrAfter += double(na) * toMs;
				for (int i = 0; i < 9; i++) { gWcMs[i] += ms[i]; gWcBinds[i] += f.wcBinds[i]; }
				gWcStamps += double(f.wcUsed - f.wcBegin);
				gWcSwitches += double(f.wcUsed - f.wcBegin - 1);
				gWcFrames++;
			}
		}

		for (auto& it : frame) {
			Stat& st = gStats[it.first];
			st.totalMs += it.second;
			if (it.second > st.maxMs) st.maxMs = it.second;
			st.frames++;
		}
		gNvrMs += nvr;
		gResolvedFrames++;

		const double frameMs = stop > start ? double(stop - start) * toMs : 0.0;
		if (frameMs > 0.0 && frameMs < kMaxFrameMs) {
			if (!work || work < start || work > stop) work = start;	// no marker: count the whole frame as busy
			gGpuFrameMs += frameMs;
			gGpuBusyMs += double(stop - work) * toMs;
			gGpuFrames++;
		}
		return true;
	}

	void FillHw(IDirect3DDevice9* Device) {
		std::string gpu = "?", res = "?", rend = "native D3D9";
		IDirect3D9* d3d = nullptr;
		if (SUCCEEDED(Device->GetDirect3D(&d3d)) && d3d) {
			D3DADAPTER_IDENTIFIER9 id;
			if (SUCCEEDED(d3d->GetAdapterIdentifier(0, 0, &id))) gpu = id.Description;
			d3d->Release();
		}
		IDirect3DSurface9* bb = nullptr;
		if (SUCCEEDED(Device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) && bb) {
			D3DSURFACE_DESC d;
			if (SUCCEEDED(bb->GetDesc(&d))) res = std::to_string(d.Width) + "x" + std::to_string(d.Height);
			bb->Release();
		}
		char path[MAX_PATH] = {};
		if (HMODULE m = GetModuleHandleA("d3d9.dll")) {
			if (GetModuleFileNameA(m, path, MAX_PATH)) {
				std::string p = path;
				for (char& c : p) c = (char)tolower((unsigned char)c);
				if (p.find("\\windows\\") == std::string::npos) rend = "wrapper (DXVK?)";
			}
		}
		// renderer=d3d9|dxvk <version>: a d3d9.dll outside Windows\ is DXVK; its version is the "DXVK: <version>" line of FalloutNV_d3d9.log
		gRenderer = "d3d9";
		if (rend != "native D3D9") {
			std::string ver = "?";
			if (FILE* lf = fopen("FalloutNV_d3d9.log", "rb")) {
				char line[512];
				for (int i = 0; i < 40 && fgets(line, sizeof(line), lf); i++) {
					const char* v = strstr(line, "DXVK: ");
					if (v) { std::string t = v + 6; while (!t.empty() && (t.back() == '\n' || t.back() == '\r' || t.back() == ' ')) t.pop_back(); ver = t; break; }
				}
				fclose(lf);
			}
			gRenderer = "dxvk " + ver + (DxvkExt::Get() ? " (compute ext)" : " (no compute ext)");
			rend = gRenderer;
		}
		gHw = "\""+gpu+"\"" + "," + res + "," + "\""+rend+"\"";
	}

	void BenchSet(bool On) {
		TheSettingManager->SetSetting("Main.Main.Performance", "PerformancePreset", On);
		TheSettingManager->LoadSettings();
	}

	std::string Spot() {
		std::string s = "(none)";
		if (Player && Player->parentCell) {
			const char* cell = Player->parentCell->GetEditorName();
			const char* ws = nullptr;
			if (TESWorldSpace* w = Player->GetWorldSpace()) ws = w->GetEditorName();
			s = std::string(ws ? ws : "interior") + "/" + (cell ? cell : "?");
		}
		return s;
	}

	std::string CsvQ(const std::string& s) {	// quoted CSV field
		std::string o = "\"";
		for (char c : s) { if (c == '"') o += '"'; if (c != '\r' && c != '\n') o += c; }
		return o + "\"";
	}

	void FillSys(IDirect3DDevice9* Device) {
		char b[256];
		IDirect3D9* d3d = nullptr;
		if (SUCCEEDED(Device->GetDirect3D(&d3d)) && d3d) {
			D3DADAPTER_IDENTIFIER9 id;
			if (SUCCEEDED(d3d->GetAdapterIdentifier(0, 0, &id))) {
				gSys.push_back({ "gpu", id.Description });
				snprintf(b, sizeof(b), "%u.%u.%u.%u (vendor %04X device %04X)", HIWORD(id.DriverVersion.HighPart), LOWORD(id.DriverVersion.HighPart),
					HIWORD(id.DriverVersion.LowPart), LOWORD(id.DriverVersion.LowPart), id.VendorId, id.DeviceId);
				gSys.push_back({ "gpu_driver", b });
			}
			d3d->Release();
		}
		IDirect3DSwapChain9* sc = nullptr;
		if (SUCCEEDED(Device->GetSwapChain(0, &sc)) && sc) {
			D3DPRESENT_PARAMETERS pp = {};
			if (SUCCEEDED(sc->GetPresentParameters(&pp))) {
				snprintf(b, sizeof(b), "%ux%u, %s, refresh %u Hz, vsync %s, MSAA %u", pp.BackBufferWidth, pp.BackBufferHeight, pp.Windowed ? "windowed" : "fullscreen",
					pp.FullScreen_RefreshRateInHz, pp.PresentationInterval == D3DPRESENT_INTERVAL_IMMEDIATE ? "off" : "on", (UInt32)pp.MultiSampleType);
				gSys.push_back({ "display", b });
			}
			sc->Release();
		}
		char path[MAX_PATH] = {};
		if (HMODULE m = GetModuleHandleA("d3d9.dll")) GetModuleFileNameA(m, path, MAX_PATH);
		gSys.push_back({ "d3d9_dll", path });
		{ std::string p = path; for (char& ch : p) ch = (char)tolower((unsigned char)ch);
		  if (!p.empty() && p.find("\\windows\\") == std::string::npos) gSys.push_back({ "note", "d3d9.dll is a wrapper (DXVK or similar): gpu_driver is the wrapper's fake version, not the real driver" }); }
		snprintf(b, sizeof(b), "%u", Device->GetAvailableTextureMem() / (1024 * 1024));
		gSys.push_back({ "vram_free_at_start_mb", b });
		int r[4] = {}; char brand[49] = {};
		__cpuid(r, 0x80000000);
		if ((unsigned)r[0] >= 0x80000004) { for (int i = 0; i < 3; i++) { __cpuid(r, 0x80000002 + i); memcpy(brand + i * 16, r, 16); } }
		std::string cpu = brand; while (!cpu.empty() && cpu.front() == ' ') cpu.erase(cpu.begin()); while (!cpu.empty() && cpu.back() == ' ') cpu.pop_back();
		gSys.push_back({ "cpu", cpu.empty() ? "?" : cpu });
		SYSTEM_INFO si; GetNativeSystemInfo(&si);
		snprintf(b, sizeof(b), "%u", si.dwNumberOfProcessors);
		gSys.push_back({ "cpu_threads", b });
		MEMORYSTATUSEX ms = { sizeof(ms) };
		if (GlobalMemoryStatusEx(&ms)) {
			snprintf(b, sizeof(b), "%.1f GB total, %.1f GB free", ms.ullTotalPhys / 1073741824.0, ms.ullAvailPhys / 1073741824.0);
			gSys.push_back({ "ram", b });
			snprintf(b, sizeof(b), "%.0f MB (about 4096 = 4GB patch active, about 2048 = not)", ms.ullTotalVirtual / 1048576.0);
			gSys.push_back({ "game_address_space", b });
		}
		typedef LONG(WINAPI* RtlGetVersionFn)(OSVERSIONINFOW*);
		if (HMODULE nt = GetModuleHandleA("ntdll.dll")) {
			if (auto fn = (RtlGetVersionFn)GetProcAddress(nt, "RtlGetVersion")) {
				OSVERSIONINFOW v = { sizeof(v) };
				if (fn(&v) == 0) { snprintf(b, sizeof(b), "Windows %u.%u build %u", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber); gSys.push_back({ "os", b }); }
			}
		}
		gSys.push_back({ "nvgx_build", "NVGX " __DATE__ " " __TIME__
#ifdef NVGX_PROFILE_BUILD
			" (profiling build)"
#endif
		});
		gSys.push_back({ "performance_preset", TheSettingManager && TheSettingManager->GetSettingI("Main.Main.Performance", "PerformancePreset") ? "on" : "off" });
	}

	// Appends the rows collected by the report (plus the system block on the first report of the session) to NVGX.profile.csv.
	void CsvWrite() {
		FILE* f = fopen("NVGX.profile.csv", "ab");
		if (!f) { gCsvRows.clear(); return; }
		fseek(f, 0, SEEK_END);
		if (ftell(f) == 0) fputs("time,report,spot,section,name,gpu_ms,cpu_ms,value,note\r\n", f);
		SYSTEMTIME t; GetLocalTime(&t);
		char ts[32]; snprintf(ts, sizeof(ts), "%04d-%02d-%02d %02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
		const std::string spot = CsvQ(Spot());
		if (!gCsvSysDone) {
			gCsvSysDone = true;
			for (const auto& s : gSys) fprintf(f, "%s,0,%s,system,%s,,,,%s\r\n", ts, spot.c_str(), s.first.c_str(), CsvQ(s.second).c_str());
		}
		gReport++;
		for (const auto& r : gCsvRows) {
			char g[32] = "", c[32] = "", v[32] = "";
			if (r.gpu >= 0.0) snprintf(g, sizeof(g), "%.3f", r.gpu);
			if (r.cpu >= 0.0) snprintf(c, sizeof(c), "%.3f", r.cpu);
			if (r.value >= 0.0) snprintf(v, sizeof(v), "%.3f", r.value);
			fprintf(f, "%s,%u,%s,%s,%s,%s,%s,%s,%s\r\n", ts, gReport, spot.c_str(), r.section.c_str(), CsvQ(r.name).c_str(), g, c, v, CsvQ(r.note).c_str());
		}
		fclose(f);
		gCsvRows.clear();
	}

	void LogStats(double aSeconds, bool aCsv = false) {
		if (!gResolvedFrames) return;
		const double frames = double(gResolvedFrames);
		const double cpuFrames = gCpuFrames ? double(gCpuFrames) : 1.0;
		const double gpuFrame = gGpuFrames ? gGpuFrameMs / gGpuFrames : 0.0;
		const double gpuBusy = gGpuFrames ? gGpuBusyMs / gGpuFrames : 0.0;
		const double gpuIdle = gpuFrame > gpuBusy ? gpuFrame - gpuBusy : 0.0;
		const double idleShare = gpuFrame > 0.0 ? gpuIdle / gpuFrame : 0.0;
		const double nvr = gNvrMs / frames;
		const double nvrCpu = gNvrCpuMs / cpuFrames;
		const double renderCpu = gRenderFrames ? gRenderCpuMs / gRenderFrames : 0.0;
		const double fps = aSeconds > 0.0 ? gCpuFrames / aSeconds : 0.0;

		Logger::Log("[GPU]%s %.1f s, %.1f FPS (%.2f ms per frame). %u frames measured, %u skipped.",
			gTag, aSeconds, fps, fps > 0.0 ? 1000.0 / fps : 0.0, gResolvedFrames, gDroppedFrames);
		gCsvRows.clear();
		{	// renderer, and which version of each compute effect ran in this window (cs = compute, ps = D3D9 pixel passes)
			const std::string paths = DxvkExt::PathSummary();
			Logger::Log("[GPU]   renderer=%s", gRenderer.c_str());
			Logger::Log("[GPU]   paths: %s", paths.empty() ? "none reported (no compute effect drawing, or native D3D9)" : paths.c_str());
			CsvAdd("summary", "renderer", -1, -1, -1, gRenderer.c_str());
			CsvAdd("summary", "paths", -1, -1, -1, paths.c_str());
		}
		CsvAdd("summary", "fps", -1, -1, fps);
		CsvAdd("summary", "frame_ms_avg", -1, fps > 0.0 ? 1000.0 / fps : 0.0);
		CsvAdd("summary", "seconds", -1, -1, aSeconds);
		CsvAdd("hitch", "frames_over_33ms", -1, -1, gHitch[0], "under 30 FPS for that frame; loading screens included");
		CsvAdd("hitch", "frames_over_50ms", -1, -1, gHitch[1]);
		CsvAdd("hitch", "frames_over_100ms", -1, -1, gHitch[2], "visible stutter");
		CsvAdd("hitch", "frames_over_250ms", -1, -1, gHitch[3], "freezes or loading; left out of the averages");
		CsvAdd("hitch", "worst_frame_ms_incl_loads", -1, gWorstAllMs);
		if (gFrameDt.size() >= 20) {
			std::vector<float> d = gFrameDt;
			std::sort(d.begin(), d.end());
			const size_t n = d.size(), k = (n / 100) > 0 ? (n / 100) : 1;
			double tail = 0.0;
			for (size_t i = n - k; i < n; i++) tail += d[i];
			Logger::Log("[GPU]   Frame times: p50 %.2f ms, p99 %.2f ms, worst %.2f ms; 1%% low %.1f FPS (mean of the slowest %u frames of %u).",
				d[n / 2], d[(size_t)(n * 0.99) < n ? (size_t)(n * 0.99) : n - 1], d[n - 1], tail > 0.0 ? 1000.0 * k / tail : 0.0, (unsigned)k, (unsigned)n);
			CsvAdd("summary", "frame_ms_p50", -1, d[n / 2]);
			CsvAdd("summary", "frame_ms_p99", -1, d[(size_t)(n * 0.99) < n ? (size_t)(n * 0.99) : n - 1]);
			CsvAdd("summary", "frame_ms_worst", -1, d[n - 1], -1, "frames under 250 ms only");
			CsvAdd("summary", "fps_1pct_low", -1, -1, tail > 0.0 ? 1000.0 * k / tail : 0.0);
		}
		// The world render (everything but NVR's passes) is CPU-bound when the GPU finishes it no later than the CPU
		// finishes sending it: the GPU is drawing as fast as the draw calls arrive. NVR's passes run after it, on the
		// GPU only, overlapping the CPU's game logic. Idle GPU time left at the end of the frame is the GPU headroom.
		const double worldGpu = gpuBusy > nvr ? gpuBusy - nvr : 0.0;
		const double worldCpu = renderCpu > nvrCpu ? renderCpu - nvrCpu : 0.0;
		const bool worldCpuBound = worldGpu <= worldCpu * 1.05 + 0.3;
		Logger::Log("[GPU]   World render: GPU %.2f ms, CPU draw calls %.2f ms -> %s.", worldGpu, worldCpu,
			worldCpuBound ? "CPU-bound (the GPU keeps pace with the draw calls)" : "GPU-bound (the GPU finishes after the CPU)");
		Logger::Log("[GPU]   NVR passes: GPU %.2f ms, CPU %.2f ms. CPU game logic, HUD and Present: %.2f ms.",
			nvr, nvrCpu, fps > 0.0 && 1000.0 / fps > renderCpu ? 1000.0 / fps - renderCpu : 0.0);
		Logger::Log("[GPU]   GPU frame %.2f ms: busy %.2f ms, idle %.2f ms (%.0f%%, includes HUD and Present).",
			gpuFrame, gpuBusy, gpuIdle, idleShare * 100.0);
		const char* verdict;
		if (idleShare < 0.05)
			verdict = "GPU-bound. The GPU has no spare time, so cutting GPU cost (NVR passes first) raises FPS";
		else if (worldCpuBound)
			verdict = "CPU-bound. The CPU sets the frame time (world draw calls + game logic); GPU savings won't raise FPS until the headroom is gone";
		else
			verdict = "Mixed. The world render waits on the GPU, but the GPU still idles at the end of the frame";
		Logger::Log("[GPU]   Verdict: %s. GPU headroom %.2f ms per frame.", verdict, gpuIdle);
		CsvAdd("summary", "verdict", -1, -1, gpuIdle, idleShare < 0.05 ? "GPU-bound" : worldCpuBound ? "CPU-bound" : "Mixed");
		CsvAdd("summary", "world_render", worldGpu, worldCpu, -1, worldCpuBound ? "CPU-bound (draw calls)" : "GPU-bound");
		CsvAdd("summary", "nvgx_passes", nvr, nvrCpu);
		CsvAdd("summary", "game_logic_hud_present", -1, fps > 0.0 && 1000.0 / fps > renderCpu ? 1000.0 / fps - renderCpu : 0.0);
		CsvAdd("summary", "gpu_frame", gpuBusy, -1, gpuIdle, "gpu_ms = busy, value = idle ms");
		{
			MEMORYSTATUSEX ms = { sizeof(ms) };
			if (GlobalMemoryStatusEx(&ms)) {
				CsvAdd("memory", "game_address_space_used_mb", -1, -1, (ms.ullTotalVirtual - ms.ullAvailVirtual) / 1048576.0, "near the total = out-of-memory risk");
				CsvAdd("memory", "system_ram_free_mb", -1, -1, ms.ullAvailPhys / 1048576.0);
			}
			if (gDev) CsvAdd("memory", "vram_free_mb", -1, -1, gDev->GetAvailableTextureMem() / 1048576.0, "driver estimate; capped near 4 GB or less for this 32-bit game, so only falls matter");
		}

		if (WcSetting() && !gWcFrames) Logger::Log("[GPU] World breakdown debug: begin %u, bind %u, end %u, resolved %u, read failed %u, last stamps %u", gDbg[0], gDbg[1], gDbg[2], gDbg[3], gDbg[4], gDbg[5]);
		if (gWcFrames) {
			static const char* kNames[9] = { "Terrain", "Objects (PBR)", "Parallax (POM)", "Skin", "Grass", "Water", "Sky", "Lamp passes", "Untagged binds + scene setup" };
			const double wf = double(gWcFrames);
			const double pct = worldGpu > 0.0 ? 100.0 / worldGpu : 0.0;
			// "World render" above = work -> stop (first world scene start to the last NVR pass) minus the NVR passes (shadow maps included).
			// So shadow maps are NOT in that number; they are taken out of each segment below.
			double tagged = 0.0;
			Logger::Log("[GPU]   World render by category (GPU ms/frame, %% of world, binds/frame; %u frames):", gWcFrames);
			for (int i = 0; i < GpuProfiler::WC_Other; i++) {
				const double v = gWcMs[i] / wf;
				tagged += v;
				Logger::Log("[GPU]     %-30s %7.2f %5.0f%%  %7.0f", kNames[i], v, v * pct, gWcBinds[i] / wf);
				CsvAdd("world", kNames[i], v, -1, gWcBinds[i] / wf, "value = binds per frame");
			}
			double untagged = gWcMs[GpuProfiler::WC_Other] / wf - gWcNvrIn / wf;
			if (untagged < 0.0) untagged = 0.0;
			const double before = (gWcBeforeMs - gWcNvrBefore) / wf, after = (gWcAfterMs - gWcNvrAfter) / wf;
			Logger::Log("[GPU]     %-30s %7.2f %5.0f%%  %7.0f", kNames[GpuProfiler::WC_Other], untagged, untagged * pct, gWcBinds[GpuProfiler::WC_Other] / wf);
			Logger::Log("[GPU]     %-30s %7.2f %5.0f%%  (frame work start -> first world scene; raw %.2f ms minus NVR passes %.2f ms, e.g. shadow maps, which are listed in the pass table below)",
				"Before world scene", before, before * pct, gWcBeforeMs / wf, gWcNvrBefore / wf);
			if (gWcCpuFrames) {
				const double cpuB = gWcCpuBefore / gWcCpuFrames;
				const double rawB = gWcBeforeMs / wf;
				Logger::Log("[GPU]     Before: CPU %.2f ms (frame work start -> first world scene) vs GPU window %.2f ms raw (incl. NVR passes). %s", cpuB, rawB,
					rawB > cpuB ? "GPU window longer than the CPU span that issued it: the GPU is behind the CPU, real work (not starving)." : "GPU window not longer than the CPU span: possibly waiting for the CPU.");
			}
			{
				double itemSum = 0.0;
				for (const auto& it : gItemBefore) { itemSum += it.second / wf; Logger::Log("[GPU]       Before, item: %-24s %7.2f ms", it.first.c_str(), it.second / wf); }
				Logger::Log("[GPU]       Before: other (incl. any idle) %7.2f ms (Before %.2f minus the items above)", before > itemSum ? before - itemSum : 0.0, before);
				// Pre-scene binds by shader (net of NVR passes). Time between binds with no SetShaders call is charged to the last shader bound.
				std::vector<std::pair<double, int>> top;
				double preSum = 0.0;
				for (int i = 0; i < 256; i++) if (gPreMs[i] > 0.0 || gPreBinds[i] > 0.0) { top.emplace_back(gPreMs[i] / wf, i); preSum += gPreMs[i] / wf; }
				std::sort(top.begin(), top.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
				Logger::Log("[GPU]       Before, binds by pixel shader (top 8; ms/frame, binds/frame; NVR passes taken out; %.0f pre-scene timestamps/frame):", gPreStamps / wf);
				double shown = 0.0;
				for (size_t i = 0; i < top.size() && i < 8; i++) {
					shown += top[i].first;
					const int id = top[i].second;
					Logger::Log("[GPU]         %-28s %7.2f ms %7.0f binds", id < (int)gPreNames.size() ? gPreNames[id].c_str() : "?", top[i].first, gPreBinds[id] / wf);
				}
				Logger::Log("[GPU]         %-28s %7.2f ms", "other shaders", preSum - shown);
				{
					std::vector<const std::pair<const UInt32, StackBucket>*> sv;
					for (const auto& kv : gPreStacks) sv.push_back(&kv);
					std::sort(sv.begin(), sv.end(), [](auto a, auto b) { return a->second.count > b->second.count; });
					for (size_t i = 0; i < sv.size() && i < 4; i++) {
						const StackBucket& b = sv[i]->second;
						std::string nm;
						std::vector<std::pair<UInt32, std::string>> nv;
						for (const auto& n : b.names) nv.emplace_back(n.second, n.first);
						std::sort(nv.rbegin(), nv.rend());
						for (size_t k = 0; k < nv.size() && k < 5; k++) nm += (k ? ", " : "") + nv[k].second + " x" + std::to_string(nv[k].first);
						std::string ad;
						char t[16];
						for (int k = 0; k < b.n; k++) { sprintf(t, "%s%08X", k ? " " : "", (UInt32)(UINT_PTR)b.addr[k]); ad += t; }
						Logger::Log("[GPU]       Before, stack #%u: %.1f binds/frame; shaders: %s; game return addrs: %s", (UInt32)i + 1, b.count / wf, nm.c_str(), ad.c_str());
					}
				}
				Logger::Log("[GPU]         %-28s %7.2f ms (before the first pre-scene bind: clears, resolves, non-BSShader draws)", "no bind seen", gPreGap / wf);
				for (const auto& it : gItemIn) Logger::Log("[GPU]       Inside the scene, item: %-18s %7.2f ms (already counted in the categories above)", it.first.c_str(), it.second / wf);
			}
			Logger::Log("[GPU]     %-30s %7.2f %5.0f%%  (end of the first world scene -> last NVR pass; raw %.2f ms minus NVR passes %.2f ms; holds the rest of the game's render, first-person, depth resolves)",
				"After world scene", after, after * pct, gWcAfterMs / wf, gWcNvrAfter / wf);
			Logger::Log("[GPU]     NVR passes inside the scene window: %.2f ms (taken out of the untagged line).", gWcNvrIn / wf);
			CsvAdd("world", kNames[GpuProfiler::WC_Other], untagged, -1, gWcBinds[GpuProfiler::WC_Other] / wf, "value = binds per frame");
			CsvAdd("world", "Before world scene", before, -1, -1, "shadow maps not included (see pass rows)");
			CsvAdd("world", "After world scene", after, -1, -1, "first person, depth resolves, rest of the game render");
			const double sum = tagged + untagged + before + after;
			Logger::Log("[GPU]     Sum %.2f ms of World render %.2f ms (%.0f%%). Category switches per frame: %.0f (timestamps issued: %.0f)%s",
				sum, worldGpu, sum * pct, gWcSwitches / wf, gWcStamps / wf, gWcCapHit ? " [stamp cap hit]" : "");
		}

		std::vector<std::pair<std::string, Stat>> rows(gStats.begin(), gStats.end());
		std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second.totalMs + a.second.cpuMs > b.second.totalMs + b.second.cpuMs; });
		Logger::Log("[GPU]   %-28s %9s %9s %7s %9s %8s", "Pass", "GPU ms", "GPU max", "% busy", "CPU ms", "% frames");
		for (const auto& r : rows) {
			const double avg = r.second.totalMs / frames;	// per measured frame, so passes that run rarely rank lower
			Logger::Log("[GPU]   %-28s %9.3f %9.3f %6.1f%% %9.3f %7.0f%%", r.first.c_str(), avg, r.second.maxMs,
				gpuBusy > 0.0 ? avg * 100.0 / gpuBusy : 0.0, r.second.cpuMs / cpuFrames, r.second.frames * 100.0 / frames);
			char note[48]; snprintf(note, sizeof(note), "value = %% of frames; GPU max %.3f ms", r.second.maxMs);
			CsvAdd("pass", r.first.c_str(), avg, r.second.cpuMs / cpuFrames, r.second.frames * 100.0 / frames, note);
		}
		if (!gCpuOnly.empty() || !gCounts.empty()) {
			std::vector<std::pair<std::string, double>> cpu(gCpuOnly.begin(), gCpuOnly.end());
			std::sort(cpu.begin(), cpu.end());
			Logger::Log("[GPU]   CPU-only timings (avg per frame, all frames):");
			for (const auto& r : cpu) { Logger::Log("[GPU]   %-28s %9.3f ms", r.first.c_str(), r.second / cpuFrames); CsvAdd("cpu", r.first.c_str(), -1, r.second / cpuFrames); }
			std::vector<std::pair<std::string, double>> cnt(gCounts.begin(), gCounts.end());
			std::sort(cnt.begin(), cnt.end());
			Logger::Log("[GPU]   Counts (avg per frame, all frames):");
			for (const auto& r : cnt) { Logger::Log("[GPU]   %-28s %9.1f", r.first.c_str(), r.second / cpuFrames); CsvAdd("count", r.first.c_str(), -1, -1, r.second / cpuFrames, "per frame"); }
		}

		if (aCsv) {
			const std::string spotEnd = Spot();
			std::string passes;
			char buf[160];
			for (const auto& r : rows) {
				const double g = r.second.totalMs / frames, c = r.second.cpuMs / cpuFrames;
				if (g < 0.05 && c < 0.05) continue;
				snprintf(buf, sizeof(buf), "%s%s=%.3f/%.3f", passes.empty() ? "" : ";", r.first.c_str(), g, c);
				passes += buf;
			}
			for (const auto& r : gCpuOnly) {
				snprintf(buf, sizeof(buf), "%scpu:%s=%.3f", passes.empty() ? "" : ";", r.first.c_str(), r.second / cpuFrames);
				passes += buf;
			}
			if (FILE* f = fopen("NVGX.benchmark.csv", "ab")) {
				fseek(f, 0, SEEK_END);
				if (ftell(f) == 0)
					fputs("time,gpu,resolution,renderer,spot_start,spot_end,preset,seconds,fps,frame_ms,world_gpu_ms,world_cpu_ms,nvr_gpu_ms,nvr_cpu_ms,gpu_busy_ms,gpu_idle_ms,passes_gpu_cpu_ms\r\n", f);
				SYSTEMTIME t; GetLocalTime(&t);
				fprintf(f, "%02d:%02d:%02d,%s,\"%s\",\"%s\",%s,%.1f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,\"%s\"\r\n",
					t.wHour, t.wMinute, t.wSecond, gHw.c_str(), gBenchSpot.c_str(), spotEnd.c_str(), gBenchState ? "ON" : "OFF",
					aSeconds, fps, fps > 0.0 ? 1000.0 / fps : 0.0, worldGpu, worldCpu, nvr, nvrCpu, gpuBusy, gpuIdle, passes.c_str());
				fclose(f);
			}
		}
		if (TheSettingManager && TheSettingManager->SettingsMain.Profiler.Csv) CsvWrite();
		else gCsvRows.clear();
	}
}

namespace GpuProfiler {

	bool WorldOn = false;
	bool PreOn = false;

	int PreId(const char* Name) {
		if (!Name) return -1;
		auto it = gPreIds.find(Name);
		if (it != gPreIds.end()) return it->second;
		if (gPreNames.size() >= 234) return -1;
		const int id = (int)gPreNames.size();
		gPreNames.push_back(Name);
		gPreIds[Name] = id;
		return id;
	}

	void PreStack(const char* Name) {
		if (!gStack.empty()) return;	// inside an NVR pass scope
		void* fr[16];
		const USHORT got = CaptureStackBackTrace(1, 16, fr, NULL);
		void* game[12];
		int n = 0;
		UInt32 hash = 2166136261u;
		for (USHORT i = 0; i < got && n < 12; i++) {
			const UINT_PTR a = (UINT_PTR)fr[i];
			if (a < 0x00400000 || a >= 0x01400000) continue;	// FalloutNV.exe image only, skips our DLL and system frames
			game[n++] = fr[i];
			hash = (hash ^ (UInt32)a) * 16777619u;
		}
		StackBucket& b = gPreStacks[hash];
		if (!b.count) { b.n = n; memcpy(b.addr, game, sizeof(void*) * n); }
		b.count++;
		if (Name && (b.names.size() < 16 || b.names.count(Name))) b.names[Name]++;
	}

	void PreBind(IDirect3DDevice9* Device, int Id) {
		Frame& f = gFrames[gCurrent];
		if (!f.open || Id < 0 || Id >= 234) return;
		f.preBinds[Id]++;
		const UINT8 cat = (UINT8)(16 + Id);
		if (f.wcUsed && f.wcCat[f.wcUsed - 1] == cat) return;
		if (f.wcUsed >= kMaxPreStamps) {
			gWcCapHit = true;
			if (!gPreCapLogged) { gPreCapLogged = true; Logger::Log("[GPU] World breakdown: %u pre-scene timestamps in one frame, the rest of the pre-scene counts as untagged.", (UInt32)kMaxPreStamps); }
			return;
		}
		if (f.wcUsed == f.wc.size()) { f.wc.push_back(nullptr); f.wcCat.push_back(0); }
		if (!Create(Device, D3DQUERYTYPE_TIMESTAMP, f.wc[f.wcUsed])) return;
		f.wc[f.wcUsed]->Issue(D3DISSUE_END);
		f.wcCat[f.wcUsed] = cat;
		f.wcUsed++;
	}

	bool Active() { return Enabled(); }

	void WorldBegin(IDirect3DDevice9* Device, bool IsFirstPerson) {
		WorldOn = false;
		if (!Device || gBroken || !WcSetting()) return;	// (IsFirstPerson is really abRenderHands, true for the normal world render)
		Frame& f = gFrames[gCurrent];
		if (!f.open || f.wcDone) return;	// only the first world scene of a frame
		f.wcDone = true;
		PreOn = false;
		if (!f.wcStarted) { f.wcUsed = 0; for (UInt32& b : f.wcBinds) b = 0; for (UInt32& b : f.preBinds) b = 0; }
		f.wcBegin = f.wcUsed;
		WorldOn = true;
		gDbg[0]++;
		if (gRenderStart) { gWcCpuBefore += QpcMs(Now() - gRenderStart); gWcCpuFrames++; }
		WorldBind(Device, WC_Other);	// stamp before the first bind: scene setup counts as untagged
		f.wcBinds[WC_Other]--;
	}

	void WorldBind(IDirect3DDevice9* Device, int Category) {
		Frame& f = gFrames[gCurrent];
		if (!f.open || Category < 0 || Category >= WC_Count) return;
		gDbg[1]++;
		f.wcBinds[Category]++;
		if (f.wcUsed && f.wcCat[f.wcUsed - 1] == Category) return;	// same category: no timestamp
		if (f.wcUsed >= kMaxWorldStamps - 1) {	// keep one slot for the end marker
			gWcCapHit = true;
			if (!gWcCapLogged) { gWcCapLogged = true; Logger::Log("[GPU] World breakdown: %u timestamps in one frame, the rest of the frame counts as untagged.", (UInt32)kMaxWorldStamps); }
			return;
		}
		if (f.wcUsed == f.wc.size()) { f.wc.push_back(nullptr); f.wcCat.push_back(0); }
		if (!Create(Device, D3DQUERYTYPE_TIMESTAMP, f.wc[f.wcUsed])) return;
		f.wc[f.wcUsed]->Issue(D3DISSUE_END);
		f.wcCat[f.wcUsed] = (UINT8)Category;
		f.wcUsed++;
	}

	int ItemBegin(IDirect3DDevice9* Device, const char* Name) {
		if (!Device || !Name || gBroken || !WcSetting()) return -1;
		Frame& f = gFrames[gCurrent];
		if (!f.open || f.itemsUsed >= kMaxItems) return -1;
		if (f.itemsUsed == f.items.size()) f.items.emplace_back();
		Item& it = f.items[f.itemsUsed];
		if (!Create(Device, D3DQUERYTYPE_TIMESTAMP, it.b) || !Create(Device, D3DQUERYTYPE_TIMESTAMP, it.e)) return -1;
		it.name = Name;
		it.b->Issue(D3DISSUE_END);
		return (int)f.itemsUsed++;
	}

	void ItemEnd(IDirect3DDevice9* Device, int Index) {
		Frame& f = gFrames[gCurrent];
		if (Index < 0 || (size_t)Index >= f.itemsUsed) return;
		f.items[Index].e->Issue(D3DISSUE_END);
	}

	void WorldEnd(IDirect3DDevice9* Device) {
		if (!WorldOn) return;
		WorldOn = false;
		gDbg[2]++;
		Frame& f = gFrames[gCurrent];
		if (!f.open || !f.wcUsed) return;
		if (f.wcUsed == f.wc.size()) { f.wc.push_back(nullptr); f.wcCat.push_back(0); }
		if (!Create(Device, D3DQUERYTYPE_TIMESTAMP, f.wc[f.wcUsed])) return;
		f.wc[f.wcUsed]->Issue(D3DISSUE_END);
		f.wcCat[f.wcUsed] = 255;
		f.wcUsed++;
	}

	LONGLONG Tick() { return Enabled() ? Now() : 0; }

	void AddCpu(const char* Name, LONGLONG StartTick) {
		if (!StartTick || !Name || !Enabled()) return;
		gCpuOnly[Name] += QpcMs(Now() - StartTick);
	}

	void AddCount(const char* Name, UInt32 Count) {
		if (!Name || !Enabled()) return;
		gCounts[Name] += Count;
	}

	void Release() {
		gDev = nullptr;
		for (Frame& f : gFrames) {
			SafeRelease(f.disjoint); SafeRelease(f.freq); SafeRelease(f.start); SafeRelease(f.work); SafeRelease(f.stop);
			for (IDirect3DQuery9*& q : f.wc) SafeRelease(q);
			for (Item& it : f.items) { SafeRelease(it.b); SafeRelease(it.e); }
			f.items.clear(); f.itemsUsed = 0;
			f.wc.clear(); f.wcCat.clear(); f.wcUsed = 0; f.wcDone = false; f.wcBegin = (size_t)-1; f.wcStarted = false;
			for (Scope& s : f.scopes) { SafeRelease(s.begin); SafeRelease(s.end); }
			f.scopes.clear();
			f.used = 0; f.open = false; f.pending = false; f.workIssued = false;
		}
		gStack.clear();
		gRenderStart = 0;
		gBroken = false;
		WorldOn = false; PreOn = false; gWcActive = false;
	}

	static int sOccItem = -1;
	static void OccBegin(void* Device, const char* Name) { sOccItem = ItemBegin((IDirect3DDevice9*)Device, Name); }
	static void OccEnd(void* Device) { ItemEnd((IDirect3DDevice9*)Device, sOccItem); sOccItem = -1; }
	static void OccCount(const char* Name, unsigned Count) { AddCount(Name, Count); }
	static void OccCpu(const char* Name, long long StartTick) { AddCpu(Name, StartTick); }

	void FrameStart(IDirect3DDevice9* Device) {
		if (!GpuItemBegin) { GpuItemBegin = &OccBegin; GpuItemEnd = &OccEnd; }
		// Only while the profiler runs: the occlusion hooks time themselves when these are set.
		ProfCount = Enabled() ? &OccCount : nullptr;
		ProfCpu = Enabled() ? &OccCpu : nullptr;
		if (!Device || gBroken || !Enabled()) return;
		Frame& f = gFrames[gCurrent];
		if (!f.open || f.workIssued) return;	// only the first world render of a frame counts
		if (!Create(Device, D3DQUERYTYPE_TIMESTAMP, f.work)) return;
		f.work->Issue(D3DISSUE_END);
		f.workIssued = true;
		gRenderStart = Now();
		if (WcSetting()) {
			f.wcUsed = 0; f.wcBegin = (size_t)-1; f.wcStarted = true;
			for (UInt32& b : f.wcBinds) b = 0;
			for (UInt32& b : f.preBinds) b = 0;
			PreOn = true;
		}
	}

	int Begin(IDirect3DDevice9* Device, const char* Name) {
		if (!Device || !Name || gBroken || !Enabled()) return -1;
		Frame& f = gFrames[gCurrent];
		if (!f.open || f.used >= kMaxScopes) return -1;
		for (int i : gStack)
			if (!strcmp(f.scopes[i].name, Name)) return -1;	// same pass already being timed (dedicated path -> base Render)

		if (f.used == f.scopes.size()) f.scopes.emplace_back();
		Scope& s = f.scopes[f.used];
		if (!Create(Device, D3DQUERYTYPE_TIMESTAMP, s.begin) || !Create(Device, D3DQUERYTYPE_TIMESTAMP, s.end)) return -1;
		s.name = Name;
		s.depth = (int)gStack.size();
		s.begin->Issue(D3DISSUE_END);
		s.cpuStart = Now();
		gStack.push_back((int)f.used);
		return (int)f.used++;
	}

	void End(IDirect3DDevice9* Device, int Index) {
		Frame& f = gFrames[gCurrent];
		if (Index < 0 || (size_t)Index >= f.used) return;
		auto it = std::find(gStack.begin(), gStack.end(), Index);
		if (it == gStack.end()) return;	// frame changed under it
		gStack.erase(it);
		Scope& s = f.scopes[Index];
		s.end->Issue(D3DISSUE_END);
		const double cpu = QpcMs(Now() - s.cpuStart);
		gStats[s.name].cpuMs += cpu;
		if (s.depth == 0) gNvrCpuMs += cpu;
	}

	void EndFrame(IDirect3DDevice9* Device) {
		if (!Device) return;
		PreOn = false;
		if (!Enabled()) {
			if (gFrames[0].disjoint || gFrames[1].disjoint) { Release(); ResetStats(); }
			return;
		}
		if (gBroken) Release();	// a query failed (device lost or reset): rebuild from scratch
		if (!gIntervalStart) ResetStats();

		Frame& cur = gFrames[gCurrent];
		if (cur.open) {
			// Close scopes left open (an early return between Begin and End).
			for (int i : gStack) cur.scopes[i].end->Issue(D3DISSUE_END);
			gStack.clear();
			cur.stop->Issue(D3DISSUE_END);
			cur.disjoint->Issue(D3DISSUE_END);
			cur.freq->Issue(D3DISSUE_END);
			cur.open = false;
			cur.pending = true;
		}
		double frameRenderMs = 0.0;	// this frame's render span (world render start to here), for the [Stall] split
		if (gRenderStart) {
			const double ms = QpcMs(Now() - gRenderStart);
			if (ms < kMaxFrameMs) { gRenderCpuMs += ms; gRenderFrames++; frameRenderMs = ms; }
			gRenderStart = 0;
		}
		gCpuFrames++;
		{ const LONGLONG t = Now(); if (gLastFrameEnd) { const double dt = QpcMs(t - gLastFrameEnd);
			if (dt > 33.4) gHitch[0]++;
			if (dt > 50.0) gHitch[1]++;
			if (dt > 100.0) gHitch[2]++;
			if (dt > 250.0) gHitch[3]++;
			if (dt > gWorstAllMs) gWorstAllMs = dt;
			if (dt < kMaxFrameMs && gFrameDt.size() < 20000) gFrameDt.push_back((float)dt);
#ifdef NVR_DEV
			{	// stall hunt (PERF_37_OPT_PLAN item 11): a frame more than twice the recent average and over 20 ms gets one line with the tick count, so the period of a regular stall can be read off the log
				// Split of the frame: render = world render start to end of frame (NVGX passes, engine draws, present wait),
				// nvgx = NVGX's top-level passes inside it, settings = the effects' settings re-read pass, game = the rest
				// (engine update before the render: AI, scripts, Havok, other plugins). Averages beside each, to see which grows.
				static double ema = 0.0, emaRender = 0.0, emaNvgx = 0.0, emaSet = 0.0; static int lines = 0;
				static double prevNvgx = 0.0, prevSet = 0.0;
				const double nvgxMs = gNvrCpuMs >= prevNvgx ? gNvrCpuMs - prevNvgx : gNvrCpuMs;	// ResetStats zeroes it each interval
				prevNvgx = gNvrCpuMs;
				const double setTotal = TheSettingManager ? TheSettingManager->UpdateMsTotal : 0.0;
				const double setMs = setTotal >= prevSet ? setTotal - prevSet : 0.0;
				prevSet = setTotal;
				const double gameMs = (std::max)(0.0, dt - frameRenderMs);
				if (ema > 0.0 && dt > 20.0 && dt > 2.0 * ema && dt < kMaxFrameMs && lines < 5000) {
					lines++;
					Logger::Log("[Stall] tick %u frame %.1f ms (recent average %.1f ms) | game %.1f (avg %.1f) render %.1f (avg %.1f) nvgx %.1f (avg %.1f) settings %.1f (avg %.2f)",
						(unsigned)GetTickCount(), dt, ema, gameMs, ema - emaRender, frameRenderMs, emaRender, nvgxMs, emaNvgx, setMs, emaSet);
				}
				if (dt < 100.0) {
					const bool first = ema <= 0.0;
					ema = first ? dt : ema * 0.95 + dt * 0.05;
					emaRender = first ? frameRenderMs : emaRender * 0.95 + frameRenderMs * 0.05;
					emaNvgx = first ? nvgxMs : emaNvgx * 0.95 + nvgxMs * 0.05;
					emaSet = first ? setMs : emaSet * 0.95 + setMs * 0.05;
				}
			}
#endif
		} gLastFrameEnd = t; }

		gCurrent = (gCurrent + 1) % kFrames;
		Frame& f = gFrames[gCurrent];
		if (f.pending && !Resolve(f)) { Release(); return; }	// device lost: start over next frame

		if (!Create(Device, D3DQUERYTYPE_TIMESTAMPDISJOINT, f.disjoint) || !Create(Device, D3DQUERYTYPE_TIMESTAMPFREQ, f.freq) ||
			!Create(Device, D3DQUERYTYPE_TIMESTAMP, f.start) || !Create(Device, D3DQUERYTYPE_TIMESTAMP, f.stop)) {
			static bool sLogged = false;
			if (!sLogged) { sLogged = true; Logger::Log("[GPU] Could not create timestamp queries; the GPU profiler retries every frame."); }
			return;
		}
		f.disjoint->Issue(D3DISSUE_BEGIN);
		f.start->Issue(D3DISSUE_END);
		f.used = 0;
		f.workIssued = false;
		f.wcUsed = 0;
		f.wcBegin = (size_t)-1;
		f.wcStarted = false;
		f.itemsUsed = 0;
		f.wcDone = false;
		f.open = true;

		if (gHw.empty()) FillHw(Device);
		gDev = Device;
		if (gSys.empty() && TheSettingManager->SettingsMain.Profiler.Csv) FillSys(Device);
		const auto& prof = TheSettingManager->SettingsMain.Profiler;
		const bool bench = prof.AutoBenchmark;
		if (bench && !gBenchActive) {
			gBenchActive = true;
			gBenchOrig = TheSettingManager->GetSettingI("Main.Main.Performance", "PerformancePreset") != 0;
			gBenchState = false;
			BenchSet(false);
			gBenchSettleUntil = Now() + LONGLONG(kSettleSeconds * 1000.0 / QpcMs(1));
			gBenchSpot = Spot();
			gTag = " [preset OFF]";
			Logger::Log("[GPU] Auto benchmark started (preset OFF first, %.0f s windows, %.0f s settling after each flip).", prof.AutoBenchmarkSeconds, kSettleSeconds);
			ResetStats();
			return;
		}
		if (!bench && gBenchActive) {
			gBenchActive = false;
			gTag = "";
			BenchSet(gBenchOrig);
			Logger::Log("[GPU] Auto benchmark stopped; PerformancePreset back to %s.", gBenchOrig ? "true" : "false");
			ResetStats();
			return;
		}
		if (bench && Now() < gBenchSettleUntil) { ResetStats(); return; }	// settling after a flip: texture rebuilds, SpreadLod warm-up
		const double seconds = QpcMs(Now() - gIntervalStart) / 1000.0;
		float interval = bench ? prof.AutoBenchmarkSeconds : prof.IntervalSeconds;
		if (interval < 1.0f) interval = 1.0f;
		if (seconds >= interval) {
			LogStats(seconds, bench);
			if (bench) {
				gBenchState = !gBenchState;
				BenchSet(gBenchState);
				gTag = gBenchState ? " [preset ON]" : " [preset OFF]";
				gBenchSettleUntil = Now() + LONGLONG(kSettleSeconds * 1000.0 / QpcMs(1));
				gBenchSpot = Spot();
			}
			ResetStats();
		}
	}
}
