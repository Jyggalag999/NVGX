#include "BloodLens.h"

// A hit is a sudden loss of the player's health. Watching it needs no hook; slow damage (poison, radiation) stays under
// the points a frame it takes (MinDamage), a hard fall counts as a hit.
void BloodLensEffect::UpdateConstants() {
	const double now = TheFrameRateManager->Time;
	if (now == lastTime) return;	// called more than once a frame
	const float seconds = (float)(now - lastTime);
	const float hours = TimeGlobals::Get()->GameDaysPassed->data * 24.0f;
	// a load, a wait, a long stall or the effect just switched on: health may differ for other reasons than a hit
	const bool jumped = lastTime < 0.0 || seconds > 1.0f || hours < lastHours || hours - lastHours > 0.5f;
	lastTime = now;
	lastHours = hours;
	if (!Player) return;

	const int health = (int)Player->GetActorValue(Actor::ActorVal::kActorVal_Health);
	if (jumped) {
		Constants.Percent = 0.0f;
		elapsed = 0.0f;
	}
	else if (lastHealth - health >= minDamage)	// points, not a share of max health: armoured players lose only a few a hit
		TheGameEventManager->OnHitByPlayer();	// rolls Chance; sets Percent to 1 for a new splash
	lastHealth = health;

	if (TheShaderManager->GameState.isUnderwater) Constants.Percent = 0.0f;

	if (Constants.Percent <= 0.0f) {
		elapsed = 0.0f;
	}
	else {
		if (elapsed == 0.0f) {
			Constants.Params.x = (double)rand() / (RAND_MAX + 1) * (0.75f - 0.25f) + 0.25f; //from 0.25 to 0.75
			Constants.Params.y = (double)rand() / (RAND_MAX + 1) * 1.0f; //size and spread
			Constants.Params.z = (double)rand() / (RAND_MAX + 1) * (2.0f + 2.0f) - 2.0f; //from -2 to 2
		}
		elapsed += seconds;
		Constants.Percent = (std::max)(0.0f, 1.0f - elapsed / duration);
	}
	Constants.Params.w = intensity * Constants.Percent;
	Constants.BloodColor.w = elapsed;
}

void BloodLensEffect::UpdateSettings() {
	duration = (std::max)(0.1f, TheSettingManager->GetSettingF("Shaders.BloodLens.Main", "Duration"));
	intensity = TheSettingManager->GetSettingF("Shaders.BloodLens.Main", "Intensity");
	minDamage = (std::max)(1, (int)TheSettingManager->GetSettingF("Shaders.BloodLens.Main", "MinDamage"));
	Constants.BloodColor.x = TheSettingManager->GetSettingF("Shaders.BloodLens.Main", "ColorR");
	Constants.BloodColor.y = TheSettingManager->GetSettingF("Shaders.BloodLens.Main", "ColorG");
	Constants.BloodColor.z = TheSettingManager->GetSettingF("Shaders.BloodLens.Main", "ColorB");
}

void BloodLensEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_BloodLensParams", &Constants.Params);
	TheShaderManager->RegisterConstant("TESR_BloodLensColor", &Constants.BloodColor);
}

bool BloodLensEffect::ShouldRender() {
	return Constants.Percent > 0.0f; 
};