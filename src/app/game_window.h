#pragma once

#include "platform/input_state.h"

#include <QElapsedTimer>
#include <QImage>
#include <QTimer>
#include <QWidget>

namespace QtPort {

class GameWindow final : public QWidget {
    Q_OBJECT

public:
    explicit GameWindow(QWidget* parent = nullptr);
    const InputState& inputState() const { return input_; }
    bool hasLogo() const { return !logo_.isNull(); }

signals:
    // One simulation step per signal, with a monotonic timestamp in ms.
    void simulationStep(qint64 nowMs);

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    InputState input_;
    QImage logo_;
    QElapsedTimer elapsed_;
    QTimer timer_;
    qint64 nextStepMs_ = 30;
};

} // namespace QtPort
