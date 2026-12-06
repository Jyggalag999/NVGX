#include "CellProfiler.h"
#include "WeatherClass.h"
static CommandParam SetCustomConstantParams[5] = {

	{ "string",	CommandParam::ParamType::kParamType_String, 0 },
	{ "float",  CommandParam::ParamType::kParamType_Float,  0 },
	{ "float",  CommandParam::ParamType::kParamType_Float,  0 },
	{ "float",  CommandParam::ParamType::kParamType_Float,  0 },
	{ "float",  CommandParam::ParamType::kParamType_Float,  0 },

};

static CommandParam SetExtraEffectEnabledParams[2] = {

	{ "string",	CommandParam::ParamType::kParamType_String,  0 },
	{ "int",	CommandParam::ParamType::kParamType_Integer, 0 },

};

static CommandParam GetSettingParams[2] = {

	{ "string",	CommandParam::ParamType::kParamType_String, 0 },
	{ "string",	CommandParam::ParamType::kParamType_String, 0 },

};

static CommandParam SetSettingParams[3] = {

	{ "string",	CommandParam::ParamType::kParamType_String, 0 },
	{ "string",	CommandParam::ParamType::kParamType_String, 0 },
	{ "float",  CommandParam::ParamType::kParamType_Float,  0 },

};

static CommandParam ForceRainParams[1] = {

	{ "int",	CommandParam::ParamType::kParamType_Integer, 0 },

};

static CommandParam CameraTranslateParams[4] = {
	
	{ "objectRef",	CommandParam::ParamType::kParamType_ObjectRef, 0 },
	{ "float",		CommandParam::ParamType::kParamType_Float, 0 },
	{ "float",		CommandParam::ParamType::kParamType_Float, 0 },
	{ "float",		CommandParam::ParamType::kParamType_Float, 0 },
	
};

static CommandParam CameraTranslateToPositionParams[3] = {

	{ "float",		CommandParam::ParamType::kParamType_Float, 0 },
	{ "float",		CommandParam::ParamType::kParamType_Float, 0 },
	{ "float",		CommandParam::ParamType::kParamType_Float, 0 },

};

static bool CommandExecuter_IsThirdPerson(CommandArgs Args) {

	TheCommandManager->Commands.IsThirdPerson(Args.result);
	return true;

}

static bool CommandExecuter_GetVersion(CommandArgs Args) {

	TheCommandManager->Commands.GetVersion(Args.result);
	return true;

}

static bool CommandExecuter_GetLocationName(CommandArgs Args) {

	TheCommandManager->Commands.GetLocationName(Args.result);
	return true;

}

static bool CommandExecuter_SetExtraEffectEnabled(CommandArgs Args) {

	char Name[80];
	int Value;

	if (Pointers::Functions::ExtractArgs(Args.paramInfo, Args.arg1, Args.opcodeOffset, Args.thisObj, Args.Obj, Args.scriptObj, Args.eventList, &Name, &Value)) TheCommandManager->Commands.SetExtraEffectEnabled(Args.result, Name, Value);
	return true;

}

static bool CommandExecuter_SetCustomConstant(CommandArgs Args) {

	char Name[80];
	D3DXVECTOR4 Value;
	
	if (Pointers::Functions::ExtractArgs(Args.paramInfo, Args.arg1, Args.opcodeOffset, Args.thisObj, Args.Obj, Args.scriptObj, Args.eventList, &Name, &Value.x, &Value.y, &Value.z, &Value.w)) TheCommandManager->Commands.SetCustomConstant(Args.result, Name, &Value);
	return true;

}

static bool CommandExecuter_GetWeatherName(CommandArgs Args) {

	TheCommandManager->Commands.GetWeatherName(Args.result);
	return true;

}

static bool CommandExecuter_GetSetting(CommandArgs Args) {

	char Section[40];
	char Key[40];

	if (Pointers::Functions::ExtractArgs(Args.paramInfo, Args.arg1, Args.opcodeOffset, Args.thisObj, Args.Obj, Args.scriptObj, Args.eventList, &Section, &Key)) TheCommandManager->Commands.GetSetting(Args.result, Section, Key);
	return true;

}

