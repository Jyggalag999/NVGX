#include "PresetsPage.h"
#include "MenuBackend.h"
#include "MenuTheme.h"
#include "MenuData.h"
#include "MenuWidgets.h"
#include "../Locations/IniDocument.h"
#include "LocationsWindow.h"
#include "MenuUI.h"
#include "../../../lib/imgui/imgui.h"
#include <map>
#include <set>
#include <cfloat>
#include <algorithm>
#include <cmath>

// The game headers define min/max macros.
#undef min
#undef max

using namespace Locations;
using MenuWidgets::Tip;
using MenuWidgets::Muted;

namespace {
	struct OpenFile {
		std::string		path;
		IniDocument		doc;		// the edited copy
		IniDocument		orig;		// as on disk
		bool			missing = false;
		bool			diskChanged = false;	// the file changed on disk under unsaved edits (dev hot reload)
		bool			Dirty() const { return doc.Text() != orig.Text(); }
	};

	struct Selection {
		std::string		path;		// empty: nothing selected
		std::string		label;
		int				feature = -1;			// -1 for Settings.ini
		std::string		preset;					// preset name when this is a preset file, else empty
	};

	std::map<std::string, OpenFile>	gOpen;		// by lowercase path
	Selection						gSel;
	int								gFeature = 0;
	char							gFilter[64] = {};
	char							gUseFilter[64] = {};	// "where it is used" list filter
	bool							gShowMissing = false;	// show locations not in the load order
	std::string						gStatus;
	bool							gStatusError = false;
	char							gNewName[64] = {};
	int								gNewFrom = 0;
	bool							gOpenNew = false;
	bool							gOpenDelete = false;
	bool							gAddOpen = false;
	bool							gEditing = false;	// an NVR preset is open: the settings window's sidebar and pages edit it
	char							gAddSection[64] = {};
	char							gAddKey[64] = {};
	char							gAddValue[128] = {};

	void SetStatus(const std::string& s, bool error) { gStatus = s; gStatusError = error; }

	OpenFile& Open(const std::string& path) {
		std::string k = Lower(path);
		auto it = gOpen.find(k);
		if (it != gOpen.end()) return it->second;
		OpenFile& f = gOpen[k];
		f.path = path;
		f.missing = !f.orig.Load(path);
		f.doc = f.orig;
		return f;
	}

	void Select(const std::string& path, const std::string& label, int feature, const std::string& preset) {
		gSel.path = path; gSel.label = label; gSel.feature = feature; gSel.preset = preset;
		gEditing = feature == FeatureNVR && !preset.empty();	// NVR presets open in the settings pages
		gAddSection[0] = gAddKey[0] = gAddValue[0] = 0;
	}

	float Btn() { return 84.0f * MenuBackend::Scale(); }	// common button width

	std::string FileName(const std::string& p) {
		size_t s = p.find_last_of("\\/");
		return s == std::string::npos ? p : p.substr(s + 1);
	}

	bool ValidName(const char* n) {
		if (!*n) return false;
		for (const char* c = n; *c; c++) {
			if (!(isalnum((unsigned char)*c) || *c == '_' || *c == '-' || *c == ' ' || *c == '.')) return false;
		}
		return n[0] != ' ' && n[0] != '.' && n[strlen(n) - 1] != ' ' && n[strlen(n) - 1] != '.';
	}

	void ReloadConfig() {
		Data().LocReload();
	}

	void SaveFile(OpenFile& f) {
		if (f.diskChanged) {	// first Save after an outside edit only warns; the next one overwrites
			f.diskChanged = false;
			SetStatus(FileName(f.path) + " was changed on disk after you opened it. Save again to overwrite it, or Revert to load the new file.", true);
			return;
		}
		std::string err;
		if (!f.doc.Save(f.path, &err)) { SetStatus("Save failed: " + err, true); return; }
		f.orig = f.doc;
		f.missing = false;
		// a preset's values are on already; Settings.ini and the feature files need the presets read again
		if (Data().LocCommitPreview(f.path, f.doc.Text())) SetStatus("Saved " + FileName(f.path) + ".", false);
		else {
			ReloadConfig();
			SetStatus("Saved " + FileName(f.path) + " and reloaded the presets.", false);
		}
		Logger::Log("[Presets] saved %s", f.path.c_str());
	}

	void RevertFile(OpenFile& f) {
		f.missing = !f.orig.Load(f.path);
		f.doc = f.orig;
		f.diskChanged = false;
		SetStatus("Reverted " + FileName(f.path) + ".", false);
	}

	std::string PresetPath(const LocationConfig& cfg, int feature, const std::string& name) {
		return cfg.Root + "\\" + cfg.Features[feature].PresetFolder + "\\" + name + ".ini";
	}

