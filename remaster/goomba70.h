#pragma once

#include <QVector3D>

namespace goomba70 {

// View the existing mesh from its side so the face points along the DS
// walk direction. The sprite compositor mirrors the same view for turns.
// The view retains the elevation of the standard orthographic camera.
inline QVector3D walkCamera() {
    return {.942f, .28f, .522f};
}

} // namespace goomba70
