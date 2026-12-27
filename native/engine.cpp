#include "engine.hpp"
#include <vulkan/vulkan.hpp>
#include <pango/pangocairo.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr uint32_t shader[] = {
#include "shader.inc"
};
struct Push {
  int width, height, left, top, tw, th;
  float exposure, contrast, saturation, warmth, vignette, opacity, backing, wet;
};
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
  Buffer src, dst, mask;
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
    vk::DescriptorSetLayoutBinding bindings[3];
    for (uint32_t i = 0; i < 3; i++)
      bindings[i] = vk::DescriptorSetLayoutBinding(i, storage, 1, stage);
    layout = dev->createDescriptorSetLayoutUnique({{}, 3, bindings});
    vk::PushConstantRange range(stage, 0, sizeof(Push));
    pipelineLayout = dev->createPipelineLayoutUnique({{}, 1, &*layout, 1, &range});
    auto module = dev->createShaderModuleUnique({{}, sizeof(shader), shader});
    vk::PipelineShaderStageCreateInfo entry({}, stage, *module, "main");
    pipeline = dev->createComputePipelineUnique({}, {{}, entry, *pipelineLayout}).value;
    vk::DescriptorPoolSize size(storage, 3);
    descriptors = dev->createDescriptorPoolUnique({{}, 1, 1, &size});
    set = dev->allocateDescriptorSets({*descriptors, 1, &*layout})[0];
    pool = dev->createCommandPoolUnique({vk::CommandPoolCreateFlagBits::eResetCommandBuffer, family});
    command = dev->allocateCommandBuffers({*pool, vk::CommandBufferLevel::ePrimary, 1})[0];
    mask.reserve(*dev, gpu, 4);
    std::fprintf(stderr, "level=info event=livegrade_ready gpu=\"%s\"\n",
                 gpu.getProperties().deviceName.data());
  }

  /** @brief Cache shaped glyphs so dragging position or color never rerasterizes text. */
  void caption(const std::string &text, int pixels, int w, int h) {
    if (text == cached && pixels == fontPixels && w == maxWidth && h == maxHeight)
      return;
    int pad = std::min({pixels / 4, w / 8, h / 8});
    std::unique_ptr<PangoContext, decltype(&g_object_unref)> context(
        pango_font_map_create_context(pango_cairo_font_map_get_default()), g_object_unref);
    std::unique_ptr<PangoLayout, decltype(&g_object_unref)> line(pango_layout_new(context.get()),
                                                                 g_object_unref);
    std::unique_ptr<PangoFontDescription, decltype(&pango_font_description_free)> font(
        pango_font_description_from_string("Sans Bold"), pango_font_description_free);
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
    cairo_move_to(cr.get(), pad, pad);
    cairo_set_source_rgb(cr.get(), 1, 1, 1);
    pango_cairo_show_layout(cr.get(), line.get());
    cairo_surface_flush(surface.get());
    if (cairo_status(cr.get()) != CAIRO_STATUS_SUCCESS)
      throw std::runtime_error("Caption draw failed");
    tw = width;
    th = height;
    cached = text;
    fontPixels = pixels;
    maxWidth = w;
    maxHeight = h;
  }

  /** @brief Submit one frame and synchronize before REAPER reads its output. */
  void dispatch(const Push &p) {
    vk::DescriptorBufferInfo info[] = {{*src.handle, 0, src.capacity},
                                       {*dst.handle, 0, dst.capacity},
                                       {*mask.handle, 0, mask.capacity}};
    vk::WriteDescriptorSet writes[3];
    for (uint32_t i = 0; i < 3; i++)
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
                    const std::string &text) {
  if (!input || !output || w <= 0 || h <= 0 || w > 16384 || h > 16384 || inPitch < w * 4 ||
      outPitch < w * 4)
    throw std::invalid_argument("Invalid video dimensions");
  auto &v = *impl;
  size_t bytes = size_t(w) * h * 4;
  v.src.reserve(*v.dev, v.gpu, bytes);
  v.dst.reserve(*v.dev, v.gpu, bytes);
  bool show = !text.empty() && g.opacity > 0;
  if (show)
    v.caption(text, std::max(1, int(std::round(g.size * h))), w, h);
  for (int y = 0; y < h; y++)
    std::memcpy(static_cast<char *>(v.src.data) + size_t(y) * w * 4,
                static_cast<const char *>(input) + size_t(y) * inPitch, w * 4);
  v.dispatch({w, h, int((w - v.tw) * g.x), int((h - v.th) * g.y), show ? v.tw : 0, show ? v.th : 0,
              g.exposure, g.contrast, g.saturation, g.warmth, g.vignette, g.opacity, g.backing, g.wet});
  for (int y = 0; y < h; y++)
    std::memcpy(static_cast<char *>(output) + size_t(y) * outPitch,
                static_cast<const char *>(v.dst.data) + size_t(y) * w * 4, w * 4);
}