static bool CommandExecuter_SetSetting(CommandArgs Args) {

	char Section[40];
	char Key[40];
	float Value;

	if (Pointers::Functions::ExtractArgs(Args.paramInfo, Args.arg1, Args.opcodeOffset, Args.thisObj, Args.Obj, Args.scriptObj, Args.eventList, &Section, &Key, &Value)) TheCommandManager->Commands.SetSetting(Args.result, Section, Key, Value);
	return true;

}

static bool CommandExecuter_CameraTranslate(CommandArgs Args) {

	TESObjectREFR* Ref;
	NiPoint3 Value;

	if (Pointers::Functions::ExtractArgs(Args.paramInfo, Args.arg1, Args.opcodeOffset, Args.thisObj, Args.Obj, Args.scriptObj, Args.eventList, &Ref, &Value.x, &Value.y, &Value.z)) TheCommandManager->Commands.CameraTranslate(Args.result, Ref, &Value);
	return true;

}

static bool CommandExecuter_CameraRotate(CommandArgs Args) {

	TESObjectREFR* Ref;
	NiPoint3 Value;

	if (Pointers::Functions::ExtractArgs(Args.paramInfo, Args.arg1, Args.opcodeOffset, Args.thisObj, Args.Obj, Args.scriptObj, Args.eventList, &Ref, &Value.z, &Value.x, &Value.y)) TheCommandManager->Commands.CameraRotate(Args.result, Ref, &Value);
	return true;

}

static bool CommandExecuter_CameraTranslateToPosition(CommandArgs Args) {

	NiPoint3 Value;

	if (Pointers::Functions::ExtractArgs(Args.paramInfo, Args.arg1, Args.opcodeOffset, Args.thisObj, Args.Obj, Args.scriptObj, Args.eventList, &Value.x, &Value.y, &Value.z)) TheCommandManager->Commands.CameraTranslateToPosition(Args.result, &Value);
	return true;

}

static bool CommandExecuter_CameraRotateToPosition(CommandArgs Args) {

	NiPoint3 Value;

	if (Pointers::Functions::ExtractArgs(Args.paramInfo, Args.arg1, Args.opcodeOffset, Args.thisObj, Args.Obj, Args.scriptObj, Args.eventList, &Value.z, &Value.x, &Value.y)) TheCommandManager->Commands.CameraRotateToPosition(Args.result, &Value);
	return true;

}

static bool CommandExecuter_CameraLookAt(CommandArgs Args) {

	TESObjectREFR* Ref;
	NiPoint3 Value;

	if (Pointers::Functions::ExtractArgs(Args.paramInfo, Args.arg1, Args.opcodeOffset, Args.thisObj, Args.Obj, Args.scriptObj, Args.eventList, &Ref, &Value.x, &Value.y, &Value.z)) TheCommandManager->Commands.CameraLookAt(Args.result, Ref, &Value);
	return true;

}

static bool CommandExecuter_CameraLookAtPosition(CommandArgs Args) {

	NiPoint3 Value;

	if (Pointers::Functions::ExtractArgs(Args.paramInfo, Args.arg1, Args.opcodeOffset, Args.thisObj, Args.Obj, Args.scriptObj, Args.eventList, &Value.x, &Value.y, &Value.z)) TheCommandManager->Commands.CameraLookAtPosition(Args.result, &Value);
	return true;

}

static bool CommandExecuter_CameraReset(CommandArgs Args) {

	TheCommandManager->Commands.CameraReset(Args.result);
	return true;

}

static bool CommandExecuter_ForceRain(CommandArgs Args) {

	int On;

	if (Pointers::Functions::ExtractArgs(Args.paramInfo, Args.arg1, Args.opcodeOffset, Args.thisObj, Args.Obj, Args.scriptObj, Args.eventList, &On)) TheCommandManager->Commands.ForceRain(Args.result, On);
	return true;

}

