#pragma once

#include "app/scene_types.h"
#include "audio/audio_types.h"
#include "platform/input_state.h"
#include "ui/menu_painter.h"

#include <QPointF>
#include <QString>

#include <functional>
#include <optional>
#include <vector>

class QPainter;

namespace QtPort {

using VolumeAdjuster = std::function<void(VolumeChannel channel, int delta)>;

class AssetStore;

class UiController final {
public:
    explicit UiController(AssetStore& assets, VolumeAdjuster volumeAdjuster = {});

    bool load(QString* error = nullptr);

    void enter(SceneId scene, qint64 nowMs);
    void leave(SceneId scene);

    std::vector<SceneRequest> update(const UiContext& context);

    std::vector<SceneRequest> handleInput(
        const InputFrame& input,
        const UiContext& context);

    void draw(QPainter& painter, const UiContext& context) const;

    // Receives the result of a scene request from GameWindow.
    void setRequestError(const QString& error);
    void clearRequestError();

    CharacterId selectedCharacter() const { return m_selectedCharacter; }
    QString errorMessage() const { return m_errorMessage; }
    SettingsPanel settingsPanel() const { return m_settingsPanel; }
    MenuHit hoveredHit() const { return m_hoveredHit; }
    MenuHit pressedHit() const { return m_pressedHit; }
    VolumeSettings displayedVolumes() const { return m_volumes; }

private:
    MenuHit hitTest(SceneId scene, const QPointF& pointerLogical) const;

    std::optional<SceneRequest> activate(MenuHit hit, qint64 nowMs);

    void synchronizeVolumes(const VolumeSettings& contextVolumes);
    void adjustVolume(VolumeChannel channel, int delta);
    void ensureEntered(const UiContext& context);

    MenuPainter m_painter;
    VolumeAdjuster m_volumeAdjuster;

    // UI lifecycle tracking only. SceneController remains authoritative.
    SceneId m_activeScene = SceneId::Logo;
    bool m_hasEntered = false;

    CharacterId m_selectedCharacter = CharacterId::Moon;
    QString m_errorMessage;

    qint64 m_characterAnimationStartedAtMs = 0;
    SettingsPanel m_settingsPanel = SettingsPanel::Controls;

    MenuHit m_hoveredHit = MenuHit::None;
    MenuHit m_pressedHit = MenuHit::None;

    QPointF m_pointerLogical = QPointF(-1.0, -1.0);
    bool m_pointerInside = false;

    VolumeSettings m_volumes;
    VolumeSettings m_lastContextVolumes;
    bool m_hasVolumeContext = false;
};

} // namespace QtPort