#include "MenuBackend.h"
#include "MenuInput.h"
#include "MenuTheme.h"
#include <vector>
#include <algorithm>
#include "../../../lib/imgui/imgui.h"
#include "../../../lib/imgui/imgui_internal.h" // ImGui::RenderMouseCursor
#include "../../../lib/imgui/backends/imgui_impl_dx9.h"
#include "../../../lib/imgui/backends/imgui_impl_win32.h"

namespace {
	constexpr float BaseFontSize = 17.0f;
	constexpr float CursorScale = 1.75f;	// menu cursor size at 1080p (ImGui's default is 1.0, unscaled)

	bool		gMenuOpen = false;

	bool		gInitialised = false;
	bool		gFailed = false;
	bool		gStyleDirty = true;
	float		gScale = 0.0f;
	bool		gFontsBuilt = false;

	// NiDX9Renderer reset notification: bBeforeReset = true right before the D3D device is reset, false right after.
	bool __cdecl OnDeviceReset(bool abBeforeReset, void*) {
		if (!gInitialised) return true;
		if (abBeforeReset)
			ImGui_ImplDX9_InvalidateDeviceObjects();
		else
			ImGui_ImplDX9_CreateDeviceObjects();
		return true;
	}

	float ScreenScale() {
		float scale = (float)TheRenderManager->height / 1080.0f;
		if (scale < 0.5f) scale = 0.5f;
		if (scale > 3.0f) scale = 3.0f;
		return scale;
	}

	void BuildFonts(float scale) {
		ImGui_ImplDX9_InvalidateDeviceObjects(); // drops the font texture; the backend rebuilds it on the next frame
		MenuTheme::LoadFonts(floorf(BaseFontSize * scale + 0.5f));
		gFontsBuilt = true;
	}
}

bool MenuBackend::IsInitialised() { return gInitialised; }
ImFont* MenuBackend::FontRegular() { return MenuTheme::BodyFont(); }
ImFont* MenuBackend::FontSemiBold() { return MenuTheme::HeadingFont(); }
float MenuBackend::Scale() { return gScale; }
void MenuBackend::RequestStyleRefresh() { gStyleDirty = true; }

namespace {
	bool gSeeThrough = false;

	// See-through mode: a dark copy of every text triangle, offset by about a pixel, drawn just before it, so text reads
	// over a bright sky. Text quads are the ones that sample the font atlas away from its white pixel (shapes use the
	// white pixel). Each original draw command gets a shadow command in front of it with its own vertex range, so 16-bit
	// indices stay valid.
	void AddTextShadow(ImDrawData* data, float offset) {
		if (!data) return;
		const ImVec2 white = ImGui::GetIO().Fonts->TexUvWhitePixel;
		data->TotalVtxCount = data->TotalIdxCount = 0;
		std::vector<int> remap;
		for (ImDrawList* list : data->CmdLists) {
			ImVector<ImDrawCmd> cmds;
			ImVector<ImDrawIdx> idx;
			cmds.reserve(list->CmdBuffer.Size * 2);
			idx.reserve(list->IdxBuffer.Size * 2);
			for (const ImDrawCmd& cmd : list->CmdBuffer) {
				if (!cmd.UserCallback && cmd.ElemCount >= 3) {
					ImDrawCmd sh = cmd;
					sh.VtxOffset = (unsigned)list->VtxBuffer.Size;
					sh.IdxOffset = (unsigned)idx.Size;
					sh.ElemCount = 0;
					remap.clear();
					for (unsigned i = 0; i + 2 < cmd.ElemCount; i += 3) {
						const ImDrawIdx* t = &list->IdxBuffer[cmd.IdxOffset + i];
						bool text = true;
						for (int k = 0; k < 3 && text; k++) {
							const ImVec2 uv = list->VtxBuffer[cmd.VtxOffset + t[k]].uv;
							text = uv.x != white.x || uv.y != white.y;
						}
						if (!text) continue;
						for (int k = 0; k < 3; k++) {
							if (t[k] >= remap.size()) remap.resize(t[k] + 1, -1);
							if (remap[t[k]] < 0) {
								ImDrawVert v = list->VtxBuffer[cmd.VtxOffset + t[k]];
								v.pos.x += offset; v.pos.y += offset;
								v.col = (v.col & IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 0);	// black, same alpha
								remap[t[k]] = list->VtxBuffer.Size - (int)sh.VtxOffset;
								list->VtxBuffer.push_back(v);
							}
							idx.push_back((ImDrawIdx)remap[t[k]]);
						}
						sh.ElemCount += 3;
					}
					if (sh.ElemCount) cmds.push_back(sh);
				}
				ImDrawCmd orig = cmd;
				orig.IdxOffset = (unsigned)idx.Size;
				for (unsigned i = 0; i < cmd.ElemCount; i++) idx.push_back(list->IdxBuffer[cmd.IdxOffset + i]);
				cmds.push_back(orig);
			}
			list->CmdBuffer.swap(cmds);
			list->IdxBuffer.swap(idx);
			data->TotalVtxCount += list->VtxBuffer.Size;
			data->TotalIdxCount += list->IdxBuffer.Size;
		}
	}
}

