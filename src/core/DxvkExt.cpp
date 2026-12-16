#include "DxvkExt.h"
#include "DxvkKind.h"
#include "Compute/SelfTestFill.spv.h"
#include "Compute/SelfTestRead.spv.h"
#include "Compute/Blur.spv.h"

namespace {
	INvgxDxvkExt* gExt = NULL;
	uint32_t gCaps = 0;
	IUnknown* gBlur = NULL;	// Blur.comp, made on first use and kept as long as the device

	template <typename T> struct Holder {
		T* p = NULL;
		~Holder() { if (p) p->Release(); }
	};

	// Runs every part of the extension once on a 64x64 image and reads the result back. Returns the failed step, or NULL.
	// Nothing here stays allocated, so a device reset has nothing of ours to release.
	const char* SelfTest(IDirect3DDevice9* Device, INvgxDxvkExt* Ext) {
		const UINT Size = 64, Add = 3;
		Holder<IUnknown> fill, read, args;
		Holder<IDirect3DTexture9> first, second, target;
		Holder<IDirect3DSurface9> targetSurface, secondSurface, copy;

		const NvgxBindingType fillBindings[] = { NVGX_BIND_CONSTANTS, NVGX_BIND_STORAGE, NVGX_BIND_BUFFER };
		const NvgxBindingType readBindings[] = { NVGX_BIND_SAMPLED, NVGX_BIND_STORAGE, NVGX_BIND_SAMPLED };
		if (FAILED(Ext->CreateComputeShader(SpvSelfTestFill, sizeof(SpvSelfTestFill), fillBindings, 3, 16, &fill.p))) return "fill shader";
		if (FAILED(Ext->CreateComputeShader(SpvSelfTestRead, sizeof(SpvSelfTestRead), readBindings, 3, 0, &read.p))) return "read shader";
		if (FAILED(Ext->CreateStorageTexture(Size, Size, 1, D3DFMT_R32F, &first.p))) return "first storage texture";
		if (FAILED(Ext->CreateStorageTexture(Size, Size, 1, D3DFMT_R32F, &second.p))) return "second storage texture";
		if (FAILED(Ext->CreateBuffer(3 * sizeof(UINT), &args.p))) return "buffer";

		if (FAILED(Device->CreateTexture(4, 4, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &target.p, NULL))) return "render target";
		if (FAILED(target.p->GetSurfaceLevel(0, &targetSurface.p))) return "render target surface";
		if (FAILED(Device->ColorFill(targetSurface.p, NULL, D3DCOLOR_ARGB(255, 255, 0, 0)))) return "clear";

		const UINT constants[4] = { Add };
		const NvgxResource fillResources[] = { {}, { first.p, NULL, 0 }, { NULL, args.p, 0 } };
		const NvgxResource readResources[] = { { first.p, NULL, NVGX_ALL_MIPS }, { second.p, NULL, 0 }, { target.p, NULL, NVGX_ALL_MIPS } };
		if (FAILED(Ext->Dispatch(fill.p, fillResources, 3, constants, sizeof(constants), Size / 8, Size / 8, 1))) return "dispatch";
		if (FAILED(Ext->DispatchIndirect(read.p, readResources, 3, NULL, 0, args.p, 0))) return "indirect dispatch";

		if (FAILED(second.p->GetSurfaceLevel(0, &secondSurface.p))) return "result surface";
		if (FAILED(Device->CreateOffscreenPlainSurface(Size, Size, D3DFMT_R32F, D3DPOOL_SYSTEMMEM, &copy.p, NULL))) return "readback surface";
		if (FAILED(Device->GetRenderTargetData(secondSurface.p, copy.p))) return "readback";
		D3DLOCKED_RECT rect;
		if (FAILED(copy.p->LockRect(&rect, NULL, D3DLOCK_READONLY))) return "lock";
		UINT wrong = 0;
		for (UINT y = 0; y < Size; y++) {
			const float* row = (const float*)((const BYTE*)rect.pBits + y * rect.Pitch);
			for (UINT x = 0; x < Size; x++)
				if (row[x] != (float)(x + y * 64 + Add + 1)) wrong++;
		}
		copy.p->UnlockRect();
		return wrong ? "result values" : NULL;
	}
}

namespace DxvkExt {

