#pragma once
/*
* DEV ONLY (NVR_DEV) - counts the render layer's repeated work, one "[Bench] opt:" line a second with per-frame averages.
* The plain build compiles every OPT_* macro to nothing. Counters are not thread safe (a stray loading-thread bind may be
* lost), which is fine for a measurement.
*/
#ifdef NVR_DEV
#include <windows.h>
#include "../base/Logger.h"

namespace OptCounters {
	enum Id {
		SetCTSetupShader, SetCTRenderPass, SetCTOther, ConstantsOnly,
		SetupShaderCalls, HandleChanges, ClearLoops, ClearSets,
		SamplerSent, SamplerSkipped, EffectBegins, CopySetCT, CopyEffect,
		FilterCalls, FilterSkipped, IdCount
	};
	enum Source { FromOther, FromSetupShader, FromRenderPass };

	inline unsigned C[IdCount] = {};
	inline Source Current = FromOther;

	struct From {
		Source previous;
		From(Source source) : previous(Current) { Current = source; }
		~From() { Current = previous; }
	};

	// Once per rendered frame.
	inline void OnFrame() {
		static LARGE_INTEGER freq = {}, last = {};
		static unsigned frames = 0;
		LARGE_INTEGER now;
		QueryPerformanceCounter(&now);
		if (!freq.QuadPart) { QueryPerformanceFrequency(&freq); last = now; memset(C, 0, sizeof(C)); return; }
		frames++;
		if (now.QuadPart - last.QuadPart < freq.QuadPart) return;
		const double f = 1.0 / frames;
		Logger::Log("[Bench] opt: frames %u | SetCT setup %.0f pass %.0f other %.0f constOnly %.0f | SetupShader %.0f changed %.0f | clear loops %.0f sets %.0f | sampler sent %.0f skipped %.0f | effect Begin %.1f | StretchRect SetCT %.1f effect %.1f | filter calls %.0f skipped %.0f",
			frames, C[SetCTSetupShader] * f, C[SetCTRenderPass] * f, C[SetCTOther] * f, C[ConstantsOnly] * f,
			C[SetupShaderCalls] * f, C[HandleChanges] * f, C[ClearLoops] * f, C[ClearSets] * f,
			C[SamplerSent] * f, C[SamplerSkipped] * f, C[EffectBegins] * f, C[CopySetCT] * f, C[CopyEffect] * f,
			C[FilterCalls] * f, C[FilterSkipped] * f);
		memset(C, 0, sizeof(C));
		frames = 0;
		last = now;
	}
}

#define OPT_COUNT(id) (++OptCounters::C[OptCounters::id])
#define OPT_FROM(source) OptCounters::From optFrom(OptCounters::source)
#else
#define OPT_COUNT(id) ((void)0)
#define OPT_FROM(source) ((void)0)
#endif
