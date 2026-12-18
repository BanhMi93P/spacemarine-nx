/**
 * @file    gpu/d3d/hooks/state.cpp
 * @brief   N&B's D3D state calls, hooked with the native ports (d3d_native.h).
 *
 * The render and sampler state setters are the ones N&B's state tables name
 * (D3D::InitializeApiState puts them into every device's dispatch table,
 * which the game's inline SetRenderState / SetSamplerState call through).
 * The rest are D3DDevice_Set* and the CDevice internals that write the ring.
 */
#include <cstring>

#include <rex/hook.h>

#include "renut_engine/gpu/banjo_renut_select.h"
#include <rex/types.h>

#include "renut_engine/gpu/d3d/d3d_native.h"
#include "renut_engine/gpu/guest/guest_memory.h"
#include "renut_engine/gpu/banjo_renut_tuning.h"  // blur-nx (2026-11-10, port 76; its key 213): OcclusionQueriesOn
#include "renut_engine/gpu/log.h"
#include "renut_engine/gpu/render/surfaces.h"  // blur-nx (2026-11-10, port 76; its key 215): NoteSurfaceHeader
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>

#include <rex/cvar.h>

// katamari-nx (2026-11-24, the collection screen's columns 2 and 4): the game's viewport and scissor calls as given,
// and what the device holds after each, for a short window.
REXCVAR_DEFINE_INT32(katamari_diag_viewport_log_s, 0, "Katamari/Debug",
                     "Diagnostic: this many seconds after the first SetViewport, log the next "
                     "katamari_diag_viewport_log_count SetViewport / SetScissorRect calls with their arguments and the "
                     "device's viewport and window scissor after each ([vplog]; 0 = off)");
REXCVAR_DEFINE_INT32(katamari_diag_viewport_log_count, 400, "Katamari/Debug",
                     "Diagnostic: how many calls katamari_diag_viewport_log_s logs");

using namespace renut::gpu;

