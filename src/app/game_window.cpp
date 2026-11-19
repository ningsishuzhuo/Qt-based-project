#include "game_window.h"

#include "platform/resource_paths.h"
#include "render/game_renderer.h"

#include <QCloseEvent>
#include <QEvent>
#include <QFocusEvent>
#include <QFont>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>

#include <algorithm>

namespace QtPort {
namespace {

constexpr qreal kLogicalWidth = 800.0;
constexpr qreal kLogicalHeight = 600.0;

} // namespace

GameWindow::GameWindow(QWidget *parent, LevelId launchLevel)
    : QWidget(parent),
      m_sceneController(launchLevel, &m_assets),
      m_ui(m_assets, [this](VolumeChannel channel, int delta) {
          adjustVolume(channel, delta);
      }),
      m_logo(ResourcePaths::file(QStringLiteral("logo/logo1.png"))) {

    setWindowTitle(QStringLiteral("Final Project — Qt"));
    resize(static_cast<int>(kLogicalWidth), static_cast<int>(kLogicalHeight));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    m_viewport.resize(size());

    // AssetStore must be alive before UiController loads its resources.
    if (!m_ui.load(&m_uiLoadError)) {
        m_lastError = m_uiLoadError;
    }

    m_elapsed.start();

    // Initialize the UI lifecycle from the authoritative scene.
    m_ui.enter(
        m_sceneController.scene(),
        m_sceneController.sceneEnteredAtMs());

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

bool GameWindow::event(QEvent *event) {
    // QWidget normally uses Tab for focus traversal, which can swallow the
    // original game's hold-to-view minimap key before keyPressEvent sees it.
    if (event->type() == QEvent::KeyPress ||
        event->type() == QEvent::KeyRelease) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Tab) {
            if (!key->isAutoRepeat()) {
                if (event->type() == QEvent::KeyPress)
                    m_input.keyPressed(key->key());
                else
                    m_input.keyReleased(key->key());
            }
            event->accept();
            return true;
        }
    }
    return QWidget::event(event);
}