static CommandInfo CommandInfo_GetVersion					= { CommandPrefix"GetVersion", "", 0, "Returns the plugin version (console command only)", 0, 0, NULL, CommandExecuter_GetVersion, NULL, NULL, 0 };
static CommandInfo CommandInfo_GetLocationName				= { CommandPrefix"GetLocationName", "", 0, "Gets the name of the current worldspace and current cell(console command only)", 0, 0, NULL, CommandExecuter_GetLocationName, NULL, NULL, 0 };
static CommandInfo CommandInfo_SetExtraEffectEnabled		= { CommandPrefix"SetExtraEffectEnabled", "", 0, "Enables or disables a custom effect", 0, 2, SetExtraEffectEnabledParams, CommandExecuter_SetExtraEffectEnabled, NULL, NULL, 0 };
static CommandInfo CommandInfo_SetCustomConstant			= { CommandPrefix"SetCustomConstant", "", 0, "Sets the value of a custom shader constant", 0, 5, SetCustomConstantParams, CommandExecuter_SetCustomConstant, NULL, NULL, 0 };
static CommandInfo CommandInfo_GetWeatherName				= { CommandPrefix"GetWeatherName", "", 0, "Returns the plugin version (console command only)", 0, 0, NULL, CommandExecuter_GetWeatherName, NULL, NULL, 0 };
static CommandInfo CommandInfo_GetSetting					= { CommandPrefix"GetSetting", "", 0, "Gets a configuration setting", 0, 2, GetSettingParams, CommandExecuter_GetSetting, NULL, NULL, 0 };
static CommandInfo CommandInfo_SetSetting					= { CommandPrefix"SetSetting", "", 0, "Sets a configuration setting", 0, 3, SetSettingParams, CommandExecuter_SetSetting, NULL, NULL, 0 };
static CommandInfo CommandInfo_CameraTranslate				= { CommandPrefix"CameraTranslate", "", 0, "Translates the camera position in relation of the ref", 0, 4, CameraTranslateParams, CommandExecuter_CameraTranslate, NULL, NULL, 0 };
static CommandInfo CommandInfo_CameraRotate					= { CommandPrefix"CameraRotate", "", 0, "Rotates the camera in relation of the ref (yaw, pitch, roll)", 0, 4, CameraTranslateParams, CommandExecuter_CameraRotate, NULL, NULL, 0 };
static CommandInfo CommandInfo_CameraTranslateToPosition	= { CommandPrefix"CameraTranslateToPosition", "", 0, "Translates the camera position in the world", 0, 3, CameraTranslateToPositionParams, CommandExecuter_CameraTranslateToPosition, NULL, NULL, 0 };
static CommandInfo CommandInfo_CameraRotateToPosition		= { CommandPrefix"CameraRotateToPosition", "", 0, "Rotates the camera in the world (yaw, pitch, roll)", 0, 3, CameraTranslateToPositionParams, CommandExecuter_CameraRotateToPosition, NULL, NULL, 0 };
static CommandInfo CommandInfo_CameraLookAt					= { CommandPrefix"CameraLookAt", "", 0, "Looks at the ref with an offset", 0, 4, CameraTranslateParams, CommandExecuter_CameraLookAt, NULL, NULL, 0 };
static CommandInfo CommandInfo_CameraLookAtPosition			= { CommandPrefix"CameraLookAtPosition", "", 0, "Looks at the position in the world", 0, 3, CameraTranslateToPositionParams, CommandExecuter_CameraLookAtPosition, NULL, NULL, 0 };
static CommandInfo CommandInfo_ForceRain					= { CommandPrefix"ForceRain", "", 0, "1 = force a rainy weather and hold it, 0 = release back to the climate", 0, 1, ForceRainParams, CommandExecuter_ForceRain, NULL, NULL, 0 };
static CommandInfo CommandInfo_CameraReset					= { CommandPrefix"CameraReset", "", 0, "Resets the camera to the normal state", 0, 0, NULL, CommandExecuter_CameraReset, NULL, NULL, 0 };

static bool Papyrus_SetExtraEffectEnabled(BSFixedString Name, bool Value) {

	double result;

	TheCommandManager->Commands.SetExtraEffectEnabled(&result, Name.m_data, Value);
	return result;

}

static bool Papyrus_SetCustomConstant(BSFixedString Name, float Value1, float Value2, float Value3, float Value4) {

	double result;
	D3DXVECTOR4 Value = { Value1, Value2, Value3, Value4 };

	TheCommandManager->Commands.SetCustomConstant(&result, Name.m_data, &Value);
	return result;

}