	void CreatePreset(const LocationConfig& cfg, int f, const std::string& name, const Preset* from) {
		std::string path = PresetPath(cfg, f, name);
		if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) { SetStatus("A file named " + FileName(path) + " already exists.", true); return; }
		IniDocument doc;
		if (from) {
			if (!doc.Load(from->path)) { SetStatus("Could not read " + from->path, true); return; }
		} else {
			doc.Parse("");
		}
		std::string err;
		if (!doc.Save(path, &err)) { SetStatus("Could not create the preset: " + err, true); return; }
		Logger::Log("[Presets] created %s%s%s", path.c_str(), from ? " from " : "", from ? from->name.c_str() : "");
		ReloadConfig();
		OpenFile& o = Open(path);
		(void)o;
		Select(path, name, f, name);
		SetStatus("Created " + name + ". Add it to a location with the button on the right.", false);
	}

	void DeletePreset(const LocationConfig& cfg, int f, const Preset& p) {
		std::string target = p.path + ".nvrdeleted";
		if (!MoveFileExA(p.path.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) { SetStatus("Could not rename " + FileName(p.path) + " (error " + std::to_string(GetLastError()) + ").", true); return; }
		Logger::Log("[Presets] deleted %s (renamed to .nvrdeleted)", p.path.c_str());
		gOpen.erase(Lower(p.path));
		gSel = Selection();
		ReloadConfig();
		SetStatus("Renamed to " + FileName(target) + ". It no longer loads.", false);
		(void)cfg; (void)f;
	}

	// Adds the preset to the current location's [Overrides] line in the feature ini.
	void AddToCurrentLocation(const LocationConfig& cfg, int f, const std::string& preset) {
		const LocationStatus& st = Data().LocStatus();
		if (st.Target.empty()) { SetStatus("No current location.", true); return; }
		const FeatureConfig& fc = cfg.Features[f];
		OpenFile& file = Open(fc.IniPath);
		std::vector<std::string> list;
		const std::string* cur = file.doc.Get("Overrides", st.Target);
		std::string value;
		if (cur) {
			value = *cur;
			bool have = false;
			size_t pos = 0;
			while (pos <= value.size()) {
				size_t c = value.find(',', pos);
				std::string t = value.substr(pos, c == std::string::npos ? std::string::npos : c - pos);
				while (!t.empty() && t.front() == ' ') t.erase(t.begin());
				while (!t.empty() && t.back() == ' ') t.pop_back();
				if (Lower(t) == Lower(preset)) have = true;
				if (c == std::string::npos) break;
				pos = c + 1;
			}
			if (have) { SetStatus(preset + " is already in the Overrides of " + st.Target + ".", false); return; }
			if (!value.empty()) value += ",";
			value += preset;
		} else {
			// start from what the location has now so nothing changes except the addition
			const Resolution& r = st.Features[f];
			for (const std::string& s : r.stack) {
				if (!r.defaultPreset.empty() && Lower(s) == Lower(r.defaultPreset)) continue;
				if (Lower(s) == Lower(preset)) continue;
				value += s + ",";
			}
			value += preset;
		}
		file.doc.Set("Overrides", st.Target, value);
		Select(fc.IniPath, fc.IniName, f, "");
		SetStatus("Added " + preset + " to [Overrides] " + st.Target + " in " + fc.IniName + ". Save it to apply.", false);
	}

	/* ------------------------------------------------------------ layout state */

	float		gLeftUnits = 300.0f;		// left pane width at 1080p (the splitter changes it)
	int			gSubTab = 0;				// right pane: 0 = Values, 1 = Used by
	std::string	gAddKeyIn;					// lowercase section whose "Add key" row is open
	bool		gAddSectionOpen = false;

	ImVec2 DisplayCenter() {
		const ImVec2 d = ImGui::GetIO().DisplaySize;
		return ImVec2(d.x * 0.5f, d.y * 0.5f);
	}

	// A table cell with one line of text, cut with "..." (full text as tooltip when cut).
	void CellText(const std::string& text) {
		if (MenuWidgets::Ellipsized(text)) Tip(text);
	}

	/* ------------------------------------------------------------ NVR settings: typed values and the picker */

	// Same text the weather preset save writes: bool true/false, int %d, float %.6g.
	std::string FormatTyped(int type, double v) {
		char t[64];
		if (type == MenuNodeType::Boolean) return v != 0.0 ? "true" : "false";
		if (type == MenuNodeType::Integer) snprintf(t, sizeof(t), "%d", (int)floor(v + 0.5));
		else snprintf(t, sizeof(t), "%.6g", v);
		return t;
	}

	std::string LiveText(const MenuNode& n) {
		if (n.Type == MenuNodeType::String) return n.Value;
		return FormatTyped((int)n.Type, Data().SettingF(n.Section, n.Key));
	}

	bool ParseBool(const std::string& v) {
		const std::string l = Lower(v);
		if (l == "true" || l == "yes" || l == "on") return true;
		return atof(l.c_str()) != 0.0;
	}

	// What the menu knows about a key (FillNode), cached: the definitions do not change while the game runs.
	struct KeyInfo { bool ok = false; int type = -1; std::string desc; bool range = false; float lo = 0.0f, hi = 1.0f; };
	std::map<std::string, KeyInfo> gKeyInfo;

	const KeyInfo& Info(const std::string& section, const std::string& key) {
		const std::string id = Lower(section) + "|" + Lower(key);
		auto it = gKeyInfo.find(id);
		if (it != gKeyInfo.end()) return it->second;
		KeyInfo& k = gKeyInfo[id];
		MenuNode n;
		if (!Data().FillNode(n, section, key)) return k;
		k.ok = true; k.type = (int)n.Type; k.desc = n.Description;
		// "[a-b] ..." in the description: the same range the menu's sliders use
		const size_t open = n.Description.find('[');
		if (open != std::string::npos) {
			const char* p = n.Description.c_str() + open + 1;
			char* end = nullptr;
			const float a = strtof(p, &end);
			if (end != p && *end == '-') {
				const char* q = end + 1;
				char* end2 = nullptr;
				const float b = strtof(q, &end2);
				if (end2 != q && *end2 == ']' && b > a) { k.range = true; k.lo = a; k.hi = b; }
			}
		}
		return k;
	}

	void SetTyped(IniDocument& doc, const std::string& section, const std::string& key, int type, double v) { doc.Set(section, key, FormatTyped(type, v)); }

	// The value cell of an NVR setting: checkbox, integer box or float slider (range from the description, else a drag box).
	// False: not a typed NVR setting, the caller draws the text box.
	bool DrawTypedValue(OpenFile& f, const IniDocument::Item& it) {
		const KeyInfo& k = Info(it.section, it.key);
		if (!k.ok || k.type == MenuNodeType::String) return false;
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (k.type == MenuNodeType::Boolean) {
			bool b = ParseBool(it.value);
			if (MenuWidgets::Checkbox("##v", &b)) SetTyped(f.doc, it.section, it.key, k.type, b ? 1.0 : 0.0);
		}
		else if (k.type == MenuNodeType::Integer) {
			int v = (int)floor(atof(it.value.c_str()) + 0.5);
			if (ImGui::InputInt("##v", &v)) SetTyped(f.doc, it.section, it.key, k.type, v);
		}
		else {
			float v = (float)atof(it.value.c_str());
			bool changed;
			if (k.range) {
				const float lo = std::min(k.lo, v), hi = std::max(k.hi, v), step = MenuWidgets::FloatSliderStep(lo, hi);
				changed = MenuWidgets::SliderStepped("##v", &v, lo, hi, MenuWidgets::StepFormat(v, step, "%.4g"), step);
			}
			else changed = ImGui::DragFloat("##v", &v, std::max(0.001f, fabsf(v) * 0.01f), 0.0f, 0.0f, "%.4g");
			if (changed) SetTyped(f.doc, it.section, it.key, k.type, v);
			Tip(k.range ? "Drag, or Ctrl+click to type any value." : "Drag sideways, or double click to type a value.");
		}
		return true;
	}

	// Adds the keys of an NVR menu section with their live values, in menu order (only = lowercase key names, null = all).
	// Keys already in the file stay as they are; keys the Performance preset sets are skipped (presets cannot change them).
	int AddNvrKeys(IniDocument& doc, const std::string& section, const std::set<std::string>* only, int* skipped) {
		std::vector<MenuNode> keys;
		Data().MenuSettings(keys, section);
		int added = 0;
		for (const MenuNode& n : keys) {
			if (only && !only->count(Lower(n.Key))) continue;
			if (doc.Get(section, n.Key)) continue;
			if (Data().IsPresetOverridden(n.Section, n.Key)) { if (skipped) (*skipped)++; continue; }
			doc.Set(section, n.Key, LiveText(n));
			added++;
		}
		return added;
	}

	/* ------------------------------------------------------------ left pane */

	void DrawFileLink(const std::string& label, const std::string& path, int feature, const std::string& preset, const char* tag) {
		const bool sel = Lower(gSel.path) == Lower(path);
		std::string text = label;
		if (tag && *tag) text += std::string("  (") + tag + ")";
		auto it = gOpen.find(Lower(path));
		if (it != gOpen.end() && it->second.Dirty()) text += "  *";
		if (ImGui::Selectable((text + "##f" + path).c_str(), sel)) Select(path, label, feature, preset);
	}

	// One selectable row per preset type with the preset count on the right. Types that do nothing are muted
	// and say why in a tooltip.
	void DrawFeatureList(const LocationConfig& cfg) {
		const ImGuiStyle& style = ImGui::GetStyle();
		const float pad = style.FramePadding.x + 2.0f;
		for (int f = 0; f < FeatureCount; f++) {
			const FeatureConfig& fc = cfg.Features[f];
			const bool act = fc.Active();
			ImGui::PushID(f);
			const float x0 = ImGui::GetCursorPosX();
			const float rowW = ImGui::GetContentRegionAvail().x;
			ImGui::SetNextItemAllowOverlap();
			if (ImGui::Selectable("##feat", gFeature == f, ImGuiSelectableFlags_None, ImVec2(0, ImGui::GetFrameHeight()))) gFeature = f;
			if (!act) Tip(!fc.SwitchOn ? std::string(fc.Name) + " is switched off in Settings.ini (" + fc.SwitchKey + ")."
				: std::string(fc.IniName) + " is missing, so " + fc.Name + " does nothing.");
			const ImVec2 after = ImGui::GetCursorPos();
			ImGui::SameLine(x0 + pad);
			ImGui::AlignTextToFramePadding();
			if (!act) ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
			ImGui::TextUnformatted(fc.Name);
			if (!act) ImGui::PopStyleColor();
			char count[24];
			snprintf(count, sizeof(count), "%d", act ? (int)fc.Presets.size() : 0);
			ImGui::SameLine(x0 + rowW - ImGui::CalcTextSize(count).x - pad);
			ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
			ImGui::TextUnformatted(count);
			ImGui::PopStyleColor();
			ImGui::SetCursorPos(after);
			ImGui::PopID();
		}
	}

	void DrawModals(const LocationConfig& cfg, const std::vector<const Preset*>& list) {
		const float s = MenuBackend::Scale();
		const FeatureConfig& fc = cfg.Features[gFeature];

		if (gOpenNew) { ImGui::OpenPopup("New preset"); gOpenNew = false; }
		ImGui::SetNextWindowPos(DisplayCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(420.0f * s, 0.0f), ImGuiCond_Always);
		if (ImGui::BeginPopupModal("New preset", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) {
			ImGui::Text("New %s preset", fc.Name);
			ImGui::TextUnformatted("Name");
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
			const bool enter = ImGui::InputText("##name", gNewName, sizeof(gNewName), ImGuiInputTextFlags_EnterReturnsTrue);
			ImGui::TextUnformatted("Copy from");
			std::string cur = gNewFrom <= 0 || gNewFrom > (int)list.size() ? "(empty)" : list[gNewFrom - 1]->name;
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::BeginCombo("##from", cur.c_str())) {
				if (ImGui::Selectable("(empty)", gNewFrom == 0)) gNewFrom = 0;
				for (size_t i = 0; i < list.size(); i++) if (ImGui::Selectable(list[i]->name.c_str(), gNewFrom == (int)i + 1)) gNewFrom = (int)i + 1;
				ImGui::EndCombo();
			}
			const bool valid = ValidName(gNewName) && !cfg.PresetExists((Feature)gFeature, gNewName);
			if (*gNewName && !valid) Muted("Use letters, digits, space, _ - . and a name that is not taken.");
			ImGui::Spacing();
			const char* labels[2] = { "Create", "Cancel" };
			const bool enabled[2] = { valid, true };
			const int clicked = MenuWidgets::ToolbarButtons(labels, 2, enabled, 0);
			if ((clicked == 0 || (enter && valid))) {
				CreatePreset(cfg, gFeature, gNewName, gNewFrom > 0 ? list[gNewFrom - 1] : nullptr);
				ImGui::CloseCurrentPopup();
			}
			else if (clicked == 1 || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}

		if (gOpenDelete) { ImGui::OpenPopup("Delete preset"); gOpenDelete = false; }
		ImGui::SetNextWindowPos(DisplayCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(420.0f * s, 0.0f), ImGuiCond_Always);
		if (ImGui::BeginPopupModal("Delete preset", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) {
			ImGui::TextWrapped("Delete %s?", gSel.preset.c_str());
			Muted("The file is renamed to .nvrdeleted, not erased. Locations that name it fall back to their other presets.");
			ImGui::Spacing();
			const char* labels[2] = { "Delete", "Cancel" };
			const int clicked = MenuWidgets::ToolbarButtons(labels, 2, nullptr, 0);
			if (clicked == 0 || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
				auto it = fc.Presets.find(Lower(gSel.preset));
				if (it != fc.Presets.end()) { Preset copy = it->second; DeletePreset(cfg, gFeature, copy); }
				ImGui::CloseCurrentPopup();
			}
			else if (clicked == 1 || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
	}

	void DuplicatePreset(const LocationConfig& cfg) {
		const FeatureConfig& fc = cfg.Features[gFeature];
		std::string name = gSel.preset + " copy";
		for (int n = 2; cfg.PresetExists((Feature)gFeature, name); n++) name = gSel.preset + " copy " + std::to_string(n);
		auto it = fc.Presets.find(Lower(gSel.preset));
		if (it != fc.Presets.end()) CreatePreset(cfg, gFeature, name, &it->second);
	}

	std::vector<const Preset*> SortedPresets(const FeatureConfig& fc) {
		std::vector<const Preset*> list;
		for (const auto& kv : fc.Presets) list.push_back(&kv.second);
		std::sort(list.begin(), list.end(), [](const Preset* a, const Preset* b) { return Lower(a->name) < Lower(b->name); });
		return list;
	}

	void DrawLeft(const LocationConfig& cfg) {
		const ImGuiStyle& style = ImGui::GetStyle();
		const float pad = style.FramePadding.x + 2.0f;

		MenuWidgets::PageHeader("Preset types");
		DrawFeatureList(cfg);
		ImGui::Separator();

		const FeatureConfig& fc = cfg.Features[gFeature];
		if (!fc.Active()) {
			Muted(!fc.SwitchOn ? (std::string(fc.Name) + " is switched off in Settings.ini (" + fc.SwitchKey + ").").c_str()
				: (std::string(fc.IniName) + " is missing, so " + fc.Name + " does nothing.").c_str());
			DrawFileLink("Settings.ini", cfg.SettingsPath, -1, "", "");
			return;
		}

		DrawFileLink(fc.IniName, fc.IniPath, gFeature, "", "feature file");

		ImGui::SetNextItemWidth(-FLT_MIN);
		ImGui::InputTextWithHint("##filter", "Filter presets", gFilter, sizeof(gFilter));
		Tip("Type part of a preset name. [n] = place in this location's stack, later wins.");
		const std::string filter = Lower(gFilter);

		const Resolution& r = Data().LocStatus().Features[gFeature];
		const std::vector<const Preset*> list = SortedPresets(fc);

		ImGui::BeginChild("##plist", ImVec2(0, -(ImGui::GetFrameHeight() + style.ItemSpacing.y)), ImGuiChildFlags_Borders);
		const float badgeW = MenuWidgets::BadgeWidth("default");
		for (const Preset* p : list) {
			const std::string pl = Lower(p->name);
			if (!filter.empty() && pl.find(filter) == std::string::npos) continue;
			int order = -1;
			for (size_t i = 0; i < r.stack.size(); i++) if (Lower(r.stack[i]) == pl) order = (int)i + 1;
			std::string text = p->name;
			if (order > 0) text = "[" + std::to_string(order) + "] " + text;
			auto it = gOpen.find(Lower(p->path));
			if (it != gOpen.end() && it->second.Dirty()) text += " *";
			const bool isDefault = !r.defaultPreset.empty() && Lower(r.defaultPreset) == pl;
			const bool sel = Lower(gSel.path) == Lower(p->path);

			ImGui::PushID(p->name.c_str());
			const float x0 = ImGui::GetCursorPosX();
			const float rowW = ImGui::GetContentRegionAvail().x;
			ImGui::SetNextItemAllowOverlap();
			if (ImGui::Selectable("##p", sel, ImGuiSelectableFlags_None, ImVec2(0, ImGui::GetFrameHeight()))) Select(p->path, p->name, gFeature, p->name);
			const ImVec2 after = ImGui::GetCursorPos();
			ImGui::SameLine(x0 + pad);
			ImGui::AlignTextToFramePadding();
			if (order > 0) ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Accent());
			if (MenuWidgets::Ellipsized(text, rowW - pad * 2.0f - (isDefault ? badgeW + style.ItemSpacing.x : 0.0f))) Tip(text);
			if (order > 0) ImGui::PopStyleColor();
			if (isDefault) {
				ImGui::SameLine(x0 + rowW - badgeW - pad);
				MenuWidgets::Badge("default");
			}
			ImGui::SetCursorPos(after);
			ImGui::PopID();
		}
		ImGui::EndChild();

		const bool havePreset = !gSel.preset.empty() && gSel.feature == gFeature;
		const char* labels[3] = { "New", "Duplicate", "Delete" };
		const bool enabled[3] = { true, havePreset, havePreset };
		switch (MenuWidgets::ToolbarButtons(labels, 3, enabled)) {
		case 0: gNewName[0] = 0; gNewFrom = 0; gOpenNew = true; break;
		case 1: DuplicatePreset(cfg); break;
		case 2: gOpenDelete = true; break;
		}
		DrawModals(cfg, list);
	}

	/* ------------------------------------------------------------ right pane: values */

	void DrawLiveCell(const IniDocument::Item& it) {
		const int type = Data().SettingType(it.section.c_str(), it.key.c_str());
		if (type < 0) {
			ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
			ImGui::TextUnformatted("-");
			ImGui::PopStyleColor();
			Tip("Not an NVR setting.");
			return;
		}
		const float live = Data().SettingF(it.section.c_str(), it.key.c_str());
		if (type == MenuNodeType::Boolean) ImGui::TextUnformatted(live != 0.0f ? "true" : "false");
		else if (type == MenuNodeType::Integer) ImGui::Text("%d", (int)live);
		else if (type == MenuNodeType::Float) ImGui::Text("%g", live);
		else Muted("text");
	}

	void DrawValues(OpenFile& f) {
		const ImGuiStyle& style = ImGui::GetStyle();
		const float s = MenuBackend::Scale();
		const bool nvr = gSel.feature == FeatureNVR && !gSel.preset.empty();

		// Keys grouped by section, in file order.
		std::vector<IniDocument::Item> items = f.doc.Items();
		std::vector<std::string> order;
		std::map<std::string, std::vector<size_t>> bySection;
		for (size_t i = 0; i < items.size(); i++) {
			const std::string k = Lower(items[i].section);
			if (!bySection.count(k)) order.push_back(k);
			bySection[k].push_back(i);
		}
		for (const std::string& sec : f.doc.Sections()) {	// sections without keys still get a group
			if (!bySection.count(Lower(sec))) { bySection[Lower(sec)]; order.push_back(Lower(sec)); }
		}

		ImGui::BeginChild("##vals", ImVec2(0, 0), ImGuiChildFlags_None);
		if (order.empty()) Muted("The file has no keys yet. Add a section below.");

		std::set<std::string> seen;
		std::string removeSec, removeKey;
		bool doRemove = false;
		const float total = ImGui::GetContentRegionAvail().x;
		for (const std::string& lowSec : order) {
			const std::vector<size_t>& idx = bySection[lowSec];
			std::string secName = lowSec;
			for (const IniDocument::Item& it : items) if (Lower(it.section) == lowSec) { secName = it.section; break; }
			if (idx.empty()) for (const std::string& n : f.doc.Sections()) if (Lower(n) == lowSec) { secName = n; break; }

			ImGui::PushID(lowSec.c_str());
			ImGui::SetNextItemOpen(true, ImGuiCond_Once);
			ImGui::PushFont(MenuBackend::FontSemiBold());
			const bool open = ImGui::CollapsingHeader((secName + "  (" + std::to_string(idx.size()) + ")###sec").c_str());
			ImGui::PopFont();
			if (open) {
				float keyW = 0.0f;
				for (size_t i : idx) keyW = std::max(keyW, ImGui::CalcTextSize(items[i].key.c_str()).x);
				keyW = std::min(std::max(keyW + style.CellPadding.x * 2.0f + 8.0f * s, total * 0.22f), total * 0.40f);
				const float liveW = 96.0f * s;
				if (!idx.empty() && ImGui::BeginTable("##ini", nvr ? 4 : 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_PadOuterX)) {
					ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, keyW);
					ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.0f);
					if (nvr) ImGui::TableSetupColumn("Live", ImGuiTableColumnFlags_WidthFixed, liveW);
					ImGui::TableSetupColumn("##x", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight() + 4.0f);
					if (nvr) MenuWidgets::TableHeadersRow();
					for (size_t i : idx) {
						const IniDocument::Item& it = items[i];
						const bool dup = !seen.insert(lowSec + "\n" + Lower(it.key)).second;
						const std::string* o = f.orig.Get(it.section, it.key);
						const bool changed = !dup && (!o || *o != it.value);
						ImGui::PushID((int)i);
						ImGui::TableNextRow();
						if (changed) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(MenuTheme::AccentDim()));
						ImGui::TableNextColumn();
						ImGui::AlignTextToFramePadding();
						{
							const bool cut = MenuWidgets::Ellipsized(it.key);
							const std::string desc = nvr ? Info(it.section, it.key).desc : std::string();
							if (cut || !desc.empty()) Tip(cut ? (desc.empty() ? it.key : it.key + "\n" + desc) : desc);
						}
						ImGui::TableNextColumn();
						if (dup) {
							Muted(("ignored duplicate: " + it.value).c_str());
						} else if (!nvr || !DrawTypedValue(f, it)) {
							char buf[256];
							strncpy_s(buf, it.value.c_str(), _TRUNCATE);
							ImGui::SetNextItemWidth(-FLT_MIN);
							if (ImGui::InputText("##v", buf, sizeof(buf))) f.doc.Set(it.section, it.key, buf);
						}
						if (nvr) { ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); DrawLiveCell(it); }
						ImGui::TableNextColumn();
						if (MenuWidgets::Button("x", ImVec2(ImGui::GetFrameHeight(), 0))) { doRemove = true; removeSec = it.section; removeKey = it.key; }
						Tip("Remove this key from the file.");
						ImGui::PopID();
					}
					ImGui::EndTable();
				}

				// Add key row for this section
				if (gAddKeyIn == lowSec) {
					const float avail = ImGui::GetContentRegionAvail().x;
					const float bw = ImGui::CalcTextSize("Cancel").x + style.FramePadding.x * 2.0f;
					const float keyIn = std::max(80.0f * s, avail * 0.30f);
					ImGui::SetNextItemWidth(keyIn);
					ImGui::InputTextWithHint("##ak", "key", gAddKey, sizeof(gAddKey));
					ImGui::SameLine();
					ImGui::SetNextItemWidth(std::max(60.0f * s, avail - keyIn - bw * 2.0f - style.ItemSpacing.x * 3.0f));
					const bool enter = ImGui::InputTextWithHint("##av", "value", gAddValue, sizeof(gAddValue), ImGuiInputTextFlags_EnterReturnsTrue);
					ImGui::SameLine();
					const bool canAdd = gAddKey[0] != 0;
					ImGui::BeginDisabled(!canAdd);
					if (MenuWidgets::Button("Add", ImVec2(bw, 0)) || (enter && canAdd)) { f.doc.Set(secName, gAddKey, gAddValue); gAddKey[0] = gAddValue[0] = 0; }
					ImGui::EndDisabled();
					ImGui::SameLine();
					if (MenuWidgets::Button("Cancel", ImVec2(bw, 0))) gAddKeyIn.clear();
				}
				else if (MenuWidgets::SmallButton("Add key...")) { gAddKeyIn = lowSec; gAddKey[0] = gAddValue[0] = 0; gAddSectionOpen = false; }
				ImGui::Spacing();
			}
			ImGui::PopID();
		}
		if (doRemove) f.doc.Remove(removeSec, removeKey);

		// Add NVR settings / Add section row
		ImGui::Separator();
		if (!gAddSectionOpen) {
			if (MenuWidgets::Button("Add section...")) { gAddSectionOpen = true; gAddKeyIn.clear(); gAddSection[0] = gAddKey[0] = gAddValue[0] = 0; }
			Tip("Add a section and key by name (for keys no page shows).");
		}
		else {
			const float avail = ImGui::GetContentRegionAvail().x;
			const float bw = ImGui::CalcTextSize("Cancel").x + style.FramePadding.x * 2.0f;
			const float w3 = std::max(60.0f * s, (avail - bw * 2.0f - style.ItemSpacing.x * 4.0f) / 3.0f);
			ImGui::SetNextItemWidth(w3);
			ImGui::InputTextWithHint("##as", "section", gAddSection, sizeof(gAddSection));
			ImGui::SameLine(); ImGui::SetNextItemWidth(w3);
			ImGui::InputTextWithHint("##ak2", "key", gAddKey, sizeof(gAddKey));
			ImGui::SameLine(); ImGui::SetNextItemWidth(w3);
			ImGui::InputTextWithHint("##av2", "value", gAddValue, sizeof(gAddValue));
			ImGui::SameLine();
			const bool canAdd = gAddSection[0] && gAddKey[0];
			ImGui::BeginDisabled(!canAdd);
			if (MenuWidgets::Button("Add", ImVec2(bw, 0))) { f.doc.Set(gAddSection, gAddKey, gAddValue); gAddKey[0] = gAddValue[0] = 0; gAddSectionOpen = false; }
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (MenuWidgets::Button("Cancel", ImVec2(bw, 0))) gAddSectionOpen = false;
		}
		ImGui::EndChild();
	}

	/* ------------------------------------------------------------ right pane: used by */

	void DrawUsedBy(const LocationConfig& cfg) {
		const LocationStatus& st = Data().LocStatus();
		const float s = MenuBackend::Scale();
		const int f = gSel.feature;
		const FeatureConfig& fc = cfg.Features[f];

		ImGui::BeginChild("##used", ImVec2(0, 0), ImGuiChildFlags_None);

		// defaults
		const char* defKeys[2] = { nullptr, nullptr };
		if (f == FeatureNVR || f == FeatureGameSettings) { defKeys[0] = "Exterior"; defKeys[1] = "Interior"; } else defKeys[0] = "DefaultPreset";
		bool anyDefault = false;
		for (const char* dk : defKeys) {
			if (!dk) continue;
			const std::string* v = fc.Ini.Get("Main", dk);
			if (v && Lower(*v) == Lower(gSel.preset)) {
				std::string what = !strcmp(dk, "Exterior") ? "all exteriors" : !strcmp(dk, "Interior") ? "all interiors" : "everything";
				ImGui::TextColored(MenuTheme::Accent(), "Default for %s", what.c_str());
				anyDefault = true;
			}
		}
		if (!anyDefault) Muted("Not a default preset.");

		if (!st.Target.empty()) {
			const std::string label = "Add to current location (" + st.Target + ")";
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (MenuWidgets::Button(label.c_str(), ImVec2(-FLT_MIN, 0))) AddToCurrentLocation(cfg, f, gSel.preset);
			Tip("Adds " + gSel.preset + " to [Overrides] " + st.Target + " in " + fc.IniName + " (then Save that file).");
		}

		// One row per editor ID (a cell can match through an override and a keyword): the "why"s are joined.
		struct Row { std::string id; std::string why; const MenuInstalled* info; };
		std::vector<Row> rows;
		{
			std::map<std::string, size_t> byId;
			for (const PresetUse& u : cfg.FindPresetUses((Feature)f, gSel.preset)) {
				std::string why = u.kind == PresetUse::Override ? "override in " + u.via : u.kind == PresetUse::Keyword ? "keyword in " + u.via : "alias " + u.via;
				auto it = byId.find(Lower(u.editorId));
				if (it != byId.end()) { rows[it->second].why += "; " + why; continue; }
				byId[Lower(u.editorId)] = rows.size();
				rows.push_back({ u.editorId, why, Data().FindInstalled(u.editorId) });
			}
		}
		size_t installed = 0;
		for (const Row& r : rows) if (r.info) installed++;

		ImGui::SetNextItemWidth(-FLT_MIN);
		ImGui::InputTextWithHint("##usefilter", "Filter by editor ID", gUseFilter, sizeof(gUseFilter));
		MenuWidgets::Checkbox("Show not installed", &gShowMissing);
		ImGui::SameLine();
		MenuWidgets::MutedF("%zu locations, %zu installed", rows.size(), installed);
		if (!Data().CanGoTo()) Muted("Go is off: the NVSE console interface is missing.");
		const std::string filter = Lower(gUseFilter);

		const std::string go = Data().GoStatus();
		const float footer = go.empty() ? 0.0f : ImGui::GetFrameHeightWithSpacing();
		if (rows.empty()) Muted("No location uses this preset through [Overrides], KEYWORDS or aliases.");
		else if (ImGui::BeginTable("##uses", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX, ImVec2(0, -footer))) {
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("Editor ID", ImGuiTableColumnFlags_WidthFixed, 190.0f * s);
			ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 100.0f * s);
			ImGui::TableSetupColumn("Plugin", ImGuiTableColumnFlags_WidthFixed, 150.0f * s);
			ImGui::TableSetupColumn("Why", ImGuiTableColumnFlags_WidthFixed, 260.0f * s);
			ImGui::TableSetupColumn("##go", ImGuiTableColumnFlags_WidthFixed, 56.0f * s);
			MenuWidgets::TableHeadersRow();
			int n = 0;
			for (const Row& r : rows) {
				if (!r.info && !gShowMissing) continue;
				if (!filter.empty() && Lower(r.id).find(filter) == std::string::npos) continue;
				ImGui::PushID(n++);
				ImGui::TableNextRow();
				if (!r.info) ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
				ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); CellText(r.id);
				ImGui::TableNextColumn(); CellText(!r.info ? "Not installed" : r.info->worldspace ? "Worldspace" : "Interior");
				ImGui::TableNextColumn(); CellText(r.info ? r.info->plugin : "");
				ImGui::TableNextColumn(); CellText(r.why);
				if (!r.info) ImGui::PopStyleColor();
				ImGui::TableNextColumn();
				const bool canGo = r.info && Data().CanGoTo();
				ImGui::BeginDisabled(!canGo);
				if (MenuWidgets::SmallButton("Go")) {
					if (Data().RequestGoTo(r.id)) Data().CloseMenu();
				}
				ImGui::EndDisabled();
				Tip(r.info ? "Close the menu and travel there (coc, or cow for a worldspace)." : "No cell or worldspace with this editor ID in your load order");
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		if (!go.empty()) Muted(go.c_str());
		ImGui::EndChild();
	}

	/* ------------------------------------------------------------ right pane */

	void DrawNotActive(const std::string& path) {
		if (!gSel.preset.empty() && !Data().LocPresetActive(path))
			Muted("This preset is not active here; force its weather/location to see changes.");
	}

	void DrawRight(const LocationConfig& cfg) {
		if (gSel.path.empty()) { Muted("Pick a preset or a file on the left."); return; }
		OpenFile& f = Open(gSel.path);
		const ImGuiStyle& style = ImGui::GetStyle();
		const float s = MenuBackend::Scale();
		const bool dirty = f.Dirty();

		// Title line: name on the left, unsaved marker + Save / Revert on the right.
		const float btnW = std::max(ImGui::CalcTextSize("Revert").x, ImGui::CalcTextSize("Save").x) + style.FramePadding.x * 2.0f + 20.0f * s;
		const char* unsavedText = "Unsaved changes";
		const float reserve = btnW * 2.0f + style.ItemSpacing.x + (dirty ? ImGui::CalcTextSize(unsavedText).x + style.ItemSpacing.x : 0.0f) + style.ItemSpacing.x * 2.0f;
		const float total = ImGui::GetContentRegionMax().x;
		ImGui::AlignTextToFramePadding();
		ImGui::PushFont(MenuBackend::FontSemiBold());
		MenuWidgets::Ellipsized(gSel.label, std::max(60.0f * s, ImGui::GetContentRegionAvail().x - reserve));
		ImGui::PopFont();
		ImGui::SameLine(total - (reserve - style.ItemSpacing.x * 2.0f));
		if (dirty) { ImGui::TextColored(MenuTheme::Warning(), "%s", unsavedText); ImGui::SameLine(); }
		ImGui::BeginDisabled(!dirty);
		ImGui::PushStyleColor(ImGuiCol_Button, MenuTheme::AccentDim());
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, MenuTheme::AccentHover());
		if (MenuWidgets::Button("Save", ImVec2(btnW, 0))) SaveFile(f);
		ImGui::PopStyleColor(2);
		Tip("Write this file. Preset values are in the game already; Settings.ini and feature files are read again.");
		ImGui::SameLine();
		if (MenuWidgets::Button("Revert", ImVec2(btnW, 0))) RevertFile(f);
		Tip("Throw away unsaved edits to this file; the game goes back to the file's values.");
		ImGui::EndDisabled();

		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		MenuWidgets::Ellipsized(f.path);
		ImGui::PopStyleColor();
		Tip(f.path + "\n\nEdits go to the mod that provides the file; new files go to MO2's overwrite folder.");
		if (f.missing) ImGui::TextColored(MenuTheme::Warning(), "The file does not exist (Save creates it).");
		DrawNotActive(f.path);
		MenuWidgets::StatusLine(gStatus, gStatusError);

		const bool havePreset = !gSel.preset.empty() && gSel.feature >= 0;
		if (!havePreset) gSubTab = 0;
		ImGui::Spacing();
		if (MenuWidgets::TabButton("Values", gSubTab == 0)) gSubTab = 0;
		if (havePreset) {
			ImGui::SameLine();
			if (MenuWidgets::TabButton("Used by", gSubTab == 1)) gSubTab = 1;
		}
		ImGui::Spacing();

		if (gSubTab == 1 && havePreset) DrawUsedBy(cfg);
		else DrawValues(f);
	}
}