namespace {

// Whether this call is in katamari_diag_viewport_log_s's window (game thread only): from that second for 15 s, calls
// that pass 'wanted' (the full-screen ones are thousands a frame), at most katamari_diag_viewport_log_count.
bool ViewportLogOn(bool wanted = true) {
  static const int32_t at = REXCVAR_GET(katamari_diag_viewport_log_s);
  if (at <= 0) [[likely]]
    return false;
  static const auto start = std::chrono::steady_clock::now();
  static int32_t left = REXCVAR_GET(katamari_diag_viewport_log_count);
  const auto since = std::chrono::steady_clock::now() - start;
  if (!wanted || left <= 0 || since < std::chrono::seconds(at) || since > std::chrono::seconds(at + 15))
    return false;
  --left;
  return true;
}

void ViewportLogAfter(const char *what, u32 device) {
  const native::Device d = native::DeviceAt(device);
  if (!d)
    return;
  const auto f = [&](u32 o) { return std::bit_cast<float>(d.W(o)); };
  const u32 tl = d.W(native::off::WindowScissorTL), br = d.W(native::off::WindowScissorBR);
  RGPU_INFO("[vplog]   after {}: viewport {} {} {} {} | scissor rect {} {} {} {} test {} | window {},{} - {},{} | "
            "vport x {} + {} y {} + {}",
            what, f(d3d::kDeviceOffsetViewport), f(d3d::kDeviceOffsetViewport + 4),
            f(d3d::kDeviceOffsetViewport + 8), f(d3d::kDeviceOffsetViewport + 12),
            i32(d.W(native::off::ScissorRect)), i32(d.W(native::off::ScissorRect + 4)),
            i32(d.W(native::off::ScissorRect + 8)), i32(d.W(native::off::ScissorRect + 12)),
            d.W(0x2F80), tl & 0x7FFF, (tl >> 16) & 0x7FFF, br & 0x7FFF, (br >> 16) & 0x7FFF,
            f(0x2908), f(0x290C), f(0x2910), f(0x2914));
}

template <u32 State>
void SetRenderStateHook(u32 device, u32 value) {
  native::SetRenderState(native::DeviceAt(device), State, value);
}

template <u32 State>
void SetSamplerStateHook(u32 device, u32 sampler, u32 value) {
  native::SetSamplerState(native::DeviceAt(device), sampler, State, value);
}

template <u32 State>
u32 GetRenderStateHook(u32 device) {
  return native::GetRenderState(native::DeviceAt(device), State);
}

template <u32 State>
u32 GetSamplerStateHook(u32 device, u32 sampler) {
  return native::GetSamplerState(native::DeviceAt(device), sampler, State);
}

// The device's AddRef of a resource it hands out (D3DResource_AddRef,
// resource.cpp).
u32 AddRefResource(u32 resource) {
  return native::AddRefResource(resource);
}

// D3DSurface *GetRenderTarget(D3DDevice*, DWORD Index) [0x82636ED0]
u32 D3DDevice_GetRenderTarget_hook(u32 device, u32 index) {
  const native::Device d = native::DeviceAt(device);
  const u32 surface = d && index < 4 ? d.W(native::off::RenderTargets + index * 4) : 0;
  if (surface)
    AddRefResource(surface);
  return surface;
}

// D3DSurface *GetDepthStencilSurface(D3DDevice*) [0x82636F10]
u32 D3DDevice_GetDepthStencilSurface_hook(u32 device) {
  const native::Device d = native::DeviceAt(device);
  const u32 surface = d ? d.W(native::off::DepthStencil) : 0;
  if (surface)
    AddRefResource(surface);
  return surface;
}

// D3DVertexBuffer *GetStreamSource(D3DDevice*, UINT StreamNumber,
//     UINT *pOffsetInBytes, UINT *pStride) [0x82636E40]: the offset is the
// stream's fetch constant address less the buffer's.
u32 D3DDevice_GetStreamSource_hook(u32 device, u32 stream, mapped_u32 offset, mapped_u32 stride) {
  const native::Device d = native::DeviceAt(device);
  if (!d || stream >= 16)
    return 0;
  const u32 buffer = d.W(native::off::StreamSources + stream * 4);
  u32 bytes = 0;
  if (buffer) {
    const u32 fetch = d.W(native::off::TextureFetch + (95 - stream) * 8);
    bytes = fetch - native::GpuAddress(GuestPtr<const be_u32>(buffer)[6]);
    AddRefResource(buffer);
  }
  if (offset)
    *offset = bytes;
  if (stride)
    *stride = u32(d.B(native::off::StreamStrides + stream)) << 2;
  return buffer;
}

// void D3DDevice_GetViewport(D3DDevice*, D3DVIEWPORT9*) [0x82244B18]
void D3DDevice_GetViewport_hook(u32 device, mapped_u32 viewport) {
  const native::Device d = native::DeviceAt(device);
  if (!d || !viewport)
    return;
  for (u32 i = 0; i < 4; ++i)  // fctidz, the low word
    viewport[i] = u32(native::TruncateToI64(d.F(d3d::kDeviceOffsetViewport + i * 4)));
  viewport[4] = d.W(d3d::kDeviceOffsetViewport + 16);
  viewport[5] = d.W(d3d::kDeviceOffsetViewport + 20);
}

// void D3DDevice_SetClipPlane(D3DDevice*, DWORD Index, const float *pPlane) [0x826370E8]
void D3DDevice_SetClipPlane_hook(u32 device, u32 index, mapped_u32 plane) {
  native::Device d = native::DeviceAt(device);
  if (!d || !plane || index >= 6)
    return;
  for (u32 i = 0; i < 4; ++i)
    d.SetW(0x2820 + index * 16 + i * 4, plane[i]);
  d.Dirty(4, u64(1) << (54 - index));
}

// void D3DDevice_SetVertexFetchConstant(D3DDevice*, UINT VertexFetchRegister,
//     D3DVertexBuffer*, UINT Offset) [0x82637138]: a vertex fetch slot of the
// 3 in a fetch constant, made a vertex fetch constant first.
void D3DDevice_SetVertexFetchConstant_hook(u32 device, u32 reg, u32 vertex_buffer, u32 offset) {
  native::Device d = native::DeviceAt(device);
  const auto *vb = vertex_buffer ? GuestPtr<const be_u32>(vertex_buffer) : nullptr;
  if (!d || !vb || reg > 0x5F)
    return;
  const u32 slot = (0x5F - reg) / 3;
  const u32 part = (0x5F - reg) - slot * 3;
  const u32 constant = native::off::TextureFetch + slot * 24;
  const u32 type = d.W(constant) & 3;
  if (type == 0 || type == 2)
    std::memset(d.bytes + constant, 0, 24);
  d.TouchRange(constant, 24);  // banjo-nx (2026-10-26, banjo_renut_tags)
  d.SetW(constant, native::Insert(d.W(constant), 1, 0, 2));
  d.Dirty(3, u64(1) << (31 - slot));
  d.SetW(constant + part * 8, native::GpuAddress(u32(vb[6]) + offset));
  d.SetW(constant + part * 8 + 4, native::Insert(u32(vb[7]) - offset, 1, 28, 2));
}

// The boolean and integer shader constants (D3DDevice_Set{Vertex,Pixel}
// ShaderConstant{B,I}): bits from 0x2780 (vertex) / 0x2790 (pixel), a word
// of x, y, z bytes each from 0x27A0 / 0x27E0.
void SetShaderConstantsB(u32 device, u32 base, u32 start, mapped_u32 data, u32 count) {
  native::Device d = native::DeviceAt(device);
  if (!d || !data)
    return;
  for (u32 i = 0; i < count; ++i, ++start) {
    const u32 word = base + (start >> 5) * 4;
    const u32 bit = 1u << (start & 31);
    d.SetW(word, (d.W(word) & ~bit) | ((u32(data[i]) & 1) << (start & 31)));
  }
  d.Dirty(4, u64(1) << 56);
}

void SetShaderConstantsI(u32 device, u32 base, u32 start, mapped_u32 data, u32 count) {
  native::Device d = native::DeviceAt(device);
  if (!d || !data)
    return;
  for (u32 i = 0; i < count; ++i) {
    const u32 x = u32(data[i * 4]) & 0xFF, y = u32(data[i * 4 + 1]) & 0xFF;
    const u32 z = u32(data[i * 4 + 2]) & 0xFF;
    d.SetW(base + (start + i) * 4, (z << 16) | (y << 8) | x);
  }
  d.Dirty(4, u64(1) << 56);
}

// void D3DDevice_SetVertexShaderConstantB(D3DDevice*, UINT StartRegister,
//     const BOOL*, UINT BoolCount) [0x821F0B40], and the others alike.
void D3DDevice_SetVertexShaderConstantB_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsB(device, 0x2780, start, data, count);
}
void D3DDevice_SetPixelShaderConstantB_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsB(device, 0x2790, start, data, count);
}
void D3DDevice_SetVertexShaderConstantI_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsI(device, 0x27A0, start, data, count);
}
void D3DDevice_SetPixelShaderConstantI_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsI(device, 0x27E0, start, data, count);
}

// void D3DDevice_EndIndexedVertices(D3DDevice*) [0x8263ED90]: the inline end
// of BeginIndexedVertices, back to the ring pointer it saved.
void D3DDevice_EndIndexedVertices_hook(u32 device) {
  native::Device d = native::DeviceAt(device);
  if (d)
    d.SetW(native::off::Ring, d.W(0x3474));  // katamari-nx: 0x3484->0x3474
}

// void D3DDevice_SetTexture(D3DDevice*, DWORD Sampler, D3DBaseTexture*,
//     UINT64 PendingMask3) [0x821FE558]; the mask is the sampler's fetch
// constant bit, which the port derives from Sampler.
void D3DDevice_SetTexture_hook(u32 device, u32 sampler, u32 texture) {
  native::SetTexture(native::DeviceAt(device), sampler, texture);
}

