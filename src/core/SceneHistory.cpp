#include "SceneHistory.h"
#include "GpuProfiler.h"

void ViewReprojection(const D3DXMATRIX& viewNow, const D3DXMATRIX& invViewNow,
	const D3DXMATRIX& viewLast, const D3DXMATRIX& invViewLast, const D3DXMATRIX& projLast, D3DXMATRIX* result) {
	double rotation[3][3];
	for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
		double sum = 0.0;
		for (int k = 0; k < 3; k++) sum += (double)viewNow.m[k][i] * (double)viewLast.m[k][j];
		rotation[i][j] = sum;
	}
	const double move[3] = { (double)invViewNow._41 - invViewLast._41, (double)invViewNow._42 - invViewLast._42,
		(double)invViewNow._43 - invViewLast._43 };
	double translation[3];
	for (int j = 0; j < 3; j++) translation[j] = move[0] * viewLast.m[0][j] + move[1] * viewLast.m[1][j] + move[2] * viewLast.m[2][j];
	D3DXMATRIX toLastView;
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) toLastView.m[i][j] = (float)rotation[i][j];
		toLastView.m[i][3] = 0.0f;
		toLastView.m[3][i] = (float)translation[i];
	}
	toLastView.m[3][3] = 1.0f;
	D3DXMatrixMultiply(result, &toLastView, &projLast);
}

void SceneHistory::Capture(IDirect3DDevice9* Device, IDirect3DSurface9* Source, IDirect3DSurface9* DepthSource) {
	time = -1.0;
	DepthFar = 0.0f;
	D3DSURFACE_DESC source = {};
	if (!Source || FAILED(Source->GetDesc(&source))) return;
	if (!Surface || format != source.Format || width != source.Width || height != source.Height) {
		if (Surface) { Surface->Release(); Surface = nullptr; }
		if (Texture) { Texture->Release(); Texture = nullptr; }
		time = -1.0;
		if (FAILED(Device->CreateTexture((source.Width + 1) / 2, (source.Height + 1) / 2, 1, D3DUSAGE_RENDERTARGET, source.Format, D3DPOOL_DEFAULT, &Texture, NULL))) {
			static bool reported = false;
			if (!reported) Logger::Log("[ERROR] : Scene history texture could not be created (format %i)", (int)source.Format);
			reported = true;
			return;
		}
		Texture->GetSurfaceLevel(0, &Surface);
		format = source.Format;
		width = source.Width;
		height = source.Height;
	}
	GpuScope gpuScope(Device, "SceneHistory");
	if (FAILED(Device->StretchRect(Source, NULL, Surface, NULL, D3DTEXF_LINEAR))) { time = -1.0; return; }
	// Only lit reflections need previous depth. Keep the colour history usable for GI if this copy fails.
	D3DSURFACE_DESC depth = {};
	if (DepthSource && SUCCEEDED(DepthSource->GetDesc(&depth))) {
		if (!depthSurface || depth.Width != depthDesc.Width || depth.Height != depthDesc.Height || depth.Format != depthDesc.Format) {
			if (depthSurface) { depthSurface->Release(); depthSurface = nullptr; }
			if (DepthTexture) { DepthTexture->Release(); DepthTexture = nullptr; }
			if (SUCCEEDED(Device->CreateTexture((depth.Width + 1) / 2, (depth.Height + 1) / 2, 1,
				D3DUSAGE_RENDERTARGET, depth.Format, D3DPOOL_DEFAULT, &DepthTexture, nullptr))) {
				DepthTexture->GetSurfaceLevel(0, &depthSurface);
				depthDesc = depth;
			}
		}
		if (depthSurface && SUCCEEDED(Device->StretchRect(DepthSource, nullptr, depthSurface, nullptr, D3DTEXF_NONE)))
			DepthFar = TheRenderManager->CameraData.y;
	}
	view = TheRenderManager->viewMatrix;
	invView = TheRenderManager->InvViewMatrix;
	proj = TheRenderManager->projMatrix;
	time = TheFrameRateManager->Time;
}

bool SceneHistory::Usable() {
	const double age = TheFrameRateManager->Time - time;
	if (!Texture || time < 0.0 || age <= 0.0 || age > 0.5 || TheShaderManager->GameState.isCellChanged) return false;
	ViewReprojection(TheRenderManager->viewMatrix, TheRenderManager->InvViewMatrix, view, invView, proj, &Reproject);
	return true;
}