namespace {
	void DrawEditor(const LocationConfig& cfg) {
		const ImGuiStyle& style = ImGui::GetStyle();
		const float s = MenuBackend::Scale();
		OpenFile& f = Open(gSel.path);
		const bool dirty = f.Dirty();
		gFeature = FeatureNVR;

		if (MenuWidgets::Button("< Presets")) { gEditing = false; return; }
		Tip("Back to the list of preset types and presets. Unsaved edits are kept while the game runs.");

		// right end: Duplicate, Delete, unsaved marker, Save, Revert
		const float pad = style.FramePadding.x * 2.0f + 20.0f * s;
		const float dupW = ImGui::CalcTextSize("Duplicate").x + pad, delW = ImGui::CalcTextSize("Delete").x + pad;
		const float saveW = std::max(ImGui::CalcTextSize("Revert").x, ImGui::CalcTextSize("Save").x) + pad;
		const char* unsavedText = "Unsaved changes";
		const float right = dupW + delW + saveW * 2.0f + style.ItemSpacing.x * 4.0f + (dirty ? ImGui::CalcTextSize(unsavedText).x + style.ItemSpacing.x : 0.0f);
		const float tabsW = ImGui::CalcTextSize("SettingsUsed by").x + style.FramePadding.x * 4.0f + 60.0f * s;

		ImGui::SameLine(0.0f, 16.0f * s);
		ImGui::AlignTextToFramePadding();
		ImGui::PushFont(MenuBackend::FontSemiBold());
		const float nameW = std::min(ImGui::CalcTextSize(gSel.label.c_str()).x + 1.0f, std::max(60.0f * s, ImGui::GetContentRegionAvail().x - right - tabsW));
		MenuWidgets::Ellipsized(gSel.label, nameW);
		ImGui::PopFont();
		Tip(f.path + "\n\nEdits go to the mod that provides the file; new files go to MO2's overwrite folder.");
		ImGui::SameLine(0.0f, 16.0f * s);
		if (MenuWidgets::TabButton("Settings", gSubTab == 0)) gSubTab = 0;
		ImGui::SameLine();
		if (MenuWidgets::TabButton("Used by", gSubTab == 1)) gSubTab = 1;

		ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - right));
		bool duplicate = false;
		if (MenuWidgets::Button("Duplicate", ImVec2(dupW, 0))) duplicate = true;
		ImGui::SameLine();
		if (MenuWidgets::Button("Delete", ImVec2(delW, 0))) gOpenDelete = true;
		ImGui::SameLine();
		if (dirty) { ImGui::AlignTextToFramePadding(); ImGui::TextColored(MenuTheme::Warning(), "%s", unsavedText); ImGui::SameLine(); }
		ImGui::BeginDisabled(!dirty);
		ImGui::PushStyleColor(ImGuiCol_Button, MenuTheme::AccentDim());
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, MenuTheme::AccentHover());
		if (MenuWidgets::Button("Save", ImVec2(saveW, 0))) SaveFile(f);
		ImGui::PopStyleColor(2);
		Tip("Write this file. Preset values are in the game already; Settings.ini and feature files are read again.");
		ImGui::SameLine();
		if (MenuWidgets::Button("Revert", ImVec2(saveW, 0))) RevertFile(f);
		Tip("Throw away unsaved edits to this file; the game goes back to the file's values.");
		ImGui::EndDisabled();

		if (f.missing) ImGui::TextColored(MenuTheme::Warning(), "The file does not exist (Save creates it).");
		DrawNotActive(f.path);
		MenuWidgets::StatusLine(gStatus, gStatusError);

		if (gSubTab == 1) DrawUsedBy(cfg);
		else MenuUI::DrawPresetBody(f.doc, [&f] { DrawValues(f); });

		DrawModals(cfg, SortedPresets(cfg.Features[FeatureNVR]));
		if (duplicate) DuplicatePreset(cfg);	// last: it reloads the files, which replaces cfg's contents
	}
}

