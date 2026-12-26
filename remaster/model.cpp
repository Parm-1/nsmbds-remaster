#include "model.h"

#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace {
constexpr qint64 maxInputBytes = 4 * 1024 * 1024;
constexpr size_t maxElements = 40000;
constexpr int maxFaceVertices = 16;
constexpr int maxTextureSize = 2048;
constexpr int maxOutputSize = 256;
constexpr qint64 maxCoverageChecks = 24 * 1024 * 1024;
constexpr int supersample = 2;

struct Corner {
  int position;
  int texcoord;
  int normal;
};
using Triangle = std::array<Corner, 3>;

struct Model {
  std::vector<QVector3D> positions;
  std::vector<QVector2D> texcoords;
  std::vector<QVector3D> normals;
  std::vector<Triangle> triangles;
  std::optional<std::array<float, 4>> poseFrame;
};

bool number(const QByteArray &token, float &out) {
  bool ok = false;
  out = token.toFloat(&ok);
  return ok && std::isfinite(out) && std::abs(out) <= 1000000.f;
}

int resolveIndex(const QByteArray &token, size_t size) {
  bool ok = false;
  const int index = token.toInt(&ok);
  const int length = static_cast<int>(size);
  if (!ok || index == 0 || index < -length || index > length)
    return -1;
  return index < 0 ? length + index : index - 1;
}

bool readFace(const QList<QByteArray> &tokens, Model &model) {
  const auto size = tokens.size() - 1;
  if (size < 3 || size > maxFaceVertices ||
      model.triangles.size() + size - 2 > maxElements)
    return false;

  std::array<Corner, maxFaceVertices> corners;
  for (int i = 0; i < size; ++i) {
    const auto indices = tokens[i + 1].split('/');
    if (indices.size() < 2 || indices.size() > 3)
      return false;
    Corner corner{resolveIndex(indices[0], model.positions.size()),
                  resolveIndex(indices[1], model.texcoords.size()), -1};
    if (corner.position < 0 || corner.texcoord < 0)
      return false;
    if (indices.size() == 3 && !indices[2].isEmpty()) {
      corner.normal = resolveIndex(indices[2], model.normals.size());
      if (corner.normal < 0)
        return false;
    }
    corners[i] = corner;
  }
  // OBJ exports may contain convex quads. Concave polygons should be
  // triangulated at export, where the original topology is known.
  for (int i = 1; i + 1 < size; ++i)
    model.triangles.push_back({corners[0], corners[i], corners[i + 1]});
  return true;
}

bool readVertex(const QList<QByteArray> &tokens, Model &model) {
  const auto &type = tokens[0];
  const bool texture = type == "vt";
  const bool normal = type == "vn";
  float x, y, z = 0.f;
  if (tokens.size() < (texture ? 3 : 4) || !number(tokens[1], x) ||
      !number(tokens[2], y) || (!texture && !number(tokens[3], z)))
    return false;
  if (texture) {
    if (model.texcoords.size() == maxElements)
      return false;
    model.texcoords.emplace_back(x, y);
  } else {
    auto &values = normal ? model.normals : model.positions;
    if (values.size() == maxElements)
      return false;
    values.emplace_back(x, y, z);
  }
  return true;
}

bool importModel(const QString &path, Model &model, QString &error) {
  QFile file(path);
  if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly) ||
      file.isSequential() || file.size() > maxInputBytes) {
    error = QStringLiteral("Could not read OBJ within the 4 MiB limit: %1")
                .arg(path);
    return false;
  }

  int lineNumber = 0;
  while (!file.atEnd()) {
    ++lineNumber;
    QByteArray line = file.readLine(4097);
    if (line.size() > 4096) {
      error = QStringLiteral("OBJ line %1 exceeds 4096 bytes.").arg(lineNumber);
      return false;
    }
    if (line.startsWith("# singledeck-frame ")) {
      const auto fields = line.simplified().split(' ');
      std::array<float, 4> frame;
      if (model.poseFrame || fields.size() != 6 ||
          !number(fields[2], frame[0]) || !number(fields[3], frame[1]) ||
          !number(fields[4], frame[2]) || !number(fields[5], frame[3])) {
        error = QStringLiteral("Invalid shared pose frame at OBJ line %1.")
                    .arg(lineNumber);
        return false;
      }
      model.poseFrame = frame;
      continue;
    }
    const auto comment = line.indexOf('#');
    if (comment >= 0)
      line.truncate(comment);
    line = line.simplified();
    if (line.isEmpty())
      continue;
    const auto tokens = line.split(' ');
    const auto &type = tokens[0];
    bool valid = true;
    if (type == "v" || type == "vt" || type == "vn")
      valid = readVertex(tokens, model);
    else if (type == "f")
      valid = readFace(tokens, model);
    // OBJ material files are never opened. The supplied PNG is the sole
    // texture.
    if (!valid) {
      error = QStringLiteral("Invalid OBJ geometry at line %1 in %2.")
                  .arg(lineNumber)
                  .arg(path);
      return false;
    }
  }
  if (model.triangles.empty()) {
    error = QStringLiteral("OBJ has no textured faces: %1").arg(path);
    return false;
  }
  return true;
}

