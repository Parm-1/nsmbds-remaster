#pragma once
#include "changes.h"
#include "splitChanges.h"
#include "window_damage.hpp"
#include <vulkan/vulkan.hpp>
#include <cstdint>
#include <cstddef>
#include <span>
#include <stdexcept>

namespace g3 {
// Two indirect draws, their tile runs, the last overlay mask and a 256x192
// RGBA8 image per swapchain entry. A dynamic offset selects the image
// independently of the producer slot. Vulkan 1.1 permits 256-byte alignment.
class WindowHistory {
public:
    struct Batch {
        vk::DrawIndirectCommand draw{4, 0, 0, 0};
        vk::DrawIndirectCommand actors{4, 0, 0, 0};
        // Each stats word counts tiles in the low half. The high half
        // counts split tiles for scenery and actor-only groups for overlays.
        uint32_t backgroundStats = 0, shaded = 0, actorStats = 0;
    };
    static_assert(offsetof(Batch, actors) == 16 && offsetof(Batch, backgroundStats) == 32 && sizeof(Batch) == 44);
    // The shader's fixed array length also determines the offset of
    // the actor list. Select both once for the lifetime of the window.
    static constexpr uint32_t tiles = WindowWork::capacity * 8;
    const uint32_t maxRuns;
    explicit WindowHistory(WindowTileMode mode) : maxRuns(mode == WindowTileMode::Split ? 2 * tiles : tiles) {}
    static constexpr uint32_t maxActorRuns = WindowWork::capacity * 4;

private:
    static_assert(offsetof(WindowWork, repeated) == sizeof(vk::DispatchIndirectCommand));
    const uint32_t bytes =
        sizeof(Batch) + (maxRuns + maxActorRuns + WindowWork::capacity + 256 * 192) * sizeof(uint32_t);
    const uint32_t stride = (bytes + 255) & ~255u;
    vk::UniqueDescriptorSetLayout historyLayout;
    vk::UniquePipelineLayout layout;
    vk::UniquePipeline pipeline;
    vk::DescriptorSet set;
    vk::UniqueDeviceMemory memory;
    vk::UniqueBuffer buffer;

public:
    void release() {
        buffer.reset();
        memory.reset();
    }

    // Only native gameplay windows need this pipeline or storage. Old
    // recordings are discarded at resize before the buffer is replaced.
    void prepare(vk::Device device, vk::PhysicalDevice gpu, vk::DescriptorPool pool,
                 vk::DescriptorSetLayout frameLayout, unsigned count) {
        if (buffer) {
            return;
        }
        constexpr auto type = vk::DescriptorType::eStorageBufferDynamic;
        constexpr auto stage = vk::ShaderStageFlagBits::eCompute;
        if (!pipeline) {
            vk::DescriptorSetLayoutBinding state(0, type, 1, stage);
            historyLayout = device.createDescriptorSetLayoutUnique({{}, state});
            set = device.allocateDescriptorSets({pool, *historyLayout}).front();
            vk::DescriptorSetLayout sets[] = {frameLayout, *historyLayout};
            vk::PushConstantRange mode(stage, 0, 16);
            layout = device.createPipelineLayoutUnique({{}, sets, mode});
            auto code = maxRuns == tiles ? std::span<const uint32_t>(changes) : std::span<const uint32_t>(splitChanges);
            auto module = device.createShaderModuleUnique({{}, code.size_bytes(), code.data()});
            pipeline = device.createComputePipelineUnique({}, {{}, {{}, stage, *module, "main"}, *layout}).value;
        }
        using Flags = vk::BufferUsageFlagBits;
        auto usage = Flags::eStorageBuffer | Flags::eIndirectBuffer | Flags::eVertexBuffer | Flags::eTransferDst |
                     Flags::eTransferSrc;
        auto storage = device.createBufferUnique({{}, vk::DeviceSize(count) * stride, usage});
        auto req = device.getBufferMemoryRequirements(*storage);
        auto properties = gpu.getMemoryProperties();
        for (unsigned i = 0; i < properties.memoryTypeCount; ++i) {
            if ((req.memoryTypeBits & (1u << i)) &&
                (properties.memoryTypes[i].propertyFlags & vk::MemoryPropertyFlagBits::eDeviceLocal)) {
                memory = device.allocateMemoryUnique({req.size, i});
                device.bindBufferMemory(*storage, *memory, 0);
                buffer = std::move(storage);
                vk::DescriptorBufferInfo view(*buffer, 0, bytes);
                device.updateDescriptorSets(vk::WriteDescriptorSet(set, 0, 0, 1, type, nullptr, &view), {});
                return;
            }
        }
        throw std::runtime_error("No device-local memory for presentation history");
    }

