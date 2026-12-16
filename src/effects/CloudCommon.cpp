// UNOFFICIAL: plumbing shared by the two cloud renderers. See CloudCommon.h.
#include "CloudCommon.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace CloudCommon {
	bool HorizonActive = false;
}

void CloudWindClock::Step(float dt, float windAngle, float speed, float evolution, bool gameTime, bool& cut, double& moveX, double& moveY) {
	float advance = dt;
	cut = false;
	if (gameTime) {
		TimeGlobals* clock = TimeGlobals::Get();
		const double days = clock && clock->GameDaysPassed ? (double)clock->GameDaysPassed->data : -1.0;
		const double timeScale = clock && clock->TimeScale && clock->TimeScale->data > 0.0f ? (double)clock->TimeScale->data : 30.0;
		if (days >= 0.0) {
			const float dayCount = (float)days;
			const double quantum = (double)(nextafterf(dayCount, FLT_MAX) - dayCount) * 86400.0 / timeScale;
			const double lead = (std::max)(0.25, 2.0 * quantum);
			// A load (the date goes back more than a game minute), the first frame, or a jump of over 30 days: place the
			// clouds from the date. Otherwise the clock is summed frame by frame with this frame's time scale, so a TimeScale
			// change (a mod or script setting it mid-game) no longer moves the clouds.
			const bool place = lastCloudTime < 0.0 || lastDays < 0.0 || days < lastDays - 1.0 / 1440.0 || days - lastDays > 30.0;
			const char* event = nullptr;
			// The anchor: the sky position from the absolute date, at the reference time scale (30), so a given date puts the
			// clouds in the same place whatever TimeScale is set. Used on the first frame, a load, and a cut.
			auto anchor = [&]() {
				gameClock = days * 86400.0 / timeScale;
				const double total = fmod(days * 86400.0 / 30.0, 1.0e7);
				windX = fmod(cos((double)windAngle) * speed * total, 900000.0);
				windY = fmod(sin((double)windAngle) * speed * total, 900000.0);
				windZ = fmod(evolution * total, 900000.0);
				lastCloudTime = gameClock;
			};
			if (place) {
				anchor();	// from the date: the wind as it stands now, carried over the whole time since the game began
				advance = 0.0f;
				event = "placed from the date";
			}
			else {
				gameClock += (std::max)(0.0, days - lastDays) * 86400.0 / timeScale;	// a small step back (a script) holds the clouds
				const double gap = gameClock - lastCloudTime;
				// more than about three game minutes ahead in one go (a wait, sleep, or a script moving the hour): a cut, not a
				// slide. The clouds move on at once and the history starts over, so they don't smear or race across the sky.
				if (gap > (std::max)((std::max)(2.0, 4.0 * quantum), 180.0 / timeScale) + dt) {
					anchor();
					advance = 0.0f;
					cut = true;
					event = "cut ahead";
				}
				else {
					double next = lastCloudTime + dt;
					if (next > gameClock + lead) next = (std::max)(lastCloudTime, gameClock + lead);	// paused: hold
					else if (next < gameClock - lead)	// behind: catch up gently, at most twice the normal speed
						next += (std::min)((gameClock - lead - next) * (std::min)(1.0, 2.0 * dt), (double)dt);
					advance = (float)(next - lastCloudTime);
					lastCloudTime = next;
				}
			}
#ifdef NVR_DEV
			if (event || advance > 2.0f || (lastTimeScale > 0.0f && (float)timeScale != lastTimeScale))
				Logger::Log("[CloudClock] %s: days %.6f (last %.6f) timeScale %.2f (last %.2f) advance %.2f s dt %.3f", event ? event : "step",
					days, lastDays, timeScale, lastTimeScale, advance, dt);
#endif
			(void)event;
			lastDays = days;
			lastTimeScale = (float)timeScale;
		}
	}
	// wrapped at 900 km, a whole number of tiles of every noise texture, so the wrap never shows (doubles: no uneven steps)
	const double lastX = windX, lastY = windY;
	windX = fmod(windX + cos((double)windAngle) * speed * advance, 900000.0);
	windY = fmod(windY + sin((double)windAngle) * speed * advance, 900000.0);
	windZ = fmod(windZ + evolution * advance, 900000.0);
	moveX = windX - lastX; moveY = windY - lastY;
	if (fabs(moveX) > 450000.0) moveX -= copysign(900000.0, moveX);
	if (fabs(moveY) > 450000.0) moveY -= copysign(900000.0, moveY);
}