void GameWindow::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.fillRect(rect(), QColor(32, 36, 48));

    if (m_viewport.scale() <= 0.0) {
        return;
    }

    painter.save();
    painter.setTransform(m_viewport.logicalToWindow());

    const UiContext context = makeUiContext(m_elapsed.elapsed());

    if (context.scene == SceneId::Logo) {
        if (!m_logo.isNull()) {
            const QSize imageSize = m_logo.size().scaled(
                static_cast<int>(kLogicalWidth * 3.0 / 4.0),
                static_cast<int>(kLogicalHeight / 2.0),
                Qt::KeepAspectRatio);

            const QRect destination(
                QPoint(
                    (static_cast<int>(kLogicalWidth) - imageSize.width()) / 2,
                    (static_cast<int>(kLogicalHeight) - imageSize.height()) / 2),
                imageSize);

            painter.drawImage(destination, m_logo);
        } else {
            painter.setPen(Qt::white);
            painter.drawText(
                QRectF(0.0, 0.0, kLogicalWidth, kLogicalHeight),
                Qt::AlignCenter,
                QStringLiteral("Final Project"));
        }
    } else if (context.scene == SceneId::Playing && m_sceneController.renderer() && m_sceneController.gameState()) {
        // Original minimap: hold Tab to display, release to close.
        m_sceneController.renderer()->draw(
            painter, *m_sceneController.gameState(),
            m_input.isDown(Qt::Key_Tab));
    } else if (context.scene == SceneId::Result) {
        // Render the final game state behind the outcome overlay.
        if (m_sceneController.renderer() && m_sceneController.gameState()) {
            m_sceneController.renderer()->draw(
                painter, *m_sceneController.gameState(), false);
        }
        painter.save();
        painter.fillRect(QRectF(0.0, 0.0, kLogicalWidth, kLogicalHeight),
                         QColor(0, 0, 0, 190));
        const bool victory = context.result.outcome == GameOutcome::Victory;
        QFont resultFont = painter.font();
        resultFont.setPixelSize(72);
        resultFont.setBold(true);
        painter.setFont(resultFont);
        painter.setPen(victory ? QColor(255, 220, 100) : QColor(255, 100, 100));
        painter.drawText(QRectF(0.0, 190.0, kLogicalWidth, 150.0),
                         Qt::AlignCenter,
                         victory ? QStringLiteral("VICTORY")
                                 : QStringLiteral("DEFEAT"));
        painter.restore();
    } else {
        m_ui.draw(painter, context);
    }

    // Resource loading errors remain visible instead of leaving a blank page.
    if (!m_uiLoadError.isEmpty() &&
        context.scene != SceneId::Logo) {

        painter.save();
        painter.setPen(QColor(255, 100, 100));
        painter.drawText(
            QRectF(20.0, 550.0, 760.0, 35.0),
            Qt::AlignCenter,
            m_uiLoadError);
        painter.restore();
    }

    if (!m_lastError.isEmpty() && m_uiLoadError.isEmpty() && context.scene != SceneId::Logo) {
        painter.setPen(Qt::red);
        painter.drawText(QRectF(20, 550, 760, 35), Qt::AlignCenter, m_lastError);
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

bool GameWindow::requestScene(
    const SceneRequest &request,
    qint64 nowMs,
    QString *error) {

    const SceneId before = m_sceneController.scene();
    QString requestError;

    if (!m_sceneController.request(request, nowMs, &requestError)) {
        if (before == SceneId::CharacterSelect &&
            request.kind == SceneRequestKind::StartGame) {
            m_lastError.clear();
            m_ui.setRequestError(requestError);
        } else {
            m_lastError = requestError;
        }

        if (error) {
            *error = requestError;
        }

        update();
        return false;
    }

    m_lastError.clear();
    if (error) {
        error->clear();
    }

    const SceneId after = m_sceneController.scene();

    if (after != before) {
        synchronizeUiScene(before, nowMs);
        m_input.releaseAll();
    }

    if (m_sceneController.quitRequested()) {
        m_input.releaseAll();
        close();
    }

    update();
    return true;
}

void GameWindow::advanceSimulation(qint64 nowMs) {
    QString error;

    const SceneId before = m_sceneController.scene();
    const InputFrame frame = m_input.takeFrame();

    const bool succeeded =
        m_sceneController.step(frame, nowMs, &error);

    if (!succeeded) {
        m_lastError = error;
    }

    const SceneId after = m_sceneController.scene();

    if (after != before) {
        synchronizeUiScene(before, nowMs);
        m_input.releaseAll();
    } else if (m_sceneController.quitRequested()) {
        m_input.releaseAll();
    } else if (succeeded) {
        const UiContext context = makeUiContext(nowMs);

        m_ui.update(context);

        const std::vector<SceneRequest> requests =
            m_ui.handleInput(frame, context);

        // UiController currently produces at most one request per frame.
        if (!requests.empty()) {
            requestScene(requests.front(), nowMs);
        }
    }

    // Do not deliver an input frame if this logical step changed scenes
    // or requested application exit.
    if (succeeded &&
        m_sceneController.scene() == before &&
        !m_sceneController.quitRequested()) {
        emit simulationInput(frame, nowMs);
    }

    emit simulationStep(nowMs);

    if (m_sceneController.quitRequested()) {
        close();
    }
}

LogicalPoint GameWindow::logicalPoint(
    const QPointF &windowPosition) const {

    return m_viewport.toLogical(windowPosition);
}

UiContext GameWindow::makeUiContext(qint64 nowMs) const {
    UiContext context;

    context.scene = m_sceneController.scene();
    context.sceneEnteredAtMs = m_sceneController.sceneEnteredAtMs();
    context.nowMs = nowMs;
    context.result = m_sceneController.result();
    context.volumes = m_volumes;

    return context;
}

void GameWindow::synchronizeUiScene(
    SceneId previousScene,
    qint64 /* nowMs */) {

    m_ui.leave(previousScene);

    m_ui.enter(
        m_sceneController.scene(),
        m_sceneController.sceneEnteredAtMs());
}

void GameWindow::adjustVolume(
    VolumeChannel channel,
    int delta) {

    int *value = channel == VolumeChannel::Background
        ? &m_volumes.background
        : &m_volumes.battle;

    *value = std::clamp(*value + delta, 0, 10);
}

} // namespace QtPort
