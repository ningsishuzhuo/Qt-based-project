#pragma once

#include "platform/input_state.h"

#include <QPointF>
#include <QSizeF>
#include <QTransform>

namespace QtPort {

struct CameraState;

class ViewportTransform final {
  public:
    void resize(const QSizeF &windowSize);

    QTransform logicalToWindow() const;
    LogicalPoint toLogical(const QPointF &windowPosition) const;

    qreal scale() const { return m_scale; }

  private:
    QSizeF m_windowSize;
    QPointF m_offset;
    qreal m_scale = 0.0;
};

QPointF worldToLogical(const QPointF &worldPosition, const CameraState &camera);
QPointF logicalToWorld(const QPointF &logicalPosition, const CameraState &camera);

} // namespace QtPort
