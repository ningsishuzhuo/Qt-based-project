#include "game_window.h"

#include "platform/resource_paths.h"

#include <QColor>
#include <QFocusEvent>
#include <QFont>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

namespace QtPort {

GameWindow::GameWindow(QWidget* parent)
    : QWidget(parent),
      uiController_(assets_),
      logo_(ResourcePaths::file(QStringLiteral("logo/logo1.png"))) {

    setWindowTitle(QStringLiteral("Final Project — Qt"));
    resize(800, 600);

    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    // 加载菜单资源。
    if (!uiController_.load(&assetError_)) {
        if (assetError_.isEmpty()) {
            assetError_ = QStringLiteral("菜单资源加载失败。");
        }
    }

    elapsed_.start();

    currentScene_ = SceneId::Logo;
    sceneEnteredAtMs_ = 0;
    uiController_.enter(currentScene_, sceneEnteredAtMs_);

    timer_.setTimerType(Qt::PreciseTimer);
    timer_.setInterval(30);

    connect(&timer_, &QTimer::timeout, this, [this] {
        const qint64 now = elapsed_.elapsed();

        // 保留原来的模拟步进逻辑。
        int steps = 0;

        while (nextStepMs_ <= now && steps < 3) {
            emit simulationStep(nextStepMs_);
            nextStepMs_ += 30;
            ++steps;
        }

        if (nextStepMs_ <= now) {
            nextStepMs_ = now + 30;
        }

        // 处理本帧输入。
        processInput(now);

        // 更新当前页面。
        const UiContext context = makeUiContext(now);
        const std::vector<SceneRequest> requests =
            uiController_.update(context);

        processRequests(requests, now);

        update();
    });

    timer_.start();
}

LogicalPoint GameWindow::toLogicalPoint(
    const QPointF& widgetPosition) const {

    const bool inside =
        rect().contains(widgetPosition.toPoint()) &&
        width() > 0 &&
        height() > 0;

    if (width() <= 0 || height() <= 0) {
        return {QPointF(-1.0, -1.0), false};
    }

    const QPointF logicalPosition(
        widgetPosition.x() * 800.0 / width(),
        widgetPosition.y() * 600.0 / height());

    return {logicalPosition, inside};
}

UiContext GameWindow::makeUiContext(qint64 nowMs) const {
    UiContext context;

    context.scene = currentScene_;
    context.sceneEnteredAtMs = sceneEnteredAtMs_;
    context.nowMs = nowMs;

    return context;
}

void GameWindow::processInput(qint64 nowMs) {
    const InputFrame frame = input_.takeFrame();
    const UiContext context = makeUiContext(nowMs);

    const std::vector<SceneRequest> requests =
        uiController_.handleInput(frame, context);

    processRequests(requests, nowMs);
}

void GameWindow::processRequests(
    const std::vector<SceneRequest>& requests,
    qint64 nowMs) {

    for (const SceneRequest& request : requests) {
        switch (request.kind) {

        case SceneRequestKind::OpenCharacterSelect:
            transitionTo(SceneId::CharacterSelect, nowMs);
            break;

        case SceneRequestKind::OpenSettings:
            transitionTo(SceneId::Settings, nowMs);
            break;

        case SceneRequestKind::BackToMenu:
            transitionTo(SceneId::MainMenu, nowMs);
            break;

        case SceneRequestKind::StartGame:
            // 开始游戏请求只转发，不在这里创建 GameSession。
            // 每次进入选角页面最多发送一次，避免重复点击。
            if (request.character.has_value() &&
                !startRequestEmitted_) {

                startRequestEmitted_ = true;
                emit sceneRequestRequested(request);
            }
            break;

        case SceneRequestKind::Restart:
            emit sceneRequestRequested(request);
            break;

        case SceneRequestKind::Quit:
            emit sceneRequestRequested(request);
            close();
            return;
        }
    }
}

void GameWindow::transitionTo(SceneId scene, qint64 nowMs) {
    if (currentScene_ == scene) {
        return;
    }

    uiController_.leave(currentScene_);

    currentScene_ = scene;
    sceneEnteredAtMs_ = nowMs;

    if (scene == SceneId::CharacterSelect) {
        startRequestEmitted_ = false;
    }

    uiController_.enter(currentScene_, sceneEnteredAtMs_);
}

void GameWindow::paintEvent(QPaintEvent*) {
    QPainter painter(this);

    painter.fillRect(rect(), QColor(32, 36, 48));

    // 所有 UI 绘制统一使用 800×600 逻辑画布。
    painter.save();
    painter.scale(
        static_cast<qreal>(width()) / 800.0,
        static_cast<qreal>(height()) / 600.0);

    if (currentScene_ == SceneId::Logo) {
        if (!logo_.isNull()) {
            const QSize size = logo_.size().scaled(
                600,
                300,
                Qt::KeepAspectRatio);

            const QRect destination(
                QPoint(
                    (800 - size.width()) / 2,
                    (600 - size.height()) / 2),
                size);

            painter.drawImage(destination, logo_);
        } else {
            painter.setPen(Qt::white);
            painter.drawText(
                QRectF(0.0, 0.0, 800.0, 600.0),
                Qt::AlignCenter,
                QStringLiteral("Final Project"));
        }
    } else {
        const UiContext context =
            makeUiContext(elapsed_.isValid() ? elapsed_.elapsed() : 0);

        uiController_.draw(painter, context);
    }

    // 显示菜单资源加载错误，便于发现资源问题。
    if (!assetError_.isEmpty()) {
        painter.save();

        QFont font = painter.font();
        font.setPointSize(12);
        font.setBold(true);

        painter.setFont(font);
        painter.setPen(QColor(255, 80, 80));

        painter.drawText(
            QRectF(20.0, 560.0, 760.0, 30.0),
            Qt::AlignCenter,
            assetError_);

        painter.restore();
    }

    painter.restore();
}

void GameWindow::keyPressEvent(QKeyEvent* event) {
    if (!event->isAutoRepeat()) {
        input_.keyPressed(event->key());
    }

    if (event->key() == Qt::Key_Escape ||
        event->key() == Qt::Key_F4) {
        close();
    }

    event->accept();
}

void GameWindow::keyReleaseEvent(QKeyEvent* event) {
    if (!event->isAutoRepeat()) {
        input_.keyReleased(event->key());
    }

    event->accept();
}

void GameWindow::mouseMoveEvent(QMouseEvent* event) {
    input_.mouseMoved(toLogicalPoint(event->position()));
    event->accept();
}

void GameWindow::mousePressEvent(QMouseEvent* event) {
    input_.mousePressed(
        event->button(),
        toLogicalPoint(event->position()));

    event->accept();
}

void GameWindow::mouseReleaseEvent(QMouseEvent* event) {
    input_.mouseReleased(
        event->button(),
        toLogicalPoint(event->position()));

    event->accept();
}

void GameWindow::focusOutEvent(QFocusEvent* event) {
    input_.focusLost();
    QWidget::focusOutEvent(event);
}

} // namespace QtPort