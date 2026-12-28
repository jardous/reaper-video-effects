#include "engine.hpp"
#include <vulkan/vulkan.hpp>
#include <pango/pangocairo.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace {
constexpr uint32_t shader[] = {
#include "shader.inc"
};
struct Push {
  int width, height, left, top, tw, th;
  float exposure, contrast, saturation, warmth, vignette, opacity, backing, wet;
  int mode, bw, bh;
  float progress, softness, reveal;
  int look;
  float mix, scale, time;
  int overlay;
  float overlayMix, overlayScale, overlayTime;
};
static_assert(sizeof(Push) <= 128);
struct Buffer {
  vk::UniqueDeviceMemory memory;
  vk::UniqueBuffer handle;
  void *data = nullptr;
  size_t capacity = 0;

  /** @brief Grow mapped storage only when the image outgrows its allocation. */
  void reserve(vk::Device device, vk::PhysicalDevice gpu, size_t bytes) {
    if (bytes <= capacity)
      return;
    if (bytes > gpu.getProperties().limits.maxStorageBufferRange)
      throw std::length_error("Frame exceeds Vulkan storage range");
    auto next = device.createBufferUnique({{}, bytes, vk::BufferUsageFlagBits::eStorageBuffer});
    auto req = device.getBufferMemoryRequirements(*next);
    auto props = gpu.getMemoryProperties();
    auto flags = vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent;
    // REAPER needs every output pixel on the CPU. Reading uncached PCIe memory
    // directly is much slower than using a coherent, host-cached allocation.
    uint32_t best = props.memoryTypeCount;
    for (uint32_t i = 0; i < props.memoryTypeCount; ++i) {
      if (!(req.memoryTypeBits & (1u << i)) || (props.memoryTypes[i].propertyFlags & flags) != flags)
        continue;
      best = i;
      if (props.memoryTypes[i].propertyFlags & vk::MemoryPropertyFlagBits::eHostCached)
        break;
    }
    if (best == props.memoryTypeCount)
      throw std::runtime_error("No coherent Vulkan memory");
    auto allocation = device.allocateMemoryUnique({req.size, best});
    device.bindBufferMemory(*next, *allocation, 0);
    auto ptr = device.mapMemory(*allocation, 0, bytes);
    handle = std::move(next);
    memory = std::move(allocation);
    data = ptr;
    capacity = bytes;
  }
};
} // namespace

struct Engine::Impl {
  vk::UniqueInstance instance;
  vk::PhysicalDevice gpu;
  vk::UniqueDevice dev;
  vk::Queue queue;
  vk::UniqueDescriptorSetLayout layout;
  vk::UniquePipelineLayout pipelineLayout;
  vk::UniquePipeline pipeline;
  vk::UniqueDescriptorPool descriptors;
  vk::DescriptorSet set;
  vk::UniqueCommandPool pool;
  vk::CommandBuffer command;
  Buffer src, dst, mask, incoming;
  int cachedStyle = -1, cachedInk = -1;
  std::string cached;
  int fontPixels = 0, maxWidth = 0, maxHeight = 0, tw = 0, th = 0;

  /** @brief Select hardware compute, then allocate one reusable command buffer. */
  Impl() {
    instance = vk::createInstanceUnique({});
    uint32_t family = 0;
    for (auto candidate : instance->enumeratePhysicalDevices()) {
      if (candidate.getProperties().deviceType == vk::PhysicalDeviceType::eCpu)
        continue;
      auto families = candidate.getQueueFamilyProperties();
      for (uint32_t j = 0; j < families.size(); j++) {
        if (families[j].queueFlags & vk::QueueFlagBits::eCompute) {
          gpu = candidate;
          family = j;
          break;
        }
      }
      if (gpu)
        break;
    }
    if (!gpu)
      throw std::runtime_error("No Vulkan GPU");
    float priority = 1;
    vk::DeviceQueueCreateInfo q({}, family, 1, &priority);
    dev = gpu.createDeviceUnique({{}, 1, &q});
    queue = dev->getQueue(family, 0);
    constexpr auto storage = vk::DescriptorType::eStorageBuffer;
    constexpr auto stage = vk::ShaderStageFlagBits::eCompute;
    vk::DescriptorSetLayoutBinding bindings[4];
    for (uint32_t i = 0; i < 4; i++)
      bindings[i] = vk::DescriptorSetLayoutBinding(i, storage, 1, stage);
    layout = dev->createDescriptorSetLayoutUnique({{}, 4, bindings});
    vk::PushConstantRange range(stage, 0, sizeof(Push));
    pipelineLayout = dev->createPipelineLayoutUnique({{}, 1, &*layout, 1, &range});
    auto module = dev->createShaderModuleUnique({{}, sizeof(shader), shader});
    vk::PipelineShaderStageCreateInfo entry({}, stage, *module, "main");
    pipeline = dev->createComputePipelineUnique({}, {{}, entry, *pipelineLayout}).value;
    vk::DescriptorPoolSize size(storage, 4);
    descriptors = dev->createDescriptorPoolUnique({{}, 1, 1, &size});
    set = dev->allocateDescriptorSets({*descriptors, 1, &*layout})[0];
    pool = dev->createCommandPoolUnique({vk::CommandPoolCreateFlagBits::eResetCommandBuffer, family});
    command = dev->allocateCommandBuffers({*pool, vk::CommandBufferLevel::ePrimary, 1})[0];
    mask.reserve(*dev, gpu, 4);
    incoming.reserve(*dev, gpu, 4);
    std::fprintf(stderr, "level=info event=livegrade_ready gpu=\"%s\"\n",
                 gpu.getProperties().deviceName.data());
  }

