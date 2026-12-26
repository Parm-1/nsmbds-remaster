#pragma once
#include <QImage>
#include <QVulkanFunctions>
#include <QtMath>
#include <cstring>
#include <rhi/qrhi_platform.h>
#include <vector>

namespace sd {

// QRhi's temporary texture uploads can allocate and unmap several MiB
// every frame. Record copies on the same graphics queue as the layer draw.
// Each frame slot gets its own host-coherent mapping. QRhi waits for that
// slot's previous submission before recording new commands into it.
class VulkanUpload {
  struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void *mapping = nullptr;
    VkDeviceSize capacity = 0;
  };
  QRhi *rhi;
  VkDevice device;
  QVulkanDeviceFunctions *vk;
  VkPhysicalDeviceMemoryProperties memory{};
  std::vector<Buffer> frames;

  void release(Buffer &b) {
    if (b.mapping)
      vk->vkUnmapMemory(device, b.memory);
    if (b.buffer)
      vk->vkDestroyBuffer(device, b.buffer, nullptr);
    if (b.memory)
      vk->vkFreeMemory(device, b.memory, nullptr);
    b = {};
  }

  bool reserve(Buffer &b, VkDeviceSize bytes) {
    if (b.capacity >= bytes)
      return true;
    release(b);
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = qNextPowerOfTwo(quint64(bytes - 1));
    info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vk->vkCreateBuffer(device, &info, nullptr, &b.buffer) != VK_SUCCESS)
      return false;
    VkMemoryRequirements req;
    vk->vkGetBufferMemoryRequirements(device, b.buffer, &req);
    constexpr auto host = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    for (uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
      if (!(req.memoryTypeBits & (1u << i)) ||
          (memory.memoryTypes[i].propertyFlags & host) != host)
        continue;
      VkMemoryAllocateInfo alloc{};
      alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
      alloc.allocationSize = req.size;
      alloc.memoryTypeIndex = i;
      if (vk->vkAllocateMemory(device, &alloc, nullptr, &b.memory) !=
          VK_SUCCESS)
        continue;
      if (vk->vkBindBufferMemory(device, b.buffer, b.memory, 0) != VK_SUCCESS ||
          vk->vkMapMemory(device, b.memory, 0, VK_WHOLE_SIZE, 0, &b.mapping) !=
              VK_SUCCESS)
        break;
      b.capacity = info.size;
      return true;
    }
    release(b);
    return false;
  }

public:
  struct Copy {
    QRhiTexture *texture;
    const QImage *image;
  };
  explicit VulkanUpload(QRhi *rhi) : rhi(rhi) {
    auto *handles =
        static_cast<const QRhiVulkanNativeHandles *>(rhi->nativeHandles());
    device = handles->dev;
    vk = handles->inst->deviceFunctions(device);
    handles->inst->functions()->vkGetPhysicalDeviceMemoryProperties(
        handles->physDev, &memory);
    frames.resize(rhi->resourceLimit(QRhi::FramesInFlight));
  }
  VulkanUpload(const VulkanUpload &) = delete;
  ~VulkanUpload() {
    // Only on widget teardown or device change, never during playback.
    vk->vkDeviceWaitIdle(device);
    for (auto &b : frames)
      release(b);
  }

  bool record(QRhiCommandBuffer *cb, const std::vector<Copy> &copies) {
    if (copies.empty())
      return true;
    const auto slot = unsigned(rhi->currentFrameSlot());
    if (slot >= frames.size())
      return false;
    auto &b = frames[slot];
    VkDeviceSize bytes = 0;
    for (auto &copy : copies) {
      const auto texture = copy.texture->nativeTexture();
      if (!texture.object ||
          (texture.layout != VK_IMAGE_LAYOUT_UNDEFINED &&
           texture.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL))
        return false;
      bytes += copy.image->sizeInBytes();
    }
    if (!reserve(b, bytes))
      return false;
    auto *dst = static_cast<char *>(b.mapping);
    for (auto &copy : copies) {
      std::memcpy(dst, copy.image->constBits(), copy.image->sizeInBytes());
      dst += copy.image->sizeInBytes();
    }
    cb->beginExternal();
    auto *native = static_cast<const QRhiVulkanCommandBufferNativeHandles *>(
        cb->nativeHandles());
    auto cmd = native->commandBuffer;
    VkDeviceSize offset = 0;
    for (auto &copy : copies) {
      auto src = copy.texture->nativeTexture();
      VkImageMemoryBarrier barrier{};
      barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
      barrier.oldLayout = VkImageLayout(src.layout);
      barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
      barrier.srcAccessMask = src.layout == VK_IMAGE_LAYOUT_UNDEFINED
                                  ? 0
                                  : VK_ACCESS_SHADER_READ_BIT;
      barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex =
          VK_QUEUE_FAMILY_IGNORED;
      barrier.image = reinterpret_cast<VkImage>(src.object);
      barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vk->vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                               VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                               nullptr, 1, &barrier);
      VkBufferImageCopy region{};
      region.bufferOffset = offset;
      region.bufferRowLength = copy.image->bytesPerLine() / 4;
      region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      region.imageExtent = {unsigned(copy.image->width()),
                            unsigned(copy.image->height()), 1};
      vk->vkCmdCopyBufferToImage(cmd, b.buffer, barrier.image,
                                 barrier.newLayout, 1, &region);
      offset += copy.image->sizeInBytes();
      barrier.oldLayout = barrier.newLayout;
      barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
      barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
      vk->vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                               VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0,
                               nullptr, 0, nullptr, 1, &barrier);
      copy.texture->setNativeLayout(barrier.newLayout);
    }
    cb->endExternal();
    return true;
  }
};
} // namespace sd
