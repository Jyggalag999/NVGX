#include "LocationsWindow.h"
#include "MenuBackend.h"
#include "MenuTheme.h"
#include "MenuData.h"
#include "MenuWidgets.h"
#include "PresetsPage.h"
#include "../../../lib/imgui/imgui.h"
#include <algorithm>

// The game headers define min/max macros.
#undef min
#undef max

namespace {
	using MenuWidgets::Tip;
	using MenuWidgets::Muted;

	int		gTab = 0;			// 0 = Presets, 1 = Current location
	bool	gShowAll = false;

	std::string FileName(const std::string& p) {
		size_t s = p.find_last_of("\\/");
		return s == std::string::npos ? p : p.substr(s + 1);
	}

	void CellText(const std::string& text) {
		if (MenuWidgets::Ellipsized(text)) Tip(text);
	}

	// Row in the "Files in use here" list: name on the left, Open on the right (jumps to the Presets tab).
	void FileRow(const std::string& label, const std::string& path, int feature, const std::string& preset, const char* tag, int& n) {
		ImGui::PushID(n++);
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::AlignTextToFramePadding();
		CellText(tag && *tag ? label + "  (" + tag + ")" : label);
		ImGui::TableNextColumn();
		const bool canOpen = Data().PresetEditor();
		ImGui::BeginDisabled(!canOpen);
		if (MenuWidgets::SmallButton("Open")) {
			PresetsPage::OpenFile(path, label, feature, preset);
			gTab = 0;
		}
		ImGui::EndDisabled();
		Tip(canOpen ? "Open this file in the Presets tab." : "The preset editor is off (Locations PresetEditor).");
		ImGui::PopID();
	}