  /** @brief Cache styled glyphs so moving or revealing a title is a shader-only change. */
  void caption(const std::string &text, int pixels, int w, int h, int style, int ink) {
    if (text == cached && pixels == fontPixels && w == maxWidth && h == maxHeight &&
        style == cachedStyle && ink == cachedInk)
      return;
    static constexpr std::array fonts = {"Sans Bold", "Serif Bold Italic", "Sans Bold",
                                         "Sans Bold", "Monospace Bold",    "Sans Bold Italic",
                                         "Sans Bold"};
    static constexpr std::array palette = {0xffffff, 0x52eeff, 0xffc539, 0xff518c,
                                           0xb6ff56, 0xff503e, 0xb49aff, 0x151721};
    const unsigned color = palette.at(ink);
    int pad = std::min({pixels / 4, w / 8, h / 8});
    std::unique_ptr<PangoContext, decltype(&g_object_unref)> context(
        pango_font_map_create_context(pango_cairo_font_map_get_default()), g_object_unref);
    std::unique_ptr<PangoLayout, decltype(&g_object_unref)> line(pango_layout_new(context.get()),
                                                                 g_object_unref);
    std::unique_ptr<PangoFontDescription, decltype(&pango_font_description_free)> font(
        pango_font_description_from_string(fonts.at(style)), pango_font_description_free);
    pango_font_description_set_absolute_size(font.get(), pixels * PANGO_SCALE);
    pango_layout_set_font_description(line.get(), font.get());
    pango_layout_set_text(line.get(), text.c_str(), -1);
    pango_layout_set_width(line.get(), (w - 2 * pad) * PANGO_SCALE);
    pango_layout_set_ellipsize(line.get(), PANGO_ELLIPSIZE_END);
    pango_layout_set_single_paragraph_mode(line.get(), true);
    int width, height;
    pango_layout_get_pixel_size(line.get(), &width, &height);
    width = std::min(w, width + 2 * pad);
    height = std::min(h, height + 2 * pad);
    mask.reserve(*dev, gpu, size_t(width) * height * 4);
    std::memset(mask.data, 0, size_t(width) * height * 4);
    std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
        cairo_image_surface_create_for_data(static_cast<unsigned char *>(mask.data),
                                            CAIRO_FORMAT_ARGB32, width, height, width * 4),
        cairo_surface_destroy);
    std::unique_ptr<cairo_t, decltype(&cairo_destroy)> cr(cairo_create(surface.get()), cairo_destroy);
    auto *c = cr.get();
    const double r = (color >> 16) / 255., green = ((color >> 8) & 255) / 255.,
                 blue = (color & 255) / 255.;
    cairo_set_line_join(c, CAIRO_LINE_JOIN_ROUND);
    if (style == 6) {
      cairo_rectangle(c, 0, 0, std::max(2, pixels / 12), height);
      cairo_set_source_rgb(c, r, green, blue);
      cairo_fill(c);
    }
    if (style == 1 || style == 5) {
      // Stacked offsets give the italic display face a solid extrusion.
      int depth = std::max(1, pixels / 10);
      for (int i = depth; i >= 1; i -= style == 1 ? depth : 1) {
        cairo_move_to(c, pad + i, pad + i);
        if (style == 5)
          cairo_set_source_rgb(c, .62, .06, .27);
        else
          cairo_set_source_rgba(c, 0, 0, 0, .8);
        pango_cairo_show_layout(c, line.get());
      }
    }
    cairo_move_to(c, pad, pad);
    if (style == 2 || style == 3) {
      pango_cairo_layout_path(c, line.get());
      if (style == 2) {
        cairo_set_source_rgb(c, .035, .035, .055);
        cairo_set_line_width(c, std::max(1., pixels * .13));
        cairo_stroke_preserve(c);
      } else {
        for (int i = 8; i > 0; --i) {
          cairo_set_source_rgba(c, r, green, blue, .065 + .32 / i);
          cairo_set_line_width(c, pixels * i * .045);
          cairo_stroke_preserve(c);
        }
      }
      if (style == 3)
        cairo_set_source_rgb(c, 1, 1, 1);
      else
        cairo_set_source_rgb(c, r, green, blue);
      cairo_fill(c);
    } else {
      cairo_set_source_rgb(c, r, green, blue);
      pango_cairo_show_layout(c, line.get());
    }
    cairo_surface_flush(surface.get());
    if (cairo_status(cr.get()) != CAIRO_STATUS_SUCCESS)
      throw std::runtime_error("Caption draw failed");
    tw = width;
    th = height;
    cached = text;
    fontPixels = pixels;
    maxWidth = w;
    maxHeight = h;
    cachedStyle = style;
    cachedInk = ink;
  }

  /** @brief Submit one frame and synchronize before REAPER reads its output. */
  void dispatch(const Push &p) {
    vk::DescriptorBufferInfo info[] = {{*src.handle, 0, src.capacity},
                                       {*dst.handle, 0, dst.capacity},
                                       {*mask.handle, 0, mask.capacity},
                                       {*incoming.handle, 0, incoming.capacity}};
    vk::WriteDescriptorSet writes[4];
    for (uint32_t i = 0; i < 4; i++)
      writes[i] =
          vk::WriteDescriptorSet(set, i, 0, 1, vk::DescriptorType::eStorageBuffer, nullptr, info + i);
    dev->updateDescriptorSets(writes, {});
    command.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
    command.bindPipeline(vk::PipelineBindPoint::eCompute, *pipeline);
    command.bindDescriptorSets(vk::PipelineBindPoint::eCompute, *pipelineLayout, 0, set, {});
    command.pushConstants(*pipelineLayout, vk::ShaderStageFlagBits::eCompute, 0, sizeof(p), &p);
    command.dispatch((p.width + 15) / 16, (p.height + 15) / 16, 1);
    command.end();
    vk::SubmitInfo submit;
    submit.setCommandBuffers(command);
    queue.submit(submit);
    queue.waitIdle();
  }
};

