#pragma once
// UNOFFICIAL: plumbing shared by the two cloud renderers (VolumetricClouds, HorizonClouds): the clouds' wind clock and which
// renderer is in charge. Taken out of VolumetricClouds.cpp unchanged in behaviour.

// The clouds' wind: the sky's own wind direction and speed move the pattern; with GameTime the clouds move by the game's clock
// (a pause or a menu stops them, waiting or sleeping moves them on, the first frame after a load places them from the game's
// date). The game keeps its day count in a float (coarse after many days), so the clouds run on their own smooth clock held to
// the game's. Offsets are doubles in metres, wrapped at 900 km (a whole number of tiles of every noise texture).
class CloudWindClock {
public:
	double	windX = 0.0, windY = 0.0, windZ = 0.0;
	// One step. dt: real seconds this frame. speed: metres per second. evolution: metres per second the detail drifts.
	// cut: set when the clock jumped ahead (a wait, a sleep): the history must start over. moveX/Y: this frame's move of the
	// pattern in metres (a wrap is not a move).
	void	Step(float dt, float windAngle, float speed, float evolution, bool gameTime, bool& cut, double& moveX, double& moveY);
private:
	double	lastCloudTime = -1.0;		// the clouds' own smooth clock
	double	gameClock = -1.0;			// the game's clock in real seconds, summed frame by frame
	double	lastDays = -1.0;			// GameDaysPassed at the last step
	float	lastTimeScale = 0.0f;		// TimeScale at the last step (dev log only)
};

namespace CloudCommon {
	// Set by HorizonClouds each frame it is the renderer in charge. While set, VolumetricClouds draws nothing and the game's own
	// cloud layers are hidden for HorizonClouds (SKYTEX TESR_CloudsHide / culling), main view only.
	extern bool	HorizonActive;
}