	// The "Current location" tab: target, keywords, the files that decide it and what each feature resolved to.
	void DrawCurrentLocation() {
		const LocationStatus& st = Data().LocStatus();
		const Locations::LocationConfig& cfg = Data().LocConfig();
		const float s = MenuBackend::Scale();

		ImGui::BeginChild("##curscroll", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
		if (st.Target.empty()) {
			Muted(st.Enabled ? "No location picked yet." : "Locations is off.");
			ImGui::EndChild();
			return;
		}

		// Summary card
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * s, 10.0f * s));
		ImGui::BeginChild("##card", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
		ImGui::PopStyleVar();
		MenuWidgets::MutedF("%s", st.Interior ? "Interior cell" : "Worldspace");
		ImGui::PushFont(MenuBackend::FontSemiBold());
		ImGui::TextColored(MenuTheme::Accent(), "%s", st.Target.c_str());
		ImGui::PopFont();
		std::string kw;
		for (const std::string& k : st.Keywords) kw += (kw.empty() ? "" : ", ") + k;
		ImGui::PushTextWrapPos(0.0f);
		ImGui::Text("Keywords: %s", kw.empty() ? "none" : kw.c_str());
		ImGui::PopTextWrapPos();
		ImGui::EndChild();
		ImGui::Spacing();

		// Weather layer
		ImGui::SetNextItemOpen(true, ImGuiCond_Once);
		if (ImGui::CollapsingHeader("Weather")) {
			if (!st.WeatherLayerOn) Muted(st.Interior ? "Interior: no weather layer here." : "Weather presets are off (settings menu, Weather page, Settings tab).");
			else if (st.Weather.empty()) Muted("No current weather.");
			else {
				ImGui::Text("Current weather: %s  (%s)", st.Weather.c_str(), st.WeatherPlugin.c_str());
				std::string presets;
				for (const std::string& p : st.WeatherPresets) presets += (presets.empty() ? "" : " > ") + p;
				ImGui::PushTextWrapPos(0.0f);
				if (presets.empty()) Muted(("No preset for this weather (Weather_" + st.Weather + "). Only the location presets apply.").c_str());
				else ImGui::Text("Weather presets (on top of the location, later wins): %s", presets.c_str());
				ImGui::PopTextWrapPos();
				if (st.WeatherBlending) ImGui::Text("Blending: %.0f%% (%s)", st.WeatherBlendT * 100.0f, st.WeatherFollowsGame ? "following the sky's transition" : "BlendSeconds");
				else Muted("Not blending.");
				if (st.TimeSlotsOn) {
					std::string hours;
					char buf[48];
					for (size_t i = 0; i < st.SlotNames.size() && i < st.SlotStarts.size(); i++) {
						snprintf(buf, sizeof(buf), "%s%s %.2f", hours.empty() ? "" : ", ", st.SlotNames[i].c_str(), st.SlotStarts[i]);
						hours += buf;
					}
					ImGui::Text("Time slots: %s -> %s, %.0f%% of the way%s", st.SlotA.c_str(), st.SlotB.c_str(), st.TimeT * 100.0f, st.Preview.empty() ? "" : " (menu preview)");
					auto list = [](const std::vector<std::string>& v) { std::string s; for (auto& p : v) s += (s.empty() ? "" : " > ") + p; return s.empty() ? std::string("none") : s; };
					ImGui::PushTextWrapPos(0.0f);
					ImGui::Text("Slot presets: %s: %s; %s: %s", st.SlotA.c_str(), list(st.SlotPresetsA).c_str(), st.SlotB.c_str(), list(st.SlotPresetsB).c_str());
					Muted(("Slot start hours: " + hours).c_str());
					ImGui::PopTextWrapPos();
				}
			}
			static std::string dumpMsg;
			if (MenuWidgets::Button("Dump weathers")) { Data().DumpWeathers(dumpMsg); }
			Tip("Write every weather of the load order to Data\\KEYWORDS\\NVR_Weathers.ini, grouped by the plugin that created it (WeatherID=Weather_WeatherID). Edit the right side to point many weathers at one NVR preset. A re-dump keeps every line and only adds new weathers.");
			if (!dumpMsg.empty()) { ImGui::PushTextWrapPos(0.0f); Muted(dumpMsg.c_str()); ImGui::PopTextWrapPos(); }
			ImGui::Spacing();
		}

		// Time slots of this location: <preset>_<slot> files next to the location's own preset
		ImGui::SetNextItemOpen(true, ImGuiCond_Once);
		if (ImGui::CollapsingHeader("Time slots of this location")) {
			static std::string slotMsg, pick;	// pick: the slot chosen while time slots are not running yet
			static bool slotMsgError = false;
			const bool timeSlots = Data().TimeSlotsEnabled();
			const std::string& top = st.LocationTopPreset;
			if (!timeSlots) Muted("Time slots are off (settings menu, Weather page, Time slots).");
			else if (top.empty()) Muted("This location has no preset to attach slot presets to.");
			else {
				ImGui::PushTextWrapPos(0.0f);
				ImGui::Text("Slot presets of %s sit right above it and under the weather presets: %s_Dawn, %s_Day, %s_Dusk, %s_Night (and _Midday, _LateNight when those hours are set).", top.c_str(), top.c_str(), top.c_str(), top.c_str(), top.c_str());
				ImGui::PopTextWrapPos();
				if (st.TimeSlotsOn) pick = st.Preview;
				else if (pick == "Plain") pick.clear();
				ImGui::SetNextItemWidth(160.0f * s);
				if (ImGui::BeginCombo("##locslot", pick.empty() ? "Time of day" : pick.c_str())) {
					std::vector<std::string> items = { "" };
					if (st.TimeSlotsOn) items.push_back("Plain");
					items.insert(items.end(), st.SlotNames.begin(), st.SlotNames.end());
					for (const std::string& it : items) {
						if (ImGui::Selectable(it.empty() ? "Time of day" : it.c_str(), it == pick)) { pick = it; if (st.TimeSlotsOn) Data().SetSlotPreview(it); }
					}
					ImGui::EndCombo();
				}
				Tip("Pick a slot to show its values while the menu is open, change values on any effect page, then save. Plain = no slot preset. Time of day = normal, nothing to save.");
				const bool isSlot = !pick.empty() && pick != "Plain";
				const std::string fileName = top + "_" + pick;
				ImGui::SameLine();
				ImGui::BeginDisabled(!isSlot);
				if (MenuWidgets::Button(isSlot ? ("Save slot preset for " + top).c_str() : "Save slot preset")) {
					std::string msg;
					slotMsgError = !Data().SaveLocationSlotPreset(pick, msg);
					slotMsg = msg;
				}
				ImGui::EndDisabled();
				Tip(isSlot ? "Writes " + fileName + ".ini in the NVR preset folder with the NVR values you changed since the slot's values were shown. It works in interiors too, and with weather presets off." : std::string("Pick a slot first."));
				auto list = [](const std::vector<std::string>& v) { std::string out; for (auto& p : v) out += (out.empty() ? "" : " > ") + p; return out.empty() ? std::string("none") : out; };
				if (st.TimeSlotsOn) {
					ImGui::PushTextWrapPos(0.0f);
					ImGui::Text("Location slot presets now: %s: %s; %s: %s", st.SlotA.c_str(), list(st.LocationSlotPresetsA).c_str(), st.SlotB.c_str(), list(st.LocationSlotPresetsB).c_str());
					ImGui::PopTextWrapPos();
				}
				if (isSlot) {
					auto p = cfg.Features[Locations::FeatureNVR].Presets.find(Locations::Lower(fileName));
					if (p != cfg.Features[Locations::FeatureNVR].Presets.end()) {
						int n = 0;
						if (ImGui::BeginTable("##slotfile", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_PadOuterX)) {
							ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch, 1.0f);
							ImGui::TableSetupColumn("##open", ImGuiTableColumnFlags_WidthFixed, 64.0f * s);
							FileRow(std::string(cfg.Features[Locations::FeatureNVR].PresetFolder) + "\\" + FileName(p->second.path), p->second.path, Locations::FeatureNVR, p->second.name, "slot preset", n);
							ImGui::EndTable();
						}
					}
					else Muted((fileName + ".ini does not exist yet. Save creates it.").c_str());
				}
				if (!slotMsg.empty()) {
					ImGui::PushTextWrapPos(0.0f);
					if (slotMsgError) ImGui::TextColored(MenuTheme::Warning(), "%s", slotMsg.c_str());
					else ImGui::TextUnformatted(slotMsg.c_str());
					ImGui::PopTextWrapPos();
				}
			}
			ImGui::Spacing();
		}

