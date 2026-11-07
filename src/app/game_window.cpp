
#include "game_window.h"

#include "platform/resource_paths.h"

#include <QFocusEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

namespace QtPort {

GameWindow::GameWindow(QWidget* parent)
    : QWidget(parent),
      logo_(ResourcePaths::file(QStringLiteral("logo/logo2.png"))) {
    setWindowTitle(QStringLiteral("Final Project — Qt"));
    resize(800, 600);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    elapsed_.start();

    timer_.setTimerType(Qt::PreciseTimer);
    timer_.setInterval(30);

    connect(&timer_, &QTimer::timeout, this, [this] {
        const qint64 now = elapsed_.elapsed();

        // Catch up a short delay without letting a stalled event loop freeze UI.
        int steps = 0;
        while (nextStepMs_ <= now && steps < 3) {
            emit simulationStep(nextStepMs_);
            nextStepMs_ += 30;
            ++steps;
        }

        if (nextStepMs_ <= now) {
            nextStepMs_ = now + 30;
        }

        update();
    });

    timer_.start();
}

void GameWindow::paintEvent(QPaintEvent*) {
    QPainter painter(this);

    painter.fillRect(rect(), QColor(32, 36, 48));

    if (!logo_.isNull()) {
        const QSize size = logo_.size().scaled(
            width() * 3 / 4,
            height() / 2,
            Qt::KeepAspectRatio
        );

        const QRect destination(
            QPoint(
                (width() - size.width()) / 2,
                (height() - size.height()) / 2
            ),
            size
        );

        painter.drawImage(destination, logo_);
    } else {
        painter.setPen(Qt::white);
        painter.drawText(
            rect(),
            Qt::AlignCenter,
            QStringLiteral("Final Project")
        );
    }
}

void GameWindow::keyPressEvent(QKeyEvent* event) {
    input_.heldKeys.insert(event->key());

    if (event->key() == Qt::Key_Escape ||
        event->key() == Qt::Key_F4) {
        close();
    }

    event->accept();
}

void GameWindow::keyReleaseEvent(QKeyEvent* event) {
    if (!event->isAutoRepeat()) {
        input_.heldKeys.remove(event->key());
    }

    event->accept();
}

void GameWindow::mouseMoveEvent(QMouseEvent* event) {
    input_.mousePosition = event->position();
    event->accept();
}

void GameWindow::mousePressEvent(QMouseEvent* event) {
    input_.mousePosition = event->position();
    input_.heldMouseButtons = event->buttons();
    event->accept();
}

void GameWindow::mouseReleaseEvent(QMouseEvent* event) {
    input_.mousePosition = event->position();
    input_.heldMouseButtons = event->buttons();
    event->accept();
}

void GameWindow::focusOutEvent(QFocusEvent* event) {
    input_.releaseAll();
    QWidget::focusOutEvent(event);
}

} // namespace QtPort
