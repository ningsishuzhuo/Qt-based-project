#pragma once

#include "game/level/level_definition.h"

#include <QRectF>
#include <QString>

#include <map>

class QImage;
class QPainter;

namespace QtPort {

class AssetStore;
struct GifClip;
struct GameState;

// B-02 public entry point. SceneController owns this object per game;
// the referenced AssetStore is shared across games and must outlive it.
class GameRenderer final {
public:
    explicit GameRenderer(AssetStore& assets);

    // Prepare minimal Icefield resources transactionally. On failure the
    // previous configuration and resource references remain unchanged.
    bool prepare(CharacterId character,
                 const LevelDefinition& level,
                 QString* error = nullptr);

    // Pure presentation: never changes GameState or advances simulation.
    // The caller has already applied ViewportTransform::logicalToWindow().
    void draw(QPainter& painter,
              const GameState& state,
              bool showMinimap) const;

    // Forget per-game display data; retain prepared assets and configuration.
    void reset();

private:
    struct PreparedAssets {
        const GifClip* moonIdle = nullptr;
        const GifClip* moonWalk = nullptr;
        const QImage* moonDeath = nullptr;
        const GifClip* minerIdle = nullptr;
        const GifClip* minerWalk = nullptr;
        const QImage* minerDeath = nullptr;
        const QImage* playerBullet = nullptr;
        const QImage* minerBullet = nullptr;
        const QImage* iceWall = nullptr;
        const QImage* moonRainAimCircle = nullptr;
        const QImage* moonRainArrow = nullptr;
        const GifClip* torch = nullptr;
        std::map<ObstacleKind, const QImage*> obstacles;
    };

    void drawGround(QPainter& painter, const GameState& state) const;
    void drawEffects(QPainter& painter, const GameState& state) const;
    void drawWorldSorted(QPainter& painter, const GameState& state) const;
    void drawHud(QPainter& painter, const GameState& state) const;

    AssetStore& m_assets; // borrowed; never cleared or destroyed here
    PreparedAssets m_preparedAssets;
    QRectF m_worldBounds;
    QRectF m_playableBounds;
    CharacterId m_character = CharacterId::Moon;
    LevelId m_levelId = LevelId::IcefieldMinimal;
    bool m_isPrepared = false;
};

} // namespace QtPort
