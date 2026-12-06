#pragma once
/*
* DEV ONLY (NVR_DEV). Shader coverage log: which shaders the game and NVGX create and draw, and what is missing or
* broken. Called only from code inside our own existing hooks, no detours or patches of its own. Lines start with
* "[ShaderCov]" and are read by tools/TestRunner/shader_coverage_report.py. TestRunner command: shadercov dump [label].
*/
#ifdef NVR_DEV

namespace ShaderCov {
	// A game shader went through ShaderManager::LoadShader. Collection is null when none claimed it.
	void	Created(const void* Shader, const char* Name, bool Vertex, const char* Collection, bool Enabled, const char* Template, bool HasDefault, bool HasExterior, bool HasInterior);
	// ShaderRecord::LoadShader outcome for one source file: "compiled", "binary" or "failed".
	void	Loaded(const char* Name, const char* SubPath, const char* Status);
	// An error or missing resource. Logged once per (kind, name, detail).
	void	Error(const char* Kind, const char* Name, const char* Detail);
	// A TESR_ float constant used by a shader or effect; checked against the registered names at dump time.
	void	Constant(const char* Owner, const char* Name);
	// SetShadersHook: the pass's shaders were bound. Ours = the handle is not the game's own. Switched = the game's was taken on
	// purpose (an extra camera's picture, or effects off), so it is not a coverage gap.
	void	Bound(const void* Vertex, const char* VertexName, bool VertexOurs, const void* Pixel, const char* PixelName, bool PixelOurs, bool Switched);
	// RenderPassImmediately detour (when installed): one object drawn with the shaders of the last Bound().
	void	Drawn();
	// Totals since the previous dump, then reset.
	void	Dump(const char* Label);
}

#endif // NVR_DEV