// void D3DDevice_SetStreamSource(D3DDevice*, UINT StreamNumber, D3DVertexBuffer*,
//     UINT OffsetInBytes, UINT Stride, UINT64 PendingMask3) [0x821F9438]
void D3DDevice_SetStreamSource_hook(u32 device, u32 stream, u32 vertex_buffer, u32 offset,
                                    u32 stride) {
  native::SetStreamSource(native::DeviceAt(device), stream, vertex_buffer, offset, stride);
}

// void D3DDevice_SetIndices(D3DDevice*, D3DIndexBuffer*) [0x821DE438]
void D3DDevice_SetIndices_hook(u32 device, u32 index_buffer) {
  native::SetIndices(native::DeviceAt(device), index_buffer);
}

// void D3DDevice_SetVertexDeclaration(D3DDevice*, D3DVertexDeclaration*) [0x821D5060]
void D3DDevice_SetVertexDeclaration_hook(u32 device, u32 declaration) {
  native::SetVertexDeclaration(native::DeviceAt(device), declaration);
}

// void D3DDevice_SetViewport(D3DDevice*, const D3DVIEWPORT9*) [0x821F2090]
void D3DDevice_SetViewport_hook(u32 device, u32 viewport) {
  static const bool vplog = REXCVAR_GET(katamari_diag_viewport_log_s) > 0;
  const auto *v = vplog ? GuestPtr<const be_u32>(viewport) : nullptr;
  if (v && ViewportLogOn(u32(v[2]) <= 300 || u32(v[3]) <= 300)) [[unlikely]] {
      RGPU_INFO("[vplog] SetViewport(struct {:08X}): {} {} {} {} z {} {}", viewport, u32(v[0]), u32(v[1]), u32(v[2]),
                u32(v[3]), std::bit_cast<float>(u32(v[4])), std::bit_cast<float>(u32(v[5])));
    native::SetViewport(native::DeviceAt(device), viewport);
    ViewportLogAfter("SetViewport", device);
    return;
  }
  native::SetViewport(native::DeviceAt(device), viewport);
}

// void D3D::SetViewport(D3DDevice*, float X, float Y, float Width, float Height,
//     float MinZ, float MaxZ) [0x821F2110]
void D3D_SetViewport_hook(u32 device, float x, float y, float width, float height, float min_z,
                          float max_z) {
  static const bool vplog = REXCVAR_GET(katamari_diag_viewport_log_s) > 0;
  if (vplog && ViewportLogOn(width <= 300.0f || height <= 300.0f)) [[unlikely]] {
    RGPU_INFO("[vplog] D3D::SetViewport(floats): {} {} {} {} z {} {}", x, y, width, height, min_z, max_z);
    native::SetViewport(native::DeviceAt(device), x, y, width, height, min_z, max_z);
    ViewportLogAfter("D3D::SetViewport", device);
    return;
  }
  native::SetViewport(native::DeviceAt(device), x, y, width, height, min_z, max_z);
}

// void D3DDevice_SetScissorRect(D3DDevice*, const RECT*) [0x821F2368]
void D3DDevice_SetScissorRect_hook(u32 device, mapped_u32 rect) {
  if (!rect)
    return;
  static const bool vplog = REXCVAR_GET(katamari_diag_viewport_log_s) > 0;
  const bool log = vplog && ViewportLogOn(!(u32(rect[0]) == 0 && u32(rect[1]) == 0 &&
                                            ((u32(rect[2]) == 65535 && u32(rect[3]) == 65535) ||
                                             (u32(rect[2]) == 1280 && u32(rect[3]) == 720))));
  if (log) [[unlikely]]
    RGPU_INFO("[vplog] SetScissorRect: {} {} {} {}", i32(u32(rect[0])), i32(u32(rect[1])), i32(u32(rect[2])),
              i32(u32(rect[3])));
  native::SetScissorRect(native::DeviceAt(device), i32(u32(rect[0])), i32(u32(rect[1])),
                         i32(u32(rect[2])), i32(u32(rect[3])));
  if (log) [[unlikely]]
    ViewportLogAfter("SetScissorRect", device);
}

// void D3D::SetSurfaceClip(CDevice*, int, int, int, int) [0x821F2460]: the
// window scissor and per-tile clip packets, nothing else.
void D3D_SetSurfaceClip_hook(u32 /*device*/, u32, u32, u32, u32) {}

// void D3DDevice_SetRenderTarget(D3DDevice*, DWORD Index, D3DSurface*) [0x82248BD0]
void D3DDevice_SetRenderTarget_hook(u32 device, u32 index, u32 surface) {
  NoteSurfaceHeader(surface);  // blur-nx (2026-11-10, port 76; its key 215: blur_renut_stack_surface_headers)
  native::SetRenderTarget(native::DeviceAt(device), index, surface);
}

// void D3DDevice_SetDepthStencilSurface(D3DDevice*, D3DSurface*) [0x82248FB0]
void D3DDevice_SetDepthStencilSurface_hook(u32 device, u32 surface) {
  NoteSurfaceHeader(surface);  // blur-nx (2026-11-10, port 76; its key 215: blur_renut_stack_surface_headers)
  native::SetDepthStencilSurface(native::DeviceAt(device), surface);
}

// void D3D::SetSurfaceInfo(CDevice*, D3DSurface*) [0x82248F20]
void D3D_SetSurfaceInfo_hook(u32 device, u32 surface) {
  native::SetSurfaceInfo(native::DeviceAt(device), surface);
}

// void D3DDevice_SetPredication(D3DDevice*, DWORD PredicationMask) [0x821F9A48]
void D3DDevice_SetPredication_hook(u32 device, u32 mask) {
  native::SetPredication(native::DeviceAt(device), mask);
}

// void D3DDevice_SetCommandBufferPredication(D3DDevice*, DWORD TilePredication,
//     DWORD RunPredication) [0x826411C0]
void D3DDevice_SetCommandBufferPredication_hook(u32 device, u32 tile_predication,
                                                u32 run_predication) {
  native::SetCommandBufferPredication(native::DeviceAt(device), tile_predication,
                                      run_predication);
}