QImage loadTexture(const QString &path) {
  QFile file(path);
  if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly) ||
      file.isSequential() || file.size() > maxInputBytes)
    return {};
  QImageReader reader(&file, "png");
  const QSize size = reader.size();
  if (!size.isValid() || size.isEmpty() || size.width() > maxTextureSize ||
      size.height() > maxTextureSize)
    return {};
  return reader.read().convertToFormat(QImage::Format_ARGB32);
}

struct ProjectedVertex {
  float x;
  float y;
  float depth;
};

float edge(const ProjectedVertex &from, const ProjectedVertex &to, float x,
           float y) {
  return (to.x - from.x) * (y - from.y) - (to.y - from.y) * (x - from.x);
}

bool render(const Model &model, const QImage &texture, QImage &canvas,
            QString &error, LiveMesh *live, QVector3D camera, bool icon=false) {
  // Y is up. The camera is just above the front-right of the model.
  const QVector3D eye = camera.normalized();
  const QVector3D right =
      QVector3D::crossProduct({0.f, 1.f, 0.f}, eye).normalized();
  const QVector3D up = QVector3D::crossProduct(eye, right);
  const QVector3D light = QVector3D(-.40f, .85f, .65f).normalized();

  std::vector<ProjectedVertex> projected;
  projected.reserve(model.positions.size());
  for (const auto &position : model.positions)
    projected.push_back({QVector3D::dotProduct(position, right),
                         QVector3D::dotProduct(position, up),
                         QVector3D::dotProduct(position, eye)});

  // Ignore unused OBJ vertices when sizing the framed pose.
  float left = INFINITY, rightEdge = -INFINITY, top = -INFINITY,
        bottom = INFINITY;
  for (const auto &triangle : model.triangles)
    for (const auto &corner : triangle) {
      const auto &p = projected[corner.position];
      left = std::min(left, p.x);
      rightEdge = std::max(rightEdge, p.x);
      bottom = std::min(bottom, p.y);
      top = std::max(top, p.y);
    }
  if (!icon && model.poseFrame) {
    const auto &frame = *model.poseFrame;
    constexpr float roundingMargin = 0.0001f;
    if (left < frame[0] - roundingMargin ||
        bottom < frame[1] - roundingMargin ||
        rightEdge > frame[2] + roundingMargin ||
        top > frame[3] + roundingMargin) {
      error =
          QStringLiteral("OBJ geometry falls outside its shared pose frame.");
      return false;
    }
    left = frame[0];
    bottom = frame[1];
    rightEdge = frame[2];
    top = frame[3];
  }
  if (rightEdge - left < 1e-6f || top - bottom < 1e-6f) {
    error = QStringLiteral("OBJ has no visible area from the pose camera.");
    return false;
  }

  const int width = canvas.width();
  const int height = canvas.height();
  const float scale = std::min(width * .94f / (rightEdge - left),
                               height * .94f / (top - bottom));
  const float baselineInset = icon ? (height - (top - bottom) * scale) * .5f
                                   : (height > supersample ? supersample : 0);
  for (auto &p : projected) {
    p.x = (p.x - (left + rightEdge) * .5f) * scale + width * .5f;
    p.y = (bottom - p.y) * scale + height - baselineInset;
  }

  std::vector<float> depth(width * height, -INFINITY);
  qint64 coverageChecks = 0;
  bool visible = false;
  float farDepth = INFINITY, nearDepth = -INFINITY;
  if (live)
    live->vertices.reserve(model.triangles.size() * 3);
  for (const auto &triangle : model.triangles) {
    const auto &a = projected[triangle[0].position];
    const auto &b = projected[triangle[1].position];
    const auto &c = projected[triangle[2].position];
    const float area = edge(a, b, c.x, c.y);
    if (std::abs(area) < 1e-6f)
      continue;

    const int firstX =
        std::max(0, static_cast<int>(std::floor(std::min({a.x, b.x, c.x}))));
    const int lastX = std::min(
        width - 1, static_cast<int>(std::ceil(std::max({a.x, b.x, c.x}))));
    const int firstY =
        std::max(0, static_cast<int>(std::floor(std::min({a.y, b.y, c.y}))));
    const int lastY = std::min(
        height - 1, static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))));
    coverageChecks += (lastX - firstX + 1) * (lastY - firstY + 1);
    if (coverageChecks > maxCoverageChecks) {
      error = QStringLiteral(
          "OBJ exceeds the rasterization budget for this image size.");
      return false;
    }

    const auto &av = model.positions[triangle[0].position];
    const auto &bv = model.positions[triangle[1].position];
    const auto &cv = model.positions[triangle[2].position];
    const auto faceNormal = QVector3D::normal(bv - av, cv - av);
    std::array<float, 3> lighting;
    std::array<QVector2D, 3> uv;
    for (int i = 0; i < 3; ++i) {
      const auto &corner = triangle[i];
      auto normal = corner.normal < 0
                        ? faceNormal
                        : model.normals[corner.normal].normalized();
      if (QVector3D::dotProduct(normal, eye) < 0.f)
        normal = -normal;
      lighting[i] =
          .62f + .48f * std::max(0.f, QVector3D::dotProduct(normal, light));
      uv[i] = model.texcoords[corner.texcoord];
      if (live) {
        const auto &p = projected[corner.position];
        farDepth = std::min(farDepth, p.depth);
        nearDepth = std::max(nearDepth, p.depth);
        live->vertices.push_back({p.x / supersample, p.y / supersample,
                                  p.depth, uv[i].x(), 1.f - uv[i].y(),
                                  lighting[i]});
      }
    }

    for (int y = firstY; y <= lastY; ++y) {
      auto *scanline = reinterpret_cast<QRgb *>(canvas.scanLine(y));
      for (int x = firstX; x <= lastX; ++x) {
        const float weightA = edge(b, c, x + .5f, y + .5f) / area;
        const float weightB = edge(c, a, x + .5f, y + .5f) / area;
        const float weightC = 1.f - weightA - weightB;
        if (std::min({weightA, weightB, weightC}) < -1e-6f)
          continue;
        const float sampleDepth =
            weightA * a.depth + weightB * b.depth + weightC * c.depth;
        float &z = depth[y * width + x];
        if (sampleDepth <= z)
          continue;

        const auto texcoord =
            uv[0] * weightA + uv[1] * weightB + uv[2] * weightC;
        const float u = std::clamp(texcoord.x(), 0.f, 1.f);
        const float v = std::clamp(texcoord.y(), 0.f, 1.f);
        const QRgb color =
            texture.pixel(qRound(u * (texture.width() - 1)),
                          qRound((1.f - v) * (texture.height() - 1)));
        if (qAlpha(color) < 128)
          continue;
        const float shade = weightA * lighting[0] + weightB * lighting[1] +
                            weightC * lighting[2];
        scanline[x] = qRgb(std::min(255, qRound(qRed(color) * shade)),
                           std::min(255, qRound(qGreen(color) * shade)),
                           std::min(255, qRound(qBlue(color) * shade)));
        z = sampleDepth;
        visible = true;
      }
    }
  }

  if (!visible)
    error = QStringLiteral("OBJ and PNG produce an empty pose.");
  if (visible && live) {
    const float depthRange = nearDepth - farDepth;
    for (auto &vertex : live->vertices)
      vertex.z = depthRange > 0.f ? (vertex.z - farDepth) / depthRange : .5f;
    live->texture = texture.convertToFormat(QImage::Format_RGBA8888);
  }
  return visible;
}
} // namespace