	void Initialize(IDirect3DDevice9* Device) {
		if (gExt || GetDxvkKind() != DxvkKind::Nvgx) return;	// only our build has it

		INvgxDxvkExt* ext = NULL;
		if (FAILED(Device->QueryInterface(IID_INvgxDxvkExt, (void**)&ext)) || !ext) {
			Logger::Log("NVGX compute: not offered by this d3d9.dll (an older build of ours, or a wrapper in front of it). DXVK-only effects are off.");
			return;
		}
		NvgxDxvkExtInfo info = {};
		const char* failed = FAILED(ext->GetInfo(&info)) || info.version != NVGX_DXVK_EXT_VERSION || !(info.caps & NVGX_DXVK_CAP_COMPUTE)
			? "version check" : SelfTest(Device, ext);
		if (failed) {
			Logger::Log("NVGX compute: self-test failed (%s). DXVK-only effects are off.", failed);
			ext->Release();
			return;
		}
		Logger::Log("NVGX compute: ready on %s (subgroup %u, shared memory %u KB), self-test passed.",
			info.deviceName, info.subgroupSize, info.maxSharedMemory / 1024);
		ext->Release();	// the extension lives as long as the device, holding a reference would keep the device alive
		gExt = ext;
		gCaps = info.caps;
	}

	INvgxDxvkExt* Get() { return gExt; }

	bool HasSampler() { return gExt && (gCaps & NVGX_DXVK_CAP_SAMPLER); }

	bool CreateDepthBlur() {
		if (gBlur || !gExt) return gBlur != NULL;
		const NvgxBindingType bindings[] = { NVGX_BIND_CONSTANTS, NVGX_BIND_SAMPLED, NVGX_BIND_SAMPLED, NVGX_BIND_STORAGE };
		if (FAILED(gExt->CreateComputeShader(SpvBlur, sizeof(SpvBlur), bindings, 4, 32, &gBlur))) gBlur = NULL;
		return gBlur != NULL;
	}

	bool DepthBlur(IDirect3DTexture9* Source, IDirect3DTexture9* Depth, IDirect3DTexture9* Temp, IDirect3DTexture9* Result,
		UINT Width, UINT Height, float Radius, float DepthDrop, float EndFade, float FarZ) {
		if (!CreateDepthBlur()) return false;
		struct { int Size[2]; int Axis; float Radius, DepthDrop, EndFade, FarZ, Pad; } k =
			{ { (int)Width, (int)Height }, 0, Radius, DepthDrop, EndFade, FarZ, 0.0f };
		NvgxResource resources[4] = { {}, { Source, NULL, NVGX_ALL_MIPS }, { Depth, NULL, NVGX_ALL_MIPS }, { Temp, NULL, 0 } };
		// 64 pixels of a row (then of a column) per group, one group row per line
		if (FAILED(gExt->Dispatch(gBlur, resources, 4, &k, sizeof(k), (Width + 63) / 64, Height, 1))) return false;
		k.Axis = 1;
		resources[1] = { Temp, NULL, NVGX_ALL_MIPS };
		resources[3] = { Result, NULL, 0 };
		return SUCCEEDED(gExt->Dispatch(gBlur, resources, 4, &k, sizeof(k), (Height + 63) / 64, Width, 1));
	}
}

namespace DxvkExt {
	namespace {
		struct PathEntry { std::string key, owner, reason; Path path; ULONGLONG when; bool logged; };
		std::vector<PathEntry> gPaths;
	}

	void ReportPath(const char* key, const char* owner, Path path, const char* reason) {
		const ULONGLONG now = GetTickCount64();
		for (PathEntry& e : gPaths) {
			if (e.key != key || e.owner != owner) continue;
			const bool changed = e.path != path;
			e.path = path; e.when = now; e.reason = reason ? reason : "";
			if (changed) Logger::Log("[DXVK] %s (%s): now %s%s%s", key, owner, path == Path::Compute ? "compute" : path == Path::Pixel ? "pixel passes" : "failed, pixel passes", reason ? ": " : "", reason ? reason : "");
			return;
		}
		gPaths.push_back({ key, owner, reason ? reason : "", path, now, true });
		Logger::Log("[DXVK] %s (%s): %s%s%s", key, owner, path == Path::Compute ? "compute" : path == Path::Pixel ? "pixel passes" : "failed, pixel passes", reason ? ": " : "", reason ? reason : "");
	}

	std::string PathText(const char* key) {
		const ULONGLONG now = GetTickCount64();
		std::string text;
		for (const PathEntry& e : gPaths) {
			if (e.key != key || now - e.when > 2000) continue;
			if (!text.empty()) text += "; ";
			text += std::string(e.path == Path::Compute ? "Compute" : e.path == Path::Pixel ? "Pixel" : "Pixel (compute failed)") + " (" + e.owner + ")";
			if (!e.reason.empty()) text += ": " + e.reason;
		}
		return text;
	}

	std::string PathSummary() {
		const ULONGLONG now = GetTickCount64();
		std::string text;
		for (const PathEntry& e : gPaths) {
			if (now - e.when > 15000) continue;	// effect off or not drawing lately
			if (!text.empty()) text += " ";
			text += e.key + "(" + e.owner + ")=" + (e.path == Path::Compute ? "cs" : e.path == Path::Pixel ? "ps" : "FAIL");
		}
		return text;
	}

	void ResetPaths() { gPaths.clear(); }
}
