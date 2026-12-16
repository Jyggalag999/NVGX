#pragma once

// NVGX compute extension of our DXVK build. The same file is used by the DXVK
// fork (src/d3d9) and by NVGX (Source Code/src/core): keep both copies equal.
//
// Get it with device->QueryInterface(__uuidof(INvgxDxvkExt), ...) or
// IID_INvgxDxvkExt. Any other d3d9.dll returns E_NOINTERFACE.
// Call everything from the thread that renders with the device.

#include <d3d9.h>
#include <stdint.h>

#define NVGX_DXVK_EXT_VERSION 1u

#define NVGX_DXVK_CAP_COMPUTE 1u
#define NVGX_DXVK_CAP_SAMPLER 2u // NVGX_BIND_SAMPLER_LINEAR

// What sits at binding N of set 0. Binding numbers are the array index
// given to CreateComputeShader.
enum NvgxBindingType : uint32_t {
  NVGX_BIND_CONSTANTS = 0, // uniform block, filled from Dispatch's constants
  NVGX_BIND_SAMPLED   = 1, // sampled image (texelFetch, or with the sampler below)
  NVGX_BIND_STORAGE   = 2, // storage image of a CreateStorageTexture texture
  NVGX_BIND_BUFFER    = 3, // storage buffer made by CreateBuffer
  // A linear, clamp-to-edge sampler, at most one per shader. The shader declares
  // no binding N for it: it declares "uniform sampler s[]" at set 1 binding 0 and
  // a push constant block whose first uint holds the index into s (low 16 bits).
  NVGX_BIND_SAMPLER_LINEAR = 4,
};

#define NVGX_MAX_BINDINGS 8u
#define NVGX_MAX_CONSTANTS 4096u
#define NVGX_ALL_MIPS 0xffffffffu

// One entry per binding. The CONSTANTS entry is ignored.
struct NvgxResource {
  IDirect3DTexture9* texture; // SAMPLED, STORAGE
  IUnknown*          buffer;  // BUFFER
  uint32_t           mip;     // SAMPLED: one level, or NVGX_ALL_MIPS. STORAGE: the level written
};

struct NvgxDxvkExtInfo {
  uint32_t version;
  uint32_t caps;
  uint32_t subgroupSize;
  uint32_t maxSharedMemory;
  char     deviceName[256];
};

static const GUID IID_INvgxDxvkExt =
  { 0x7c1f0a52, 0x6b0e, 0x4d8a, { 0x9a, 0x35, 0x41, 0x72, 0x5e, 0x0c, 0xd9, 0x83 } };

struct INvgxDxvkExt : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE GetInfo(NvgxDxvkExtInfo* pInfo) = 0;

  // spirv: a compute shader with entry point "main". The pipeline is compiled now.
  virtual HRESULT STDMETHODCALLTYPE CreateComputeShader(
    const uint32_t* pSpirv, uint32_t SizeInBytes,
    const NvgxBindingType* pBindings, uint32_t BindingCount,
    uint32_t ConstantSize, IUnknown** ppShader) = 0;

  // A default-pool render target texture that compute shaders can also write.
  // Release it before a device reset, like any default-pool resource.
  virtual HRESULT STDMETHODCALLTYPE CreateStorageTexture(
    UINT Width, UINT Height, UINT Levels, D3DFORMAT Format,
    IDirect3DTexture9** ppTexture) = 0;

  // GPU storage buffer, usable as indirect dispatch arguments.
  virtual HRESULT STDMETHODCALLTYPE CreateBuffer(uint32_t SizeInBytes, IUnknown** ppBuffer) = 0;

  virtual HRESULT STDMETHODCALLTYPE Dispatch(
    IUnknown* pShader, const NvgxResource* pResources, uint32_t ResourceCount,
    const void* pConstants, uint32_t ConstantSize,
    uint32_t GroupsX, uint32_t GroupsY, uint32_t GroupsZ) = 0;

  // pArgs: a CreateBuffer buffer holding VkDispatchIndirectCommand (3 uints) at Offset.
  virtual HRESULT STDMETHODCALLTYPE DispatchIndirect(
    IUnknown* pShader, const NvgxResource* pResources, uint32_t ResourceCount,
    const void* pConstants, uint32_t ConstantSize,
    IUnknown* pArgs, uint32_t Offset) = 0;
};
