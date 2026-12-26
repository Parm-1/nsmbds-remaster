#pragma once

#include <QPainterPath>
#include <QPainterPathStroker>

namespace numerals40 {

// Rounded display numerals for an eight-unit advance and a ten-unit ink height.
// The caller supplies the outer outline and uses the same baseline for each cell.
inline QPainterPath digit(int value) {
    QPainterPath center;
    switch (value) {
    case 0:
        center.addRoundedRect(QRectF(2.05, 0.95, 3.90, 8.10), 1.95, 1.95);
        break;
    case 1:
        center.moveTo(2.4, 2.5);
        center.lineTo(4.4, 0.95);
        center.lineTo(4.75, 9.05);
        break;
    case 2:
        center.moveTo(2.0, 2.6);
        center.cubicTo(2.6, 0.3, 5.9, 0.5, 5.9, 2.7);
        center.cubicTo(5.9, 4.6, 3.5, 5.4, 2.65, 6.8);
        center.quadTo(2.0, 7.8, 2.0, 9.05);
        center.lineTo(6.05, 9.05);
        break;
    case 3:
        center.moveTo(2.05, 1.8);
        center.cubicTo(3.6, 0.1, 5.8, 1.0, 5.8, 2.95);
        center.quadTo(5.8, 4.55, 3.7, 4.7);
        center.cubicTo(6.4, 4.55, 6.7, 8.3, 4.65, 8.98);
        center.quadTo(3.2, 9.45, 1.95, 8.35);
        break;
    case 4:
        center.moveTo(4.6, 0.95);
        center.lineTo(1.85, 7.10);
        center.lineTo(6.15, 7.10);
        center.moveTo(4.75, 5.5);
        center.lineTo(4.75, 9.05);
        break;
    case 5:
        center.moveTo(5.9, 0.95);
        center.lineTo(2.6, 0.95);
        center.lineTo(2.12, 4.75);
        center.cubicTo(3.5, 3.75, 5.8, 4.05, 5.95, 6.45);
        center.cubicTo(6.1, 9.08, 3.7, 9.82, 2.0, 8.45);
        break;
    case 6:
        center.addEllipse(QRectF(2.0, 4.45, 4.0, 4.60));
        center.moveTo(2.0, 6.75);
        center.cubicTo(1.9, 3.65, 3.1, 1.1, 5.25, 0.95);
        break;
    case 7:
        center.moveTo(1.95, 3.1);
        center.lineTo(1.95, 0.95);
        center.lineTo(6.0, 0.95);
        center.quadTo(4.7, 3.35, 3.25, 9.05);
        break;
    case 8:
        center.addEllipse(QRectF(2.3, 0.95, 3.40, 3.8));
        center.addEllipse(QRectF(1.95, 4.75, 4.10, 4.30));
        break;
    case 9:
        center.addEllipse(QRectF(2.0, 0.95, 4.0, 4.60));
        center.moveTo(6.0, 3.25);
        center.cubicTo(6.1, 6.35, 4.9, 8.9, 2.75, 9.05);
        break;
    default:
        return {};
    }

    QPainterPathStroker stroke;
    stroke.setWidth(1.7);
    stroke.setCapStyle(Qt::RoundCap);
    stroke.setJoinStyle(Qt::RoundJoin);
    return stroke.createStroke(center);
}

} // namespace numerals40
