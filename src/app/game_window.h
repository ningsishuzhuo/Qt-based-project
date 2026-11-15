#pragma once

#include "app/scene_controller.h"
#include "audio/audio_types.h"
#include "platform/input_state.h"
#include "platform/viewport_transform.h"
#include "render/asset_store.h"
#include "ui/ui_controller.h"

#include <QElapsedTimer>
#include <QImage>
#include <QTimer>
#include <QWidget>

namespace QtPort {

class GameWindow final : public QWidget {
    Q_OBJECT

  public:
    explicit GameWindow(QWidget *parent = nullptr, LevelId launchLevel = LevelId::Icefield);

    const InputState &inputState() const { return m_input; }
    const SceneController &sceneController() const { return m_sceneController; }
    const ViewportTransform &viewportTransform() const { return m_viewport; }
    bool hasLogo() const { return !m_logo.isNull(); }
    bool requestScene(const SceneRequest &request, qint64 nowMs, QString *error = nullptr);

  signals:
    // One simulation step per signal, with a monotonic timestamp in ms.
    void simulationStep(qint64 nowMs);
    // Delivered once per unchanged logical step. Consumers must not take the frame again.
    void simulationInput(QtPort::InputFrame input, qint64 nowMs);

  protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

  private:
    friend struct GameWindowTestAccess;
    void advanceSimulation(qint64 nowMs);
    LogicalPoint logicalPoint(const QPointF &windowPosition) const;
    UiContext makeUiContext(qint64 nowMs) const;
    void synchronizeUiScene(SceneId previousScene, qint64 nowMs);
    void adjustVolume(VolumeChannel channel, int delta);

    InputState m_input;
    ViewportTransform m_viewport;

    // AssetStore must outlive UiController because MenuPainter references it.
    AssetStore m_assets;
    SceneController m_sceneController;
    VolumeSettings m_volumes;
    UiController m_ui;

    QImage m_logo;
    QElapsedTimer m_elapsed;
    QTimer m_timer;
    qint64 m_nextStepMs = 30;
    QString m_lastError;
    QString m_uiLoadError;
};

} // namespace QtPort
