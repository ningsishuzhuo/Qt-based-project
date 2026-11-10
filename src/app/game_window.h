#pragma once

#include "platform/input_state.h"
#include "render/asset_store.h"
#include "ui/ui_controller.h"

#include <QElapsedTimer>
#include <QImage>
#include <QTimer>
#include <QWidget>

#include <vector>

namespace QtPort {

class GameWindow final : public QWidget {
    Q_OBJECT

public:
    explicit GameWindow(QWidget* parent = nullptr);

    const InputState& inputState() const { return input_; }
    bool hasLogo() const { return !logo_.isNull(); }

signals:
    void simulationStep(qint64 nowMs);

    // 将开始游戏等请求交给外部场景集成层处理。
    // GameWindow 不负责创建或修改 GameSession。
    void sceneRequestRequested(QtPort::SceneRequest request);

protected:
    void paintEvent(QPaintEvent* event) override;

    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;

    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

    void focusOutEvent(QFocusEvent* event) override;

private:
    LogicalPoint toLogicalPoint(const QPointF& widgetPosition) const;

    UiContext makeUiContext(qint64 nowMs) const;

    void processInput(qint64 nowMs);
    void processRequests(const std::vector<SceneRequest>& requests,
                         qint64 nowMs);

    void transitionTo(SceneId scene, qint64 nowMs);

    InputState input_;

    // AssetStore 必须先于 UiController 构造，并且晚于它析构。
    AssetStore assets_;
    UiController uiController_;

    QImage logo_;
    QString assetError_;

    SceneId currentScene_ = SceneId::Logo;
    qint64 sceneEnteredAtMs_ = 0;

    bool startRequestEmitted_ = false;

    QElapsedTimer elapsed_;
    QTimer timer_;

    qint64 nextStepMs_ = 30;
};

} // namespace QtPort