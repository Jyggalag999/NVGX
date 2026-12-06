#pragma once
#include <string>
#include <vector>
#include <functional>

namespace Locations { class IniDocument; }

namespace MenuUI {
	// Draws the settings window for one frame (the menu is open and an ImGui frame has been started).
	void		Draw();
	// Called when the menu opens: rebuilds the sidebar and the cached values.
	void		OnOpened();
	// Saves the settings file (also used by the KeySave hotkey).
	void		Save();
	// Shows a page by path ("Shaders.Bloom", "@Performance", "@Locations", "@Style"). Used by the preview program.
	void		SelectPage(const char* path);
	// The settings window's sidebar and pages, editing a preset INI (preset editor, inside the current window).
	// drawFileKeys draws the "All keys in the file" page.
	void		DrawPresetBody(Locations::IniDocument& doc, const std::function<void()>& drawFileKeys);
	// The page DrawPresetBody shows ("Shaders.Bloom", "@FileKeys"). Used by the preview program.
	void		SelectPresetPage(const char* path);
	// Starts the key capture of one binding on the Keybinds page (preview program).
	void		BeginRebind(const char* key);
#ifdef NVR_DEV
	// Dev build only: drives the pages' own write path and reads back (pages|features|sun|style|lut). One line per finding in out.
	bool		DevRoundTrip(const std::string& what, std::vector<std::string>& out);
	// Dev build only: writes one value the way a page's slider does (SetSetting, reload next frame, page rebuilt).
	bool		DevSet(const std::string& section, const std::string& key, const std::string& value);
#endif
}
