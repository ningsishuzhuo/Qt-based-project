#pragma once

#include <QRectF>

class QPainter;

namespace QtPort {

struct GameState;

class MinimapRenderer final {
public:
    // Only reads GameState. Uses logical viewport coordinates.
    static void draw(
        QPainter& painter,
        const GameState& state,
        const QRectF& worldBounds,
        const QRectF& playableBounds
    );
};

} // namespace QtPort