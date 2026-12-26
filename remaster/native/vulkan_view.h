#pragma once

#include <QImage>
#include <QRectF>
#include <QRhiWidget>
#include <functional>
#include <memory>
#include <vector>

namespace sd {

struct ViewLayer {
  QImage image;
  QRectF target;
  bool smooth = true;
};

class VulkanView final : public QRhiWidget {
public:
  static bool accelerated();
  explicit VulkanView(QWidget *parent);
  ~VulkanView() override;

  std::function<void(std::vector<ViewLayer> &)> compose;
  std::function<void()> failed;

private:
  void initialize(QRhiCommandBuffer *cb) override;
  void render(QRhiCommandBuffer *cb) override;
  void releaseResources() override;
  void fail(const char *reason);

  struct Resources;
  std::unique_ptr<Resources> resources;
  bool failureQueued = false;
  bool backendLogged = false;
};

} // namespace sd