void MenuBackend::ToggleSeeThrough() { gSeeThrough = !gSeeThrough; gStyleDirty = true; Logger::Log("Menu: see-through edit mode %s.", gSeeThrough ? "on" : "off"); }
bool MenuBackend::SeeThrough() { return gSeeThrough; }

bool MenuBackend::EnsureInit() {
	if (gInitialised) return true;
	if (gFailed) return false;

	NiDX9Renderer* renderer = NiDX9Renderer::GetSingleton();
	IDirect3DDevice9* device = TheRenderManager ? TheRenderManager->device : nullptr;
	if (!renderer || !device) return false;

	HWND hwnd = renderer->windowDevice ? renderer->windowDevice : renderer->windowFocus;
	if (!hwnd || !IsWindow(hwnd)) return false;

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr; // do not write imgui.ini into the game folder
	io.LogFilename = nullptr;
	io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange; // the game owns the Windows cursor; ImGui draws its own

	if (!ImGui_ImplWin32_Init(hwnd) || !ImGui_ImplDX9_Init(device)) {
		Logger::Log("Menu: ImGui backend initialisation failed, the menu is disabled.");
		ImGui::DestroyContext();
		gFailed = true;
		return false;
	}

	// Release and rebuild ImGui's D3D objects around every device reset (alt-tab, resolution change).
	ThisCall(0x0086BAE0, renderer, (void*)OnDeviceReset, (void*)nullptr);

	gInitialised = true;
	gStyleDirty = true;
	MenuInput::InstallWndProc(hwnd);
	Logger::Log("Menu: ImGui %s initialised.", IMGUI_VERSION);
	return true;
}

bool MenuBackend::BeginFrame(bool menuOpen) {
	if (!EnsureInit()) return false;

	const float scale = ScreenScale();
	if (gStyleDirty || scale != gScale) {
		if (scale != gScale || !gFontsBuilt) BuildFonts(scale);
		gScale = scale;
		const auto& m = TheSettingManager->SettingsMain.Menu;
		MenuTheme::Colors colors;
		memcpy(colors.accent, m.AccentColor, 3);
		memcpy(colors.background, m.BackgroundColor, 3);
		memcpy(colors.panel, m.PanelColor, 3);
		memcpy(colors.frame, m.FrameColor, 3);
		memcpy(colors.text, m.TextColor, 3);
		colors.backgroundAlpha = gSeeThrough ? m.EditOpacity : 1.0f;
		MenuTheme::Apply(scale, colors);
		gStyleDirty = false;
	}

	ImGuiIO& io = ImGui::GetIO();
	io.MouseDrawCursor = false; // drawn in EndFrame instead, bigger, in the accent color
	gMenuOpen = menuOpen;
	MenuTheme::SetPlainFont(TheSettingManager->SettingsMain.Menu.PlainFont);

	ImGui_ImplDX9_NewFrame();
	ImGui_ImplWin32_NewFrame();
	// Size the screen from the back buffer the menu draws into, not the window. Under Wine/Proton the window's client
	// rect can come back 0 pixels tall mid-session, and ImGui then draws nothing while the menu stays open.
	if (TheRenderManager && TheRenderManager->width > 0 && TheRenderManager->height > 0)
		io.DisplaySize = ImVec2((float)TheRenderManager->width, (float)TheRenderManager->height);
	if (menuOpen) MenuInput::FeedInput(); // after the backend's GetCursorPos fallback, so the menu's cursor wins
	ImGui::NewFrame();
	return true;
}

void MenuBackend::EndFrame() {
	if (gMenuOpen && ImGui::GetMouseCursor() != ImGuiMouseCursor_None)
		ImGui::RenderMouseCursor(ImGui::GetIO().MousePos, CursorScale * gScale, ImGui::GetMouseCursor(),
			MenuTheme::CursorFill(TheSettingManager->SettingsMain.Menu.CursorMatchesAccent, TheSettingManager->SettingsMain.Menu.CursorColor), IM_COL32(0, 0, 0, 255), IM_COL32(0, 0, 0, 96));
	MenuTheme::DecorateScrollbars();
	ImGui::EndFrame();
	ImGui::Render();
	if (gSeeThrough && gMenuOpen) AddTextShadow(ImGui::GetDrawData(), (std::max)(1.0f, gScale * 1.25f));
	ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
}