void CommandManager::Initialize(const PluginInterface* Interface) {

	Logger::Log("Initializing the command manager...");
	TheCommandManager = new CommandManager();

	void* CommandExecuters[] = { CommandExecuter_IsThirdPerson };
	CommandInfo* CommandInfos[] = { &CommandInfo_GetVersion, &CommandInfo_GetLocationName, &CommandInfo_SetExtraEffectEnabled, &CommandInfo_SetCustomConstant, &CommandInfo_GetWeatherName, &CommandInfo_GetSetting, &CommandInfo_SetSetting, &CommandInfo_CameraTranslate, &CommandInfo_CameraRotate, &CommandInfo_CameraTranslateToPosition, &CommandInfo_CameraRotateToPosition, &CommandInfo_CameraLookAt, &CommandInfo_CameraLookAtPosition, &CommandInfo_CameraReset, &CommandInfo_ForceRain };
	void* PapyrusCommands[] = { Papyrus_SetExtraEffectEnabled, Papyrus_SetCustomConstant };
	TheCommandManager->RegisterCommands(Interface, CommandExecuters, CommandInfos, 15, PapyrusCommands);

}

void CommandManager::PluginCommands::IsThirdPerson(double* result) {

	*result = !TheCameraManager->IsFirstPerson();

}

void CommandManager::PluginCommands::GetVersion(double* result) {

	if (InterfaceManager->IsActive(Menu::MenuType::kMenuType_Console)) Pointers::Functions::PrintToConsole(PluginVersion::VersionString);
	*result = 1;

}

void CommandManager::PluginCommands::GetLocationName(double* result) {

	if (InterfaceManager->IsActive(Menu::MenuType::kMenuType_Console)) {
		const char* worldName = NULL;
		const char* regionName = NULL;
		const char* cellName = Player->parentCell ? Player->parentCell->GetEditorName() : NULL;

		std::string s = "Worldspace: ";
		if (TESWorldSpace* currentWS = Player->GetWorldSpace()) worldName = currentWS->GetEditorName();
		if (worldName != NULL)
			s += worldName;
		else
			s += "(no worldspace)";
		s += ", Region: ";
		if (TESRegion* currentRE = Player->GetRegion()) regionName = currentRE->GetEditorName();
		if (regionName != NULL)
			s += regionName;
		else
			s += "(no region)";
		s += ", Cell: ";
		s += cellName ? cellName : "(no editor id)";
		Pointers::Functions::PrintToConsole(s.c_str());
	}
	*result = 1;

}

void CommandManager::PluginCommands::SetExtraEffectEnabled(double* result, const char* Name, bool Value) {

	*result = 0;

}

void CommandManager::PluginCommands::SetCustomConstant(double* result, const char* Name, D3DXVECTOR4* Value) {

	TheShaderManager->SetCustomConstant(Name, *Value);
	*result = 1;

}

void CommandManager::PluginCommands::GetWeatherName(double* result) {

	if (InterfaceManager->IsActive(Menu::MenuType::kMenuType_Console)) {
		const char* weatherName = NULL;

		if (TESWeatherEx* currentWE = (TESWeatherEx*)TheShaderManager->ShaderConst.pWeather) weatherName = currentWE->GetEditorName();
		std::string s = "Weather: ";
		if (weatherName != NULL)
			s += weatherName;
		else
			s += "(no weather)";
		Pointers::Functions::PrintToConsole(s.c_str());
	}
	*result = 1;

}

void CommandManager::PluginCommands::GetSetting(double* result, const char* Section, const char* Key) {

	*result = TheSettingManager->GetSettingF(Section, Key);

}

void CommandManager::PluginCommands::SetSetting(double* result, const char* Section, const char* Key, float Value) {
	
	LONGLONG profileStart = CellProfiler::Tick();
	TheSettingManager->SetSettingF(Section, Key, Value);
	if (!TheSettingManager->SettingsMain.Main.BatchScriptSettings) TheSettingManager->FlushPendingReload(); // original behaviour: rebuild right away
	CellProfiler::OnScriptSetting(profileStart);
	*result = 1; 

}

void CommandManager::PluginCommands::CameraTranslate(double* result, TESObjectREFR* Ref, NiPoint3* Value) {
	
	CameraManager::CameraManagerCommands* CameraCommands = TheCameraManager->CameraCommands;

	CameraCommands->IsTranslating = true;
	CameraCommands->Ref = Ref;
	CameraCommands->Position.x = Value->z;
	CameraCommands->Position.y = Value->y;
	CameraCommands->Position.z = Value->x;
	*result = 1;

}

