#include <algorithm>
#include <cmath>
#ifdef NVR_DEV
#include <set>
#include <string>
#endif

#include "HandBlood.h"

bool HandBloodShaders::CompiledIn() {
	static int compiled = -1;
	if (compiled < 0) {
		compiled = (!TheSettingManager->Original() && TheSettingManager->GetSettingI("Shaders.HandBlood.Status", "Enabled") != 0) ? 1 : 0;
		if (compiled) {
			Logger::Log("[HandBlood] on: define added to the object shaders");
			if (!TheSettingManager->GetMenuShaderEnabled("PBR")) Logger::Log("[HandBlood] PBR shaders are off: the object shaders are not replaced, so no blood will show");
		}
	}
	return compiled == 1;
}

bool HandBloodShaders::Active() {
	return Enabled && CompiledIn() && !TheSettingManager->Original() && TheSettingManager->SettingsMain.Main.RenderEffects;
}

void HandBloodShaders::UpdateSettings() {
	const char* main = "Shaders.HandBlood.Main";
	Settings.PerHit = std::clamp(TheSettingManager->GetSettingF(main, "PerHit"), 0.0f, 1.0f);
	Settings.Reach = std::clamp(TheSettingManager->GetSettingF(main, "Reach"), 10.0f, 1000.0f);
	Settings.DryTime = std::clamp(TheSettingManager->GetSettingF(main, "DryTime"), 1.0f, 3600.0f);
	Settings.FadeTime = std::clamp(TheSettingManager->GetSettingF(main, "FadeTime"), 0.0f, 36000.0f);
	Settings.CellSize = std::clamp(TheSettingManager->GetSettingF(main, "CellSize"), 0.2f, 20.0f);
	Settings.Color[0] = std::clamp(TheSettingManager->GetSettingF(main, "ColorR"), 0.0f, 1.0f);
	Settings.Color[1] = std::clamp(TheSettingManager->GetSettingF(main, "ColorG"), 0.0f, 1.0f);
	Settings.Color[2] = std::clamp(TheSettingManager->GetSettingF(main, "ColorB"), 0.0f, 1.0f);
	Settings.Brightness = std::clamp(TheSettingManager->GetSettingF(main, "Brightness"), 0.05f, 2.0f);
	Settings.Run = std::clamp(TheSettingManager->GetSettingF(main, "Run"), 0.0f, 2.0f);
	Settings.RunTime = std::clamp(TheSettingManager->GetSettingF(main, "RunTime"), 0.1f, 60.0f);
	Settings.DebugView = TheSettingManager->GetSettingI(main, "DebugView") != 0;
}

void HandBloodShaders::OnHit(float x, float y, float z, float scale) {
	if (!Active() || Settings.PerHit <= 0.0f) return;
	// distance from the camera to the middle of the body (the actor's position is at its feet)
	const float dx = x - TheRenderManager->CameraPosition.x;
	const float dy = y - TheRenderManager->CameraPosition.y;
	const float dz = z + 70.0f * scale - TheRenderManager->CameraPosition.z;
	const float distance = sqrtf(dx * dx + dy * dy + dz * dz);
	if (distance >= Settings.Reach) return;
	if (amount < 0.02f) {	// clean: a new spatter
		random = random * 1664525u + 1013904223u;
		seed = (float)((random >> 8) % 997);
	}
	const float closeness = 1.0f - distance / Settings.Reach;
	amount = std::clamp(amount + Settings.PerHit * (0.35f + 0.65f * closeness), 0.0f, 1.0f);
	wet = 1.0f;
	sinceHit = 0.0f;
#ifdef NVR_DEV
	Logger::Log("[HandBlood] blood %.0f units away: amount %.2f", distance, amount);
#endif
}