namespace PresetsPage {

bool SelectPreset(int feature, const char* name) {
	const LocationConfig& cfg = Data().LocConfig();
	if (feature < 0 || feature >= FeatureCount) return false;
	auto it = cfg.Features[feature].Presets.find(Lower(name));
	if (it == cfg.Features[feature].Presets.end()) return false;
	gFeature = feature;
	Select(it->second.path, it->second.name, feature, it->second.name);
	return true;
}

void ShowSubTab(int tab) {
	gSubTab = tab;
}

void OpenFile(const std::string& path, const std::string& label, int feature, const std::string& preset) {
	if (feature >= 0) gFeature = feature;
	Select(path, label, feature, preset);
	gSubTab = 0;
}

void PushPreviews() {
	for (auto& kv : gOpen) {
		auto& f = kv.second;
		if (f.Dirty()) Data().LocPreviewPreset(f.path, f.doc.Text());
		else Data().LocEndPreview(f.path);
	}
}

void DiscardEdits() {
	gOpen.clear();
	gStatus.clear();
}

int RefreshFromDisk() {
	int changed = 0, held = 0;
	for (auto& kv : gOpen) {
		auto& f = kv.second;	// OpenFile also names a function in this namespace
		IniDocument disk;
		const bool missing = !disk.Load(f.path);
		if (missing == f.missing && (missing || disk.Text() == f.orig.Text())) continue;
		changed++;
		if (f.Dirty()) { f.diskChanged = true; held++; continue; }	// keep the user's edits; Save warns first
		f.orig = disk;
		f.doc = disk;
		f.missing = missing;
	}
	if (held) SetStatus(std::to_string(held) + " open file(s) changed on disk under unsaved edits. Revert loads the new text; Save asks first.", true);
	else if (changed) SetStatus("Loaded " + std::to_string(changed) + " file(s) changed on disk.", false);
	return changed;
}

int UnsavedCount() {
	int n = 0;
	for (auto& kv : gOpen) if (kv.second.Dirty()) n++;
	return n;
}

void Draw() {
	const LocationStatus& st = Data().LocStatus();
	if (!st.Enabled) {
		ImGui::TextWrapped("%s", st.Warning.empty() ? "Locations is not running yet, so there are no presets to manage." : st.Warning.c_str());
		return;
	}
	const LocationConfig& cfg = Data().LocConfig();
	const float s = MenuBackend::Scale();
	const ImGuiStyle& style = ImGui::GetStyle();

	if (gEditing && gSel.feature == FeatureNVR && !gSel.preset.empty() && cfg.Features[FeatureNVR].Active()) {
		DrawEditor(cfg);
		return;
	}

	const ImVec2 avail = ImGui::GetContentRegionAvail();
	const float maxLeft = std::max(160.0f, std::min(520.0f * s, avail.x * 0.55f));
	const float minLeft = std::min(220.0f * s, maxLeft);
	float leftW = std::max(minLeft, std::min(maxLeft, gLeftUnits * s));

	// Both panes use the same roomy padding.
	auto pane = [&](const char* id, float width, void (*draw)(const LocationConfig&)) {
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * s, 12.0f * s));
		ImGui::BeginChild(id, ImVec2(width, avail.y), ImGuiChildFlags_AlwaysUseWindowPadding);
		ImGui::PopStyleVar();
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * s, 8.0f * s));
		draw(cfg);
		ImGui::PopStyleVar();
		ImGui::EndChild();
	};
	pane("##pl", leftW, DrawLeft);
	if (MenuWidgets::SplitterV("##plsplit", &leftW, minLeft, maxLeft, avail.y)) gLeftUnits = leftW / s;
	pane("##pr", 0.0f, DrawRight);
	(void)style;
}

}

