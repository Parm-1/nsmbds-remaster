#include "vulkan_view.h"
#include "vulkan_upload.h"

#include <QDebug>
#include <QFile>
#include <QTimer>
#include <QtEndian>
#include <QtMath>
#include <rhi/qrhi.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>

namespace sd {
namespace {

struct Vertex {
  float x, y;
  float u, v;
  float uLimit, vLimit;
  float pixelLayout;
};

constexpr auto noTexture = std::numeric_limits<std::size_t>::max();

struct Draw {
  const ViewLayer *layer;
  QRectF visible;
  std::size_t textureIndex = noTexture;
  QRhiShaderResourceBindings *bindings = nullptr;
};

struct TextureSlot {
  std::unique_ptr<QRhiTexture> texture;
  std::array<std::unique_ptr<QRhiShaderResourceBindings>, 2> bindings;
  qint64 cacheKey = 0;
  bool claimed = false;

  bool fits(const QSize &required) const {
    return texture && required.width() <= texture->pixelSize().width() &&
           required.height() <= texture->pixelSize().height();
  }
};

QShader loadShader(const char *path) {
  QFile file(QString::fromLatin1(path));
  return file.open(QIODevice::ReadOnly)
             ? QShader::fromSerialized(file.readAll())
             : QShader{};
}

std::unique_ptr<QRhiShaderResourceBindings>
makeBindings(QRhi *rhi, QRhiTexture *texture, QRhiSampler *sampler) {
  std::unique_ptr<QRhiShaderResourceBindings> bindings(
      rhi->newShaderResourceBindings());
  bindings->setBindings({QRhiShaderResourceBinding::sampledTexture(
      0, QRhiShaderResourceBinding::FragmentStage, texture, sampler)});
  if (!bindings->create())
    return {};
  return bindings;
}

void queueUpload(QRhiResourceUpdateBatch *updates, QRhiTexture *texture,
                 const QImage &image) {
  // Vulkan copies these bytes to staging while recording beginPass. The frame
  // owns the image until then. Using the raw upload also lets both byte layouts
  // use the same RGBA8 texture storage.
  QRhiTextureSubresourceUploadDescription upload(QByteArray::fromRawData(
      reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes()));
  upload.setSourceSize(image.size());
  upload.setDataStride(image.bytesPerLine());
  updates->uploadTexture(texture, QRhiTextureUploadEntry(0, 0, upload));
}

void appendQuad(std::vector<Vertex> &vertices, const Draw &draw,
                const QSize &capacity, const QSize &widgetSize) {
  const QImage &image = draw.layer->image;
  const QRectF &target = draw.layer->target;
  const QRectF &visible = draw.visible;
  const float usedU = float(image.width()) / capacity.width();
  const float usedV = float(image.height()) / capacity.height();
  const float uLimit = (image.width() - 0.5f) / capacity.width();
  const float vLimit = (image.height() - 0.5f) / capacity.height();

  // QImage's 32-bit word formats are BGRA in memory on native Linux x86.
  // RGBA8888_Premultiplied is RGBA in memory. RGB32 is always opaque.
  float pixelLayout = 0.0f;
  if (image.format() == QImage::Format_RGB32)
    pixelLayout = 2.0f;
  else if (image.format() == QImage::Format_ARGB32_Premultiplied)
    pixelLayout = 1.0f;

  // Vulkan NDC runs from -1 to +1 down the viewport. Logical coordinates
  // normalize against the widget so high-DPI targets map to physical pixels.
  const auto vertex = [&](qreal x, qreal y) -> Vertex {
    return {
        float(2 * x / widgetSize.width() - 1),
        float(2 * y / widgetSize.height() - 1),
        float((x - target.left()) / target.width() * usedU),
        float((y - target.top()) / target.height() * usedV),
        uLimit,
        vLimit,
        pixelLayout,
    };
  };

  vertices.push_back(vertex(visible.left(), visible.top()));
  vertices.push_back(vertex(visible.left(), visible.bottom()));
  vertices.push_back(vertex(visible.right(), visible.top()));
  vertices.push_back(vertex(visible.right(), visible.bottom()));
}

bool supportedFormat(QImage::Format format) {
  return format == QImage::Format_RGB32 ||
         format == QImage::Format_ARGB32_Premultiplied ||
         format == QImage::Format_RGBA8888_Premultiplied;
}

} // namespace

struct VulkanView::Resources {
  explicit Resources(QRhi *device) : device(device), upload(device) {}

