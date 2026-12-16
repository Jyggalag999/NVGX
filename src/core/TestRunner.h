#pragma once
/*
* DEV ONLY - remove before publishing (see _PLAN/TEST_RUNNER.md).
*
* Test runner: plays a test script from Data\NVR_Tests\<[_Main.Develop.Main] TestScript> once per game session,
* line by line with waits, so in-game tests run back to back without typing. Off while TestScript is empty.
* Every step is logged as "[Test] ..." in NVGX.log; screenshots (effects output, no HUD) go to
* Data\NVR_Tests\shots. tools/TestRunner/nvr_test_report.py turns the log and shots into a report.
*
* Script lines (# = comment):
*   echo <text>                      log a marker
*   wait <seconds>                   real time
*   set <Section> <Key> <value>      NVR setting (bool/int/float/string by the setting's type)
*   console <line>                   any console command (fw, set GameHour to 17, coc ...)
*   reload                           Locations: re-read the Cartographer files and re-apply
*   screenshot <name>                save the next frame to shots\<name>.png
*   burst <name> <n> [every] [crop]  record n frames (every k-th) without stalling, then save shots\<name>_NN.png (1280x720; crop = 1:1 bottom centre)
*   compare <a> <b> [same|differ]    note for the report: compare two screenshots
*   expect <text>                    note for the report: the log since the last step must contain <text>
*   end                              stop here
* Other commands can be added by features with TestRunner::Register.
*/

#include <functional>

struct IDirect3DSurface9;

class TestRunner {
public:
	typedef std::function<bool(const std::vector<std::string>& args, std::string& message)> Command;

	static void Update();									// main loop, every frame
	static void OnUIRendered();	// after the ImGui menu is drawn (screenshots named menu*)
	static void OnFrameRendered(IDirect3DSurface9* apSurface);	// after the effects, before the HUD
	static void Register(const char* asName, const Command& aCommand);
	static bool Running();
};
