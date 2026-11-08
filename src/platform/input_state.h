#pragma once

#include <QMetaType>
#include <QPointF>
#include <QSet>
#include <Qt>
#include <QtGlobal>

#include <optional>
#include <vector>

namespace QtPort {

enum class InputAction { MoveLeft, MoveRight, MoveUp, MoveDown, Attack, Ultimate, Dash, Minimap, Back, Quit };

enum class InputEventKind { Pressed, Released, FocusLost };

struct InputEvent {
    quint64 sequence = 0;
    InputEventKind kind = InputEventKind::Pressed;
    std::optional<InputAction> action;
    bool keyboard = false;
    QPointF logicalPosition;
    bool insideViewport = false;
};

struct InputFrame {
    QSet<InputAction> heldActions;
    QPointF pointerLogical;
    bool pointerInside = false;
    std::vector<InputEvent> events;
};

struct LogicalPoint {
    QPointF position;
    bool insideViewport = false;
};

// Stores raw Qt input as well as translated actions. takeFrame transfers only
// edge events; held actions remain present until their final physical input
// releases.
class InputState final {
  public:
    QSet<int> heldKeys;
    Qt::MouseButtons heldMouseButtons = Qt::NoButton;
    QPointF mousePosition;

    bool isDown(int key) const { return heldKeys.contains(key); }
    InputFrame takeFrame();

    void keyPressed(int key);
    void keyReleased(int key);
    void mouseMoved(const LogicalPoint &point);
    void mousePressed(Qt::MouseButton button, const LogicalPoint &point);
    void mouseReleased(Qt::MouseButton button, const LogicalPoint &point);
    void focusLost();
    void releaseAll();

  private:
    void appendEvent(InputEventKind kind, std::optional<InputAction> action, bool keyboard, const LogicalPoint &point);
    bool actionIsHeld(InputAction action) const;
    void updateActionAfterKeyChange(InputAction action, bool wasHeld, InputEventKind kind);

    QSet<InputAction> m_heldActions;
    std::vector<InputEvent> m_events;
    bool m_pointerInside = false;
    bool m_attackActive = false;
    quint64 m_nextSequence = 1;
};

} // namespace QtPort

Q_DECLARE_METATYPE(QtPort::InputFrame)