  QRhi *device;
  QRhiTexture::Format targetFormat = QRhiTexture::UnknownFormat;
  std::unique_ptr<QRhiRenderPassDescriptor> pass;
  std::unique_ptr<QRhiTextureRenderTarget> target;
  std::array<std::unique_ptr<QRhiSampler>, 2> samplers;
  std::unique_ptr<QRhiShaderResourceBindings> layout;
  std::unique_ptr<QRhiGraphicsPipeline> pipeline;
  std::unique_ptr<QRhiBuffer> vertexBuffer;
  std::vector<TextureSlot> textures;
  std::vector<Vertex> vertices;
  VulkanUpload upload;

  std::size_t matchingTexture(qint64 key) const {
    for (std::size_t i = 0; i < textures.size(); ++i) {
      if (textures[i].cacheKey == key && textures[i].texture)
        return i;
    }
    return noTexture;
  }

  std::size_t availableTexture(const QSize &required) {
    std::size_t spare = noTexture;
    for (std::size_t i = 0; i < textures.size(); ++i) {
      if (textures[i].claimed)
        continue;
      if (textures[i].fits(required))
        return i;
      if (spare == noTexture)
        spare = i;
    }
    if (spare != noTexture)
      return spare;
    textures.emplace_back();
    return textures.size() - 1;
  }

  bool ensureCapacity(TextureSlot &slot, const QSize &required) {
    if (slot.fits(required))
      return true;
    const int limit = device->resourceLimit(QRhi::TextureSizeMax);
    if (required.width() > limit || required.height() > limit)
      return false;
    const QSize old = slot.texture ? slot.texture->pixelSize() : QSize(0, 0);
    const auto grow = [limit](int current, int size) {
      if (size <= current)
        return current;
      // Leave room for moving crops without rounding large layers up to the
      // next power of two on either axis.
      constexpr int block = 32;
      const int wanted = std::max(size, current + current / 2);
      return std::min(limit, ((wanted + block - 1) / block) * block);
    };
    const QSize capacity(grow(old.width(), required.width()),
                         grow(old.height(), required.height()));
    slot.bindings = {};
    slot.texture.reset(device->newTexture(QRhiTexture::RGBA8, capacity));
    slot.cacheKey = 0;
    return slot.texture->create();
  }
};

bool VulkanView::accelerated() {
  // Probe before exposing the window so a software-only Vulkan installation
  // can fall back to OpenGL. Verify the actual Qt device in initialize().
  QVulkanInstance probe;
  if (!probe.create())
    return false;
  uint32_t count = 0;
  auto *vk = probe.functions();
  if (vk->vkEnumeratePhysicalDevices(probe.vkInstance(), &count, nullptr) !=
          VK_SUCCESS ||
      !count)
    return false;
  std::vector<VkPhysicalDevice> devices(count);
  if (vk->vkEnumeratePhysicalDevices(probe.vkInstance(), &count,
                                     devices.data()) != VK_SUCCESS)
    return false;
  bool explicitIndex = false;
  const int selected = qEnvironmentVariableIntValue(
      "QT_VK_PHYSICAL_DEVICE_INDEX", &explicitIndex);
  const bool pinned = explicitIndex && selected >= 0 && uint32_t(selected) < count;
  for (uint32_t i = 0; i < count; ++i) {
    if (pinned && uint32_t(selected) != i)
      continue;
    VkPhysicalDeviceProperties props{};
    vk->vkGetPhysicalDeviceProperties(devices[i], &props);
    if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ||
        props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)
      return true;
  }
  return false;
}

VulkanView::VulkanView(QWidget *parent) : QRhiWidget(parent) {
  setApi(Api::Vulkan);
  setAutoRenderTarget(false);
  setAttribute(Qt::WA_TransparentForMouseEvents);
  setFocusPolicy(Qt::NoFocus);
  connect(this, &QRhiWidget::renderFailed, this,
          [this] { fail("Qt could not render the widget"); });
}

VulkanView::~VulkanView() = default;

