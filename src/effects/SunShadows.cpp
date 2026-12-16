#include <algorithm>
#include <cmath>

#include "SunShadows.h"
#include "../core/GpuProfiler.h"
#include "../core/DxvkExt.h"
#include "../core/Compute/Contact.spv.h"
#include "../core/Compute/ContactLines.h"

void SunShadowsEffect::SetCT() {
	EffectRecord::SetCT();

	// Change shadow atlas sampler state if anisotropy is supposed to be used.
	int anisotropy = TheShaderManager->Effects.ShadowsExteriors->Settings.ShadowMaps.Anisotropy;
	if (anisotropy) {
		TheRenderManager->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_ANISOTROPIC);
		TheRenderManager->SetSamplerState(1, D3DSAMP_MAXANISOTROPY, anisotropy);
	}
}
// The compute switches are read here, not by ShadowsExteriors: that effect loads its settings before this one exists.
void SunShadowsEffect::UpdateSettings() {
	const char* sss = "Shaders.ShadowsExteriors.ScreenSpace";
	const bool original = TheSettingManager->Original();
	ContactSetting = !original && TheSettingManager->GetSettingI(sss, "ContactCompute") != 0;
	BlurSetting = !original && TheSettingManager->GetSettingI(sss, "BlurCompute") != 0;
}

void SunShadowsEffect::RegisterTextures() {
	TheTextureManager->RegisterTexture("TESR_ContactLight", (IDirect3DBaseTexture9**)&ContactLight);
	TheTextureManager->RegisterTexture("TESR_SunBlurred", (IDirect3DBaseTexture9**)&Blurred);
}

void SunShadowsEffect::ReleaseContact() {
	if (ContactLight) { ContactLight->Release(); ContactLight = nullptr; }
	contactWidth = contactHeight = 0;
}

void SunShadowsEffect::ReleaseBlur() {
	if (BlurTemp) { BlurTemp->Release(); BlurTemp = nullptr; }
	if (Blurred) { Blurred->Release(); Blurred = nullptr; }
	blurWidth = blurHeight = 0;
}

bool SunShadowsEffect::PrepareBlur() {
	ComputeBlur = false;
	INvgxDxvkExt* ext = DxvkExt::Get();
	const D3DXVECTOR4& data = TheShaderManager->Effects.ShadowsExteriors->Constants.ScreenSpaceData;
	if (!BlurSetting || !ext || blurFailed || !Enabled || !Effect || !ShouldRender() ||
		data.y < 0.0f || data.y > DxvkExt::MaxDepthBlurRadius || !Effect->GetTechnique(4)) {
		if (BlurSetting && ext) DxvkExt::ReportPath("BlurCompute", "SunShadows", blurFailed ? DxvkExt::Path::Failed : DxvkExt::Path::Pixel);
		return false;
	}

	const UInt32 width = TheRenderManager->width, height = TheRenderManager->height;
	if (!Blurred || blurWidth != width || blurHeight != height) {
		ReleaseBlur();
		if (!DxvkExt::CreateDepthBlur() ||
			FAILED(ext->CreateStorageTexture(width, height, 1, D3DFMT_G16R16, &BlurTemp)) ||
			FAILED(ext->CreateStorageTexture(width, height, 1, D3DFMT_G16R16, &Blurred))) {
			Logger::Log("[ERROR] : SunShadows could not set up the compute blur, using the pixel shader");
			ReleaseBlur();
			blurFailed = true;
			return false;
		}
		blurWidth = width;
		blurHeight = height;
		Logger::Log("SunShadows: blurred in compute, %u x %u", width, height);
	}
	ComputeBlur = true;
	return true;
}

// Between technique 4/5's march and composite: the march's result is in the shadow pass texture, the composite reads Blurred.
void SunShadowsEffect::BeforePass(IDirect3DDevice9* Device, UINT Pass) {
	if (!ComputeBlur || Pass != 1) return;
	GpuScope scope(Device, "SunShadows.Blur");
	const D3DXVECTOR4& data = TheShaderManager->Effects.ShadowsExteriors->Constants.ScreenSpaceData;
	// 3500 and the end fade (SSS_MAXDEPTH) as SunShadows.fx passes them to DepthBlur
	if (!DxvkExt::DepthBlur(TheShaderManager->Effects.ShadowsExteriors->Textures.ShadowPassTexture,
		TheShaderManager->Effects.CombineDepth->Textures.CombinedDepthTexture, BlurTemp, Blurred,
		blurWidth, blurHeight, data.y, 3500.0f, data.z * data.x, TheRenderManager->CameraData.y)) {
		Logger::Log("[ERROR] : SunShadows compute blur failed, using the pixel shader");
		blurFailed = true;
		DxvkExt::ReportPath("BlurCompute", "SunShadows", DxvkExt::Path::Failed);
	}
	else DxvkExt::ReportPath("BlurCompute", "SunShadows", DxvkExt::Path::Compute);
}

