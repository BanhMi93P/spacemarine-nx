// banjo-nx (2026-10-21, internal resolution, the user's request: 648p handheld, 900p docked, the HUD at the display's
// resolution; sa2-nx and Peggle 2 switch their resolution by the console's mode too).
//
// An emulator trace of a gameplay frame: the 3D scene into a 1280x720 target, depth of field into a second one, the bloom
// chain, the final composite (pixel shader 981A6A58F2ABFA42) into that second target, then the HUD over it (alpha-blended
// quads without the depth or stencil test) and its resolve to the front buffer. Every target of the frame is drawn at the
// internal resolution (surfaces.cpp, LatchResolutionScaleLocked; the post-processing buffers and shadow maps keep the
// console's sizes); right after the composite and SMAA (render/smaa.cpp) one full-screen pass scales the composite's
// target into its UI target at the display's resolution (shaders/host/ui_upscale_ps.hlsl: bilinear, one sample a pixel,
// the user's choice in every config; ui_upscale_bicubic_ps.hlsl with banjo_renut_upscale_filter 1), and the rest of the
// frame's lookups of that target answer the UI target
// (RedirectToUiSurfaceLocked): the HUD, its clears and the resolve to the front buffer, which the present shows as it is.
// Recorded like render/smaa.cpp: the utility layout, its bindless tables and push block.
#include "renut_engine/gpu/render/ui_scale.h"

#include <memory>
#include <unordered_map>

#include <plume_render_interface.h>

#include "renut_engine/gpu/backend/backend.h"
#include "renut_engine/gpu/backend/gpu_profile.h"
#include "renut_engine/gpu/backend/video.h"
#include "renut_engine/gpu/banjo_renut_tuning.h"
#include "renut_engine/gpu/log.h"
#include "renut_engine/gpu/render/bound_textures.h"
#include "renut_engine/gpu/render/surfaces.h"

#include <algorithm>
#include <cmath>

#include "host_shaders/fsr_easu_ps.spirv.h"
#include "host_shaders/fsr_rcas_ps.spirv.h"
#include "host_shaders/smaa_vs.spirv.h"
#include "host_shaders/ui_depth_upscale_ps.spirv.h"
#include "host_shaders/ui_upscale_bicubic_ps.spirv.h"
#include "host_shaders/ui_upscale_mako_fast_ps.spirv.h"
#include "host_shaders/ui_upscale_mako_fp16_ps.spirv.h"
#include "host_shaders/ui_upscale_mako_ps.spirv.h"
#include "host_shaders/ui_upscale_ps.spirv.h"
#if defined(PLUME_DEKO3D)
#include "host_shaders/fsr_easu_ps.deko3d.h"
#include "host_shaders/fsr_rcas_ps.deko3d.h"
#include "host_shaders/smaa_vs.deko3d.h"
#include "host_shaders/ui_depth_upscale_ps.deko3d.h"
#include "host_shaders/ui_upscale_bicubic_ps.deko3d.h"
#include "host_shaders/ui_upscale_mako_fast_ps.deko3d.h"
#include "host_shaders/ui_upscale_mako_fp16_ps.deko3d.h"
#include "host_shaders/ui_upscale_mako_ps.deko3d.h"
#include "host_shaders/ui_upscale_ps.deko3d.h"
#endif
#if defined(_WIN32)
#include "host_shaders/fsr_easu_ps.dxil.h"
#include "host_shaders/fsr_rcas_ps.dxil.h"
#include "host_shaders/smaa_vs.dxil.h"
#include "host_shaders/ui_depth_upscale_ps.dxil.h"
#include "host_shaders/ui_upscale_bicubic_ps.dxil.h"
#include "host_shaders/ui_upscale_mako_fast_ps.dxil.h"
#include "host_shaders/ui_upscale_mako_fp16_ps.dxil.h"
#include "host_shaders/ui_upscale_mako_ps.dxil.h"
#include "host_shaders/ui_upscale_ps.dxil.h"
#endif