    void select(vk::CommandBuffer cmd, vk::DescriptorSet frame, unsigned index, bool reset, bool layered,
                vk::Buffer upload, vk::DeviceSize workOffset, vk::DeviceSize at, unsigned pitch,
                WindowGrouping grouping) {
        using Stage = vk::PipelineStageFlagBits;
        using Access = vk::AccessFlagBits;
        using Point = vk::PipelineBindPoint;
        auto draw = Stage::eDrawIndirect | Stage::eVertexInput;
        auto compute = Stage::eComputeShader;
        auto transfer = Stage::eTransfer;
        uint32_t offset = index * stride;
        // The preceding use of this history entry may still be queued.
        // Its compute writes must reach the comparison, and its draw
        // must finish reading the indirect command before we reset it.
        vk::BufferMemoryBarrier reuse(Access::eShaderWrite | Access::eTransferWrite,
                                      Access::eTransferWrite | Access::eShaderRead | Access::eShaderWrite,
                                      VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, *buffer, offset, bytes);
        cmd.pipelineBarrier(draw | compute | transfer, compute | transfer, {}, {}, reuse, {});
        Batch init;
        cmd.updateBuffer(*buffer, offset, sizeof(init), &init);
        vk::MemoryBarrier ready(Access::eTransferWrite, Access::eShaderRead | Access::eShaderWrite);
        cmd.pipelineBarrier(transfer, compute, {}, ready, {}, {});
        cmd.bindPipeline(Point::eCompute, *pipeline);
        vk::DescriptorSet sets[] = {frame, set};
        cmd.bindDescriptorSets(Point::eCompute, *layout, 0, sets, offset);
        uint32_t mode[] = {reset, layered, pitch, uint32_t(grouping)};
        cmd.pushConstants(*layout, vk::ShaderStageFlagBits::eCompute, 0, sizeof(mode), mode);
        if (reset) {
            cmd.dispatch(WindowWork::capacity, 1, 1);
        } else {
            // A zero count leaves both draw counts at their initialized zero.
            cmd.dispatchIndirect(upload, workOffset);
        }
        vk::MemoryBarrier indirect(Access::eShaderWrite | Access::eTransferWrite,
                                   Access::eIndirectCommandRead | Access::eVertexAttributeRead);
        if (pitch) {
            draw |= transfer;
            indirect.dstAccessMask |= Access::eTransferRead;
        }
        cmd.pipelineBarrier(transfer | compute, draw, {}, indirect, {}, {});
        if (pitch) {
            cmd.copyBuffer(*buffer, upload, vk::BufferCopy(offset, at, sizeof(Batch)));
            // The counters rotate with the producer slot, independently
            // of the history image. Publish them for the host after the
            // slot fence and order the next copy to the same 44 bytes.
            vk::BufferMemoryBarrier counters(Access::eTransferWrite, Access::eHostRead | Access::eTransferWrite,
                                              VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, upload, at,
                                              sizeof(Batch));
            cmd.pipelineBarrier(transfer, Stage::eHost | transfer, {}, {}, counters, {});
        }
    }

    void draw(vk::CommandBuffer cmd, unsigned index, bool actors = false) {
        vk::DeviceSize offset = index * stride;
        cmd.bindVertexBuffers(0, *buffer, offset + sizeof(Batch) + (actors ? maxRuns * sizeof(uint32_t) : 0));
        cmd.drawIndirect(*buffer, offset + (actors ? offsetof(Batch, actors) : 0), 1, sizeof(vk::DrawIndirectCommand));
    }
};
} // namespace g3
