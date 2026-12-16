#pragma once
/*
* A plugin's extra camera drawing the world: B42 Optics' picture-in-picture scope, which JIP LN's ProjectExtraCamera draws with
* BSShaderUtil::AccumulateScene / RenderScene into a small square texture, outside the frame's own passes and with NVGX's
* shaders bound. Scope camera handling adapted from Vegas Shaders (adeesababa/VegasShaders, src/core/ScopeCamera.h).
* The hooks are in NewVegas/Hooks/Render.cpp (namespace ScopeScene). Settings: [_Main.Main.Scope].
*/
namespace ScopeCamera {
	// settings (ReadSettings)
	inline bool Detect = true, OwnCamera = true, Clouds = true, Shadows = true;
	inline int Shaders = 1;		// 0 NVGX's shaders, 1 the same without parallax, 2 the game's shaders
	inline int Water = 1;		// 1: water with the game's shaders (NVGX's read the main view's screen buffers)

	// state
	inline bool HooksIn = false;			// both game functions are detoured
	inline bool InScene = false;			// an extra camera's scene is being drawn now
	inline bool NonScope = false;			// ... one that is not a scope (cube map, reflection camera)
	inline bool GameShaders = false;		// ... every draw of it takes the game's own shaders
	inline bool GameWater = false;			// ... its water takes the game's own shaders
	inline unsigned CloudBinds = 0;			// the game's cloud layer shader bound inside scope pictures
	inline const NiCamera* Pending = nullptr;	// a plugin just accumulated the world's scene for this camera
	inline UInt32 PendingCaller = 0;		// that call's return address
	inline unsigned ScenesDrawn = 0;		// scope pictures drawn this session
	inline unsigned OtherScenesDrawn = 0;	// other plugin scenes of the world (cube maps...)
	inline unsigned Frame = 0;				// frames seen by Render::RenderHook

	inline bool Active() { return HooksIn && Detect && !TheSettingManager->Original(); }

	// Live, but read only every 30th frame.
	inline void ReadSettings(bool now = false) {
		if (!now && Frame % 30) return;
		Detect = TheSettingManager->GetSettingI("Main.Main.Scope", "Detect") != 0;
		OwnCamera = TheSettingManager->GetSettingI("Main.Main.Scope", "OwnCamera") != 0;
		Clouds = TheSettingManager->GetSettingI("Main.Main.Scope", "Clouds") != 0;
		Shadows = TheSettingManager->GetSettingI("Main.Main.Scope", "Shadows") != 0;
		Shaders = std::clamp(TheSettingManager->GetSettingI("Main.Main.Scope", "Shaders"), 0, 2);
		Water = std::clamp(TheSettingManager->GetSettingI("Main.Main.Scope", "Water"), 0, 1);
	}
}