void VulkanView::fail(const char *reason) {
  if (failureQueued)
    return;
  failureQueued = true;
  qWarning() << "Native Vulkan presentation failed:" << reason;
  QTimer::singleShot(0, this, [this] {
    auto callback = failed;
    if (callback)
      callback();
  });
}

void VulkanView::releaseResources() { resources.reset(); }

void VulkanView::initialize(QRhiCommandBuffer *) {
  if (failureQueued)
    return;

  QRhi *device = rhi();
  const auto driver = device->driverInfo();
  if (device->backend() != QRhi::Vulkan ||
      driver.deviceType == QRhiDriverInfo::CpuDevice ||
      device->isDeviceLost()) {
    qWarning() << "Native presentation backend" << device->backendName()
               << driver;
    fail("a hardware Vulkan QRhi device is required");
    return;
  }
  if (!backendLogged) {
    backendLogged = true;
    qInfo() << "Native presentation" << device->backendName() << driver;
  }

  if (!resources || resources->device != device)
    resources = std::make_unique<Resources>(device);
  auto &gpu = *resources;

  // The widget owns its color texture. A color-only target avoids allocating
  // and clearing an unused depth/stencil attachment on a full-size view.
  auto *color = colorTexture();
  if (!color || sampleCount() != 1) {
    fail("the widget requires a single-sample color texture");
    return;
  }
  gpu.target.reset(
      device->newTextureRenderTarget({QRhiColorAttachment(color)}));
  if (gpu.targetFormat != color->format()) {
    gpu.pipeline.reset();
    gpu.pass.reset();
    gpu.targetFormat = color->format();
  }
  if (!gpu.pass)
    gpu.pass.reset(gpu.target->newCompatibleRenderPassDescriptor());
  if (!gpu.pass) {
    fail("could not create the layer render pass");
    return;
  }
  gpu.target->setRenderPassDescriptor(gpu.pass.get());
  if (!gpu.target->create()) {
    fail("could not create the layer render target");
    return;
  }
  if (gpu.pipeline)
    return;

  const QShader vert = loadShader(":/native/layers.vert.qsb");
  const QShader frag = loadShader(":/native/layers.frag.qsb");
  if (!vert.isValid() || !frag.isValid()) {
    fail("could not load the layer shaders");
    return;
  }

  if (!gpu.layout) {
    for (std::size_t i = 0; i < gpu.samplers.size(); ++i) {
      const auto filter = i == 0 ? QRhiSampler::Nearest : QRhiSampler::Linear;
      auto &sampler = gpu.samplers[i];
      sampler.reset(device->newSampler(filter, filter, QRhiSampler::None,
                                       QRhiSampler::ClampToEdge,
                                       QRhiSampler::ClampToEdge));
      if (!sampler->create()) {
        fail("could not create a layer sampler");
        return;
      }
    }
    gpu.layout = makeBindings(device, nullptr, nullptr);
  }

  if (!gpu.layout) {
    fail("could not create the layer binding layout");
    return;
  }
  gpu.pipeline.reset(device->newGraphicsPipeline());
  gpu.pipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
  gpu.pipeline->setShaderStages(
      {{QRhiShaderStage::Vertex, vert}, {QRhiShaderStage::Fragment, frag}});
  QRhiVertexInputLayout vertexLayout;
  vertexLayout.setBindings({QRhiVertexInputBinding(sizeof(Vertex))});
  vertexLayout.setAttributes({
      {0, 0, QRhiVertexInputAttribute::Float2, offsetof(Vertex, x)},
      {0, 1, QRhiVertexInputAttribute::Float2, offsetof(Vertex, u)},
      {0, 2, QRhiVertexInputAttribute::Float2, offsetof(Vertex, uLimit)},
      {0, 3, QRhiVertexInputAttribute::Float, offsetof(Vertex, pixelLayout)},
  });
  gpu.pipeline->setVertexInputLayout(vertexLayout);
  QRhiGraphicsPipeline::TargetBlend blend;
  blend.enable =
      true; // One, OneMinusSrcAlpha for premultiplied color and alpha.
  gpu.pipeline->setTargetBlends({blend});
  gpu.pipeline->setShaderResourceBindings(gpu.layout.get());
  gpu.pipeline->setRenderPassDescriptor(gpu.pass.get());
  if (!gpu.pipeline->create())
    fail("could not create the layer pipeline");
}

