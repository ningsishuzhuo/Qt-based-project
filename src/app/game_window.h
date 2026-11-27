#pragma once

#include "app/scene_controller.h"
#include "audio/audio_service.h"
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
    explicit GameWindow(
        QWidget *parent = nullptr,
        LevelId launchLevel = LevelId::Icefield);

    const InputState &inputState() const { return m_input; }
    const SceneController &sceneController() const { return m_sceneController; }
    const ViewportTransform &viewportTransform() const { return m_viewport; }
    bool hasLogo() const { return !m_logoFrames[0].isNull(); }

    bool requestScene(
        const SceneRequest &request,
        qint64 nowMs,
        QString *error = nullptr);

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
    void synchronizeMusic();

    void adjustVolume(VolumeChannel channel, int delta);

    InputState m_input;
    ViewportTransform m_viewport;

    // Declared first so m_timer, m_ui, m_sceneController and m_audio are
    // destroyed before the assets they may borrow.
    AssetStore m_assets;

    // AudioService owns music playback and volume settings.
    AudioService m_audio;
    MusicTrack m_musicTrack = MusicTrack::None;

    SceneController m_sceneController;
    UiController m_ui;

    QImage m_logoFrames[3];
    int m_logoFrameIndex = 0;

    QElapsedTimer m_elapsed;
    QTimer m_timer;

    qint64 m_nextStepMs = 30;

    QString m_lastError;
    QString m_uiLoadError;
    QString m_resultFontFamily;
};

} // namespace QtPort