/** @brief Initialize the hardware pipeline. */
Engine::Engine() : impl(std::make_unique<Impl>()) {}
/** @brief Release resources in reverse dependency order. */
Engine::~Engine() = default;

/** @brief Stage strided host data and draw one graded frame. */
void Engine::render(const void *input, void *output, int w, int h, int inPitch, int outPitch, Grade g,
                    const std::string &text, SecondFrame second) {
  if (!input || !output || w <= 0 || h <= 0 || w > 16384 || h > 16384 || inPitch < w * 4 ||
      outPitch < w * 4)
    throw std::invalid_argument("Invalid video dimensions");
  auto &v = *impl;
  size_t bytes = size_t(w) * h * 4;
  v.src.reserve(*v.dev, v.gpu, bytes);
  v.dst.reserve(*v.dev, v.gpu, bytes);
  bool show = !text.empty() && g.opacity > 0;
  if (show)
    v.caption(text, std::max(1, int(std::round(g.size * h))), w, h, g.style, g.ink);
  if (second.data) {
    if (second.width <= 0 || second.height <= 0 || second.width > 16384 || second.height > 16384 ||
        second.pitch < second.width * 4)
      throw std::invalid_argument("Invalid incoming video dimensions");
    v.incoming.reserve(*v.dev, v.gpu, size_t(second.width) * second.height * 4);
    for (int y = 0; y < second.height; y++)
      std::memcpy(static_cast<char *>(v.incoming.data) + size_t(y) * second.width * 4,
                  static_cast<const char *>(second.data) + size_t(y) * second.pitch, second.width * 4);
  }
  for (int y = 0; y < h; y++)
    std::memcpy(static_cast<char *>(v.src.data) + size_t(y) * w * 4,
                static_cast<const char *>(input) + size_t(y) * inPitch, w * 4);
  v.dispatch({w,
              h,
              int((w - v.tw) * g.x),
              int((h - v.th) * g.y),
              show ? v.tw : 0,
              show ? v.th : 0,
              g.exposure,
              g.contrast,
              g.saturation,
              g.warmth,
              g.vignette,
              g.opacity,
              g.backing,
              g.wet,
              g.transition,
              second.data ? second.width : 0,
              second.data ? second.height : 0,
              g.progress,
              g.softness,
              g.reveal,
              g.look,
              g.mix,
              g.scale,
              g.time,
              g.overlay,
              g.overlayMix,
              g.overlayScale,
              g.overlayTime});
  for (int y = 0; y < h; y++)
    std::memcpy(static_cast<char *>(output) + size_t(y) * outPitch,
                static_cast<const char *>(v.dst.data) + size_t(y) * w * 4, w * 4);
}
