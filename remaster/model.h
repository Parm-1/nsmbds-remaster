#pragma once

#include <QImage>
#include <QString>
#include <QVector3D>

#include <vector>

struct LiveVertex {
  float x, y, z;
  float u, v;
  float light;
};

struct LiveMesh {
  // Triangle list in source order. XY is in output pixels from the
  // top-left. Z ranges from 0 (far) to 1 (near) within this mesh.
  // UV is top-down and lighting multiplies the sampled RGB.
  std::vector<LiveVertex> vertices;
  QImage texture; // RGBA8888, with the source texture's alpha.
};

// Import one authored pose and project it into the requested sprite box.
// Each call uses a fixed orthographic camera and a transparent background.
bool renderModel(QString modelPath, QString texturePath, int width, int height,
                 QImage &out, QString &error, LiveMesh *live = nullptr,
                 QVector3D camera = {.40f, .28f, 1.f});

// A standalone icon has its own camera and centered framing. Apply its
// material to the private texture before lighting and edge sampling.
QImage renderModelIcon(QString modelPath, QString texturePath, QVector3D camera,
                       void (*material)(QImage &));