		// Files in use here
		ImGui::SetNextItemOpen(true, ImGuiCond_Once);
		if (ImGui::CollapsingHeader("Files in use here")) {
			Muted(("Everything that decides the presets of " + st.Target).c_str());
			if (ImGui::BeginTable("##files", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_PadOuterX)) {
				ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch, 1.0f);
				ImGui::TableSetupColumn("##open", ImGuiTableColumnFlags_WidthFixed, 64.0f * s);
				int n = 0;
				FileRow("Settings.ini", cfg.SettingsPath, -1, "", "", n);
				for (int f = 0; f < Locations::FeatureCount; f++) {
					const Locations::FeatureConfig& fc = cfg.Features[f];
					const Locations::Resolution& r = st.Features[f];
					if (!fc.Active() || !r.valid) continue;
					FileRow(fc.IniName, fc.IniPath, f, "", fc.Name, n);
					for (size_t i = 0; i < r.stack.size(); i++) {
						auto p = fc.Presets.find(Locations::Lower(r.stack[i]));
						if (p == fc.Presets.end()) continue;
						FileRow(std::string(fc.PresetFolder) + "\\" + FileName(p->second.path), p->second.path, f, p->second.name, i == 0 ? "default" : "", n);
					}
				}
				for (const std::string& k : cfg.KeywordFilesFor(st.Target)) {
					ImGui::TableNextRow();
					ImGui::TableNextColumn();
					ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
					CellText("KEYWORDS\\" + k + "  (read only)");
					ImGui::PopStyleColor();
					ImGui::TableNextColumn();
				}
				ImGui::EndTable();
			}
			ImGui::Spacing();
		}

		MenuWidgets::Checkbox("Show values from the default preset too", &gShowAll);

		for (int f = 0; f < Locations::FeatureCount; f++) {
			const Locations::Resolution& r = st.Features[f];
			const char* name = Data().FeatureName(f);
			ImGui::PushID(f);
			ImGui::SetNextItemOpen(true, ImGuiCond_Once);
			ImGui::PushFont(MenuBackend::FontSemiBold());
			const bool open = ImGui::CollapsingHeader(name);
			ImGui::PopFont();
			if (open) {
				if (!r.valid) {
					const std::string& why = (f == Locations::FeatureLighting && !st.LightingNote.empty()) ? st.LightingNote : r.reason;
					Muted(("Not used: " + (why.empty() ? std::string("nothing to do") : why)).c_str());
				}
				else {
					std::string stack;
					for (const std::string& p : r.stack) stack += (stack.empty() ? "" : " > ") + p;
					ImGui::PushTextWrapPos(0.0f);
					ImGui::Text("Presets (later wins): %s", stack.c_str());
					ImGui::PopTextWrapPos();
					if (!st.Applied[f]) Muted("Same presets as before, nothing was written.");
					if (ImGui::BeginTable("##loc", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) {
						ImGui::TableSetupColumn("Setting", ImGuiTableColumnFlags_WidthStretch, 2.2f);
						ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.2f);
						ImGui::TableSetupColumn("From preset", ImGuiTableColumnFlags_WidthStretch, 1.6f);
						MenuWidgets::TableHeadersRow();
						int shown = 0;
						for (const Locations::ResolvedValue& v : r.values) {
							if (!gShowAll && v.source == r.defaultPreset) continue;
							shown++;
							ImGui::TableNextRow();
							ImGui::TableNextColumn(); CellText(v.section + " : " + v.key);
							ImGui::TableNextColumn(); CellText(v.value);
							ImGui::TableNextColumn(); CellText(v.source);
						}
						if (!shown) {
							ImGui::TableNextRow();
							ImGui::TableNextColumn();
							ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
							ImGui::TextUnformatted("Only the default preset's values apply here.");
							ImGui::PopStyleColor();
						}
						ImGui::EndTable();
					}
				}
				ImGui::Spacing();
			}
			ImGui::PopID();
		}
		ImGui::EndChild();
	}

	// Read the files from disk again; unsaved editor changes go.
	void Reload() {
		PresetsPage::DiscardEdits();
		Data().LocReload();
	}

	// Fixed bar: title, tabs, unsaved marker and Reload.
	void DrawHeaderBar(bool presetsTab) {
		const ImGuiStyle& style = ImGui::GetStyle();
		const float s = MenuBackend::Scale();
		const float barH = ImGui::GetFrameHeight() + style.WindowPadding.y * 2.0f;
		ImGui::BeginChild("##lochdr", ImVec2(0, barH), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

		ImGui::AlignTextToFramePadding();
		ImGui::PushFont(MenuBackend::FontSemiBold());
		ImGui::TextUnformatted("Locations");
		ImGui::PopFont();
		ImGui::SameLine(0.0f, 28.0f * s);
		if (presetsTab) {
			if (MenuWidgets::TabButton("Presets", gTab == 0)) gTab = 0;
			ImGui::SameLine();
		}
		if (MenuWidgets::TabButton("Current location", gTab == 1)) gTab = 1;

		const int unsaved = PresetsPage::UnsavedCount();
		const float bw = ImGui::CalcTextSize("Reload").x + style.FramePadding.x * 2.0f + 24.0f * s;
		char text[64] = {};
		if (unsaved) snprintf(text, sizeof(text), "%d file%s unsaved", unsaved, unsaved == 1 ? "" : "s");
		const float right = bw + (unsaved ? ImGui::CalcTextSize(text).x + style.ItemSpacing.x * 2.0f : 0.0f);
		ImGui::SameLine(ImGui::GetContentRegionMax().x - right);
		if (unsaved) {
			ImGui::AlignTextToFramePadding();
			ImGui::TextColored(MenuTheme::Warning(), "%s", text);
			Tip("Edited preset files that are not saved yet. They are kept while the game runs.");
			ImGui::SameLine(0, style.ItemSpacing.x * 2.0f);
		}
		if (MenuWidgets::Button("Reload", ImVec2(bw, 0))) {
			if (unsaved) ImGui::OpenPopup("Reload presets");
			else Reload();
		}
		Tip("Re-read the preset files from disk (for edits made outside the menu). Unsaved menu edits are lost.");
		ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
		if (ImGui::BeginPopupModal("Reload presets", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
			ImGui::Text("%s. Reload throws those edits away.", text);
			if (MenuWidgets::Button("Reload", ImVec2(bw, 0))) { Reload(); ImGui::CloseCurrentPopup(); }
			ImGui::SameLine();
			if (MenuWidgets::Button("Cancel", ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
		ImGui::EndChild();
	}
}

void LocationsWindow::OnOpened() {
}

void LocationsWindow::ShowTab(int tab) {
	gTab = tab;
}

void LocationsWindow::Draw() {
	ImGuiIO& io = ImGui::GetIO();
	const float s = MenuBackend::Scale();

	// Escape closes the window unless a text field or a dialog is in use.
	if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !io.WantTextInput && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
		Data().CloseMenu();
		return;
	}

	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x * 0.70f, io.DisplaySize.y * 0.80f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(900.0f * s, io.DisplaySize.x), std::min(560.0f * s, io.DisplaySize.y)), ImVec2(io.DisplaySize.x, io.DisplaySize.y));

	ImGui::Begin("Locations##nvr", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

	const LocationStatus& st = Data().LocStatus();
	if (!st.Enabled) {
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextColored(MenuTheme::Warning(), "%s", st.Warning.empty() ? "Locations is not running yet." : st.Warning.c_str());
		ImGui::PopTextWrapPos();
	}
	else {
		const bool presetsTab = Data().PresetEditor();
		if (!presetsTab && gTab == 0) gTab = 1;
		DrawHeaderBar(presetsTab);
		if (gTab == 0) {
			ImGui::BeginChild("##presets", ImVec2(0, 0), ImGuiChildFlags_None);
			PresetsPage::Draw();
			ImGui::EndChild();
		}
		else DrawCurrentLocation();
		PresetsPage::PushPreviews();	// unsaved preset edits show in the game at once
	}

	ImGui::End();
}
