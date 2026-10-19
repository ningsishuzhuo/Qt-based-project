#pragma once

#include <QPointF>
#include <QSet>
#include <Qt>

namespace QtPort {

// A held-key snapshot; focus loss must release every key and mouse button.
struct InputState {
    QSet<int> heldKeys;
    Qt::MouseButtons heldMouseButtons = Qt::NoButton;
    QPointF mousePosition;

    bool isDown(int key) const { return heldKeys.contains(key); }
    void releaseAll() {
        heldKeys.clear();
        heldMouseButtons = Qt::NoButton;
    }
};

} // namespace QtPort