void CommandManager::PluginCommands::CameraRotate(double* result, TESObjectREFR* Ref, NiPoint3* Value) {

	CameraManager::CameraManagerCommands* CameraCommands = TheCameraManager->CameraCommands;

	CameraCommands->IsRotating = true;
	CameraCommands->Ref = Ref;
	CameraCommands->Rotation.x = Value->z;
	CameraCommands->Rotation.y = Value->x;
	CameraCommands->Rotation.z = Value->y;
	*result = 1;

}

void CommandManager::PluginCommands::CameraTranslateToPosition(double* result, NiPoint3* Value) {
	
	CameraManager::CameraManagerCommands* CameraCommands = TheCameraManager->CameraCommands;

	CameraCommands->IsTranslatingToPosition = true;
	CameraCommands->Position.x = Value->x;
	CameraCommands->Position.y = Value->y;
	CameraCommands->Position.z = Value->z;
	*result = 1;

}

void CommandManager::PluginCommands::CameraRotateToPosition(double* result, NiPoint3* Value) {
	
	CameraManager::CameraManagerCommands* CameraCommands = TheCameraManager->CameraCommands;

	CameraCommands->IsRotatingToPosition = true;
	CameraCommands->Rotation.x = Value->z;
	CameraCommands->Rotation.y = Value->x;
	CameraCommands->Rotation.z = Value->y;
	*result = 1;

}

void CommandManager::PluginCommands::CameraLookAt(double* result, TESObjectREFR* Ref, NiPoint3* Value) {

	CameraManager::CameraManagerCommands* CameraCommands = TheCameraManager->CameraCommands;

	CameraCommands->IsLookingAt = true;
	CameraCommands->Ref = Ref;
	CameraCommands->LookingAtOffset.x = Value->z;
	CameraCommands->LookingAtOffset.y = Value->y;
	CameraCommands->LookingAtOffset.z = Value->x;
	*result = 1;

}

void CommandManager::PluginCommands::CameraLookAtPosition(double* result, NiPoint3* Value) {
	
	CameraManager::CameraManagerCommands* CameraCommands = TheCameraManager->CameraCommands;

	CameraCommands->IsLookingAtPosition = true;
	CameraCommands->LookingAtPosition.x = Value->x;
	CameraCommands->LookingAtPosition.y = Value->y;
	CameraCommands->LookingAtPosition.z = Value->z;
	*result = 1;

}

void CommandManager::PluginCommands::CameraReset(double* result) {
	
	CameraManager::CameraManagerCommands* CameraCommands = TheCameraManager->CameraCommands;

	CameraCommands->IsTranslating = false;
	CameraCommands->IsRotating = false;
	CameraCommands->IsTranslatingToPosition = false;
	CameraCommands->IsRotatingToPosition = false;
	CameraCommands->IsLookingAt = false;
	CameraCommands->IsLookingAtPosition = false;
	*result = 1;

}

// How well a weather rains, best first: 3 = type Rainy with a precipitation model, 2 = a rain / storm precipitation model (weather mods often
// type a raining weather Cloudy), 1 = type Rainy without a model, 0 = not rainy. Snow never counts.
static int RainScore(TESWeather* Weather) {

	if (!Weather) return 0;
	const UInt8 type = Weather->GetWeatherType();
	if (type == TESWeather::WeatherType::kType_Snow) return 0;
	bool model = false, rainModel = false;
	__try {
		const char* path = Weather->model.nifPath.m_data;
		if (path && path[0]) {
			model = true;
			char low[260]; size_t n = 0;
			for (; n + 1 < sizeof(low) && path[n]; n++) low[n] = (char)tolower((unsigned char)path[n]);
			low[n] = 0;
			rainModel = strstr(low, "rain") || strstr(low, "storm") || strstr(low, "precip");
		}
	}
	__except (EXCEPTION_EXECUTE_HANDLER) { model = rainModel = false; }
	if (type == TESWeather::WeatherType::kType_Rainy) return model ? 3 : 1;
	return rainModel ? 2 : 0;

}

