#include "sprite_draw.h"

#include <QPainter>
#include <QTransform>

#include <algorithm>

namespace QtPort {

void drawSprite(
    QPainter& painter,
    const QImage& image,
    const SpriteDraw& draw) {

    if (image.isNull() || draw.destinationLogical.isEmpty()) {
        return;
    }

    const qreal opacity =
        std::clamp(draw.opacity, qreal(0.0), qreal(1.0));

    QRect source = draw.sourcePixels;

    if (source.isEmpty()) {
        source = image.rect();
    } else {
        source = source.intersected(image.rect());

        if (source.isEmpty()) {
            return;
        }
    }

    painter.save();

    painter.setOpacity(opacity);

    const QPointF center =
        draw.destinationLogical.center();

    painter.translate(center);

    // Qt 逻辑坐标中 Y 向下，因此这里的正角度表现为顺时针。
    painter.rotate(draw.rotationDegrees);

    if (draw.mirrorX) {
        painter.scale(-1.0, 1.0);
    }

    const QRectF centeredDestination(
        -draw.destinationLogical.width() / 2.0,
        -draw.destinationLogical.height() / 2.0,
        draw.destinationLogical.width(),
        draw.destinationLogical.height());

    painter.drawImage(
        centeredDestination,
        image,
        source);

    painter.restore();
}

} // namespace QtPort