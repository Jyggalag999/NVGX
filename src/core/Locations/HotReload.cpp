#ifdef NVR_DEV
// DEV ONLY - not in the plain build. See HotReload.h.
#include "HotReload.h"
#include "LocationApply.h"
#include "../Menu/PresetsPage.h"
#include <map>
#include <vector>
#include <cstdio>

namespace {
	typedef unsigned long long HrSig;	// U64 is taken by the engine headers

	const HrSig kCheckMs = 500;

	HrSig		gNextCheck = 0;
	bool	gHaveBase = false;
	HrSig		gPresetsApplied = 0, gPresetsSeen = 0;
	HrSig		gTomlApplied = 0, gTomlSeen = 0;
	HrSig		gInboxApplied = 0, gInboxSeen = 0;
	bool	gWaitLogged = false;

	void Mix(HrSig& h, const void* p, size_t n) {
		const unsigned char* b = (const unsigned char*)p;
		for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ULL; }
	}

	void MixFileTime(HrSig& h, const std::string& asPath) {
		// GetFileAttributesEx goes through MO2's file system to the real file and sees edits at once;
		// FindFirstFile's times can be stale there (dev test 2026-12-09), so it is used for the names only.
		WIN32_FILE_ATTRIBUTE_DATA a;
		if (!GetFileAttributesExA(asPath.c_str(), GetFileExInfoStandard, &a)) { HrSig z = 0; Mix(h, &z, sizeof(z)); return; }
		Mix(h, &a.ftLastWriteTime, sizeof(a.ftLastWriteTime));
		Mix(h, &a.nFileSizeLow, sizeof(a.nFileSizeLow));
	}

	// The *.ini files in a folder: names (order-free) and each file's time and size.
	HrSig FolderSig(const std::string& asFolder, int* apCount = nullptr) {
		HrSig sum = 0;
		int count = 0;
		WIN32_FIND_DATAA fd;
		HANDLE h = FindFirstFileA((asFolder + "\\*.ini").c_str(), &fd);
		if (h != INVALID_HANDLE_VALUE) {
			do {
				if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
				HrSig e = 1469598103934665603ULL;
				for (char* c = fd.cFileName; *c; c++) { char l = (char)tolower((unsigned char)*c); Mix(e, &l, 1); }
				MixFileTime(e, asFolder + "\\" + fd.cFileName);
				sum += e;	// order-free
				count++;
			} while (FindNextFileA(h, &fd));
			FindClose(h);
		}
		if (apCount) *apCount = count;
		return sum;
	}

	HrSig PresetsSig(bool abLog = false) {
		const Locations::LocationConfig& cfg = TheLocationManager->GetConfig();
		HrSig h = 1469598103934665603ULL;
		std::string root = cfg.Root.empty() ? std::string("Data\\Config\\Cartographer") : cfg.Root;
		int n = 0;
		HrSig s = FolderSig(root, &n); Mix(h, &s, sizeof(s));
		if (abLog) Logger::Log("[HotReload] %s: %d ini", root.c_str(), n);
		for (int i = 0; i < Locations::FeatureCount; i++) {
			const Locations::FeatureConfig& f = cfg.Features[i];
			if (!f.IniPath.empty()) MixFileTime(h, f.IniPath);
			// the loaded presets by path: an edit shows even if the folder listing does not
			HrSig ps = 0;
			for (const auto& p : f.Presets) { HrSig e = 1469598103934665603ULL; MixFileTime(e, p.second.path); ps += e; }	// order-free
			Mix(h, &ps, sizeof(ps));
			if (!f.PresetFolder || !*f.PresetFolder) continue;
			s = FolderSig(root + "\\" + f.PresetFolder, &n); Mix(h, &s, sizeof(s));
			if (abLog) Logger::Log("[HotReload] %s\\%s: %d ini listed, %d loaded", root.c_str(), f.PresetFolder, n, (int)f.Presets.size());
		}
		if (!cfg.SettingsPath.empty()) MixFileTime(h, cfg.SettingsPath);
		s = FolderSig("Data\\KEYWORDS", &n); Mix(h, &s, sizeof(s));
		if (abLog) Logger::Log("[HotReload] Data\\KEYWORDS: %d ini", n);
		return h;
	}

	HrSig TomlSig() {
		char path[MAX_PATH];
		GetCurrentDirectoryA(MAX_PATH, path);
		strcat_s(path, TomlSettingsFile);
		WIN32_FILE_ATTRIBUTE_DATA a;
		if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a)) return 0;
		HrSig h = 1469598103934665603ULL;
		Mix(h, &a.ftLastWriteTime, sizeof(a.ftLastWriteTime));
		Mix(h, &a.nFileSizeLow, sizeof(a.nFileSizeLow));
		return h;
	}

	/* ---------------------------------------------------------------- inbox
	* MO2 only shows the game the files that existed at launch (plus what the game itself creates), so a preset
	* written into a mod folder while the game runs stays invisible. The inbox exists from the first launch on
	* (the game creates it), so outside edits to it are seen. Blocks in it:
	*   >>> Config\Cartographer\NVRPresets\Name.ini
	*   (file contents)
	* are written by the game (MO2 puts them in overwrite), the inbox is emptied and the presets are read again.
	*/
	const char* kInbox = "Data\\NVGX_Inbox.txt";
	const char* kInboxHeader =
		"; NVGX dev build inbox. To add files while the game runs, write blocks below this header:\r\n"
		";   >>> Config\\Cartographer\\NVRPresets\\Name.ini\r\n"
		";   (file contents)\r\n"
		"; Paths are under Data and must be .ini files in Config\\Cartographer or KEYWORDS. The game writes each file\r\n"
		"; (MO2 puts it in overwrite), empties this file and reads the presets again.\r\n";

	HrSig InboxSig() { HrSig h = 1469598103934665603ULL; MixFileTime(h, kInbox); return h; }

	bool WriteText(const std::string& asPath, const std::string& asText) {
		FILE* f = nullptr;
		if (fopen_s(&f, asPath.c_str(), "wb") || !f) return false;
		const bool ok = fwrite(asText.data(), 1, asText.size(), f) == asText.size();
		return fclose(f) == 0 && ok;
	}

	void EnsureInbox() {
		if (GetFileAttributesA(kInbox) != INVALID_FILE_ATTRIBUTES) return;
		if (WriteText(kInbox, kInboxHeader)) Logger::Log("[HotReload] created %s", kInbox);
		else Logger::Log("[HotReload] could not create %s (error %lu)", kInbox, GetLastError());
	}

	// "config\cartographer\..." or "keywords\...", .ini, no "..", no drive or leading slash. Returns the Data path or "".
	std::string InboxTarget(std::string asPath) {
		while (!asPath.empty() && (asPath.back() == ' ' || asPath.back() == '\t')) asPath.pop_back();
		size_t i = asPath.find_first_not_of(" \t");
		if (i == std::string::npos) return "";
		asPath = asPath.substr(i);
		for (char& c : asPath) if (c == '/') c = '\\';
		std::string l = asPath;
		for (char& c : l) c = (char)tolower((unsigned char)c);
		if (l.find("..") != std::string::npos || l.find(':') != std::string::npos || l[0] == '\\') return "";
		if (l.rfind("data\\", 0) == 0) { asPath = asPath.substr(5); l = l.substr(5); }
		if (l.size() < 5 || l.compare(l.size() - 4, 4, ".ini")) return "";
		if (l.rfind("config\\cartographer\\", 0) && l.rfind("keywords\\", 0)) return "";
		return "Data\\" + asPath;
	}

	void MakeParents(const std::string& asPath) {
		for (size_t i = asPath.find('\\'); i != std::string::npos; i = asPath.find('\\', i + 1))
			CreateDirectoryA(asPath.substr(0, i).c_str(), nullptr);	// existing folders fail harmlessly
	}

	// Writes every block; returns how many files were written (-1: the inbox has no blocks).
	int ProcessInbox() {
		std::string text;
		{
			FILE* f = nullptr;
			if (fopen_s(&f, kInbox, "rb") || !f) return -1;
			char buf[4096]; size_t n;
			while ((n = fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
			fclose(f);
		}
		std::vector<std::pair<std::string, std::vector<std::string>>> blocks;
		size_t pos = 0;
		while (pos <= text.size()) {
			size_t e = text.find('\n', pos);
			std::string line = text.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (line.rfind(">>>", 0) == 0) blocks.push_back({ line.substr(3), {} });
			else if (!blocks.empty()) blocks.back().second.push_back(line);
			if (e == std::string::npos) break;
			pos = e + 1;
		}
		if (blocks.empty()) return -1;
		int written = 0;
		for (auto& b : blocks) {
			const std::string target = InboxTarget(b.first);
			if (target.empty()) { Logger::Log("[HotReload] inbox: refused '%s' (must be a .ini under Config\\Cartographer or KEYWORDS)", b.first.c_str()); continue; }
			while (!b.second.empty() && b.second.back().find_first_not_of(" \t") == std::string::npos) b.second.pop_back();
			std::string body;
			for (auto& l : b.second) body += l + "\r\n";
			MakeParents(target);
			if (WriteText(target, body)) { written++; Logger::Log("[HotReload] inbox: wrote %s (%zu lines)", target.c_str(), b.second.size()); }
			else Logger::Log("[HotReload] inbox: could not write %s (error %lu)", target.c_str(), GetLastError());
		}
		WriteText(kInbox, kInboxHeader);	// emptied even when a block was refused: the log says why
		return written;
	}

	// On/off settings of every effect and shader, before the toml is read again.
	std::map<std::string, bool> SwitchStates() {
		std::map<std::string, bool> m;
		for (auto& e : TheShaderManager->EffectsNames) m[e.first] = TheSettingManager->GetMenuShaderEnabled(e.first.c_str());
		for (auto& s : TheShaderManager->ShaderNames) m[s.first] = TheSettingManager->GetMenuShaderEnabled(s.first.c_str());
		return m;
	}

	// The toml was read again: only effects and shaders whose on/off setting the reload changed are switched.
	// (Comparing with the live state flipped effects the toml never touched: their live state can differ from
	// the setting for other reasons. Dev test 2026-12-09.)
	bool Changed(const std::map<std::string, bool>& aBefore, const std::string& asName, bool& arNow) {
		arNow = TheSettingManager->GetMenuShaderEnabled(asName.c_str());
		auto it = aBefore.find(asName);
		return it != aBefore.end() && it->second != arNow;
	}

	void SyncSwitches(const std::map<std::string, bool>& aBefore) {
		bool now;
		for (auto& e : TheShaderManager->EffectsNames) {
			EffectRecord* r = e.second ? *e.second : nullptr;
			if (r && Changed(aBefore, e.first, now) && r->Enabled != now) {
				Logger::Log("[HotReload] %s -> %s", e.first.c_str(), r->Enabled ? "off" : "on");
				TheShaderManager->SwitchShaderStatus(e.first.c_str());
			}
		}
		for (auto& s : TheShaderManager->ShaderNames) {
			ShaderCollection* c = s.second ? *s.second : nullptr;
			if (c && Changed(aBefore, s.first, now) && c->Enabled != now) {
				Logger::Log("[HotReload] %s -> %s", s.first.c_str(), c->Enabled ? "off" : "on");
				TheShaderManager->SwitchShaderStatus(s.first.c_str());
			}
		}
	}
}

void HotReload::Update() {
	if (!TheLocationManager || !TheSettingManager || !TheShaderManager) return;
	const HrSig now = GetTickCount64();
	if (now < gNextCheck) return;
	gNextCheck = now + kCheckMs;

	if (!gHaveBase) EnsureInbox();
	const HrSig inbox = InboxSig();
	if (gHaveBase && inbox != gInboxApplied && inbox == gInboxSeen) {	// changed and held one check
		const int written = ProcessInbox();
		gInboxApplied = gInboxSeen = InboxSig();	// our own rewrite is not a change
		if (written > 0) {
			gPresetsApplied ^= 1;	// read the presets again (with the menu-edit wait below)
			std::string msg = "NVGX: inbox wrote " + std::to_string(written) + " file(s)";
			InterfaceManager->ShowMessage(msg.c_str());
		}
	}
	else gInboxSeen = inbox;

	const HrSig presets = PresetsSig(!gHaveBase);
	const HrSig toml = TomlSig();
	if (!gHaveBase) {	// first check: what was read at startup is the baseline
		gInboxApplied = gInboxSeen = inbox;
		gPresetsApplied = gPresetsSeen = presets;
		gTomlApplied = gTomlSeen = toml;
		gHaveBase = true;
		Logger::Log("[HotReload] watching the preset INIs and the settings toml (dev build)");
		return;
	}

	// a change counts once it has held for one more check (the writer has finished)
	const bool presetsChanged = presets != gPresetsApplied && presets == gPresetsSeen;
	const bool tomlChanged = toml != gTomlApplied && toml == gTomlSeen;
	gPresetsSeen = presets;
	gTomlSeen = toml;
	if (!presetsChanged && !tomlChanged) return;

	// hasUnsavedChanges is no use here: time slot blending and preset applies set it every frame
	if (TheLocationManager->HasMenuEdits()) {
		if (!gWaitLogged) {
			Logger::Log("[HotReload] files changed on disk; waiting for the menu's unsaved changes to be saved or reverted");
			InterfaceManager->ShowMessage("NVGX: files changed on disk. Save or revert the menu to load them.");
			gWaitLogged = true;
		}
		return;
	}
	gWaitLogged = false;

	std::map<std::string, bool> switchesBefore;
	if (tomlChanged) {
		Logger::Log("[HotReload] settings toml changed, reading it again");
		switchesBefore = SwitchStates();
		TheSettingManager->Config.Init();
		TheSettingManager->LoadSettings();
	}
	// the toml reload drops the preset values from the live config, so presets are applied again either way
	if (presetsChanged) Logger::Log("[HotReload] preset INIs changed, reading them again");
	TheLocationManager->Reload();
	if (tomlChanged) { SyncSwitches(switchesBefore); TheSettingManager->hasUnsavedChanges = false; }
	const int editor = PresetsPage::RefreshFromDisk();

	gPresetsApplied = presets;
	gTomlApplied = toml;
	std::string msg = std::string("NVGX: reloaded ") + (presetsChanged && tomlChanged ? "presets and settings" : presetsChanged ? "presets" : "settings");
	if (editor) msg += " (" + std::to_string(editor) + " open in the editor)";
	InterfaceManager->ShowMessage(msg.c_str());
}
#endif // NVR_DEV