bool CommandManager::ForceRain(bool On, std::string& Message) {

	Sky* sky = Tes ? Tes->sky : NULL;
	if (!sky) { Message = "No sky loaded."; return false; }
	if (!On) {
		sky->ResetWeather();
		Message = "Weather released back to the climate.";
		return true;
	}
	TESWeather* pick = NULL;
	int best = 0;
	bool fromClimate = false;
	int total = 0;
	// the climate's own weathers first (best score wins), else every loaded weather
	if (sky->firstClimate) {
		for (TList<TESClimate::WeatherType>::Iterator Itr = sky->firstClimate->weatherTypes.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
			total++;
			const int score = RainScore(Itr.Get()->weather);
			if (score > best) { best = score; pick = Itr.Get()->weather; fromClimate = true; }
		}
	}
	if (!pick && DataHandler) {
		for (TList<TESWeather>::Iterator Itr = DataHandler->weathers.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
			const int score = RainScore(Itr.Get());
			if (score > best) { best = score; pick = Itr.Get(); }
		}
	}
	if (!pick) {
		char buf[120];
		sprintf_s(buf, "No rainy weather found (climate has %d weathers, none rain).", total);
		Message = buf;
		return false;
	}
	sky->SetWeatherOverride(pick);
	const char* name = ((TESForm*)pick)->GetEditorName();
	static const char* kWhy[4] = { "", "type Rainy, no precipitation model", "rain precipitation model", "type Rainy with precipitation" };
	Message = std::string("Forced weather ") + (name ? name : "(unnamed)") + " (" + kWhy[best & 3] + (fromClimate ? ", from the current climate)." : ", not in the current climate).");
	return true;

}

void CommandManager::PluginCommands::ForceRain(double* result, int On) {

	std::string message;
	*result = CommandManager::ForceRain(On != 0, message) ? 1 : 0;
	Pointers::Functions::PrintToConsole(message.c_str());

}

// How well a weather snows, best first: 3 = type Snow with a snow precipitation model, 2 = a snow precipitation model (any type),
// 1 = type Snow without one, 0 = no snow.
static int SnowScore(TESWeather* Weather) {

	const int reason = WeatherClass::SnowReason(Weather);
	if (!reason) return 0;
	char model[260];
	const bool snowModel = WeatherClass::PrecipitationModel(Weather, model, sizeof(model)) && (strstr(model, "snow") || strstr(model, "blizzard"));
	if (reason == 1) return snowModel ? 3 : 1;
	return 2;

}

bool CommandManager::ForceSnow(bool On, std::string& Message) {

	Sky* sky = Tes ? Tes->sky : NULL;
	if (!sky) { Message = "No sky loaded."; return false; }
	if (!On) {
		sky->ResetWeather();
		Message = "Weather released back to the climate.";
		return true;
	}
	TESWeather* pick = NULL;
	int best = 0;
	bool fromClimate = false;
	int total = 0;
	// the climate's own weathers first (best score wins), else every loaded weather
	if (sky->firstClimate) {
		for (TList<TESClimate::WeatherType>::Iterator Itr = sky->firstClimate->weatherTypes.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
			total++;
			const int score = SnowScore(Itr.Get()->weather);
			if (score > best) { best = score; pick = Itr.Get()->weather; fromClimate = true; }
		}
	}
	if (!pick && DataHandler) {
		for (TList<TESWeather>::Iterator Itr = DataHandler->weathers.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
			const int score = SnowScore(Itr.Get());
			if (score > best) { best = score; pick = Itr.Get(); }
		}
	}
	if (!pick) {
		char buf[160];
		sprintf_s(buf, "No snow weather found (climate has %d weathers, none snow; no loaded weather is typed Snow or has a snow model).", total);
		Message = buf;
		return false;
	}
	sky->SetWeatherOverride(pick);
	const char* name = ((TESForm*)pick)->GetEditorName();
	static const char* kWhy[4] = { "", "type Snow, no precipitation model", "snow precipitation model", "type Snow with a snow model" };
	Message = std::string("Forced weather ") + (name ? name : "(unnamed)") + " (" + kWhy[best & 3] + (fromClimate ? ", from the current climate)." : ", not in the current climate).");
	if (best == 2 && !WeatherClass::DetectionOn()) Message += " Snow detection is off, so the game state does not count it as snow.";
	return true;

}
