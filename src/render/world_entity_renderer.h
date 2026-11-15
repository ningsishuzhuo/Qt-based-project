#pragma once

#include <QSizeF>

#include <array>

class QImage;
class QPainter;

namespace QtPort {

struct GifClip;
struct GameState;
struct EnemyState;
struct AttackView;
struct DropState;
struct EffectView;

// Prepared sprite references are borrowed from AssetStore; never own or mutate
// combat state here. The enum ordering is defined by game_types.h.
struct EnemySpriteSet {
    const GifClip* idle = nullptr;
    const GifClip* walk = nullptr;
    const GifClip* roar = nullptr;
    const GifClip* jump = nullptr;
    const QImage* death = nullptr;
    qreal drawSize = 96.0;
};

struct WorldEntityAssets {
    std::array<EnemySpriteSet, 3> enemies;
    const GifClip* moonIdle = nullptr;
    const GifClip* moonWalk = nullptr;
    const GifClip* eliteBreak = nullptr;
    const QImage* playerBullet = nullptr;
    const QImage* loveBullet = nullptr;
    const QImage* sunSwordQi = nullptr;
    const QImage* minerBullet = nullptr;
    const QImage* bossBullet = nullptr;
    const QImage* iceSpike = nullptr;
    std::array<const QImage*, 4> drops{};
    const QImage* moonFireball = nullptr;
    const QImage* moonWave = nullptr;
    const QImage* moonCage = nullptr;
    const GifClip* sunSlash = nullptr;
    const QImage* sunShield = nullptr;
    const QImage* sunHalo = nullptr;
    const QImage* loveRecover = nullptr;
    const QImage* lovePurify = nullptr;
};

class WorldEntityRenderer final {
public:
    static qreal enemyFootDepth(const EnemyState& enemy,
                                const WorldEntityAssets& assets);
    static void drawEnemy(QPainter& painter, const GameState& state,
                          const EnemyState& enemy, const WorldEntityAssets& assets);
    static void drawAttack(QPainter& painter, const GameState& state,
                           const AttackView& attack, const WorldEntityAssets& assets);
    static void drawDrop(QPainter& painter, const GameState& state,
                         const DropState& drop, const WorldEntityAssets& assets);
    static int visibleSpikeCount(const EffectView& effect);
    static void drawEffect(QPainter& painter, const GameState& state,
                           const EffectView& effect, const WorldEntityAssets& assets,
                           int spikeIndex = -1);
};

} // namespace QtPort
