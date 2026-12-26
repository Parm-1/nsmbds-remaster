#pragma once
#include "g3/surface.hpp"
#include "g3/layout.hpp"
#include <vulkan/vulkan.hpp>
#include <array>
#include <algorithm>
#include <stdexcept>
#include "presentVertex.h"
#include "presentFragment.h"

namespace g3 {
// One graphics/present queue. The acquire semaphore follows the producer
// slot, while the present semaphore follows the swapchain image.
template <unsigned Slots> class Swapchain {
    struct Frame {
        vk::UniqueCommandBuffer cmd;
        vk::UniqueSemaphore acquired;
        vk::UniqueFence done;
        vk::DescriptorSet set;
        vk::Buffer source;
        bool pending = false;
    };
    struct Image {
        vk::UniqueImageView view;
        vk::UniqueFramebuffer fb;
        vk::UniqueSemaphore rendered;
    };
    struct Layout {
        float x, y, texelsPerPixel;
        uint32_t width, first, software;
    };
    Surface &window;
    vk::PhysicalDevice gpu;
    vk::Device device;
    vk::Queue queue;
    vk::SurfaceKHR surface;
    vk::UniqueDescriptorSetLayout setLayout;
    vk::UniqueDescriptorPool descriptors;
    vk::UniquePipelineLayout layout;
    vk::UniqueRenderPass pass;
    vk::UniquePipeline pipeline;
    vk::UniqueSwapchainKHR chain;
    std::vector<Image> images;
    std::array<Frame, Slots> frames;
    vk::Extent2D extent;
    vk::SurfaceFormatKHR format;
    bool rebuild = true;

    void initPipeline() {
        using Stage = vk::ShaderStageFlagBits;
        using Type = vk::DescriptorType;
        vk::DescriptorSetLayoutBinding binding(0, Type::eStorageBuffer, 1, Stage::eFragment);
        setLayout = device.createDescriptorSetLayoutUnique({{}, binding});
        vk::DescriptorPoolSize size(Type::eStorageBuffer, Slots);
        descriptors = device.createDescriptorPoolUnique({{}, Slots, size});
        vk::PushConstantRange range(Stage::eFragment, 0, sizeof(Layout));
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
                                       vk::AccessFlagBits::eColorAttachmentWrite);
        pass = device.createRenderPassUnique({{}, target, subpass, acquired});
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
                                        caps.currentTransform, alpha, mode, true, chain.get());
        auto replacement = device.createSwapchainKHRUnique(info);
        images.clear();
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
              vk::CommandPool pool)
        : window(w), gpu(physical), device(d), queue(q), surface(s) {
        auto formats = gpu.getSurfaceFormatsKHR(surface);
        auto selected = std::find_if(formats.begin(), formats.end(), [](auto f) {
            return (f.format == vk::Format::eB8G8R8A8Unorm || f.format == vk::Format::eR8G8B8A8Unorm) &&
                   f.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear;
        });
        if (selected == formats.end()) {
            throw std::runtime_error("No Vulkan UNORM window format (use --present sdl)");
        }
        format = *selected;
        initPipeline();
        for (auto &f : frames) {
            f.acquired = device.createSemaphoreUnique({});
            f.done = device.createFenceUnique({});
            f.cmd = std::move(device.allocateCommandBuffersUnique({pool, vk::CommandBufferLevel::ePrimary, 1}).front());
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
        f.pending = false;
    }
    void draw(unsigned slot, vk::Buffer source, unsigned width, bool software, bool dual, bool bottom) {
        auto requested = window.drawable();
        if (!requested.width || !requested.height) {
            return;
        }
        if (rebuild || extent.width != requested.width || extent.height != requested.height) {
            resize(requested);
        }
        if (!extent.width || !extent.height) {
            return;
        }
        auto &f = frames[slot];
        wait(slot);
        uint32_t index = 0;
        auto status = device.acquireNextImageKHR(*chain, UINT64_MAX, *f.acquired, {}, &index);
        if (status == vk::Result::eErrorOutOfDateKHR) {
            rebuild = true;
            return;
        }
        if (status != vk::Result::eSuccess && status != vk::Result::eSuboptimalKHR) {
            throw std::runtime_error("Vulkan image acquisition failed");
        }
        auto &image = images[index];
        unsigned plane = width * (width * 3 / 4);
        if (f.source != source) {
            vk::DescriptorBufferInfo input(source, 0, plane * 8);
            vk::WriteDescriptorSet update(f.set, 0, 0, 1, vk::DescriptorType::eStorageBuffer, nullptr, &input);
            device.updateDescriptorSets(update, {});
            f.source = source;
        }
        auto cmd = *f.cmd;
        cmd.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
        if (!software) {
            vk::MemoryBarrier readable(vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead);
            cmd.pipelineBarrier(vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eFragmentShader,
                                {}, readable, {}, {});
        }
        vk::ClearValue black(vk::ClearColorValue(std::array{0.f, 0.f, 0.f, 1.f}));
        cmd.beginRenderPass({*pass, *image.fb, {{0, 0}, extent}, black}, vk::SubpassContents::eInline);
        cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, *pipeline);
        cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *layout, 0, f.set, {});
        int count = dual ? 2 : 1;
        auto r = firstLCD(extent.width, extent.height, count);
        for (int i = 0; r.w && i < count; ++i) {
            cmd.setViewport(0, vk::Viewport(float(r.x), float(r.y), float(r.w), float(r.h), 0, 1));
            cmd.setScissor(0, vk::Rect2D({r.x, r.y}, {unsigned(r.w), unsigned(r.h)}));
            Layout params{float(r.x), float(r.y), float(width) / r.w, width, (i || (!dual && bottom)) ? plane : 0u,
                          software};
            cmd.pushConstants(*layout, vk::ShaderStageFlagBits::eFragment, 0, sizeof(params), &params);
            cmd.draw(3, 1, 0, 0);
            r.y += r.h;
        }
        cmd.endRenderPass();
        cmd.end();
        vk::PipelineStageFlags stage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
        device.resetFences(*f.done);
        vk::SubmitInfo submit(*f.acquired, stage, cmd, *image.rendered);
        queue.submit(submit, *f.done);
        f.pending = true;
        vk::PresentInfoKHR present(*image.rendered, *chain, index);
        auto result = queue.presentKHR(&present);
        if (result == vk::Result::eErrorOutOfDateKHR || result == vk::Result::eSuboptimalKHR) {
            rebuild = true;
        } else if (result != vk::Result::eSuccess) {
            throw std::runtime_error("Vulkan presentation failed");
        }
    }
};
} // namespace g3
