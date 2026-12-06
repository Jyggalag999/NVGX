#pragma once
/*
* Interior lamp shadows: static/moving split ([_Main.Main.Performance] LampShadowSplit).
* Each lamp keeps a "static layer" (six distance maps of the casters that have not moved for a while). A cube face
* is then made by copying the static face and drawing only the moving casters on top with a MIN blend: the cube
* stores length(light - pos) / radius, so the minimum is the nearest occluder and no depth copy is needed.
* Same picture as drawing every caster; no hooks or engine writes.
*/
class ShadowManager;

namespace LampShadowSplit {
	// Once per lamp shadow pass, before the lamps are drawn.
	void BeginFrame();
	// Draws this lamp's cube map with the split. False: not handled, the caller draws it the usual way.
	bool RenderLamp(ShadowManager* Manager, ShadowSceneLight** Lights, UInt32 LightIndex);
	// The slot's cube map was drawn by other code: what we know about its content is gone.
	void SlotWritten(UInt32 LightIndex);
	// Drops every static layer (cube size changed).
	void Release();
}
