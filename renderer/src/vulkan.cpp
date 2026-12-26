#include "g3/vulkan.hpp"
#include <vulkan/vulkan.hpp>

#include <algorithm>
#include <bit>
#include <bitset>
#include <cstring>
#include <stdexcept>

#include "vertex.h"
#include "fragment.h"

namespace g3 {
namespace {
using Usage = vk::BufferUsageFlagBits;
using Memory = vk::MemoryPropertyFlagBits;
using Stage = vk::PipelineStageFlagBits;
using Access = vk::AccessFlagBits;
using Layout = vk::ImageLayout;
using Format = vk::Format;
using Shader = vk::ShaderStageFlagBits;

constexpr unsigned textureSize = 512 * 1024, paletteSize = 96 * 1024;
constexpr unsigned vramSize = textureSize + paletteSize, pageSize = 4096;
constexpr unsigned vertexBytes = Geometry::maxVertices * sizeof(Vertex);
constexpr unsigned indexBytes = Geometry::maxVertices * 3 * sizeof(Index);
constexpr unsigned slots = 3;
constexpr auto colorFormat = Format::eR8G8B8A8Unorm;
constexpr auto depthFormat = Format::eD32Sfloat;
static_assert(sizeof(Vertex) == 36 && std::endian::native == std::endian::little);

struct Buffer {
    vk::UniqueDeviceMemory memory;
    vk::UniqueBuffer buffer;
    std::byte *mapped = nullptr;
};
struct Target {
    vk::UniqueDeviceMemory memory;
    vk::UniqueImage image;
    vk::UniqueImageView view;
};
struct Slot {
    Target color, depth;
    vk::UniqueFramebuffer framebuffer;
    Buffer upload, readback;
    vk::UniqueCommandBuffer cmd;
    vk::UniqueFence fence;
    bool captured = false, timed = false;
    unsigned query = 0;
};

unsigned pipelineKey(const Batch &b) {
    return b.faces | (b.blend << 2) | (b.writeDepth << 3) | (b.equalDepth << 4) | (b.format << 5);
}

} // namespace

struct Vulkan::Impl {
    vk::UniqueInstance instance;
    vk::PhysicalDeviceProperties properties;
    vk::PhysicalDeviceMemoryProperties memory;
    vk::UniqueDevice device;
    vk::Queue queue;
    vk::UniqueCommandPool pool;
    vk::UniqueRenderPass pass;
    vk::UniqueDescriptorSetLayout setLayout;
    vk::UniqueDescriptorPool descriptorPool;
    vk::DescriptorSet set;
    vk::UniquePipelineLayout layout;
    vk::UniqueShaderModule vs, fs;
    vk::UniquePipelineCache cache;
    std::array<vk::UniquePipeline, 32 * 9> pipelines;
    Buffer vram;
    std::array<std::byte, vramSize> shadow{};
    std::bitset<vramSize / pageSize> dirty;
    vk::UniqueQueryPool queries;
    std::uint64_t timestampMask = 0;
    double totalUs = 0;
    unsigned timedFrames = 0;
    std::array<Slot, slots> ring;
    unsigned current = slots - 1;
    unsigned scale;
    vk::Extent2D extent;

