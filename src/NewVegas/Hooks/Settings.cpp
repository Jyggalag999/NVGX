#pragma once

bool getDXVKPresent(); // RenderManager.cpp

// Transparency multisampling (bTransparencyMultisampling:Display with MSAA) makes the game turn alpha testing into
// alpha-to-coverage. Under DXVK that becomes Vulkan alpha-to-coverage, which turns every partly transparent texel of
// grass, leaves, hair and fences into a dithered screen-door pattern. With DisableTMSAAWithDXVK the game reads 0 for
// that setting when d3d9.dll is DXVK, so it keeps plain alpha testing. Checked once; the INI value is never changed.
static bool TMSAAOverridden() {
	static int State = -1;
	if (State < 0) State = (TheSettingManager->SettingsMain.Main.DisableTMSAAWithDXVK && getDXVKPresent()) ? 1 : 0;
	return State == 1;
}

bool (__thiscall* ReadSetting)(INISettingCollection*, GameSetting*) = (bool (__thiscall*)(INISettingCollection*, GameSetting*))Hooks::ReadSetting;
bool __fastcall ReadSettingHook(INISettingCollection* This, UInt32 edx, GameSetting* Setting) {

	bool r = (*ReadSetting)(This, Setting);

	if (!strcmp(Setting->Name, "iLocation X:Display") || !strcmp(Setting->Name, "iLocation Y:Display"))
		Setting->iValue = 0;
	else if (!strcmp(Setting->Name, "bFull Screen:Display"))
		TheSettingManager->SetWindowedMode(Setting->iValue);
	else if (!strcmp(Setting->Name, "SIntroSequence:General") && TheSettingManager->SettingsMain.Main.ReplaceIntro)
		Setting->pValue = (char*)IntroMovie;
	else if (!strcmp(Setting->Name, "SMainMenuMovie:General") && TheSettingManager->SettingsMain.Main.ReplaceIntro)
		Setting->pValue = (char*)MainMenuMovie;
	else if ((!strcmp(Setting->Name, "SMainMenuMusic:General") || !strcmp(Setting->Name, "STitleMusic:Loading")) && TheSettingManager->SettingsMain.Main.ReplaceIntro)
		Setting->pValue = (char*)MainMenuMusic;
	else if (!strcmp(Setting->Name, "bDoCanopyShadowPass:Display") || !strcmp(Setting->Name, "bDoActorShadows:Display") || !strcmp(Setting->Name, "iActorShadowCountExt:Display") || !strcmp(Setting->Name, "iActorShadowCountInt:Display"))
		Setting->iValue = 0;
	else if (!strcmp(Setting->Name, "iMultiSample:Display") && Setting->iValue < 2 && TheSettingManager->SettingsMain.Main.ForceMSAA)
		Setting->iValue = 2;
	else if (!strcmp(Setting->Name, "bTransparencyMultisampling:Display") && Setting->iValue && TMSAAOverridden()) {
		Setting->iValue = 0;
		Logger::Log("DXVK found: transparency multisampling off for this session (DisableTMSAAWithDXVK), so alpha-tested grass and foliage are not dithered.");
	}
	else if (!strcmp(Setting->Name, "bDoHighDynamicRange:BlurShaderHDR"))
		Setting->iValue = 1;
	else if (!strcmp(Setting->Name, "bUseBlurShader:BlurShader"))
		Setting->iValue = 0;
	else if (!strcmp(Setting->Name, "bUseWaterHiRes:Water"))
		Setting->iValue = 1;
	else if (!strcmp(Setting->Name, "bForceHighDetailReflections:Water"))
		Setting->iValue = 0;
	return r;

}

bool (__thiscall* WriteSetting)(INISettingCollection*, GameSetting*) = (bool (__thiscall*)(INISettingCollection*, GameSetting*))Hooks::WriteSetting;
bool __fastcall WriteSettingHook(INISettingCollection* This, UInt32 edx, GameSetting* Setting) {

	if (!strcmp(Setting->Name, "fNearDistance:Display") || !strcmp(Setting->Name, "fNear1stPersonDistance:Display"))
		return true;
	else if (!strcmp(Setting->Name, "fDefaultFOV:Display") || !strcmp(Setting->Name, "fDefaultWorldFOV:Display") || !strcmp(Setting->Name, "fDefault1stPersonFOV:Display") || !strcmp(Setting->Name, "fPipboy1stPersonFOV:Display"))
		return true;
	else if (!strcmp(Setting->Name, "fLODFadeOutMultActors:LOD") || !strcmp(Setting->Name, "fLODFadeOutMultItems:LOD") || !strcmp(Setting->Name, "fLODFadeOutMultObjects:LOD"))
		return true;
	else if (!strcmp(Setting->Name, "SIntroSequence:General") || !strcmp(Setting->Name, "SMainMenuMovie:General") || !strcmp(Setting->Name, "SMainMenuMusic:General") || !strcmp(Setting->Name, "STitleMusic:Loading"))
		return true;
	else if (!strcmp(Setting->Name, "bTransparencyMultisampling:Display") && TMSAAOverridden())
		return true; // keep the user's INI value: the 0 is only for this session
	return (*WriteSetting)(This, Setting);
	
}

void MainMenuMusicFix(char* DestinationBuffer, size_t Size, char* SourceBuffer) {

	char Buffer[64] = { NULL };

	strcpy(Buffer, "Data\\Music\\Special\\");
	strcat(Buffer, MainMenuMusic);
	strcat(Buffer, ".mp3");
	strcpy(DestinationBuffer, Buffer);

}