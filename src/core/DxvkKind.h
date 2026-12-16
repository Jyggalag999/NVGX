#pragma once

// Which d3d9.dll is running (RenderManager.cpp). Nvgx = our DXVK build (it exports NVGX_GetDxvkInfo).
enum class DxvkKind { None, Stock, Nvgx };

DxvkKind	GetDxvkKind();				// read once
const char*	DxvkKindName();				// "none", "stock DXVK", "NVGX DXVK 3.2.1"
bool		DxvkSharpensCoverage();		// our build with d3d9.sharpenAlphaToCoverage on
bool		DxvkTMSAAOverridden();		// DisableTMSAAWithDXVK is applied this session
std::string	DxvkStatusText();			// the menu's line under DisableTMSAAWithDXVK