#ifdef NVR_DEV
// DEV ONLY - remove before publishing (see _PLAN/TEST_RUNNER.md). Test runner command "presetedit".
namespace {
	std::string							gDevPath;		// the temporary weather preset
	struct DevExpect { std::string section, key; int type; double value; };
	std::vector<DevExpect>				gDevExpect;

	bool DevFormat(std::vector<std::string>& lines) {
		struct Case { const char* name; const char* in; const char* sec1; const char* key1; const char* sec2; const char* key2; const char* want; };
		const Case cases[] = {
			{ "spaced", "[A]\r\nx = 1\r\ny = 2\r\n", "A", "z", "B", "k", "[A]\r\nx = 1\r\ny = 2\r\nz = v\r\n\r\n[B]\r\nk = v\r\n" },
			{ "tight", "[A]\nx=1\n", "A", "z", "B", "k", "[A]\nx=1\nz=v\n\n[B]\nk=v\n" },
			{ "mixed", "[A]\nx = 1\n[B]\nq=1\nr=2\n", "B", "s", "A", "y", "[A]\nx = 1\ny = v\n[B]\nq=1\nr=2\ns=v\n" },
			{ "empty", "", "A", "k", "A", "j", "[A]\r\nk=v\r\nj=v\r\n" },
			{ "existing", "[A]\nKey = 1\n", "a", "key", "A", "n", "[A]\nKey = v\nn = v\n" },
		};
		bool ok = true;
		for (const Case& c : cases) {
			IniDocument d;
			d.Parse(c.in);
			d.Set(c.sec1, c.key1, "v");
			d.Set(c.sec2, c.key2, "v");
			const bool pass = d.Text() == c.want;
			ok = ok && pass;
			std::string got = d.Text();
			for (size_t p; (p = got.find("\r")) != std::string::npos;) got.replace(p, 1, "\\r");
			for (size_t p; (p = got.find("\n")) != std::string::npos;) got.replace(p, 1, "\\n");
			lines.push_back(std::string("format ") + c.name + (pass ? " OK" : " FAILED, got: " + got));
		}
		return ok;
	}