    Impl(unsigned scale, bool timestamps);
    ~Impl() {
        (void) vkDeviceWaitIdle(*device);
    }
    void initPass();
    void initSlot(Slot &slot);
    vk::UniqueDeviceMemory allocate(vk::MemoryRequirements req, vk::MemoryPropertyFlags flags);
    Buffer buffer(unsigned bytes, vk::BufferUsageFlags flags, bool mapped);
    Target target(Format format, vk::ImageUsageFlags usage, vk::ImageAspectFlagBits aspect);
    vk::Pipeline pipeline(const Batch &batch);
    void update(unsigned offset, std::span<const std::byte> bytes, unsigned size, unsigned base);
    void uploadVram(Slot &slot);
    void submit(const Frame &frame, bool capture);
    void wait(Slot &slot) {
        if (device->waitForFences(*slot.fence, true, UINT64_MAX) != vk::Result::eSuccess) {
            throw std::runtime_error("Vulkan fence timeout");
        }
        if (slot.timed) {
            std::uint64_t ticks[2];
            auto result = device->getQueryPoolResults(*queries, slot.query, 2, sizeof(ticks), ticks, sizeof(ticks[0]),
                                                      vk::QueryResultFlagBits::e64);
            if (result != vk::Result::eSuccess) {
                throw std::runtime_error("timestamp query failed");
            }
            totalUs += double((ticks[1] - ticks[0]) & timestampMask) * properties.limits.timestampPeriod / 1000;
            ++timedFrames;
            slot.timed = false;
        }
    }
};

Vulkan::Impl::Impl(unsigned factor, bool timestamps) : scale(factor), extent(256 * factor, 192 * factor) {
    if (scale < 1 || scale > 16) {
        throw std::invalid_argument("scale must be 1..16");
    }
    vk::ApplicationInfo app("G3", 1, nullptr, 0, VK_API_VERSION_1_1);
    instance = vk::createInstanceUnique({{}, &app});
    vk::PhysicalDevice selected;
    unsigned family = 0;
    int best = -1;
    for (auto gpu : instance->enumeratePhysicalDevices()) {
        auto props = gpu.getProperties();
        if (props.apiVersion < VK_API_VERSION_1_1 || !(gpu.getFormatProperties(depthFormat).optimalTilingFeatures &
                                                       vk::FormatFeatureFlagBits::eDepthStencilAttachment)) {
            continue;
        }
        auto queues = gpu.getQueueFamilyProperties();
        int score = props.deviceType == vk::PhysicalDeviceType::eDiscreteGpu     ? 2
                    : props.deviceType == vk::PhysicalDeviceType::eIntegratedGpu ? 1
                                                                                 : 0;
        for (unsigned i = 0; i < queues.size(); ++i) {
            if (score > best && (queues[i].queueFlags & vk::QueueFlagBits::eGraphics)) {
                selected = gpu;
                family = i;
                properties = props;
                best = score;
            }
        }
    }
    if (!selected) {
        throw std::runtime_error("no suitable Vulkan 1.1 graphics device with D32 depth");
    }
    memory = selected.getMemoryProperties();
    float priority = 1;
    vk::DeviceQueueCreateInfo q({}, family, 1, &priority);
    device = selected.createDeviceUnique({{}, q});
    queue = device->getQueue(family, 0);
    pool = device->createCommandPoolUnique({vk::CommandPoolCreateFlagBits::eResetCommandBuffer, family});
    initPass();

    vram = buffer(vramSize, Usage::eStorageBuffer | Usage::eTransferDst, false);
    dirty.set();
    constexpr auto ssbo = vk::DescriptorType::eStorageBuffer;
    vk::DescriptorSetLayoutBinding binding(0, ssbo, 1, Shader::eFragment);
    setLayout = device->createDescriptorSetLayoutUnique({{}, binding});
    vk::DescriptorPoolSize poolSize(ssbo, 1);
    descriptorPool = device->createDescriptorPoolUnique({{}, 1, poolSize});
    set = device->allocateDescriptorSets({*descriptorPool, *setLayout}).front();
    vk::DescriptorBufferInfo info(*vram.buffer, 0, vramSize);
    vk::WriteDescriptorSet write(set, 0, 0, 1, ssbo, nullptr, &info);
    device->updateDescriptorSets(write, {});
    layout = device->createPipelineLayoutUnique({{}, *setLayout});
    vs = device->createShaderModuleUnique({{}, sizeof(vertex), vertex});
    fs = device->createShaderModuleUnique({{}, sizeof(fragment), fragment});
    cache = device->createPipelineCacheUnique({});
    if (timestamps) {
        unsigned bits = selected.getQueueFamilyProperties()[family].timestampValidBits;
        if (!bits) {
            throw std::runtime_error("graphics queue has no timestamp support");
        }
        timestampMask = UINT64_MAX >> (64 - bits);
        queries = device->createQueryPoolUnique({{}, vk::QueryType::eTimestamp, slots * 2});
    }
    for (unsigned i = 0; i < slots; ++i) {
        ring[i].query = i * 2;
        initSlot(ring[i]);
    }
}

vk::UniqueDeviceMemory Vulkan::Impl::allocate(vk::MemoryRequirements req, vk::MemoryPropertyFlags flags) {
    for (unsigned i = 0; i < memory.memoryTypeCount; ++i) {
        if ((req.memoryTypeBits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & flags) == flags) {
            return device->allocateMemoryUnique({req.size, i});
        }
    }
    throw std::runtime_error("no suitable Vulkan memory type");
}

Buffer Vulkan::Impl::buffer(unsigned bytes, vk::BufferUsageFlags flags, bool mapped) {
    Buffer out;
    out.buffer = device->createBufferUnique({{}, bytes, flags});
    out.memory = allocate(device->getBufferMemoryRequirements(*out.buffer),
                          mapped ? Memory::eHostVisible | Memory::eHostCoherent : Memory::eDeviceLocal);
    device->bindBufferMemory(*out.buffer, *out.memory, 0);
    if (mapped) {
        out.mapped = static_cast<std::byte *>(device->mapMemory(*out.memory, 0, bytes));
    }
    return out;
}

Target Vulkan::Impl::target(Format format, vk::ImageUsageFlags usage, vk::ImageAspectFlagBits aspect) {
    Target out;
    out.image = device->createImageUnique({{},
                                           vk::ImageType::e2D,
                                           format,
                                           {extent.width, extent.height, 1},
                                           1,
                                           1,
                                           vk::SampleCountFlagBits::e1,
                                           vk::ImageTiling::eOptimal,
                                           usage});
    out.memory = allocate(device->getImageMemoryRequirements(*out.image), Memory::eDeviceLocal);
    device->bindImageMemory(*out.image, *out.memory, 0);
    out.view =
        device->createImageViewUnique({{}, *out.image, vk::ImageViewType::e2D, format, {}, {aspect, 0, 1, 0, 1}});
    return out;
}

void Vulkan::Impl::initPass() {
    using Load = vk::AttachmentLoadOp;
    using Store = vk::AttachmentStoreOp;
    constexpr auto one = vk::SampleCountFlagBits::e1;
    vk::AttachmentDescription attachments[] = {{{},
                                                colorFormat,
                                                one,
                                                Load::eClear,
                                                Store::eStore,
                                                Load::eDontCare,
                                                Store::eDontCare,
                                                Layout::eUndefined,
                                                Layout::eColorAttachmentOptimal},
                                               {{},
                                                depthFormat,
                                                one,
                                                Load::eClear,
                                                Store::eDontCare,
                                                Load::eDontCare,
                                                Store::eDontCare,
                                                Layout::eUndefined,
                                                Layout::eDepthStencilAttachmentOptimal}};
    vk::AttachmentReference color(0, Layout::eColorAttachmentOptimal), depth(1, Layout::eDepthStencilAttachmentOptimal);
    vk::SubpassDescription subpass({}, vk::PipelineBindPoint::eGraphics, 0, nullptr, 1, &color, nullptr, &depth);
    pass = device->createRenderPassUnique({{}, attachments, subpass});
}

void Vulkan::Impl::initSlot(Slot &slot) {
    using Image = vk::ImageUsageFlagBits;
    using Aspect = vk::ImageAspectFlagBits;
    slot.color = target(colorFormat, Image::eColorAttachment | Image::eTransferSrc, Aspect::eColor);
    slot.depth = target(depthFormat, Image::eDepthStencilAttachment | Image::eTransientAttachment, Aspect::eDepth);
    vk::ImageView views[] = {*slot.color.view, *slot.depth.view};
    slot.framebuffer = device->createFramebufferUnique({{}, *pass, views, extent.width, extent.height, 1});
    slot.upload = buffer(vramSize + vertexBytes + indexBytes,
                         Usage::eVertexBuffer | Usage::eIndexBuffer | Usage::eTransferSrc, true);
    auto cmds = device->allocateCommandBuffersUnique({*pool, vk::CommandBufferLevel::ePrimary, 1});
    slot.cmd = std::move(cmds.front());
    slot.fence = device->createFenceUnique({vk::FenceCreateFlagBits::eSignaled});
}

vk::Pipeline Vulkan::Impl::pipeline(const Batch &b) {
    auto &p = pipelines[pipelineKey(b)];
    if (p) {
        return *p;
    }
    vk::PipelineShaderStageCreateInfo stages[] = {{{}, Shader::eVertex, *vs, "main"},
                                                  {{}, Shader::eFragment, *fs, "main"}};
    // Retain a generic shader for mixed batches. For homogeneous draws the
    // driver can eliminate all unrelated texture decoders at pipeline creation.
    const vk::SpecializationMapEntry entry(0, 0, sizeof(b.format));
    const vk::SpecializationInfo format(1, &entry, sizeof(b.format), &b.format);
    stages[1].pSpecializationInfo = &format;
    vk::VertexInputBindingDescription binding(0, sizeof(Vertex));
    vk::VertexInputAttributeDescription attrs[] = {{0, 0, Format::eR32G32B32A32Sfloat, offsetof(Vertex, position)},
                                                   {1, 0, Format::eR32G32Sfloat, offsetof(Vertex, s)},
                                                   {2, 0, Format::eR8G8B8A8Unorm, offsetof(Vertex, rgba)},
                                                   {3, 0, Format::eR32G32Uint, offsetof(Vertex, texture)}};
    vk::PipelineVertexInputStateCreateInfo input({}, binding, attrs);
    vk::PipelineInputAssemblyStateCreateInfo assembly({}, vk::PrimitiveTopology::eTriangleList);
    vk::Rect2D scissor({0, 0}, extent);
    vk::PipelineViewportStateCreateInfo viewport({}, 1, nullptr, 1, &scissor);
    using Cull = vk::CullModeFlagBits;
    auto cull = b.faces == 3 ? Cull::eNone : b.faces == 2 ? Cull::eBack : Cull::eFront;
    vk::PipelineRasterizationStateCreateInfo raster({}, false, false, vk::PolygonMode::eFill, cull,
                                                    vk::FrontFace::eCounterClockwise, false, 0, 0, 0, 1);
    vk::PipelineMultisampleStateCreateInfo samples;
    vk::PipelineDepthStencilStateCreateInfo depth({}, true, b.writeDepth,
                                                  b.equalDepth ? vk::CompareOp::eEqual : vk::CompareOp::eLess);
    using Factor = vk::BlendFactor;
    using Component = vk::ColorComponentFlagBits;
    vk::PipelineColorBlendAttachmentState blend(b.blend, Factor::eSrcAlpha, Factor::eOneMinusSrcAlpha,
                                                vk::BlendOp::eAdd, Factor::eOne, Factor::eOne, vk::BlendOp::eMax,
                                                Component::eR | Component::eG | Component::eB | Component::eA);
    vk::PipelineColorBlendStateCreateInfo blending({}, false, vk::LogicOp::eCopy, blend);
    const auto dynamicViewport = vk::DynamicState::eViewport;
    vk::PipelineDynamicStateCreateInfo dynamic({}, dynamicViewport);
    vk::GraphicsPipelineCreateInfo create({}, stages, &input, &assembly, nullptr, &viewport, &raster, &samples, &depth,
                                          &blending, &dynamic, *layout, *pass);
    p = device->createGraphicsPipelineUnique(*cache, create).value;
    return *p;
}

void Vulkan::Impl::update(unsigned offset, std::span<const std::byte> bytes, unsigned size, unsigned base) {
    if (offset > size || bytes.size() > size - offset) {
        throw std::out_of_range("G3 VRAM write");
    }
    if (bytes.empty()) {
        return;
    }
    offset += base;
    std::memcpy(shadow.data() + offset, bytes.data(), bytes.size());
    for (unsigned i = offset / pageSize; i <= (offset + bytes.size() - 1) / pageSize; ++i) {
        dirty.set(i);
    }
}

// One shared device-local copy. Synchronize it only when texture or palette data changes.
void Vulkan::Impl::uploadVram(Slot &slot) {
    if (dirty.none()) {
        return;
    }
    auto cmd = *slot.cmd;
    vk::BufferMemoryBarrier barrier(Access::eShaderRead, Access::eTransferWrite, VK_QUEUE_FAMILY_IGNORED,
                                    VK_QUEUE_FAMILY_IGNORED, *vram.buffer, 0, vramSize);
    cmd.pipelineBarrier(Stage::eFragmentShader, Stage::eTransfer, {}, {}, barrier, {});
    std::array<vk::BufferCopy, vramSize / pageSize> copies;
    unsigned count = 0;
    for (unsigned i = 0; i < dirty.size();) {
        if (!dirty[i]) {
            ++i;
            continue;
        }
        unsigned offset = i * pageSize;
        while (i < dirty.size() && dirty[i]) {
            ++i;
        }
        unsigned bytes = i * pageSize - offset;
        std::memcpy(slot.upload.mapped + offset, shadow.data() + offset, bytes);
        copies[count++] = vk::BufferCopy(offset, offset, bytes);
    }
    cmd.copyBuffer(*slot.upload.buffer, *vram.buffer, count, copies.data());
    std::swap(barrier.srcAccessMask, barrier.dstAccessMask);
    cmd.pipelineBarrier(Stage::eTransfer, Stage::eFragmentShader, {}, {}, barrier, {});
}

void Vulkan::Impl::submit(const Frame &f, bool capture) {
    if (f.vertices.size_bytes() > vertexBytes || f.indices.size_bytes() > indexBytes) {
        throw std::length_error("G3 frame exceeds upload capacity");
    }
    for (const auto &b : f.batches) {
        auto v = b.viewport;
        if ((v & 255) > ((v >> 16) & 255) || ((v >> 8) & 255) > (v >> 24) || (v >> 24) >= 192) {
            throw std::invalid_argument("invalid G3 viewport");
        }
        if (b.faces < 1 || b.faces > 3 || b.format > 8 || b.first > f.indices.size() ||
            b.count > f.indices.size() - b.first) {
            throw std::invalid_argument("invalid G3 batch");
        }
    }
    const unsigned next = (current + 1) % slots;
    auto &slot = ring[next];
    wait(slot);
    if (capture && !slot.readback.buffer) {
        slot.readback = buffer(extent.width * extent.height * 4, Usage::eTransferDst, true);
    }
    auto *dst = slot.upload.mapped + vramSize;
    if (!f.vertices.empty()) {
        std::memcpy(dst, f.vertices.data(), f.vertices.size_bytes());
    }
    if (!f.indices.empty()) {
        std::memcpy(dst + vertexBytes, f.indices.data(), f.indices.size_bytes());
    }

    auto cmd = *slot.cmd;
    cmd.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
    if (queries) {
        cmd.resetQueryPool(*queries, slot.query, 2);
        cmd.writeTimestamp(Stage::eTopOfPipe, *queries, slot.query);
    }
    uploadVram(slot);
    auto channel = [&](unsigned shift) { return float((f.clearColor >> shift) & 31) / 31; };
    vk::ClearValue clear[] = {vk::ClearColorValue(std::array{channel(0), channel(5), channel(10), channel(16)}),
                              vk::ClearDepthStencilValue(f.clearDepth / 32767.f, 0)};
    cmd.beginRenderPass({*pass, *slot.framebuffer, {{0, 0}, extent}, clear}, vk::SubpassContents::eInline);
    cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *layout, 0, set, {});
    constexpr vk::DeviceSize vertexOffset = vramSize;
    cmd.bindVertexBuffers(0, *slot.upload.buffer, vertexOffset);
    cmd.bindIndexBuffer(*slot.upload.buffer, vramSize + vertexBytes, vk::IndexType::eUint16);
    unsigned lastKey = ~0u, lastViewport = ~0u;
    for (auto &b : f.batches) {
        if (!b.count) {
            continue;
        }
        if (pipelineKey(b) != lastKey) {
            cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline(b));
            lastKey = pipelineKey(b);
        }
        if (b.viewport != lastViewport) {
            unsigned x = b.viewport & 255, y = (b.viewport >> 8) & 255;
            unsigned right = (b.viewport >> 16) & 255, top = b.viewport >> 24;
            vk::Viewport vp(float(x * scale), float((191 - top) * scale), float((right + 1 - x) * scale),
                            float((top + 1 - y) * scale), 0, 1);
            cmd.setViewport(0, vp);
            lastViewport = b.viewport;
        }
        cmd.drawIndexed(b.count, 1, b.first, 0, 0);
    }
    cmd.endRenderPass();
    if (queries) {
        cmd.writeTimestamp(Stage::eBottomOfPipe, *queries, slot.query + 1);
    }
    if (capture) {
        vk::ImageMemoryBarrier toCopy(Access::eColorAttachmentWrite, Access::eTransferRead,
                                      Layout::eColorAttachmentOptimal, Layout::eTransferSrcOptimal,
                                      VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, *slot.color.image,
                                      {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
        cmd.pipelineBarrier(Stage::eColorAttachmentOutput, Stage::eTransfer, {}, {}, {}, toCopy);
        vk::BufferImageCopy copy(0, 0, 0, {vk::ImageAspectFlagBits::eColor, 0, 0, 1}, {},
                                 {extent.width, extent.height, 1});
        cmd.copyImageToBuffer(*slot.color.image, Layout::eTransferSrcOptimal, *slot.readback.buffer, copy);
        vk::MemoryBarrier toHost(Access::eTransferWrite, Access::eHostRead);
        cmd.pipelineBarrier(Stage::eTransfer, Stage::eHost, {}, toHost, {}, {});
    }
    cmd.end();
    device->resetFences(*slot.fence);
    vk::SubmitInfo submit({}, {}, *slot.cmd);
    queue.submit(submit, *slot.fence);
    dirty.reset();
    slot.captured = capture;
    slot.timed = bool(queries);
    current = next;
}

Vulkan::Vulkan(unsigned scale, bool timestamps) : impl(std::make_unique<Impl>(scale, timestamps)) {}
Vulkan::~Vulkan() = default;
std::string_view Vulkan::deviceName() const {
    return impl->properties.deviceName.data();
}
void Vulkan::writeTexture(unsigned offset, std::span<const std::byte> data) {
    impl->update(offset, data, textureSize, 0);
}
void Vulkan::writePalette(unsigned offset, std::span<const std::byte> data) {
    impl->update(offset, data, paletteSize, textureSize);
}
void Vulkan::submit(const Frame &frame, bool capture) {
    impl->submit(frame, capture);
}
double Vulkan::wait() {
    for (auto &slot : impl->ring) {
        impl->wait(slot);
    }
    double us = impl->timedFrames ? impl->totalUs / impl->timedFrames : 0;
    impl->totalUs = 0;
    impl->timedFrames = 0;
    return us;
}
std::span<const std::byte> Vulkan::pixels() {
    auto &slot = impl->ring[impl->current];
    if (!slot.captured) {
        throw std::logic_error("submit with capture enabled before pixels()");
    }
    impl->wait(slot);
    return {slot.readback.mapped, impl->extent.width * impl->extent.height * 4};
}

} // namespace g3
