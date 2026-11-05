#pragma once

#include <QImage>
#include <QRect>
#include <QRectF>

class QPainter;

namespace QtPort {

struct SpriteDraw {
    QRect sourcePixels;
    QRectF destinationLogical;
    bool mirrorX = false;
    qreal rotationDegrees = 0.0;
    qreal opacity = 1.0;
};

void drawSprite(
    QPainter& painter,
    const QImage& image,
    const SpriteDraw& draw);

} // namespace QtPort