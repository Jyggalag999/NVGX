#pragma once

#include <string>
#include <vector>

// The "Presets" page of the settings menu: create, edit, save and delete the Cartographer-format preset INIs
// that Locations uses, see where a preset is used and jump to those locations.
namespace PresetsPage {
	// Draws the page body (inside the content child window).
	void		Draw();
	// Number of files with edits that are not saved yet.
	int			UnsavedCount();
	// Shows unsaved preset edits in the game (call once per frame while the window draws).
	void		PushPreviews();
	// Throws away every unsaved edit and forgets the loaded files, so they are read from disk again.
	void		DiscardEdits();
	// Files changed on disk: open files without unsaved edits take the new text, files with edits are flagged so
	// Save warns before overwriting. Returns how many open files changed.
	int			RefreshFromDisk();
	// Selects a preset of a feature (used by the preview program); false if it does not exist.
	bool		SelectPreset(int feature, const char* name);
	// Selects a file (feature ini, Settings.ini or a preset) for editing; feature -1 = Settings.ini.
	// Right pane tab: 0 = Values, 1 = Used by (preview program).
	void		ShowSubTab(int tab);
	void		OpenFile(const std::string& path, const std::string& label, int feature, const std::string& preset);
#ifdef NVR_DEV
	// DEV ONLY (test runner "presetedit"): format|run|check|show|showempty|cleanup, see PresetsPage.cpp.
	bool		DevTest(const std::string& mode, std::vector<std::string>& lines);
#endif
}