// void D3DDevice_SetShaderGPRAllocation(D3DDevice*, DWORD Flags,
//     DWORD VertexShaderCount, DWORD PixelShaderCount) [0x821EFD38]
void D3DDevice_SetShaderGPRAllocation_hook(u32 device, u32 flags, u32 vertex_count,
                                           u32 pixel_count) {
  native::SetShaderGPRAllocation(native::DeviceAt(device), flags, vertex_count, pixel_count);
}

// void D3D::CleanupGprAllocationSetup(CDevice*) [0x82637208]
void D3D_CleanupGprAllocationSetup_hook(u32 device) {
  native::CleanupGprAllocationSetup(native::DeviceAt(device));
}

// void D3DDevice_SetScreenExtentQueryMode(D3DDevice*, D3DSCREENEXTENTQUERYMODE)
// [0x826414C0]
void D3DDevice_SetScreenExtentQueryMode_hook(u32 device, u32 mode) {
  native::SetScreenExtentQueryMode(native::DeviceAt(device), mode);
}

// void D3DDevice_UnsetAll(D3DDevice*) [0x82634C10]
void D3DDevice_UnsetAll_hook(u32 device) {
  native::UnsetAll(native::DeviceAt(device));
}

// void D3D::ResetAllState(CDevice*, BOOL) [0x82255C98]
void D3D_ResetAllState_hook(u32 device, u32 /*skip_packets*/) {
  native::ResetAllState(native::DeviceAt(device));
}

// void D3D::InvalidateConstants(D3DDevice*) [0x82634B90]
void D3D_InvalidateConstants_hook(u32 device) {
  native::InvalidateConstants(native::DeviceAt(device));
}

// void D3DDevice_BlockUntilIdle(D3DDevice*) [0x82640010] (IDA: the second
// D3D::InvalidateConstants): waits for the device's current fence (N&B calls
// it before releasing a device).
void D3DDevice_BlockUntilIdle_hook(u32 device) {
  native::InvalidateConstantsAndWait(native::DeviceAt(device));
}

} // namespace

// blur-nx (2026-11-10/11, port 76; its key 213: blur_renut_occlusion_queries): D3DQuery_GetData's answer. Renut runs no
// GPU packets, so the counts an occlusion query waits for never come: under Renut, Issue(END) leaves the sample blocks
// as they were (zeros, then whatever the memory held) and GetData said "not ready" to every query for ever, so whatever
// a game hides by a query was never drawn (Blur's light glows, the tail lights' red glow). AnswerOcclusionQuery, called
// before the game's own GetData runs, writes into every block of an issued occlusion query what the reference's GPU
// writes at the ZPASS event (the SDK's command_processor.cpp, ExecutePacketType3_EVENT_WRITE_ZPD): the block zeroed,
// Total_A and ZPass_A = 1000 samples passed (little-endian, as the GPU writes them), and clears the issue's fence word,
// which GetData compares with the GPU's read pointer: the counts are in.
// The query object as XDK 2.0.11164's GetData reads it (blur-nx, sub_8224CD70; D3DQuery_Issue is sub_8224CAE8, the two
// functions holding the 0xFFFFFEED sentinel): type 9 (occlusion) at +4, issued (bit 0x40) in the byte at +20, the fence
// at +24, up to 30 sample-block pointers from +28 and their number at +148, 64-byte blocks (END counts at +0, BEGIN at
// +32). A game at another XDK checks its own GetData against this before it registers it.
// Not hooked in the base: Beautiful Katamari's XDK 2.0.5632 image links no D3DQuery_Issue / GetData (no instruction or
// data word of it holds 0xFFFFFEED). A game whose image has GetData adds RENUT_D3DQUERY_GETDATA_HOOK(sub_<address>) to
// the hook list below (or calls AnswerOcclusionQuery from a GetData hook of its own), and runs post-codegen again
// (tools/post_codegen.py: direct_calls.py --redo) so GetData's callers go through the hooked entry.
namespace renut::gpu::native {
namespace {
constexpr u32 kQueryFakeSamples = 1000;  // the SDK's query_occlusion_fake_sample_count
u32 QueryBe(const u8 *p) { return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | u32(p[3]); }
void QueryLe(u8 *p, u32 v) {
  p[0] = u8(v);
  p[1] = u8(v >> 8);
  p[2] = u8(v >> 16);
  p[3] = u8(v >> 24);
}
}  // namespace

// blur-nx (2026-11-11, port 76; its key 213): a query block's physical address as the game's GetData forms it from a
// pointer at query +28: (p & 0x1FFFFFFF) + (((p >> 20) + 0x200) & 0x1000), read through the 0xC0000000 mapping. A
// pointer in the 0xE0000000 range (Blur's blocks: E6D8DFC0) is a page further on (the console's 4 KB offset of that
// range). Answers written at the pointer's own page were never read: GetData read the sentinel there and said not ready.
u32 QueryBlockPhysical(u32 p) { return (p & 0x1FFFFFFFu) + ((((p >> 20) + 0x200u) & 0x1000u)); }

bool AnswerOcclusionQuery(u32 query) {
  if (!banjo::renut_gpu::OcclusionQueriesOn())
    return false;
  u8 *q = GuestPtr<u8>(query);
  if (!q || QueryBe(q + 4) != 9 || !(q[20] & 0x40))
    return false;
  const u32 blocks = std::min<u32>(QueryBe(q + 148), 30);
  bool answered = false;
  for (u32 i = 0; i < blocks; ++i) {
    const u32 pointer = QueryBe(q + 28 + 4 * i);
    if (!pointer)
      continue;
    // Every issued query, not only blocks holding the sentinel (under Renut they hold zeros or leftover memory): the
    // reference's answer for every query is 1000 passed.
    u8 *block = GuestPhysicalPtr<u8>(QueryBlockPhysical(pointer));
    std::memset(block, 0, 64);
    QueryLe(block + 0, kQueryFakeSamples);   // Total_A
    QueryLe(block + 16, kQueryFakeSamples);  // ZPass_A
    answered = true;
  }
  if (answered) {
    std::memset(q + 24, 0, 4);
    static uint32_t logged = 0;
    if (logged++ < 4)
      RGPU_INFO("[renut] occlusion query {:08X}: {} block(s) answered with {} samples passed, as the reference's GPU "
                "does (blur_renut_occlusion_queries)", query, blocks, kQueryFakeSamples);
  }
  return answered;
}
}  // namespace renut::gpu::native

