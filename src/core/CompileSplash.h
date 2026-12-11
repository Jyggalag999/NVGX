#pragma once

// "Compiling shaders" screen with a progress bar at startup. Shader and effect compiles (first start, or after the
// cache was cleared by an update or a settings change) happen before the game draws anything, so without this the
// window sits black for a while. Total = every effect file plus every game shader name NVR has a source file or
// template for (counted once with the same rules the loader uses). Each shader or effect the loader handles calls
// Tick; the screen shows only once something actually compiles, redrawn at most every 100 ms. Only D3D9 calls on the
// game's own device: no engine hooks or patches. Stops for good on the first game frame (Done).
namespace CompileSplash {
	void Tick(bool Compiling);	// one shader or effect handled: true = being compiled now, false = loaded from the cache
	void Pump();				// the loader is waiting on a worker thread: keep the screen and the window alive
	void Done();				// first presented game frame: never draw again, free the fonts
}