bool SunShadowsEffect::DispatchContact(IDirect3DDevice9* Device) {
	INvgxDxvkExt* ext = DxvkExt::Get();
	ShadowsExteriorEffect* shadows = TheShaderManager->Effects.ShadowsExteriors;
	const ShadowsExteriorEffect::ShadowStruct& s = shadows->Constants;
	// DebugView 1 compares the old march with the pixel shader's contact march: that stays D3D9
	if (!ContactSetting || !ext || contactFailed || !Enabled || !Effect || !ShouldRender() ||
		s.ScreenSpaceData.x == 0.0f || s.ContactData.x == 0.0f || s.ContactData2.w == 1.0f || !Effect->GetTechnique(2)) {
		if (ContactSetting && ext) DxvkExt::ReportPath("ContactCompute", "SunShadows", contactFailed ? DxvkExt::Path::Failed : DxvkExt::Path::Pixel, contactFailed ? nullptr : "contact shadows not drawing");
		return false;
	}

	if (!ContactShader) {
		const NvgxBindingType bindings[] = { NVGX_BIND_CONSTANTS, NVGX_BIND_SAMPLED, NVGX_BIND_SAMPLED, NVGX_BIND_STORAGE };
		if (FAILED(ext->CreateComputeShader(SpvContact, sizeof(SpvContact), bindings, 4, sizeof(ContactConstants), &ContactShader))) {
			Logger::Log("[ERROR] : SunShadows could not create the contact shadow compute shader, using the pixel shader");
			contactFailed = true;
			return false;
		}
	}
	const UInt32 width = TheRenderManager->width, height = TheRenderManager->height;
	if (!ContactLight || contactWidth != width || contactHeight != height) {
		ReleaseContact();
		if (FAILED(ext->CreateStorageTexture(width, height, 1, D3DFMT_R32F, &ContactLight))) {
			Logger::Log("[ERROR] : SunShadows could not create the contact shadow target, using the pixel shader");
			contactFailed = true;
			return false;
		}
		contactWidth = width;
		contactHeight = height;
		Logger::Log("Contact shadows: marched in compute, %u x %u", width, height);
	}

	GpuScope scope(Device, "SunShadows.Contact");
	const D3DXMATRIX& proj = TheRenderManager->projMatrix;
	const D3DXVECTOR4& sun = TheShaderManager->ShaderConst.ViewSpaceLightDir;
	D3DXVECTOR3 light(sun.x, sun.y, sun.z);
	D3DXVec3Normalize(&light, &light);

	ContactConstants k = {};
	k.Project[0] = 0.5f + 0.5f * proj._31; k.Project[1] = 0.5f - 0.5f * proj._32;
	k.Project[2] = 0.5f * proj._11; k.Project[3] = -0.5f * proj._22;
	k.NearZ = TheRenderManager->CameraData.x;
	k.FarZ = TheRenderManager->CameraData.y;
	const int samples = (int)s.ContactData.y;
	k.MaxPixels = samples * 4.0f * height / 1080.0f;
	k.Size[0] = width; k.Size[1] = height; k.Size[3] = samples;
	k.Size[2] = (std::min)((int)ceilf(k.MaxPixels) + 1, 512 - 64);	// Contact.comp LINE
	k.RayLength = s.ContactData.z;
	k.Thickness = s.ContactData.w;
	k.MaxDepth = s.ScreenSpaceData.z * s.ScreenSpaceData.x;
	k.HardSamples = s.ContactData2.x;
	k.FadeSamples = s.ContactData2.y;
	const float toSun[3] = { light.x, light.y, light.z };
	ContactLines(k, toSun, width, height);
	if (!k.Lines) {	// nothing to march this frame: only this frame is drawn, compute stays on
		DxvkExt::ReportPath("ContactCompute", "SunShadows", DxvkExt::Path::Pixel, "no light lines this frame");
		return false;
	}

	NvgxResource resources[4] = {};
	resources[1] = { TheShaderManager->Effects.CombineDepth->Textures.CombinedDepthTexture, NULL, NVGX_ALL_MIPS };
	resources[2] = { TheTextureManager->DepthTextureViewModel, NULL, NVGX_ALL_MIPS };
	resources[3] = { ContactLight, NULL, 0 };
	if (SUCCEEDED(ext->Dispatch(ContactShader, resources, 4, &k, sizeof(k), 256, (k.Lines + 255) / 256, 1))) {
		DxvkExt::ReportPath("ContactCompute", "SunShadows", DxvkExt::Path::Compute);
		return true;
	}
	Logger::Log("[ERROR] : SunShadows contact shadow dispatch failed, using the pixel shader");
	contactFailed = true;
	DxvkExt::ReportPath("ContactCompute", "SunShadows", DxvkExt::Path::Failed);
	return false;
}
