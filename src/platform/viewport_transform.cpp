#include "viewport_transform.h"

#include "game/game_state.h"

#include <algorithm>

namespace QtPort {
namespace {

constexpr qreal kLogicalWidth = 800.0;
constexpr qreal kLogicalHeight = 600.0;

} // namespace

void ViewportTransform::resize(const QSizeF &windowSize) {
    m_windowSize = windowSize;
    m_offset = {};
    m_scale = 0.0;

    if (windowSize.width() <= 0.0 || windowSize.height() <= 0.0) {
        return;
    }

    m_scale = std::min(windowSize.width() / kLogicalWidth, windowSize.height() / kLogicalHeight);
    m_offset = {(windowSize.width() - kLogicalWidth * m_scale) / 2.0,
                (windowSize.height() - kLogicalHeight * m_scale) / 2.0};
}

QTransform ViewportTransform::logicalToWindow() const {
    QTransform transform;
    transform.translate(m_offset.x(), m_offset.y());
    transform.scale(m_scale, m_scale);
    return transform;
}

LogicalPoint ViewportTransform::toLogical(const QPointF &windowPosition) const {
    if (m_scale <= 0.0) {
        return {windowPosition, false};
    }

    const QPointF logical = (windowPosition - m_offset) / m_scale;
    const bool inside =
        logical.x() >= 0.0 && logical.x() < kLogicalWidth && logical.y() >= 0.0 && logical.y() < kLogicalHeight;
    return {logical, inside};
}

QPointF worldToLogical(const QPointF &worldPosition, const CameraState &camera) {
    return worldPosition - camera.worldTopLeft;
}

QPointF logicalToWorld(const QPointF &logicalPosition, const CameraState &camera) {
    return logicalPosition + camera.worldTopLeft;
}

} // namespace QtPort
