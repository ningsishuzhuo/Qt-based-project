#pragma once

#include "game/level/level_definition.h"
#include "render/hud_renderer.h"
#include "render/world_entity_renderer.h"

#include <QRectF>
#include <QString>

#include <array>

#include <map>

class QImage;
class QPainter;

namespace QtPort {

class AssetStore;
struct GifClip;
struct GameState;
struct ActorPose;
struct EffectView;

// Per-character animation references, borrowed from AssetStore.
struct CharacterVisualAssets {
    const GifClip* idle = nullptr;
    const GifClip* walk = nullptr;
    const GifClip* attack = nullptr;
    const QImage* death = nullptr;
};

// Presentation entry point. SceneController owns this object per game;
// the referenced AssetStore is shared across games and must outlive it.
class GameRenderer final {
public:
    explicit GameRenderer(AssetStore& assets);

    // Prepare Icefield resources transactionally. On failure the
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
        // B-04 playable characters: Moon, Sun, Love.
        std::array<CharacterVisualAssets, 3> characters{};
        const QImage* moonFireballAura = nullptr;
        const QImage* loveCross = nullptr;
        const QImage* loveParticle = nullptr;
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
        HudAssets hud;
        WorldEntityAssets entities;
        std::map<ObstacleKind, const QImage*> obstacles;
    };

    void drawGround(QPainter& painter, const GameState& state) const;
    void drawEffects(QPainter& painter, const GameState& state) const;
    void drawWorldSorted(QPainter& painter, const GameState& state) const;
    void drawHud(QPainter& painter, const GameState& state) const;
    void drawCharacterEffect(QPainter& painter, const GameState& state,
                             const EffectView& effect) const;

    AssetStore& m_assets; // borrowed; never cleared or destroyed here
    PreparedAssets m_preparedAssets;
    QRectF m_worldBounds;
    QRectF m_playableBounds;
    CharacterId m_character = CharacterId::Moon;
    LevelId m_levelId = LevelId::IcefieldMinimal;
    bool m_isPrepared = false;
};

} // namespace QtPort
