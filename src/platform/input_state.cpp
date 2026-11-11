#include "input_state.h"

#include <QKeyEvent>

namespace QtPort {
namespace {

std::optional<InputAction> actionForKey(int key) {
    switch (key) {
    case Qt::Key_A:
    case Qt::Key_Left:
        return InputAction::MoveLeft;
    case Qt::Key_D:
    case Qt::Key_Right:
        return InputAction::MoveRight;
    case Qt::Key_W:
    case Qt::Key_Up:
        return InputAction::MoveUp;
    case Qt::Key_S:
    case Qt::Key_Down:
        return InputAction::MoveDown;
    case Qt::Key_Q:
    case Qt::Key_Shift:
        return InputAction::Ultimate;
    case Qt::Key_Space:
        return InputAction::Dash;
    case Qt::Key_Tab:
        return InputAction::Minimap;
    case Qt::Key_Escape:
        return InputAction::Back;
    case Qt::Key_F4:
        return InputAction::Quit;
    default:
        return std::nullopt;
    }
}

} // namespace

InputFrame InputState::takeFrame() {
    InputFrame frame;
    frame.heldActions = m_heldActions;
    frame.pointerLogical = mousePosition;
    frame.pointerInside = m_pointerInside;
    frame.events.swap(m_events);
    return frame;
}

void InputState::keyPressed(int key) {
    if (heldKeys.contains(key)) {
        return;
    }

    const std::optional<InputAction> action = actionForKey(key);
    const bool wasHeld = action.has_value() && actionIsHeld(*action);
    heldKeys.insert(key);

    if (action.has_value()) {
        updateActionAfterKeyChange(*action, wasHeld, InputEventKind::Pressed);
        return;
    }

    appendEvent(InputEventKind::Pressed, std::nullopt, true, {mousePosition, m_pointerInside});
}

void InputState::keyReleased(int key) {
    if (!heldKeys.contains(key)) {
        return;
    }

    const std::optional<InputAction> action = actionForKey(key);
    const bool wasHeld = action.has_value() && actionIsHeld(*action);
    heldKeys.remove(key);

    if (action.has_value()) {
        updateActionAfterKeyChange(*action, wasHeld, InputEventKind::Released);
        return;
    }

    appendEvent(InputEventKind::Released, std::nullopt, true, {mousePosition, m_pointerInside});
}

void InputState::mouseMoved(const LogicalPoint &point) {
    mousePosition = point.position;
    m_pointerInside = point.insideViewport;
}

void InputState::mousePressed(Qt::MouseButton button, const LogicalPoint &point) {
    mouseMoved(point);
    heldMouseButtons |= button;

    std::optional<InputAction> action;
    if (button == Qt::LeftButton && point.insideViewport && !m_attackActive) {
        m_attackActive = true;
        m_heldActions.insert(InputAction::Attack);
        action = InputAction::Attack;
    }

    appendEvent(InputEventKind::Pressed, action, false, point);
}

void InputState::mouseReleased(Qt::MouseButton button, const LogicalPoint &point) {
    mouseMoved(point);
    heldMouseButtons &= ~Qt::MouseButtons(button);

    std::optional<InputAction> action;
    if (button == Qt::LeftButton && m_attackActive) {
        m_attackActive = false;
        m_heldActions.remove(InputAction::Attack);
        action = InputAction::Attack;
    }

    appendEvent(InputEventKind::Released, action, false, point);
}

void InputState::focusLost() {
    releaseAll();
    appendEvent(InputEventKind::FocusLost, std::nullopt, false, {mousePosition, m_pointerInside});
}

void InputState::releaseAll() {
    heldKeys.clear();
    heldMouseButtons = Qt::NoButton;
    m_heldActions.clear();
    m_events.clear();
    m_attackActive = false;
}

void InputState::appendEvent(InputEventKind kind, std::optional<InputAction> action, bool keyboard,
                             const LogicalPoint &point) {
    m_events.push_back({m_nextSequence++, kind, action, keyboard, point.position, point.insideViewport});
}

bool InputState::actionIsHeld(InputAction action) const {
    switch (action) {
    case InputAction::MoveLeft:
        return heldKeys.contains(Qt::Key_A) || heldKeys.contains(Qt::Key_Left);
    case InputAction::MoveRight:
        return heldKeys.contains(Qt::Key_D) || heldKeys.contains(Qt::Key_Right);
    case InputAction::MoveUp:
        return heldKeys.contains(Qt::Key_W) || heldKeys.contains(Qt::Key_Up);
    case InputAction::MoveDown:
        return heldKeys.contains(Qt::Key_S) || heldKeys.contains(Qt::Key_Down);
    case InputAction::Attack:
        return m_attackActive;
    case InputAction::Ultimate:
        return heldKeys.contains(Qt::Key_Q) || heldKeys.contains(Qt::Key_Shift);
    case InputAction::Dash:
        return heldKeys.contains(Qt::Key_Space);
    case InputAction::Minimap:
        return heldKeys.contains(Qt::Key_Tab);
    case InputAction::Back:
        return heldKeys.contains(Qt::Key_Escape);
    case InputAction::Quit:
        return heldKeys.contains(Qt::Key_F4);
    }
    return false;
}

void InputState::updateActionAfterKeyChange(InputAction action, bool wasHeld, InputEventKind kind) {
    const bool isHeld = actionIsHeld(action);
    std::optional<InputAction> changedAction;
    if (wasHeld != isHeld) {
        changedAction = action;
        if (isHeld) {
            m_heldActions.insert(action);
        } else {
            m_heldActions.remove(action);
        }
    }

    appendEvent(kind, changedAction, true, {mousePosition, m_pointerInside});
}

} // namespace QtPort