namespace renut::gpu {
namespace {

enum ShaderKind : uint32_t {
  kShaderBilinear = 0,
  kShaderBicubic = 1,
  kShaderFsrEasu = 2,
  kShaderFsrRcas = 3,
  kShaderMako = 4,
  kShaderMakoFast = 5,
  kShaderMakoFp16 = 6,
  kShaderCount = 7,
};

struct ScratchTarget {
  std::unique_ptr<plume::RenderTexture> texture;
  std::unique_ptr<plume::RenderTextureView> view;
  std::unique_ptr<plume::RenderFramebuffer> framebuffer;
  uint32_t slot = kInvalidDescriptor;
  uint32_t width = 0;
  uint32_t height = 0;
  plume::RenderFormat format = plume::RenderFormat::UNKNOWN;
  plume::RenderTextureLayout layout = plume::RenderTextureLayout::UNKNOWN;

  void Release() {
    if (slot != kInvalidDescriptor) {
      Video::FreeTextureSlotLocked(slot);
      slot = kInvalidDescriptor;
    }
    if (framebuffer)
      Video::RetireLocked(std::move(framebuffer));
    if (view)
      Video::RetireLocked(std::move(view));
    if (texture)
      Video::RetireLocked(std::move(texture));
    width = 0;
    height = 0;
    format = plume::RenderFormat::UNKNOWN;
    layout = plume::RenderTextureLayout::UNKNOWN;
  }
};

struct UiScalePass {
  bool failed = false;  // a shader could not be made: the HUD stays at the internal resolution
  std::unique_ptr<plume::RenderShader> vs;
  std::unique_ptr<plume::RenderShader> ps[kShaderCount];
  std::unordered_map<uint32_t, std::unique_ptr<plume::RenderPipeline>> pipelines;  // by format and shader kind
  // The UI target's framebuffer, for the surface and generation it was made for.
  const HostSurface *target = nullptr;
  uint64_t target_generation = 0;
  std::unique_ptr<plume::RenderFramebuffer> framebuffer;
  // Intermediate texture for 2-pass FSR 1 Full (EASU -> RCAS).
  ScratchTarget fsr_scratch;
  // The depth pass (UiDepthAfterCompositeLocked): its shader, pipelines by the depth format, framebuffer.
  std::unique_ptr<plume::RenderShader> depth_ps;
  std::unordered_map<uint32_t, std::unique_ptr<plume::RenderPipeline>> depth_pipelines;
  const HostSurface *depth_target = nullptr;
  uint64_t depth_generation = 0;
  std::unique_ptr<plume::RenderFramebuffer> depth_framebuffer;
  bool depth_failed = false;
};
UiScalePass g_pass;

plume::RenderShader *ShaderFor(VideoState &s, uint32_t kind) {
  UiScalePass &p = g_pass;
  if (!p.vs) {
    p.vs = CreateHostShader(s.device.get(), RENUT_HOST_SHADER(smaa_vs), "smaa_vs");
    if (!p.vs) {
      p.failed = true;
      RGPU_WARN("[renut] the upscale's vertex shader could not be made: the HUD stays at the internal resolution");
      return nullptr;
    }
  }
  if (kind >= kShaderCount)
    kind = kShaderBilinear;
  if (!p.ps[kind]) {
    switch (kind) {
      case kShaderBilinear:
        p.ps[kind] = CreateHostShader(s.device.get(), RENUT_HOST_SHADER(ui_upscale_ps), "ui_upscale_ps");
        break;
      case kShaderBicubic:
        p.ps[kind] = CreateHostShader(s.device.get(), RENUT_HOST_SHADER(ui_upscale_bicubic_ps), "ui_upscale_bicubic_ps");
        break;
      case kShaderFsrEasu:
        p.ps[kind] = CreateHostShader(s.device.get(), RENUT_HOST_SHADER(fsr_easu_ps), "fsr_easu_ps");
        break;
      case kShaderFsrRcas:
        p.ps[kind] = CreateHostShader(s.device.get(), RENUT_HOST_SHADER(fsr_rcas_ps), "fsr_rcas_ps");
        break;
      case kShaderMako:
        p.ps[kind] = CreateHostShader(s.device.get(), RENUT_HOST_SHADER(ui_upscale_mako_ps), "ui_upscale_mako_ps");
        break;
      case kShaderMakoFast:
        p.ps[kind] = CreateHostShader(s.device.get(), RENUT_HOST_SHADER(ui_upscale_mako_fast_ps),
                                      "ui_upscale_mako_fast_ps");
        break;
      case kShaderMakoFp16:
        p.ps[kind] = CreateHostShader(s.device.get(), RENUT_HOST_SHADER(ui_upscale_mako_fp16_ps),
                                      "ui_upscale_mako_fp16_ps");
        break;
    }
    if (!p.ps[kind]) {
      RGPU_WARN("[renut] upscale shader kind {} failed to build", kind);
      return nullptr;
    }
  }
  return p.ps[kind].get();
}

plume::RenderPipeline *Pipeline(VideoState &s, plume::RenderFormat format, uint32_t kind) {
  UiScalePass &p = g_pass;
  auto &pipeline = p.pipelines[(uint32_t(format) << 3) | kind];
  if (!pipeline) {
    plume::RenderShader *ps = ShaderFor(s, kind);
    if (!ps)
      return nullptr;
    plume::RenderGraphicsPipelineDesc desc;
    desc.pipelineLayout = s.utility_layout.get();
    desc.vertexShader = p.vs.get();
    desc.pixelShader = ps;
    desc.primitiveTopology = plume::RenderPrimitiveTopology::TRIANGLE_LIST;
    desc.cullMode = plume::RenderCullMode::NONE;
    desc.renderTargetCount = 1;
    desc.renderTargetFormat[0] = format;
    desc.renderTargetBlend[0] = plume::RenderBlendDesc::Copy();
    desc.depthTargetFormat = plume::RenderFormat::UNKNOWN;
    pipeline = s.device->createGraphicsPipeline(desc);
    if (!pipeline) {
      RGPU_WARN("[renut] the upscale's pipeline could not be made (kind {})", kind);
      return nullptr;
    }
    pipeline->setName("renut UI upscale");
  }
  return pipeline.get();
}

bool EnsureFsrScratch(VideoState &s, ScratchTarget &t, uint32_t width, uint32_t height, plume::RenderFormat format) {
  if (t.texture && t.width == width && t.height == height && t.format == format && t.slot != kInvalidDescriptor &&
      t.framebuffer)
    return true;
  t.Release();
  t.texture = s.device->createTexture(plume::RenderTextureDesc::ColorTarget(width, height, format));
  if (!t.texture)
    return false;
  t.texture->setName("renut FSR1 EASU scratch");
  t.view = t.texture->createTextureView(plume::RenderTextureViewDesc::Texture2D(format));
  if (!t.view) {
    t.Release();
    return false;
  }
  t.slot = Video::AllocateTextureSlotLocked();
  if (t.slot == kInvalidDescriptor) {
    t.Release();
    return false;
  }
  Video::SetTextureSlotLocked(t.slot, t.texture.get(), t.view.get());
  const plume::RenderTexture *colors[1] = {t.texture.get()};
  t.framebuffer = s.device->createFramebuffer(plume::RenderFramebufferDesc(colors, 1, nullptr));
  if (!t.framebuffer) {
    t.Release();
    return false;
  }
  t.width = width;
  t.height = height;
  t.format = format;
  return true;
}

plume::RenderPipeline *DepthPipeline(VideoState &s, plume::RenderFormat format) {
  UiScalePass &p = g_pass;
  if (!p.depth_ps) {
    if (!p.vs)
      p.vs = CreateHostShader(s.device.get(), RENUT_HOST_SHADER(smaa_vs), "smaa_vs");
    p.depth_ps = CreateHostShader(s.device.get(), RENUT_HOST_SHADER(ui_depth_upscale_ps), "ui_depth_upscale_ps");
    if (!p.vs || !p.depth_ps) {
      p.depth_failed = true;
      RGPU_WARN("[renut] the UI depth pass's shaders could not be made");
      return nullptr;
    }
  }
  auto &pipeline = p.depth_pipelines[uint32_t(format)];
  if (!pipeline) {
    plume::RenderGraphicsPipelineDesc desc;
    desc.pipelineLayout = s.utility_layout.get();
    desc.vertexShader = p.vs.get();
    desc.pixelShader = p.depth_ps.get();
    desc.primitiveTopology = plume::RenderPrimitiveTopology::TRIANGLE_LIST;
    desc.cullMode = plume::RenderCullMode::NONE;
    desc.renderTargetCount = 0;
    desc.depthTargetFormat = format;
    desc.depthEnabled = true;
    desc.depthWriteEnabled = true;
    desc.depthFunction = plume::RenderComparisonFunction::ALWAYS;
    pipeline = s.device->createGraphicsPipeline(desc);
    if (!pipeline) {
      p.depth_failed = true;
      RGPU_WARN("[renut] the UI depth pass's pipeline could not be made");
      return nullptr;
    }
    pipeline->setName("renut UI depth upscale");
  }
  return pipeline.get();
}

}  // namespace

HostSurface *UiDepthAfterCompositeLocked(HostSurface *depth) {
  VideoState &s = State();
  UiScalePass &p = g_pass;
  if (p.depth_failed || !UiRedirectedLocked() || !depth || !depth->depth || !depth->texture ||
      depth->samples != plume::RenderSampleCount::COUNT_1 || depth->scale == UiScale() || !s.command_list)
    return nullptr;
  plume::RenderPipeline *pipeline = DepthPipeline(s, depth->format);
  if (!pipeline)
    return nullptr;
  HostSurface *ui = UiDepthSurfaceLocked(depth);
  const uint32_t source_slot = SurfaceSampleSlotLocked(depth);
  if (!ui || source_slot == kInvalidDescriptor)
    return nullptr;
  if (p.depth_target != ui || p.depth_generation != ui->generation || !p.depth_framebuffer) {
    if (p.depth_framebuffer)
      Video::RetireLocked(std::move(p.depth_framebuffer));
    p.depth_framebuffer = s.device->createFramebuffer(plume::RenderFramebufferDesc(nullptr, 0, ui->texture.get()));
    p.depth_target = ui;
    p.depth_generation = ui->generation;
    if (!p.depth_framebuffer)
      return nullptr;
  }
  static const uint32_t kLabel = gpu_profile::Label("UI depth upscale");
  gpu_profile::Mark(s, kLabel);
  plume::RenderCommandList *cmd = s.command_list;
  plume::RenderTextureBarrier barriers[2];
  uint32_t count = 0;
  if (depth->layout != plume::RenderTextureLayout::SHADER_READ) {
    barriers[count++] = plume::RenderTextureBarrier(depth->texture.get(), plume::RenderTextureLayout::SHADER_READ);
    depth->layout = plume::RenderTextureLayout::SHADER_READ;
  }
  if (ui->layout != plume::RenderTextureLayout::DEPTH_WRITE) {
    barriers[count++] = plume::RenderTextureBarrier(ui->texture.get(), plume::RenderTextureLayout::DEPTH_WRITE);
    ui->layout = plume::RenderTextureLayout::DEPTH_WRITE;
  }
  if (count)
    cmd->barriers(plume::RenderBarrierStage::GRAPHICS, nullptr, 0, barriers, count);
  const uint32_t source_width = depth->scale.Size(depth->width);
  const uint32_t source_height = depth->scale.Size(depth->height);
  const uint32_t width = ui->scale.Size(ui->width);
  const uint32_t height = ui->scale.Size(ui->height);
  UtilityPush push{};
  push.scale[0] = 1.0f / float(source_width);
  push.scale[1] = 1.0f / float(source_height);
  push.translate[0] = float(source_width);
  push.translate[1] = float(source_height);
  push.texture_index = source_slot;
  push.sampler_index = kPointClampSamplerSlot;
  cmd->setGraphicsPipelineLayout(s.utility_layout.get());
  cmd->setGraphicsDescriptorSet(s.texture_set.get(), 0);
  cmd->setGraphicsDescriptorSet(s.sampler_set.get(), 1);
  cmd->setFramebuffer(p.depth_framebuffer.get());
  // The stencil is not the scene's (a shader cannot write it): 0, as cleared.
  if (plume::RenderFormatIsStencil(ui->format))
    cmd->clearDepthStencil(false, true, 0.0f, 0);
  cmd->setViewports(plume::RenderViewport(0.0f, 0.0f, float(width), float(height)));
  cmd->setScissors(plume::RenderRect(0, 0, int32_t(width), int32_t(height)));
  cmd->setPipeline(pipeline);
  cmd->setGraphicsPushConstants(0, &push, 0, sizeof(push));
  cmd->drawInstanced(3, 1, 0, 0);
  ++ui->writes;
  ui->write_seq = ++g_surface_write_seq;  // blur-nx (2026-11-18): written whole now (as the colour pass below)
  RedirectDepthToUiLocked();
  banjo::renut_gpu::CountUiDepth(true);
  return ui;
}

bool UiScaleAfterCompositeLocked(HostSurface *surface) {
  NoteCompositeLocked();
  VideoState &s = State();
  if (g_pass.failed || !surface || surface->depth || !surface->texture ||
      surface->samples != plume::RenderSampleCount::COUNT_1 || surface->scale == UiScale() || UiRedirectedLocked() ||
      !s.command_list) {
    if (surface && surface->scale == UiScale())
      banjo::renut_gpu::CountUiUpscale(false);
    return false;
  }
  const int filter = banjo::renut_gpu::UpscaleFilter();
  HostSurface *ui = UiSurfaceLocked(surface);
  const uint32_t source_slot = SurfaceSampleSlotLocked(surface);
  if (!ui || source_slot == kInvalidDescriptor)
    return false;
  UiScalePass &p = g_pass;
  if (p.target != ui || p.target_generation != ui->generation || !p.framebuffer) {
    if (p.framebuffer)
      Video::RetireLocked(std::move(p.framebuffer));
    const plume::RenderTexture *colors[1] = {ui->texture.get()};
    p.framebuffer = s.device->createFramebuffer(plume::RenderFramebufferDesc(colors, 1, nullptr));
    p.target = ui;
    p.target_generation = ui->generation;
    if (!p.framebuffer)
      return false;
  }

  const uint32_t source_width = surface->scale.Size(surface->width);
  const uint32_t source_height = surface->scale.Size(surface->height);
  const uint32_t width = ui->scale.Size(ui->width);
  const uint32_t height = ui->scale.Size(ui->height);

  bool fsr_two_pass = (filter == 2);
  plume::RenderPipeline *easu_pipeline = nullptr;
  plume::RenderPipeline *rcas_pipeline = nullptr;
  plume::RenderPipeline *single_pipeline = nullptr;
  uint32_t single_kind = kShaderBilinear;
  uint32_t single_sampler = kLinearClampSamplerSlot;

  if (fsr_two_pass) {
    easu_pipeline = Pipeline(s, ui->format, kShaderFsrEasu);
    rcas_pipeline = Pipeline(s, ui->format, kShaderFsrRcas);
    if (!easu_pipeline || !rcas_pipeline || !EnsureFsrScratch(s, p.fsr_scratch, width, height, ui->format))
      fsr_two_pass = false;
  }

  if (!fsr_two_pass) {
    if (filter == 1)
      single_kind = kShaderBicubic;
    else if (filter == 2 || filter == 5)
      single_kind = kShaderFsrEasu;
    else if (filter == 3) {
      single_kind = kShaderBilinear;
      single_sampler = kPointClampSamplerSlot;
    } else if (filter == 6) {
      single_kind = !banjo::renut_gpu::MakoFast()      ? kShaderMako
                    : banjo::renut_gpu::MakoFp16On()  ? kShaderMakoFp16
                                                      : kShaderMakoFast;
    }
    single_pipeline = Pipeline(s, ui->format, single_kind);
    if (!single_pipeline && single_kind == kShaderMakoFp16) {
      single_kind = kShaderMakoFast;
      single_pipeline = Pipeline(s, ui->format, single_kind);
    }
    if (!single_pipeline && single_kind == kShaderMakoFast) {
      single_kind = kShaderMako;
      single_pipeline = Pipeline(s, ui->format, single_kind);
    }
    if (!single_pipeline) {
      single_kind = kShaderBilinear;
      single_pipeline = Pipeline(s, ui->format, kShaderBilinear);
      single_sampler = kLinearClampSamplerSlot;
    }
    if (!single_pipeline)
      return false;
  }

  static const uint32_t kLabel = gpu_profile::Label("UI upscale");
  gpu_profile::Mark(s, kLabel);
  plume::RenderCommandList *cmd = s.command_list;
  cmd->setGraphicsPipelineLayout(s.utility_layout.get());
  cmd->setGraphicsDescriptorSet(s.texture_set.get(), 0);
  cmd->setGraphicsDescriptorSet(s.sampler_set.get(), 1);

  if (fsr_two_pass) {
    plume::RenderTextureBarrier b1[2];
    uint32_t c1 = 0;
    if (surface->layout != plume::RenderTextureLayout::SHADER_READ) {
      b1[c1++] = plume::RenderTextureBarrier(surface->texture.get(), plume::RenderTextureLayout::SHADER_READ);
      surface->layout = plume::RenderTextureLayout::SHADER_READ;
    }
    if (p.fsr_scratch.layout != plume::RenderTextureLayout::COLOR_WRITE) {
      b1[c1++] = plume::RenderTextureBarrier(p.fsr_scratch.texture.get(), plume::RenderTextureLayout::COLOR_WRITE);
      p.fsr_scratch.layout = plume::RenderTextureLayout::COLOR_WRITE;
    }
    if (c1)
      cmd->barriers(plume::RenderBarrierStage::GRAPHICS, nullptr, 0, b1, c1);

    UtilityPush easu{};
    easu.scale[0] = 1.0f / float(source_width);
    easu.scale[1] = 1.0f / float(source_height);
    easu.translate[0] = float(source_width) / float(width);
    easu.translate[1] = float(source_height) / float(height);
    easu.texture_index = source_slot;
    easu.sampler_index = kLinearClampSamplerSlot;
    easu.param0 = banjo::renut_gpu::FsrFlat();
    cmd->setFramebuffer(p.fsr_scratch.framebuffer.get());
    cmd->setViewports(plume::RenderViewport(0.0f, 0.0f, float(width), float(height)));
    cmd->setScissors(plume::RenderRect(0, 0, int32_t(width), int32_t(height)));
    cmd->setPipeline(easu_pipeline);
    cmd->setGraphicsPushConstants(0, &easu, 0, sizeof(easu));
    cmd->drawInstanced(3, 1, 0, 0);

    plume::RenderTextureBarrier b2[2];
    uint32_t c2 = 0;
    b2[c2++] = plume::RenderTextureBarrier(p.fsr_scratch.texture.get(), plume::RenderTextureLayout::SHADER_READ);
    p.fsr_scratch.layout = plume::RenderTextureLayout::SHADER_READ;
    if (ui->layout != plume::RenderTextureLayout::COLOR_WRITE) {
      b2[c2++] = plume::RenderTextureBarrier(ui->texture.get(), plume::RenderTextureLayout::COLOR_WRITE);
      ui->layout = plume::RenderTextureLayout::COLOR_WRITE;
    }
    cmd->barriers(plume::RenderBarrierStage::GRAPHICS, nullptr, 0, b2, c2);

    UtilityPush rcas{};
    rcas.texture_index = p.fsr_scratch.slot;
    rcas.sampler_index = kPointClampSamplerSlot;
    rcas.param0 = std::exp2(-banjo::renut_gpu::FsrSharpnessStops());
    rcas.param1 = banjo::renut_gpu::FsrFlat();
    cmd->setFramebuffer(p.framebuffer.get());
    cmd->setViewports(plume::RenderViewport(0.0f, 0.0f, float(width), float(height)));
    cmd->setScissors(plume::RenderRect(0, 0, int32_t(width), int32_t(height)));
    cmd->setPipeline(rcas_pipeline);
    cmd->setGraphicsPushConstants(0, &rcas, 0, sizeof(rcas));
    cmd->drawInstanced(3, 1, 0, 0);
  } else {
    // One barrier for both (plume's deko3d back end merges a call's transitions). The UI target is not cleared: the pass
    // writes every pixel, without blending and with the whole write mask (a partial one would read the target back).
    plume::RenderTextureBarrier barriers[2];
    uint32_t count = 0;
    if (surface->layout != plume::RenderTextureLayout::SHADER_READ) {
      barriers[count++] = plume::RenderTextureBarrier(surface->texture.get(), plume::RenderTextureLayout::SHADER_READ);
      surface->layout = plume::RenderTextureLayout::SHADER_READ;
    }
    if (ui->layout != plume::RenderTextureLayout::COLOR_WRITE) {
      barriers[count++] = plume::RenderTextureBarrier(ui->texture.get(), plume::RenderTextureLayout::COLOR_WRITE);
      ui->layout = plume::RenderTextureLayout::COLOR_WRITE;
    }
    if (count)
      cmd->barriers(plume::RenderBarrierStage::GRAPHICS, nullptr, 0, barriers, count);

    UtilityPush push{};
    push.scale[0] = 1.0f / float(source_width);
    push.scale[1] = 1.0f / float(source_height);
    if (filter == 2 || filter == 5) {
      push.translate[0] = float(source_width) / float(width);
      push.translate[1] = float(source_height) / float(height);
      push.param0 = banjo::renut_gpu::FsrFlat();
    } else if (filter == 6) {
      push.translate[0] = float(source_width);
      push.translate[1] = float(source_height);
      push.param0 = banjo::renut_gpu::MakoSharpness();
      push.param1 = banjo::renut_gpu::MakoFlat();
    } else {
      push.translate[0] = float(source_width);
      push.translate[1] = float(source_height);
    }
    push.texture_index = source_slot;
    push.sampler_index = single_sampler;
    cmd->setFramebuffer(p.framebuffer.get());
    cmd->setViewports(plume::RenderViewport(0.0f, 0.0f, float(width), float(height)));
    cmd->setScissors(plume::RenderRect(0, 0, int32_t(width), int32_t(height)));
    cmd->setPipeline(single_pipeline);
    cmd->setGraphicsPushConstants(0, &push, 0, sizeof(push));
    if (single_kind == kShaderMakoFp16)
      BindUtilityTextures(cmd, push, 1);
    cmd->drawInstanced(3, 1, 0, 0);
  }

  ++ui->writes;  // banjo_renut_resolve_skip: the target changed
  // blur-nx (2026-11-18, the band at the top of the race at any internal height but the display's): the pass writes the
  // whole UI target, so it is written now, after every other view of its EDRAM. Without this its write_seq stayed at the
  // last frame's HUD, and the HUD's first blended draw (InheritEdramBeforeDrawLocked, blur_renut_edram_inherit) took the
  // post-processing buffers drawn over the same tiles earlier in the frame (1024x512, 512x256, 320x180 at base 000; at
  // the console's scale, as the UI target is in handheld mode) over its top rows. On the console the composite is the
  // newest write there. At the display's height no UI target is used, so 720 showed nothing.
  ui->write_seq = ++g_surface_write_seq;
  g_blur_color_write_last = ui->write_seq;
  ui->blur_inherit_checked = g_blur_color_write_last;
  RedirectToUiSurfaceLocked();
  banjo::renut_gpu::CountUiUpscale(true);
  return true;
}

}  // namespace renut::gpu
