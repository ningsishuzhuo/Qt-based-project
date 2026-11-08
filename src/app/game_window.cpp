#include "game_window.h"

#include "platform/resource_paths.h"

#include <QCloseEvent>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>

namespace QtPort {
namespace {

constexpr qreal kLogicalWidth = 800.0;
constexpr qreal kLogicalHeight = 600.0;

} // namespace

GameWindow::GameWindow(QWidget *parent)
    : QWidget(parent), m_logo(ResourcePaths::file(QStringLiteral("logo/logo1.png"))) {
    setWindowTitle(QStringLiteral("Final Project — Qt"));
    resize(static_cast<int>(kLogicalWidth), static_cast<int>(kLogicalHeight));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    m_viewport.resize(size());

    m_elapsed.start();
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(30);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        const qint64 nowMs = m_elapsed.elapsed();

        // Catch up briefly without allowing a stalled event loop to freeze the UI.
        int steps = 0;
        while (m_nextStepMs <= nowMs && steps < 3) {
            advanceSimulation(m_nextStepMs);
            m_nextStepMs += 30;
            ++steps;
        }
        if (m_nextStepMs <= nowMs) {
            m_nextStepMs = nowMs + 30;
        }
        update();
    });
    m_timer.start();
}

void GameWindow::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.fillRect(rect(), QColor(32, 36, 48));
    if (m_viewport.scale() <= 0.0) {
        return;
    }

    painter.save();
    painter.setTransform(m_viewport.logicalToWindow());
    if (!m_logo.isNull()) {
        const QSize size = m_logo.size().scaled(static_cast<int>(kLogicalWidth * 3.0 / 4.0),
                                                static_cast<int>(kLogicalHeight / 2.0), Qt::KeepAspectRatio);
        const QRect destination(QPoint((static_cast<int>(kLogicalWidth) - size.width()) / 2,
                                       (static_cast<int>(kLogicalHeight) - size.height()) / 2),
                                size);
        painter.drawImage(destination, m_logo);
    } else {
        painter.setPen(Qt::white);
        painter.drawText(QRectF(0.0, 0.0, kLogicalWidth, kLogicalHeight), Qt::AlignCenter,
                         QStringLiteral("Final Project"));
    }
    painter.restore();
}

void GameWindow::keyPressEvent(QKeyEvent *event) {
    if (!event->isAutoRepeat()) {
        m_input.keyPressed(event->key());
    }
    event->accept();
}

void GameWindow::keyReleaseEvent(QKeyEvent *event) {
    if (!event->isAutoRepeat()) {
        m_input.keyReleased(event->key());
    }
    event->accept();
}

void GameWindow::mouseMoveEvent(QMouseEvent *event) {
    m_input.mouseMoved(logicalPoint(event->position()));
    event->accept();
}

void GameWindow::mousePressEvent(QMouseEvent *event) {
    m_input.mousePressed(event->button(), logicalPoint(event->position()));
    event->accept();
}

void GameWindow::mouseReleaseEvent(QMouseEvent *event) {
    m_input.mouseReleased(event->button(), logicalPoint(event->position()));
    event->accept();
}

void GameWindow::focusOutEvent(QFocusEvent *event) {
    m_input.focusLost();
    QWidget::focusOutEvent(event);
}

void GameWindow::resizeEvent(QResizeEvent *event) {
    m_viewport.resize(event->size());
    QWidget::resizeEvent(event);
}

void GameWindow::closeEvent(QCloseEvent *event) {
    m_timer.stop();
    m_input.releaseAll();
    event->accept();
}

bool GameWindow::requestScene(const SceneRequest &request, qint64 nowMs, QString *error) {
    const SceneId before = m_sceneController.scene();
    if (!m_sceneController.request(request, nowMs, error)) {
        return false;
    }
    if (m_sceneController.scene() != before || m_sceneController.quitRequested()) {
        m_input.releaseAll();
    }
    if (m_sceneController.quitRequested()) {
        close();
    }
    return true;
}

void GameWindow::advanceSimulation(qint64 nowMs) {
    QString error;
    const SceneId before = m_sceneController.scene();
    const InputFrame frame = m_input.takeFrame();
    const bool succeeded = m_sceneController.step(frame, nowMs, &error);
    if (!succeeded) {
        m_lastError = error;
    }
    if (m_sceneController.scene() != before || m_sceneController.quitRequested()) {
        m_input.releaseAll();
    } else if (succeeded) {
        emit simulationInput(frame, nowMs);
    }
    emit simulationStep(nowMs);

    if (m_sceneController.quitRequested()) {
        close();
    }
}

LogicalPoint GameWindow::logicalPoint(const QPointF &windowPosition) const {
    return m_viewport.toLogical(windowPosition);
}

} // namespace QtPort