void VulkanView::render(QRhiCommandBuffer *cb) {
  static_assert(Q_BYTE_ORDER == Q_LITTLE_ENDIAN);
  if (failureQueued || !resources)
    return;
  if (rhi()->isDeviceLost()) {
    fail("the Vulkan device was lost");
    return;
  }

  std::vector<ViewLayer> layers;
  if (compose)
    compose(layers);
  auto &gpu = *resources;
  gpu.vertices.clear();
  for (auto &slot : gpu.textures)
    slot.claimed = false;

  const QSize logicalSize = size();
  const QRectF viewport(QPointF(0, 0), QSizeF(logicalSize));
  std::vector<Draw> draws;
  std::vector<VulkanUpload::Copy> copies;
  draws.reserve(layers.size());
  for (const auto &layer : layers) {
    const QRectF visible = layer.target.intersected(viewport);
    if (layer.image.isNull() || !layer.target.isValid() || visible.isEmpty())
      continue;
    if (!supportedFormat(layer.image.format())) {
      fail("a presentation layer has an unsupported pixel format");
      return;
    }
    auto &draw = draws.emplace_back(Draw{&layer, visible});
    draw.textureIndex = gpu.matchingTexture(layer.image.cacheKey());
    if (draw.textureIndex != noTexture)
      gpu.textures[draw.textureIndex].claimed = true;
  }

  auto *updates = draws.empty() ? nullptr : rhi()->nextResourceUpdateBatch();
  for (auto &draw : draws) {
    const QImage &image = draw.layer->image;
    if (draw.textureIndex == noTexture) {
      // Another draw in this frame may already have uploaded the same image.
      draw.textureIndex = gpu.matchingTexture(image.cacheKey());
      if (draw.textureIndex == noTexture) {
        draw.textureIndex = gpu.availableTexture(image.size());
        auto &slot = gpu.textures[draw.textureIndex];
        if (!gpu.ensureCapacity(slot, image.size())) {
          fail("could not allocate a layer texture");
          break;
        }
        copies.push_back({slot.texture.get(), &image});
        slot.cacheKey = image.cacheKey();
      }
    }
    auto &slot = gpu.textures[draw.textureIndex];
    slot.claimed = true;
    const std::size_t filter = draw.layer->smooth ? 1 : 0;
    auto &bindings = slot.bindings[filter];
    if (!bindings)
      bindings =
          makeBindings(rhi(), slot.texture.get(), gpu.samplers[filter].get());
    if (!bindings) {
      fail("could not bind a layer texture");
      break;
    }
    draw.bindings = bindings.get();
    appendQuad(gpu.vertices, draw, slot.texture->pixelSize(), logicalSize);
  }

  if (!failureQueued && !draws.empty()) {
    const auto bytes = quint32(gpu.vertices.size() * sizeof(Vertex));
    if (!gpu.vertexBuffer || gpu.vertexBuffer->size() < bytes) {
      gpu.vertexBuffer.reset(rhi()->newBuffer(QRhiBuffer::Dynamic,
                                              QRhiBuffer::VertexBuffer,
                                              qNextPowerOfTwo(bytes - 1)));
      if (!gpu.vertexBuffer->create())
        fail("could not allocate the layer geometry buffer");
    }
    if (!failureQueued)
      updates->updateDynamicBuffer(gpu.vertexBuffer.get(), 0, bytes,
                                   gpu.vertices.data());
  }

  if (failureQueued) {
    if (updates)
      updates->release();
    return;
  }
  if (!gpu.upload.record(cb, copies))
    for (const auto &copy : copies)
      queueUpload(updates, copy.texture, *copy.image);
  cb->beginPass(gpu.target.get(), Qt::black, {1.0f, 0}, updates);
  if (!draws.empty()) {
    const QSize pixelSize = gpu.target->pixelSize();
    cb->setViewport(QRhiViewport(0, 0, pixelSize.width(), pixelSize.height()));
    cb->setGraphicsPipeline(gpu.pipeline.get());
    const QRhiCommandBuffer::VertexInput input(gpu.vertexBuffer.get(), 0);
    cb->setVertexInput(0, 1, &input);
    quint32 first = 0;
    for (const Draw &draw : draws) {
      cb->setShaderResources(draw.bindings);
      cb->draw(4, 1, first);
      first += 4;
    }
  }
  cb->endPass();
}

} // namespace sd
