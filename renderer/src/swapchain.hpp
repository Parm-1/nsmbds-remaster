#pragma once
#include "g3/surface.hpp"
#include "g3/layout.hpp"
#include "window_damage.hpp"
#include "window_history.hpp"
#include <cstring>
#include <vulkan/vulkan.hpp>
#include <array>
#include <algorithm>
#include <stdexcept>
#include "presentVertex.h"
#include "presentFragment.h"
#include "presentSoftware.h"
#include "changedVertex.h"
#include "tileVertex.h"
#include "tileFragment.h"

namespace g3 {
enum class Scanout { Software, Screens, Terrain, Layers };

// Untiled windows, first presents and repaints can draw a complete
// actor layer without a GPU history pass.
struct TileDraw {
    vk::DrawIndirectCommand draw{4, 0, 0, 0};
    uint32_t ids[ActorCoverage::maxOverlayRuns];
};
static_assert(offsetof(TileDraw, ids) == sizeof(vk::DrawIndirectCommand));

// One graphics/present queue. The acquire semaphore follows the producer
// slot, while the present semaphore follows the swapchain image.
template <unsigned Slots> class Swapchain {
    struct Frame {
        vk::UniqueSemaphore acquired;
        vk::UniqueFence done;
        vk::DescriptorSet set;
        vk::Buffer upload;
        vk::DeviceSize tiles = 0;
        std::byte *tileData = nullptr;
        TerrainDamage coverage;
        unsigned overlayFlags = 0;
        bool prepareTiles = false;
        std::byte *work = nullptr;
        vk::DeviceSize workOffset = 0;
        uint64_t workVersion = 0;
        const std::byte *counter = nullptr;
        vk::DeviceSize counterOffset = 0;
        uint32_t tilePixels = 0;
        bool pending = false;
    };
    struct Recording {
        vk::UniqueCommandBuffer cmd;
        unsigned key = ~0u;
        std::array<vk::Rect2D, 2> clips{};
    };
    struct Image {
        vk::UniqueImageView view;
        vk::UniqueFramebuffer fb;
        vk::UniqueSemaphore rendered;
        // Acquired images and producer slots advance independently.
        // One command per area variant, populated only on demand.
        std::array<std::array<Recording, 6>, Slots> recordings;
        TerrainDamage damage;
        bool terrainReady = false, cached = false;
    };
    struct Layout {
        float height, first, bias;
        unsigned pitch;
    };
    Surface &window;
    vk::PhysicalDevice gpu;
    vk::Device device;
    vk::Queue queue;
    vk::SurfaceKHR surface;
    vk::UniqueDescriptorSetLayout setLayout;
    vk::UniqueDescriptorPool descriptors;
    vk::UniquePipelineLayout layout;
    vk::UniquePipeline changed;
    WindowHistory history;
    WindowPlan windowPlan;
    std::array<vk::RectLayerKHR, WindowRegions::capacity> cachedRegions;
    unsigned regionCount = 0;
    uint64_t regionPixels = 0, reusedPlans = 0, snapshotReads = 0;
    uint64_t overlayUploadRuns = 0, overlayUploadBytes = 0;
    WindowTileMode tileMode;
    bool tiled = false;
    uint64_t groups = 0, actorOnly = 0, skipped = 0, tiles = 0, splits = 0, runs = 0, actorTiles = 0, actorRuns = 0;
    uint64_t presentRegions = 0, presentRegionPixels = 0, fineWindows = 0, halfWindows = 0, workBytes = 0;
    vk::UniqueRenderPass pass, retain, split;
    bool incremental;
    bool partialFrame = false;
    uint64_t pixels = 0;
    vk::CommandPool pool;
    vk::UniqueSampler nearest;
    vk::UniquePipeline pipeline, softwarePipeline, tilePipeline;
    vk::UniqueSwapchainKHR chain;
    std::vector<Image> images;
    std::array<Frame, Slots> frames;
    vk::Extent2D extent;
    vk::SurfaceFormatKHR format;
    bool rebuild = true;

    void initPipeline(unsigned scale) {
        using Stage = vk::ShaderStageFlagBits;
        using Type = vk::DescriptorType;
        vk::DescriptorSetLayoutBinding bindings[] = {
            {0, Type::eCombinedImageSampler, 1, Stage::eFragment | Stage::eCompute},
            {1, Type::eStorageBuffer, 1, Stage::eFragment},
            {2, Type::eCombinedImageSampler, 1, Stage::eFragment},
            {3, Type::eUniformBuffer, 1, Stage::eCompute}};
        setLayout = device.createDescriptorSetLayoutUnique({{}, bindings});
        vk::DescriptorPoolSize sizes[] = {{Type::eCombinedImageSampler, 2 * Slots},
                                          {Type::eStorageBuffer, Slots},
                                          {Type::eUniformBuffer, Slots},
                                          {Type::eStorageBufferDynamic, 1}};
        descriptors = device.createDescriptorPoolUnique({{}, Slots + 1, sizes});
        vk::SamplerCreateInfo sampler;
        sampler.magFilter = sampler.minFilter = vk::Filter::eNearest;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = vk::SamplerAddressMode::eClampToEdge;
        nearest = device.createSamplerUnique(sampler);
        vk::PushConstantRange range(Stage::eVertex, 0, sizeof(Layout));
        layout = device.createPipelineLayoutUnique({{}, *setLayout, range});
        using Load = vk::AttachmentLoadOp;
        using Store = vk::AttachmentStoreOp;
        vk::AttachmentDescription target({}, format.format, vk::SampleCountFlagBits::e1, Load::eClear, Store::eStore,
                                         Load::eDontCare, Store::eDontCare, vk::ImageLayout::eUndefined,
                                         vk::ImageLayout::ePresentSrcKHR);
        vk::AttachmentReference color(0, vk::ImageLayout::eColorAttachmentOptimal);
        vk::SubpassDescription subpass({}, vk::PipelineBindPoint::eGraphics, {}, color);
        // The first layout transition must wait on the acquire semaphore.
        auto output = vk::PipelineStageFlagBits::eColorAttachmentOutput;
        vk::SubpassDependency acquired(VK_SUBPASS_EXTERNAL, 0, output, output, {},
                                       vk::AccessFlagBits::eColorAttachmentRead |
                                           vk::AccessFlagBits::eColorAttachmentWrite);
        pass = device.createRenderPassUnique({{}, target, subpass, acquired});
        // Once initialized, the opaque screen triangle replaces every pixel
        // inside the render area. Preserve the bars and unchanged rows outside.
        target.initialLayout = vk::ImageLayout::ePresentSrcKHR;
        target.loadOp = Load::eDontCare;
        retain = device.createRenderPassUnique({{}, target, subpass, acquired});
        // Two scissors can leave a hole inside the render area. Those
        // pixels must survive even though neither draw touches them.
        target.loadOp = Load::eLoad;
        split = device.createRenderPassUnique({{}, target, subpass, acquired});
        auto vs = device.createShaderModuleUnique({{}, sizeof(presentVertex), presentVertex});
        auto fs = device.createShaderModuleUnique({{}, sizeof(presentFragment), presentFragment});
        vk::PipelineShaderStageCreateInfo stages[] = {{{}, Stage::eVertex, *vs, "main"},
                                                      {{}, Stage::eFragment, *fs, "main"}};
        vk::PipelineVertexInputStateCreateInfo input;
        vk::PipelineInputAssemblyStateCreateInfo assembly({}, vk::PrimitiveTopology::eTriangleList);
        vk::PipelineViewportStateCreateInfo view({}, 1, nullptr, 1, nullptr);
        vk::PipelineRasterizationStateCreateInfo raster;
        raster.lineWidth = 1;
        vk::PipelineMultisampleStateCreateInfo samples;
        vk::PipelineColorBlendAttachmentState colorState;
        colorState.colorWriteMask = vk::ColorComponentFlags(15);
        vk::PipelineColorBlendStateCreateInfo blending({}, false, vk::LogicOp::eCopy, colorState);
        vk::DynamicState options[] = {vk::DynamicState::eViewport, vk::DynamicState::eScissor};
        vk::PipelineDynamicStateCreateInfo dynamic({}, options);
        vk::GraphicsPipelineCreateInfo info({}, stages, &input, &assembly, nullptr, &view, &raster, &samples, nullptr,
                                            &blending, &dynamic, *layout, *pass);
        pipeline = device.createGraphicsPipelineUnique({}, info).value;
        auto software = device.createShaderModuleUnique({{}, sizeof(presentSoftware), presentSoftware});
        stages[1].module = *software;
        softwarePipeline = device.createGraphicsPipelineUnique({}, info).value;
        auto tiles = device.createShaderModuleUnique({{}, sizeof(tileVertex), tileVertex});
        auto actors = device.createShaderModuleUnique({{}, sizeof(tileFragment), tileFragment});
        stages[0].module = *tiles;
        stages[1].module = *actors;
        vk::VertexInputBindingDescription binding(0, sizeof(uint32_t), vk::VertexInputRate::eInstance);
        vk::VertexInputAttributeDescription attribute(0, 0, vk::Format::eR32Uint, 0);
        input.setVertexBindingDescriptions(binding);
        input.setVertexAttributeDescriptions(attribute);
        assembly.topology = vk::PrimitiveTopology::eTriangleStrip;
        // The actor attachment has one integer scale for its entire lifetime.
        // Specialize only the overlay. Other draws sample the native LCD.
        const vk::SpecializationMapEntry entry(0, 0, sizeof(scale));
        const vk::SpecializationInfo actorScale(1, &entry, sizeof(scale), &scale);
        stages[1].pSpecializationInfo = &actorScale;
        tilePipeline = device.createGraphicsPipelineUnique({}, info).value;
        stages[1].pSpecializationInfo = nullptr;
        auto regions = device.createShaderModuleUnique({{}, sizeof(changedVertex), changedVertex});
        stages[0].module = *regions;
        stages[1].module = *fs;
        changed = device.createGraphicsPipelineUnique({}, info).value;
    }
    void resize(vk::Extent2D requested) {
        auto caps = gpu.getSurfaceCapabilitiesKHR(surface);
        if (caps.currentExtent.width != UINT32_MAX) {
            extent = caps.currentExtent;
        } else {
            extent = vk::Extent2D{std::clamp(requested.width, caps.minImageExtent.width, caps.maxImageExtent.width),
                                  std::clamp(requested.height, caps.minImageExtent.height, caps.maxImageExtent.height)};
        }
        if (!extent.width || !extent.height) {
            return;
        }
        if (chain) {
            device.waitIdle();
        }
        uint32_t count = std::max(3u, caps.minImageCount);
        if (caps.maxImageCount) {
            count = std::min(count, caps.maxImageCount);
        }
        auto mode = vk::PresentModeKHR::eFifo;
        if (window.uncapped()) {
            auto modes = gpu.getSurfacePresentModesKHR(surface);
            if (std::find(modes.begin(), modes.end(), vk::PresentModeKHR::eImmediate) != modes.end()) {
                mode = vk::PresentModeKHR::eImmediate;
            } else if (std::find(modes.begin(), modes.end(), vk::PresentModeKHR::eMailbox) != modes.end()) {
                mode = vk::PresentModeKHR::eMailbox;
            }
        }
        auto flags = static_cast<uint32_t>(caps.supportedCompositeAlpha);
        auto alpha = static_cast<vk::CompositeAlphaFlagBitsKHR>(flags & (0u - flags));
        vk::SwapchainCreateInfoKHR info({}, surface, count, format.format, format.colorSpace, extent, 1,
                                        vk::ImageUsageFlagBits::eColorAttachment, vk::SharingMode::eExclusive, {},
                                        caps.currentTransform, alpha, mode, false, chain.get());
        auto replacement = device.createSwapchainKHRUnique(info);
        images.clear();
        history.release();
        // Compositor hints depend on viewport coordinates as well as damage.
        windowPlan.invalidate();
        chain = std::move(replacement);
        for (auto image : device.getSwapchainImagesKHR(*chain)) {
            Image out;
            out.view = device.createImageViewUnique(
                {{}, image, vk::ImageViewType::e2D, format.format, {}, {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1}});
            out.fb = device.createFramebufferUnique({{}, *pass, *out.view, extent.width, extent.height, 1});
            out.rendered = device.createSemaphoreUnique({});
            images.push_back(std::move(out));
        }
        rebuild = false;
    }

public:
    Swapchain(Surface &w, vk::PhysicalDevice physical, vk::Device d, vk::Queue q, vk::SurfaceKHR s,
              vk::CommandPool pool, bool incremental, WindowTileMode mode, unsigned scale)
        : window(w), gpu(physical), device(d), queue(q), surface(s), history(mode, scale), tileMode(mode),
          incremental(incremental), pool(pool) {
        auto formats = gpu.getSurfaceFormatsKHR(surface);
        auto selected = std::find_if(formats.begin(), formats.end(), [](auto f) {
            return (f.format == vk::Format::eB8G8R8A8Unorm || f.format == vk::Format::eR8G8B8A8Unorm) &&
                   f.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear;
        });
        if (selected == formats.end()) {
            throw std::runtime_error("No Vulkan UNORM window format (use --present sdl)");
        }
        format = *selected;
        initPipeline(scale);
        for (auto &f : frames) {
            f.acquired = device.createSemaphoreUnique({});
            f.done = device.createFenceUnique({});
            f.set = device.allocateDescriptorSets({*descriptors, *setLayout}).front();
        }
    }
    void wait(unsigned slot) {
        auto &f = frames[slot];
        if (!f.pending) {
            return;
        }
        if (device.waitForFences(*f.done, true, UINT64_MAX) != vk::Result::eSuccess) {
            throw std::runtime_error("Vulkan present fence failed");
        }
        if (f.tilePixels) {
            WindowHistory::Batch batch;
            std::memcpy(&batch, f.counter + f.counterOffset, sizeof(batch));
            auto valid = [](uint32_t count, uint32_t runs, uint32_t limit) {
                return runs <= limit && runs <= count && count <= 8 * runs;
            };
            uint32_t drawn = batch.actorStats & 1023u, reads = (batch.actorStats >> 10) & 1023u;
            uint32_t coveredGroups = batch.actorStats >> 20;
            uint32_t touched = batch.backgroundStats & 65535u, splitTiles = batch.backgroundStats >> 16;
            if (splitTiles > touched || (splitTiles && tileMode != WindowTileMode::Split) ||
                !valid(touched + splitTiles, batch.draw.instanceCount, history.maxRuns) ||
                batch.actors.instanceCount > WindowHistory::maxActorRuns || batch.actors.instanceCount > drawn ||
                drawn > 32 * batch.actors.instanceCount || coveredGroups > std::min(WindowWork::capacity, drawn) ||
                coveredGroups > 4 * batch.actors.instanceCount || touched + drawn > 768 || reads + drawn > 768 ||
                batch.shaded > uint64_t(touched) * f.tilePixels) {
                throw std::runtime_error("Invalid Vulkan window tile count");
            }
            skipped += uint64_t(768) * f.tilePixels - batch.shaded;
            tiles += touched;
            splits += splitTiles;
            runs += batch.draw.instanceCount;
            actorOnly += coveredGroups;
            snapshotReads += reads * 64 * history.pixelBytes;
            actorTiles += drawn;
            actorRuns += batch.actors.instanceCount;
            f.tilePixels = 0;
        }
        f.pending = false;
    }
    void invalidateWork(unsigned slot) {
        frames[slot].workVersion = 0;
    }
    void attach(unsigned slot, vk::ImageView color, const vk::DescriptorBufferInfo &camera, vk::DeviceSize tileOffset,
                vk::DeviceSize counterOffset, std::byte *mapped, bool timestamps) {
        auto &frame = frames[slot];
        frame.upload = camera.buffer;
        frame.workOffset = camera.offset + camera.range - sizeof(WindowWork);
        frame.work = mapped + frame.workOffset;
        frame.counter = timestamps ? mapped : nullptr;
        frame.counterOffset = counterOffset;
        frame.tiles = tileOffset;
        frame.tileData = mapped + tileOffset;
        auto set = frame.set;
        vk::DescriptorImageInfo actors(*nearest, color, vk::ImageLayout::eGeneral);
        vk::DescriptorBufferInfo scanout(camera.buffer, 0, 256 * 384 * sizeof(uint32_t));
        using Type = vk::DescriptorType;
        vk::WriteDescriptorSet writes[] = {{set, 1, 0, 1, Type::eStorageBuffer, nullptr, &scanout},
                                           {set, 2, 0, 1, Type::eCombinedImageSampler, &actors},
                                           {set, 3, 0, 1, Type::eUniformBuffer, nullptr, &camera}};
        device.updateDescriptorSets(writes, {});
    }
    void setOverlay(unsigned slot, const TerrainDamage &coverage, bool wiping, bool blending) {
        auto &frame = frames[slot];
        frame.coverage = coverage;
        frame.overlayFlags = unsigned(wiping) | (unsigned(blending) << 1);
        frame.prepareTiles = true;
    }
    void setLCD(unsigned slot, vk::ImageView lcd) {
        vk::DescriptorImageInfo sampled(*nearest, lcd, vk::ImageLayout::eGeneral);
        vk::WriteDescriptorSet write(frames[slot].set, 0, 0, 1, vk::DescriptorType::eCombinedImageSampler, &sampled);
        device.updateDescriptorSets(write, {});
        // A descriptor update invalidates all recordings that reference it.
        for (auto &image : images) {
            for (auto &rec : image.recordings[slot]) {
                rec.key = ~0u;
            }
        }
    }
    bool compared() const {
        return tiled;
    }
    std::size_t terrainWarmupLimit() const {
        if (!extent.width || !extent.height || rebuild) {
            return 0;
        }
        return compareWindowTiles(firstLCD(extent.width, extent.height, 1), tileMode) ? images.size() : 0;
    }
    void windowStats(TerrainStats &stats) const {
        stats.presentRegions = presentRegions;
        stats.presentRegionPixels = presentRegionPixels;
        stats.fineWindows = fineWindows;
        stats.halfWindows = halfWindows;
        stats.windowGroups = groups;
        stats.actorOnlyGroups = actorOnly;
        stats.windowWorkBytes = workBytes;
        stats.windowSnapshotBytes = history.snapshotBytes();
        stats.windowSnapshotReadBytes = snapshotReads;
        stats.reusedWindowPlans = reusedPlans;
        stats.skippedWindowPixels = skipped;
        stats.backgroundTiles = tiles;
        stats.backgroundSplits = splits;
        stats.backgroundRuns = runs;
        stats.drawnOverlayTiles = actorTiles;
        stats.overlayRuns = actorRuns;
        stats.overlayUploadBytes = overlayUploadBytes;
        stats.overlayUploadRuns = overlayUploadRuns;
    }
    bool partial() const {
        return partialFrame;
    }
    uint64_t drawnPixels() const {
        return pixels;
    }
    // An optional render command runs before the window pass. Return
    // false before submission if the surface cannot accept an image.
    bool draw(unsigned slot, Scanout source, bool dual, bool bottom, vk::CommandBuffer render = {},
              const TerrainDamage &damage = TerrainDamage::full(), vk::QueryPool queries = {}, uint32_t endQuery = 0) {
        bool terrain = source == Scanout::Terrain || source == Scanout::Layers;
        // Acquired images need not follow presentation order. Each must
        // catch up with all changes since its own previous presentation,
        // including an update skipped while the surface was unavailable.
        for (auto &image : images) {
            image.damage.include(damage);
            if (!terrain) {
                image.terrainReady = image.cached = false;
            }
        }
        auto requested = window.drawable();
        if (!requested.width || !requested.height) {
            return false;
        }
        if (rebuild || extent.width != requested.width || extent.height != requested.height) {
            resize(requested);
        }
        if (!extent.width || !extent.height) {
            return false;
        }
        auto &f = frames[slot];
        wait(slot);
        uint32_t index = 0;
        auto status = device.acquireNextImageKHR(*chain, UINT64_MAX, *f.acquired, {}, &index);
        if (status == vk::Result::eErrorOutOfDateKHR) {
            rebuild = true;
            return false;
        }
        if (status != vk::Result::eSuccess && status != vk::Result::eSuboptimalKHR) {
            throw std::runtime_error("Vulkan image acquisition failed");
        }
        auto &image = images[index];
        bool software = source == Scanout::Software;
        int count = dual ? 2 : 1;
        auto r = firstLCD(extent.width, extent.height, count);
        vk::Rect2D area({0, 0}, extent);
        unsigned variant = 0, draws = 1;
        partialFrame = false;
        pixels = uint64_t(extent.width) * extent.height;
        std::array<vk::Rect2D, 2> clips{};
        auto rect = [](LCDRect b) { return vk::Rect2D({b.x, b.y}, {unsigned(b.w), unsigned(b.h)}); };
        // Prepare on the first presentation, before timed gameplay.
        // Captures, fractional tile edges and the dual LCD path use
        // the ordinary presentation shader.
        bool eligible = terrain && render && compareWindowTiles(r, tileMode);
        if (eligible) {
            history.prepare(device, gpu, *descriptors, *setLayout, images.size());
        }
        tiled = eligible && image.terrainReady;
        auto grouping = tiled ? windowGrouping(r, tileMode) : WindowGrouping::Joined;
        halfWindows += grouping == WindowGrouping::Halves;
        fineWindows += grouping == WindowGrouping::Exact;
        bool newPlan = false;
        if (tiled) {
            // The GPU selects the quads. Keep the recorded command
            // independent of the current image's damage and defer the
            // optional compositor hints until after submission.
            area = clips[0] = rect(r);
            pixels = uint64_t(r.w) * r.h;
            if (image.cached) {
                newPlan = windowPlan.prepare(image.damage);
                reusedPlans += !newPlan;
                const auto &work = *windowPlan.work;
                workBytes += windowPlan.upload(f.work, f.workVersion);
                groups += work.count;
                if (!incremental && work.count) {
                    partialFrame = work.repeated != ~0u;
                }
            } else {
                groups += WindowWork::capacity;
            }
            variant = image.cached ? 4 : 5;
            if (f.counter) {
                f.tilePixels = (r.w / 32) * (r.h / 24);
            }
        } else if (image.terrainReady && r.w) {
            WindowDamage plan(image.damage, r);
            area = rect(plan.area);
            draws = plan.count;
            pixels = 0;
            for (unsigned i = 0; i < draws; ++i) {
                clips[i] = rect(plan.clips[i]);
                pixels += uint64_t(clips[i].extent.width) * clips[i].extent.height;
            }
            partialFrame = pixels < uint64_t(r.w) * r.h;
            variant = draws == 2 ? 2 : partialFrame ? 1 : 3;
        } else {
            clips[0] = rect({r.x, r.y, r.w, r.h * count});
        }
        if (!tiled && source == Scanout::Layers && f.prepareTiles) {
            // Only the direct path needs a host-generated list. The
            // same list can repaint this slot until its actors change.
            TileDraw tiles;
            tiles.draw.instanceCount = ActorCoverage::listRuns(f.coverage.tiles, tiles.ids);
            tiles.draw.firstVertex = f.overlayFlags * 4u;
            auto bytes = sizeof(tiles.draw) + tiles.draw.instanceCount * sizeof(uint32_t);
            std::memcpy(f.tileData, &tiles, bytes);
            overlayUploadBytes += bytes;
            overlayUploadRuns += tiles.draw.instanceCount;
            f.prepareTiles = false;
        }
        auto &rec = image.recordings[slot][variant];
        // Standalone repaints can reuse the same slot without a scene
        // submission. Only a paired scene resets the timestamp queries.
        unsigned key = (queries ? 16u : 0u) | (unsigned(source) << 2) | (dual << 1) | bottom;
        if (!rec.cmd) {
            rec.cmd =
                std::move(device.allocateCommandBuffersUnique({pool, vk::CommandBufferLevel::ePrimary, 1}).front());
        }
        auto cmd = *rec.cmd;
        if (rec.key != key || (!tiled && rec.clips != clips)) {
            cmd.begin(vk::CommandBufferBeginInfo{});
            if (!software) {
                vk::MemoryBarrier readable(vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead);
                vk::PipelineStageFlags consumers = vk::PipelineStageFlagBits::eFragmentShader;
                if (tiled) {
                    consumers |= vk::PipelineStageFlagBits::eComputeShader;
                }
                cmd.pipelineBarrier(vk::PipelineStageFlagBits::eComputeShader, consumers, {}, readable, {}, {});
            }
            if (tiled) {
                history.select(cmd, f.set, index, !image.cached, source == Scanout::Layers, f.upload, f.workOffset,
                               f.counterOffset, f.counter ? unsigned(r.w / 32) : 0u, grouping);
            }
            vk::ClearValue black(vk::ClearColorValue(std::array{0.f, 0.f, 0.f, 1.f}));
            cmd.beginRenderPass({draws == 2 || tiled ? *split
                                 : variant           ? *retain
                                                     : *pass,
                                 *image.fb, area, black},
                                vk::SubpassContents::eInline);
            cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, software ? *softwarePipeline
                                                               : tiled  ? *changed
                                                                        : *pipeline);
            cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *layout, 0, f.set, {});
            if (r.w) {
                int h = r.h * count;
                cmd.setViewport(0, vk::Viewport(float(r.x), float(r.y), float(r.w), float(h), 0, 1));
                // The triangle and the tile quads can interpolate a texel
                // boundary from opposite sides. Break exact ties the same
                // way, with a shift smaller than the nearest non-tie.
                float bias = terrain && !(r.w % 32) && r.w <= 8192 ? 1.f / 1048576 : 0.f;
                Layout params{dual || terrain ? 1.f : .5f, !dual && bottom ? .5f : 0.f, bias, unsigned(r.w / 32)};
                cmd.pushConstants(*layout, vk::ShaderStageFlagBits::eVertex, 0, sizeof(params), &params);
                if (tiled) {
                    cmd.setScissor(0, area);
                    history.draw(cmd, index);
                } else {
                    for (unsigned i = 0; i < draws; ++i) {
                        cmd.setScissor(0, clips[i]);
                        cmd.draw(3, 1, 0, 0);
                    }
                }
                if (source == Scanout::Layers) {
                    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, *tilePipeline);
                    if (tiled) {
                        history.draw(cmd, index, true);
                    } else {
                        cmd.bindVertexBuffers(0, f.upload, f.tiles + sizeof(vk::DrawIndirectCommand));
                        for (unsigned i = 0; i < draws; ++i) {
                            cmd.setScissor(0, clips[i]);
                            cmd.drawIndirect(f.upload, f.tiles, 1, sizeof(vk::DrawIndirectCommand));
                        }
                    }
                }
            }
            cmd.endRenderPass();
            if (queries) {
                cmd.writeTimestamp(vk::PipelineStageFlagBits::eBottomOfPipe, queries, endQuery);
            }
            cmd.end();
            rec.key = key;
            rec.clips = clips;
        }
        vk::PipelineStageFlags stage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
        device.resetFences(*f.done);
        // Keep the acquire wait on the window pass only. A single
        // fence covers both batches and protects this slot's uploads.
        vk::SubmitInfo windowPass(*f.acquired, stage, cmd, *image.rendered);
        if (render) {
            vk::SubmitInfo batches[] = {vk::SubmitInfo({}, {}, render), windowPass};
            queue.submit(batches, *f.done);
        } else {
            queue.submit(windowPass, *f.done);
        }
        f.pending = true;
        vk::PresentInfoKHR present(*image.rendered, *chain, index);
        vk::Result result;
        if (incremental && variant) {
            vk::RectLayerKHR fallback[2];
            auto *rectangles = fallback;
            unsigned n = 0;
            uint64_t hinted = 0;
            if (tiled && image.cached) {
                if (newPlan) {
                    regionCount = 0;
                    regionPixels = 0;
                    WindowRegions::visit(image.damage, r, [&](LCDRect b) {
                        cachedRegions[regionCount++] = vk::RectLayerKHR({b.x, b.y}, {unsigned(b.w), unsigned(b.h)}, 0);
                        regionPixels += uint64_t(b.w) * b.h;
                    });
                }
                rectangles = cachedRegions.data();
                n = regionCount;
                hinted = regionPixels;
                partialFrame = n && hinted < pixels;
            }
            // On reset or empty damage, use the viewport. A zero
            // rectangle count would include the entire swapchain image.
            if (!n) {
                rectangles = fallback;
                for (unsigned i = 0; i < draws; ++i) {
                    rectangles[n++] = vk::RectLayerKHR(clips[i].offset, clips[i].extent, 0);
                }
                hinted = pixels;
            }
            if (render) {
                presentRegions += n;
                presentRegionPixels += hinted;
            }
            vk::PresentRegionKHR region(n, rectangles);
            vk::PresentRegionsKHR regions(region);
            present.pNext = &regions;
            result = queue.presentKHR(&present);
        } else {
            result = queue.presentKHR(&present);
        }
        image.damage = {};
        image.terrainReady = terrain;
        image.cached = tiled;
        if (result == vk::Result::eErrorOutOfDateKHR || result == vk::Result::eSuboptimalKHR) {
            rebuild = true;
        } else if (result != vk::Result::eSuccess) {
            throw std::runtime_error("Vulkan presentation failed");
        }
        return true;
    }
};
} // namespace g3