bool renderModel(QString modelPath, QString texturePath, int width, int height,
                 QImage &out, QString &error, LiveMesh *live, QVector3D camera) {
  out = {};
  error.clear();
  if (live)
    *live = {};
  if (width <= 0 || height <= 0 || width > maxOutputSize ||
      height > maxOutputSize) {
    error = QStringLiteral("Pose dimensions must be between 1 and 256 pixels.");
    return false;
  }

  Model model;
  if (!importModel(modelPath, model, error))
    return false;
  const QImage texture = loadTexture(texturePath);
  if (texture.isNull()) {
    error = QStringLiteral("Could not read an explicit PNG texture within 2048 "
                           "× 2048 and 4 MiB: %1")
                .arg(texturePath);
    return false;
  }

  QImage canvas(width * supersample, height * supersample,
                QImage::Format_ARGB32_Premultiplied);
  canvas.fill(Qt::transparent);
  LiveMesh candidate;
  if (!render(model, texture, canvas, error, live ? &candidate : nullptr, camera))
    return false;
  out = canvas
            .scaled(width, height, Qt::IgnoreAspectRatio,
                    Qt::SmoothTransformation)
            .convertToFormat(QImage::Format_RGBA8888);
  if (live)
    *live = std::move(candidate);
  return true;
}

QImage renderModelIcon(QString modelPath, QString texturePath, QVector3D camera,
                       void (*material)(QImage &)) {
  Model model;
  QString error;
  if (!importModel(modelPath, model, error)) return {};
  QImage texture = loadTexture(texturePath);
  if (texture.isNull()) return {};
  if (material) material(texture);
  constexpr int side = 192;
  QImage canvas(side * supersample, side * supersample,
                QImage::Format_ARGB32_Premultiplied);
  canvas.fill(Qt::transparent);
  if (!render(model, texture, canvas, error, nullptr, camera, true)) return {};
  return canvas.scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}