	// Creates Weather_<current weather>.ini (refuses if it exists), adds two sections with their current values, changes one bool,
	// int and float through the typed path, saves (the save reloads the presets).
	bool DevRun(std::vector<std::string>& lines) {
		const LocationConfig& cfg = Data().LocConfig();
		const std::string weather = Data().CurrentWeather();
		if (weather.empty()) { lines.push_back("no current weather"); return false; }
		if (!cfg.Features[FeatureNVR].Active()) { lines.push_back("NVR feature off"); return false; }
		const std::string name = Data().WeatherFileName(weather, "", false);
		const std::string path = PresetPath(cfg, FeatureNVR, name);
		if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) { lines.push_back(path + " exists already: not touching it"); return false; }
		CreatePreset(Data().LocConfig(), FeatureNVR, name, nullptr);
		if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES) { lines.push_back("could not create " + path + ": " + gStatus); return false; }
		gDevPath = path;
		OpenFile& f = Open(path);
		const char* sections[2] = { "Shaders.VolumetricClouds.Main", "Shaders.PBR.Metal" };
		for (const char* sec : sections) {
			int skipped = 0;
			const int added = AddNvrKeys(f.doc, sec, nullptr, &skipped);
			lines.push_back(std::string("added ") + sec + ": " + std::to_string(added) + " keys, " + std::to_string(skipped) + " skipped");
		}
		gDevExpect.clear();
		bool have[3] = { false, false, false };
		for (const IniDocument::Item& it : f.doc.Items()) {
			const KeyInfo& k = Info(it.section, it.key);
			if (!k.ok || k.type > MenuNodeType::Float || have[k.type]) continue;
			if (_stricmp(it.key.c_str(), "Enabled") == 0) continue;	// keep the effect on
			const double live = Data().SettingF(it.section.c_str(), it.key.c_str());
			double v;
			if (k.type == MenuNodeType::Boolean) v = live != 0.0 ? 0.0 : 1.0;
			else if (k.type == MenuNodeType::Integer) v = floor(live + 0.5) + 1.0;
			else v = k.range ? k.lo + (k.hi - k.lo) * 0.37 : live * 0.5 + 0.25;
			if (k.type == MenuNodeType::Float) v = atof(FormatTyped(k.type, v).c_str());
			SetTyped(f.doc, it.section, it.key, k.type, v);
			gDevExpect.push_back({ it.section, it.key, k.type, v });
			have[k.type] = true;
			lines.push_back("typed " + it.section + " " + it.key + " = " + FormatTyped(k.type, v) + " (live " + FormatTyped(k.type, live) + ")");
		}
		SaveFile(f);
		lines.push_back("saved: " + gStatus);
		return have[0] && have[1] && have[2] && !gStatusError;
	}

	// The file on disk reads back the same keys, and the running values match (the preset applies to the current weather).
	bool DevCheck(std::vector<std::string>& lines) {
		if (gDevPath.empty()) { lines.push_back("run first"); return false; }
		IniDocument d;
		if (!d.Load(gDevPath)) { lines.push_back("could not read " + gDevPath); return false; }
		std::string text = d.Text();
		for (size_t p; (p = text.find("\r\n")) != std::string::npos;) text.replace(p, 2, " | ");
		lines.push_back("file: " + text);
		bool ok = true;
		for (const DevExpect& e : gDevExpect) {
			const std::string* v = d.Get(e.section, e.key);
			const double live = Data().SettingF(e.section.c_str(), e.key.c_str());
			const bool fileOk = v && *v == FormatTyped(e.type, e.value);
			const bool liveOk = fabs(live - e.value) <= 1e-4 * std::max(1.0, fabs(e.value));
			ok = ok && fileOk && liveOk;
			lines.push_back(e.section + " " + e.key + ": file " + (v ? *v : std::string("-")) + (fileOk ? " OK" : " WRONG") + ", live " + FormatTyped(e.type, live) + (liveOk ? " OK" : " WRONG"));
		}
		return ok;
	}

	bool DevCleanup(std::vector<std::string>& lines) {
		if (gDevPath.empty()) { lines.push_back("nothing to clean up"); return true; }
		const bool ok = DeleteFileA(gDevPath.c_str()) != 0;
		// folders the run created (no preset mod installed): removed only when empty
		for (std::string dir = gDevPath; ;) {
			const size_t cut = dir.find_last_of("\\/");
			if (cut == std::string::npos) break;
			dir = dir.substr(0, cut);
			if (Lower(dir).size() < 6 || Lower(dir).rfind("\\data") == Lower(dir).size() - 5 || !RemoveDirectoryA(dir.c_str())) break;
			lines.push_back("removed empty folder " + dir);
		}
		gOpen.erase(Lower(gDevPath));
		gSel = Selection();
		ReloadConfig();
		lines.push_back((ok ? "deleted " : "could not delete ") + gDevPath);
		gDevPath.clear();
		return ok;
	}
}

namespace PresetsPage {
bool DevTest(const std::string& mode, std::vector<std::string>& lines) {
	if (mode == "format") return DevFormat(lines);
	if (mode == "run") return DevRun(lines);
	if (mode == "check") return DevCheck(lines);
	if (mode == "cleanup") return DevCleanup(lines);
	if (mode == "show" || mode == "showempty") {	// the page as a user sees it: the test preset open on the clouds page
		if (gDevPath.empty()) { lines.push_back("run first"); return false; }
		OpenFile(gDevPath, FileName(gDevPath), FeatureNVR, FileName(gDevPath).substr(0, FileName(gDevPath).size() - 4));
		MenuUI::SelectPresetPage(mode == "show" ? "Shaders.VolumetricClouds" : "@FileKeys");
		LocationsWindow::ShowTab(0);
		Data().OpenLocationsWindow();
		return true;
	}
	lines.push_back("usage: presetedit format|run|check|show|showempty|cleanup");
	return false;
}
}
#endif
