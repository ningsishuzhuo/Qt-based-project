#pragma once

#include "game/game_types.h"

#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QString>

class QPainter;

namespace QtPort {

namespace detail {
QImage removeMenuButtonBackground(const QImage& source);
}

class AssetStore;
struct GifClip;

// Presentation-only hit targets. Scene transitions remain the responsibility of SceneController.
enum class MenuHit {
    None,
    OpenCharacterSelect,
    OpenSettings,
    PreviousCharacter,
    NextCharacter,
    ConfirmCharacter,
    SettingsBack,
    SettingsPreviousPage,
    SettingsNextPage,
    BackgroundVolumeDown,
    BackgroundVolumeUp,
    GameVolumeDown,
    GameVolumeUp
};

enum class SettingsPanel {
    Controls,
    Volume
};

// Draws and hit-tests the legacy menu pages.
// It does not own AssetStore, scene state, audio playback, or GameSession.
// The AssetStore must outlive this object.
//
// All pointer coordinates must use the 800x600 logical canvas coordinate system.
class MenuPainter final {
public:
    explicit MenuPainter(AssetStore& assets);

    bool load(QString* error = nullptr);

    void drawMainMenu(
        QPainter& painter,
        const QPointF& pointerLogical = QPointF(-1.0, -1.0)) const;

    void drawCharacterSelect(
        QPainter& painter,
        CharacterId selectedCharacter,
        qint64 nowMs,
        qint64 characterAnimationStartedAtMs,
        const QPointF& pointerLogical = QPointF(-1.0, -1.0)) const;

    void drawSettings(
        QPainter& painter,
        SettingsPanel panel,
        int backgroundVolume,
        int gameVolume,
        const QPointF& pointerLogical = QPointF(-1.0, -1.0)) const;

    MenuHit hitTestMainMenu(const QPointF& pointerLogical) const;

    MenuHit hitTestCharacterSelect(const QPointF& pointerLogical) const;

    MenuHit hitTestSettings(
        const QPointF& pointerLogical,
        SettingsPanel panel) const;

    static QRectF mainMenuButtonRect(int index);
    static QRectF characterActionRect(int index);
    static QRectF settingsActionRect(int index);
    static QRectF settingsVolumeButtonRect(int index);

private:
    AssetStore& m_assets;

    const QImage* m_background = nullptr;
    QImage m_menuButtons[3];
    QImage m_menuHoverButtons[3];
    const QImage* m_portraits[3] = {nullptr, nullptr, nullptr};
    const QImage* m_characterIcons[3] = {nullptr, nullptr, nullptr};
    const GifClip* m_characterGifs[3] = {nullptr, nullptr, nullptr};

    QString m_fontFamily;
    bool m_loaded = false;
};

} // namespace QtPort