void HandBloodShaders::UpdateConstants() {
	if (!CompiledIn() || !Player) return;
	const double now = TheFrameRateManager->Time;
	if (now == lastFrameTime) return;
	const bool gap = lastFrameTime >= 0.0 && now - lastFrameTime > 5.0;	// was switched off for a while
	lastFrameTime = now;

	// the game clock stands still in menus: nothing dries or runs there
	const float hour = TimeGlobals::Get()->GameHour->data;
	const bool running = hour != lastHour || TimeGlobals::Get()->TimeScale->data == 0.0f;
	lastHour = hour;
	const float dt = running ? std::clamp((float)TheFrameRateManager->ElapsedTime, 0.0f, 0.25f) : 0.0f;

	const bool jumped = timeJump.Check(1.0f);	// a load, or an hour or more passed (wait, sleep): washed
	if (jumped || gap) amount = 0.0f;
	if (BloodStainsEffect* watch = TheShaderManager->Effects.BloodStains) {
		if (jumped || gap) watch->ForgetActors();
		else if (Active()) watch->Walk(now);	// the actor watch also runs for us alone and indoors
	}

	wet = std::clamp(wet - dt / Settings.DryTime, 0.0f, 1.0f);
	if (Settings.FadeTime > 0.0f) amount *= expf(-dt / Settings.FadeTime);
	if (TheShaderManager->GameState.isUnderwater) amount = 0.0f;	// washed off
	if (amount < 0.003f) amount = 0.0f;
	sinceHit = std::clamp(sinceHit + dt, 0.0f, 1e6f);

	draw[0] = Settings.DebugView ? 1.0f : amount;
	draw[1] = Settings.DebugView ? 1.0f : wet;
	draw[2] = Settings.CellSize;
	draw[3] = seed;
	for (int i = 0; i < 3; i++) draw[4 + i] = std::clamp(Settings.Color[i] * Settings.Brightness, 0.0f, 1.0f);
	draw[7] = Settings.DebugView ? Settings.Run : Settings.Run * (1.0f - expf(-sinceHit / Settings.RunTime));
}

void HandBloodShaders::BeginFirstPerson(IDirect3DDevice9* Device) {
	firstPerson = true;
	if (!CompiledIn()) return;
#ifdef NVR_DEV
	static bool checked = false;
	if (!checked) {	// compatibility check: does anything else use c218-c219 during first-person draws?
		checked = true;
		float values[8] = {};
		const HRESULT result = Device->GetPixelShaderConstantF(218, values, 2);
		Logger::Log("[HandBlood] c218-c219 before our first write: hr %08X, %f %f %f %f / %f %f %f %f",
			result, values[0], values[1], values[2], values[3], values[4], values[5], values[6], values[7]);
	}
#endif
	if (Active() && draw[0] > 0.0f) {
		Device->SetPixelShaderConstantF(218, draw, 2);
		set = true;
	}
}

// Every pass bound while the first-person model draws (the constants are written again in case something overwrote them).
void HandBloodShaders::OnBind(IDirect3DDevice9* Device, const char* PixelShader, const char* VertexShader, const char* Geometry) {
	// c16-c17 for our skin shaders (bare hands): written for every skin pass, zero outside first person
	SkinShaders* skin = TheShaderManager->Shaders.Skin;
	if (CompiledIn() && skin && skin->Enabled && PixelShader && !strncmp(PixelShader, "SKIN", 4)) {
		static const float off[8] = {};
		TheRenderManager->device->SetPixelShaderConstantF(16, firstPerson && set ? draw : off, 2);
	}
	if (!firstPerson) return;
#ifdef NVR_DEV
	if (CompiledIn()) {	// which shaders draw the weapon, gloves and hands
		static std::set<std::string> seen;
		const std::string pair = std::string(PixelShader ? PixelShader : "?") + " + " + (VertexShader ? VertexShader : "?");
		if (seen.size() < 200 && seen.insert(pair).second)
			Logger::Log("[HandBlood] first-person draw: %s (first seen on %s, Pip-Boy %s)", pair.c_str(), Geometry ? Geometry : "?",
				InterfaceManager->IsPipBoyOpen() ? "open" : "closed");
	}
#endif
	if (set) Device->SetPixelShaderConstantF(218, draw, 2);
}

void HandBloodShaders::EndFirstPerson(IDirect3DDevice9* Device) {
	firstPerson = false;
	if (!set) return;
	const float off[8] = {};
	Device->SetPixelShaderConstantF(218, off, 2);	// nothing in the world gets blood
	set = false;
}