// blur-nx (2026-11-10/11, port 76; its key 213): D3DQuery_GetData(query, data, size, flags) at the game's own address:
// the answer above, then the game's GetData (its __imp__), whose result the game gets. Under the emulated renderer the
// game's GetData alone (BANJO_RENUT_HOOK). One line in the hook list: RENUT_D3DQUERY_GETDATA_HOOK(sub_8224CD70);
// (blur-nx's address; the base registers none, see AnswerOcclusionQuery).
#define RENUT_D3DQUERY_GETDATA_HOOK(subroutine)                                                                   \
  REX_IMPORT(__imp__##subroutine, renut_query_get_data_original_##subroutine, u32(u32, u32, u32, u32));          \
  static u32 renut_query_get_data_##subroutine(u32 query, u32 data, u32 size, u32 flags) {                        \
    ::renut::gpu::native::AnswerOcclusionQuery(query);                                                            \
    return renut_query_get_data_original_##subroutine(query, data, size, flags);                                  \
  }                                                                                                               \
  BANJO_RENUT_HOOK(subroutine, renut_query_get_data_##subroutine)

// ---------------------------------------------------------------------------
// Space Marine (XDK 2.0.20500.16384 D3D9LTCG) state, shader constant, RS & SS hooks
// ---------------------------------------------------------------------------

namespace {

constexpr u32 kSmVertexFOffset =
    u32(offsetof(d3d::Device, m_Constants) + offsetof(d3d::Constants, VertexShaderF));
constexpr u32 kSmPixelFOffset =
    u32(offsetof(d3d::Device, m_Constants) + offsetof(d3d::Constants, PixelShaderF));
static_assert(kSmVertexFOffset == 0x780 && kSmPixelFOffset == 0x1780);

void MarkSMConstantRange(native::Device device, u32 dst_off, u32 bytes) {
  if (!bytes)
    return;
  const u32 dst_end = dst_off + bytes;
  for (u32 word = 0; word < 2; ++word) {
    const u32 base = word == 0 ? kSmVertexFOffset : kSmPixelFOffset;
    const u32 lo = std::max(dst_off, base);
    const u32 hi = std::min(dst_end, base + 4096u);
    if (lo < hi) {
      const u32 first_g = (lo - base) >> 6;
      const u32 last_g = (hi - 1u - base) >> 6;
      u64 mask = 0;
      for (u32 g = first_g; g <= last_g; ++g)
        mask |= uint64_t(1) << (63u - g);
      device.SetQ(word * 8u, device.Q(word * 8u) | mask);
    }
  }
}

void SetSMShaderConstantF(u32 device_va, u32 start, u32 data_va, u32 count, u64 pending_mask,
                          bool pixel) {
  auto *dev = GuestPtr<d3d::Device>(device_va);
  if (!dev)
    return;
  const u32 pending_word = pixel ? 1u : 0u;
  const u64 cur_pending = u64(dev->m_Pending[pending_word]);
  u64 range_mask = 0;
  if (count && start < 256 && count <= 256 - start) {
    const u32 first_g = start >> 2;
    const u32 last_g = (start + count - 1u) >> 2;
    for (u32 g = first_g; g <= last_g; ++g)
      range_mask |= uint64_t(1) << (63u - g);
  }
  const u64 full_mask = pending_mask | range_mask;
  if (range_mask) {
    if (const u8 *src = GuestPtr<const u8>(data_va)) {
      const u32 base_off = pixel ? kSmPixelFOffset : kSmVertexFOffset;
      u8 *dst = reinterpret_cast<u8 *>(dev) + base_off + start * 16u;
      if ((cur_pending & full_mask) == full_mask) {
        std::memcpy(dst, src, count * 16u);
        return;
      }
      if (u32(*reinterpret_cast<const be_u32 *>(reinterpret_cast<const u8 *>(dev) +
                                                d3d::kDeviceOffsetCommandBuffer)) == 0u) {
        u64 changed_mask = 0;
        for (u32 i = 0; i < count; ++i) {
          uint64_t a[2], b[2];
          std::memcpy(a, dst + i * 16u, 16);
          std::memcpy(b, src + i * 16u, 16);
          if ((a[0] ^ b[0]) | (a[1] ^ b[1])) {
            std::memcpy(dst + i * 16u, b, 16);
            changed_mask |= uint64_t(1) << (63u - ((start + i) >> 2));
          }
        }
        if (changed_mask)
          dev->m_Pending[pending_word] = cur_pending | changed_mask;
        return;
      }
      std::memcpy(dst, src, count * 16u);
    }
  }
  dev->m_Pending[pending_word] = cur_pending | full_mask;
}

void ApplySMShaderConstants(native::Device device, bool pixel, const u8 *table) {
  if (!table)
    return;
  // Do not clear m_Pending[0] / m_Pending[1]: CaptureDelta relies on those dirty
  // bits to copy modified VertexShaderF / PixelShaderF groups to the render thread.
  (void)pixel;
  if (u64(*reinterpret_cast<const be_u64 *>(table + 8)) != 0)
    device.Dirty(4, u64(1) << 56);
  const u32 size = u32(*reinterpret_cast<const be_u32 *>(table + 16));
  const u8 *p = table + 20;
  const u8 *const end = p + size;
  while (p < end) {
    const u16 count = u16(*reinterpret_cast<const be_u16 *>(p + 2));
    p += 4;
    if (count == 0)
      break;
    p += 4;
  }
  while (p < end) {
    const u16 off = u16(*reinterpret_cast<const be_u16 *>(p));
    const u16 count = u16(*reinterpret_cast<const be_u16 *>(p + 2));
    p += 4;
    if (count == 0)
      break;
    const u32 bytes = u32(count) * 4u;
    if (p + bytes > end)
      break;
    const u32 dst_off = native::off::TextureFetch + off;
    std::memcpy(device.bytes + dst_off, p, bytes);
    device.TouchRange(dst_off, bytes);
    MarkSMConstantRange(device, dst_off, bytes);
    p += bytes;
  }
  while (p < end) {
    const u16 off = u16(*reinterpret_cast<const be_u16 *>(p));
    const u16 count = u16(*reinterpret_cast<const be_u16 *>(p + 2));
    p += 4;
    if (count == 0)
      break;
    u32 dst_off = native::off::TextureFetch + off;
    for (u16 i = 0; i + 1u < count && p + 8 <= end; i += 2) {
      const u32 mask = u32(*reinterpret_cast<const be_u32 *>(p));
      const u32 bits = u32(*reinterpret_cast<const be_u32 *>(p + 4));
      device.SetW(dst_off, (device.W(dst_off) & mask) | bits);
      dst_off += 4;
      p += 8;
    }
  }
}

void SMSetTexture_hook(u32 device, u32 sampler, u32 texture) {
  native::Device d = native::DeviceAt(device);
  native::SetTexture(d, sampler, texture);
  if (!texture && d && sampler < d3d::kTextureFetchSlots) {
    const u32 fetch0 = native::off::TextureFetch + sampler * 24u;
    d.SetW(fetch0, d.W(fetch0) & ~3u);
  }
}

void SMSetVertexShader_hook(u32 device_va, u32 shader_va) {
  native::Device d = native::DeviceAt(device_va);
  if (!d)
    return;
  if (shader_va)
    d.Dirty(2, 0x80000ULL);
  if (const u32 previous = d.W(d3d::kDeviceOffsetVertexShader))
    native::TagResourceFence(d, previous, false);
  d.SetW(d3d::kDeviceOffsetVertexShader, shader_va);
  d.SetB(native::off::Flags2, d.B(native::off::Flags2) & 0x7Fu);
  if (shader_va && shader_va + 872u != 0) {
    if (const auto *off_ptr = GuestPtr<const be_u32>(shader_va + 892u)) {
      if (const u32 rel = u32(*off_ptr))
        ApplySMShaderConstants(d, false, GuestPtr<const u8>(shader_va + 872u + rel));
    }
  }
}

void SMSetPixelShader_hook(u32 device_va, u32 shader_va) {
  native::Device d = native::DeviceAt(device_va);
  if (!d)
    return;
  if (const u32 previous = d.W(d3d::kDeviceOffsetPixelShader))
    native::TagResourceFence(d, previous, false);
  d.SetW(d3d::kDeviceOffsetPixelShader, shader_va);
  d.Dirty(2, 0x120000ULL);
  if (shader_va) {
    if (const auto *off_ptr = GuestPtr<const be_u32>(shader_va + 60u)) {
      if (const u32 rel = u32(*off_ptr))
        ApplySMShaderConstants(d, true, GuestPtr<const u8>(shader_va + 40u + rel));
    }
  }
}

[[maybe_unused]] static void UnusedKatamariStateReferences() {
  (void)&D3DDevice_GetRenderTarget_hook;
  (void)&D3DDevice_GetDepthStencilSurface_hook;
  (void)&D3DDevice_GetStreamSource_hook;
  (void)&D3DDevice_GetViewport_hook;
  (void)&D3DDevice_SetClipPlane_hook;
  (void)&D3DDevice_SetVertexFetchConstant_hook;
  (void)&SetShaderConstantsB;
  (void)&D3DDevice_SetVertexShaderConstantB_hook;
  (void)&D3DDevice_SetPixelShaderConstantB_hook;
  (void)&D3DDevice_SetVertexShaderConstantI_hook;
  (void)&D3DDevice_SetPixelShaderConstantI_hook;
  (void)&D3DDevice_EndIndexedVertices_hook;
  (void)&D3DDevice_SetTexture_hook;
  (void)&D3DDevice_SetIndices_hook;
  (void)&D3DDevice_SetVertexDeclaration_hook;
  (void)&D3DDevice_SetViewport_hook;
  (void)&D3D_SetViewport_hook;
  (void)&D3DDevice_SetScissorRect_hook;
  (void)&D3D_SetSurfaceClip_hook;
  (void)&D3DDevice_SetRenderTarget_hook;
  (void)&D3DDevice_SetDepthStencilSurface_hook;
  (void)&D3D_SetSurfaceInfo_hook;
  (void)&D3DDevice_SetPredication_hook;
  (void)&D3DDevice_SetCommandBufferPredication_hook;
  (void)&D3DDevice_SetShaderGPRAllocation_hook;
  (void)&D3D_CleanupGprAllocationSetup_hook;
  (void)&D3DDevice_SetScreenExtentQueryMode_hook;
  (void)&D3DDevice_UnsetAll_hook;
  (void)&D3D_ResetAllState_hook;
  (void)&D3D_InvalidateConstants_hook;
  (void)&D3DDevice_BlockUntilIdle_hook;
  (void)&GetRenderStateHook<10>;
  (void)&GetSamplerStateHook<0>;
}

}  // namespace

BANJO_RENUT_HOOK_RAW(sub_8221F2D8) {
  SetSMShaderConstantF(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u64, false);
}
BANJO_RENUT_HOOK_RAW(sub_8221F410) {
  SetSMShaderConstantF(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u64, true);
}
BANJO_RENUT_HOOK_RAW(sub_8221AE20) {
  native::SetIndices(native::DeviceAt(ctx.r3.u32), ctx.r4.u32);
}
BANJO_RENUT_HOOK_RAW(sub_8221AD00) {
  D3DDevice_SetStreamSource_hook(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
}
BANJO_RENUT_HOOK_RAW(sub_8221D9E8) {
  SMSetPixelShader_hook(ctx.r3.u32, ctx.r4.u32);
}
BANJO_RENUT_HOOK_RAW(sub_8221AF28) {
  SMSetVertexShader_hook(ctx.r3.u32, ctx.r4.u32);
}
BANJO_RENUT_HOOK_RAW(sub_8221B0F8) {
  SMSetTexture_hook(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
BANJO_RENUT_HOOK_RAW(sub_82216B58) {
  native::SetViewport(native::DeviceAt(ctx.r3.u32), float(ctx.f1.f64), float(ctx.f2.f64),
                      float(ctx.f3.f64), float(ctx.f4.f64), float(ctx.f5.f64),
                      float(ctx.f6.f64));
}
BANJO_RENUT_HOOK_RAW(sub_82216A60) {
  if (const auto *rect = ctx.r4.u32 ? GuestPtr<const be_u32>(ctx.r4.u32) : nullptr) {
    native::SetScissorRect(native::DeviceAt(ctx.r3.u32), i32(u32(rect[0])), i32(u32(rect[1])),
                           i32(u32(rect[2])), i32(u32(rect[3])));
  }
}
BANJO_RENUT_HOOK_RAW(sub_822154F8) {
  native::SetRenderTarget(native::DeviceAt(ctx.r3.u32), ctx.r4.u32, ctx.r5.u32);
}
BANJO_RENUT_HOOK_RAW(sub_82215138) {
  native::SetDepthStencilSurface(native::DeviceAt(ctx.r3.u32), ctx.r4.u32);
}

void SMOcclusionQueryBatchBlock_hook(u32 batch_va) {
  if (!banjo::renut_gpu::OcclusionQueriesOn())
    return;
  const u8 *batch = GuestPtr<const u8>(batch_va);
  if (!batch)
    return;
  auto be32 = [](const u8 *p) -> u32 {
    return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | u32(p[3]);
  };
  auto le32 = [](u8 *p, u32 v) {
    p[0] = u8(v);
    p[1] = u8(v >> 8);
    p[2] = u8(v >> 16);
    p[3] = u8(v >> 24);
  };
  const u32 blocks_per_query = be32(batch + 28);
  const u32 stride = be32(batch + 32);
  const u32 issued = be32(batch + 36);
  const u32 buf_va = be32(batch + 40);
  const u32 buf_uncached_va = be32(batch + 44);
  if (!issued || !stride || !blocks_per_query || (!buf_va && !buf_uncached_va))
    return;
  const u64 total_bytes = u64(issued) * stride;
  if (total_bytes > (4u << 20))
    return;
  static std::atomic<u32> running_samples{0};
  const u32 base_samples = running_samples.fetch_add(issued * 1000u, std::memory_order_relaxed);
  auto fill = [&](u8 *base) {
    if (!base)
      return;
    std::memset(base, 0, size_t(total_bytes));
    for (u32 q = 0; q < issued; ++q) {
      // Space Marine uses a cumulative hardware ZPASS_DONE counter: sub_82207F20 reads query 0 as
      // baseline, and sub_8221CCC8 tests whether each subsequent query's sum differs from the
      // previous query (visible iff curr != prev). Write strictly increasing totals so every mesh passes.
      u8 *blk = base + size_t(q) * stride;
      le32(blk + 16, base_samples + (q + 1u) * 1000u);
    }
  };
  u8 *p_cached = buf_va ? GuestPtr<u8>(buf_va) : nullptr;
  u8 *p_uncached = buf_uncached_va ? GuestPtr<u8>(buf_uncached_va) : nullptr;
  fill(p_cached);
  if (p_uncached && p_uncached != p_cached)
    fill(p_uncached);
  static uint32_t logged = 0;
  if (logged++ < 4)
    RGPU_INFO("[renut] occlusion query batch {:08X}: {} queries x {} blocks answered (cumulative +1000/query)",
              batch_va, issued, blocks_per_query);
}

#define SM_RENUT_HOOK_RS(subroutine, state_idx) \
  BANJO_RENUT_HOOK_RAW(subroutine) { SetRenderStateHook<state_idx>(ctx.r3.u32, ctx.r4.u32); }

#define SM_RENUT_HOOK_SS(subroutine, state_idx) \
  BANJO_RENUT_HOOK_RAW(subroutine) { SetSamplerStateHook<state_idx>(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32); }

SM_RENUT_HOOK_RS(sub_82211340, 10);
SM_RENUT_HOOK_RS(sub_82211500, 11);
SM_RENUT_HOOK_RS(sub_82211320, 12);
SM_RENUT_HOOK_RS(sub_82232A90, 13);
SM_RENUT_HOOK_RS(sub_82209198, 14);
SM_RENUT_HOOK_RS(sub_8221EE90, 15);
SM_RENUT_HOOK_RS(sub_8221EF90, 16);
SM_RENUT_HOOK_RS(sub_82210750, 17);
SM_RENUT_HOOK_RS(sub_8221F180, 18);
SM_RENUT_HOOK_RS(sub_8221F200, 19);
SM_RENUT_HOOK_RS(sub_8221EF10, 20);
SM_RENUT_HOOK_RS(sub_82232B80, 21);
SM_RENUT_HOOK_RS(sub_82232BF0, 22);
SM_RENUT_HOOK_RS(sub_82232B10, 23);
SM_RENUT_HOOK_RS(sub_82225C78, 24);
SM_RENUT_HOOK_RS(sub_8222A3E0, 25);
SM_RENUT_HOOK_RS(sub_82205570, 26);
SM_RENUT_HOOK_RS(sub_8221E5A0, 27);
SM_RENUT_HOOK_RS(sub_82232E20, 28);
SM_RENUT_HOOK_RS(sub_82221120, 29);
SM_RENUT_HOOK_RS(sub_822210E0, 30);
SM_RENUT_HOOK_RS(sub_82211048, 31);
SM_RENUT_HOOK_RS(sub_82211028, 32);
SM_RENUT_HOOK_RS(sub_8221CCB0, 33);
SM_RENUT_HOOK_RS(sub_82221108, 34);
SM_RENUT_HOOK_RS(sub_8221CC98, 35);
SM_RENUT_HOOK_RS(sub_82232EC8, 36);
SM_RENUT_HOOK_RS(sub_82232F00, 37);
SM_RENUT_HOOK_RS(sub_82232F38, 38);
SM_RENUT_HOOK_RS(sub_82232E98, 39);
SM_RENUT_HOOK_RS(sub_82232F80, 40);
SM_RENUT_HOOK_RS(sub_82232FA0, 41);
SM_RENUT_HOOK_RS(sub_82232FC0, 42);
SM_RENUT_HOOK_RS(sub_82228DB0, 43);
SM_RENUT_HOOK_RS(sub_82233150, 44);
SM_RENUT_HOOK_RS(sub_822331B0, 45);
SM_RENUT_HOOK_RS(sub_82233140, 46);
SM_RENUT_HOOK_RS(sub_82233208, 47);
SM_RENUT_HOOK_RS(sub_82233028, 48);
SM_RENUT_HOOK_RS(sub_82233058, 49);
SM_RENUT_HOOK_RS(sub_82211120, 50);
SM_RENUT_HOOK_RS(sub_8220DD78, 51);
SM_RENUT_HOOK_RS(sub_8220DCD8, 52);
SM_RENUT_HOOK_RS(sub_82226538, 53);
SM_RENUT_HOOK_RS(sub_82233080, 54);
SM_RENUT_HOOK_RS(sub_822330C0, 55);
SM_RENUT_HOOK_RS(sub_82233100, 56);
SM_RENUT_HOOK_RS(sub_82233800, 57);
SM_RENUT_HOOK_RS(sub_82233790, 58);
SM_RENUT_HOOK_RS(sub_822337C8, 59);
SM_RENUT_HOOK_RS(sub_82233260, 60);
SM_RENUT_HOOK_RS(sub_82233280, 61);
SM_RENUT_HOOK_RS(sub_822332A8, 62);
SM_RENUT_HOOK_RS(sub_822332D0, 63);
SM_RENUT_HOOK_RS(sub_822332F8, 64);
SM_RENUT_HOOK_RS(sub_82233320, 65);
SM_RENUT_HOOK_RS(sub_82233348, 66);
SM_RENUT_HOOK_RS(sub_82233370, 67);
SM_RENUT_HOOK_RS(sub_82233390, 68);
SM_RENUT_HOOK_RS(sub_822333B0, 69);
SM_RENUT_HOOK_RS(sub_822333D8, 70);
SM_RENUT_HOOK_RS(sub_82233400, 71);
SM_RENUT_HOOK_RS(sub_82233428, 72);
SM_RENUT_HOOK_RS(sub_82233450, 73);
SM_RENUT_HOOK_RS(sub_82233478, 74);
SM_RENUT_HOOK_RS(sub_822334A0, 75);
SM_RENUT_HOOK_RS(sub_82221838, 76);
SM_RENUT_HOOK_RS(sub_82215468, 77);
SM_RENUT_HOOK_RS(sub_822335C8, 78);
SM_RENUT_HOOK_RS(sub_82233660, 79);
SM_RENUT_HOOK_RS(sub_822336F8, 80);
SM_RENUT_HOOK_RS(sub_82221878, 81);
SM_RENUT_HOOK_RS(sub_82233838, 82);
SM_RENUT_HOOK_RS(sub_82233868, 83);
SM_RENUT_HOOK_RS(sub_82233890, 84);
SM_RENUT_HOOK_RS(sub_822338C0, 85);
SM_RENUT_HOOK_RS(sub_822338E8, 86);
SM_RENUT_HOOK_RS(sub_82233918, 87);
SM_RENUT_HOOK_RS(sub_82233948, 88);
SM_RENUT_HOOK_RS(sub_82233970, 89);
SM_RENUT_HOOK_RS(sub_82211100, 90);
SM_RENUT_HOOK_RS(sub_82210DA8, 91);
SM_RENUT_HOOK_RS(sub_8220D2B8, 92);
SM_RENUT_HOOK_RS(sub_82222878, 93);
SM_RENUT_HOOK_RS(sub_822339F8, 94);
SM_RENUT_HOOK_RS(sub_82233A08, 95);
SM_RENUT_HOOK_RS(sub_822114E0, 96);
SM_RENUT_HOOK_RS(sub_822112C8, 97);
SM_RENUT_HOOK_RS(sub_82232D18, 98);
SM_RENUT_HOOK_RS(sub_82232D50, 99);
SM_RENUT_HOOK_RS(sub_82232DC8, 100);

SM_RENUT_HOOK_SS(sub_82234018, 0);
SM_RENUT_HOOK_SS(sub_82234068, 1);
SM_RENUT_HOOK_SS(sub_822340B8, 2);
SM_RENUT_HOOK_SS(sub_82233FA8, 3);
SM_RENUT_HOOK_SS(sub_82211C20, 4);
SM_RENUT_HOOK_SS(sub_82211CE8, 5);
SM_RENUT_HOOK_SS(sub_82233BE0, 6);
SM_RENUT_HOOK_SS(sub_82233E00, 7);
SM_RENUT_HOOK_SS(sub_82233EA8, 8);
SM_RENUT_HOOK_SS(sub_82233CE0, 9);
SM_RENUT_HOOK_SS(sub_82233B40, 10);
SM_RENUT_HOOK_SS(sub_82233A60, 11);
SM_RENUT_HOOK_SS(sub_82233C38, 12);
SM_RENUT_HOOK_SS(sub_82233F28, 13);
SM_RENUT_HOOK_SS(sub_82234108, 14);
SM_RENUT_HOOK_SS(sub_82233D58, 15);
SM_RENUT_HOOK_SS(sub_82234160, 16);
SM_RENUT_HOOK_SS(sub_822341B8, 17);
SM_RENUT_HOOK_SS(sub_82234210, 18);
SM_RENUT_HOOK_SS(sub_82234268, 19);

#undef SM_RENUT_HOOK_RS
#undef SM_RENUT_HOOK_SS

BANJO_RENUT_HOOK(sub_82208A88, SMOcclusionQueryBatchBlock_hook);
RENUT_D3DQUERY_GETDATA_HOOK(sub_822379F8);
