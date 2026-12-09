#pragma once
/*
* DEV ONLY (NVR_DEV): hot reload of the preset INIs and the settings toml.
*
* Every 500 ms the modified time and size of the Cartographer INIs (Settings.ini, the feature INIs, every preset
* folder), Data\KEYWORDS\*.ini and the settings toml are checked. Once a change has held for one more check (the
* writer is done), the files are read again: presets through LocationManager::Reload (blended, like a location
* change), the toml through Config.Init + LoadSettings, with effects switched on/off to match. The preset editor
* takes the new text for open files without unsaved edits.
*
* Nothing reloads while the settings menu has unsaved edits (LocationManager::HasMenuEdits) (they would be lost); it waits until they are saved
* or reverted. Edits made through the menu also land here (one extra, harmless reload).
*/

namespace HotReload {
	void Update();	// every frame, main thread (ShaderManager::UpdateConstants)
}
