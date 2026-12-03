#include "game_renderer.h"

#include "game/game_state.h"
#include "platform/viewport_transform.h"
#include "render/asset_store.h"
#include "render/hud_renderer.h"
#include "render/minimap_renderer.h"
#include "render/sprite_draw.h"
#include "render/world_entity_renderer.h"

#include <QColor>
#include <QFont>
#include <QImage>
#include <QPainter>
#include <QPen>
#include <QSize>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace QtPort {
namespace {

void drawAtWorldCenter(QPainter& painter,
                       const QImage& image,
                       const QPointF& worldCenter,
                       const QSizeF& logicalSize,
                       const CameraState& camera,
                       bool mirrorX = false,
                       qreal rotationDegrees = 0.0,
                       qreal opacity = 1.0) {
    if (image.isNull() || logicalSize.isEmpty()) {
        return;
    }
    const QPointF center = worldToLogical(worldCenter, camera);
    const QRectF destination(center.x() - logicalSize.width() / 2.0,
                             center.y() - logicalSize.height() / 2.0,
                             logicalSize.width(), logicalSize.height());
    drawSprite(painter, image,
               SpriteDraw{QRect{}, destination, mirrorX, rotationDegrees, opacity});
}

QRectF worldRectToLogical(const QRectF& rect, const CameraState& camera) {
    return QRectF(worldToLogical(rect.topLeft(), camera), rect.size());
}


unsigned int hashTile(int tileX, int tileY) {
    const unsigned int x = static_cast<unsigned int>(tileX);
    const unsigned int y = static_cast<unsigned int>(tileY);
    unsigned int hash = x * 73856093u;
    hash ^= y * 19349663u;
    hash ^= (x + y) * 83492791u;
    return hash;
}

float hash01(unsigned int key) {
    unsigned int value = key * 747796405u + 2891336453u;
    value = ((value >> ((value >> 28u) + 4u)) ^ value) * 277803737u;
    value = (value >> 22u) ^ value;
    return static_cast<float>(value & 0x00FFFFFFu) /
           static_cast<float>(0x01000000u);
}

int floorDiv(int value, int divisor) {
    if (divisor <= 0) {
        return 0;
    }
    if (value >= 0) {
        return value / divisor;
    }
    return -(((-value) + divisor - 1) / divisor);
}

QColor iceGroundTileColor(unsigned int hash) {
    static const std::array<QColor, 6> palette = {
        QColor(188, 206, 214), QColor(176, 197, 206),
        QColor(166, 190, 201), QColor(157, 183, 196),
        QColor(148, 176, 191), QColor(198, 214, 222)
    };
    return palette[hash % palette.size()];
}

QColor iceGroundAccentColor(unsigned int hash) {
    static const std::array<QColor, 5> palette = {
        QColor(131, 168, 185), QColor(143, 177, 193),
        QColor(120, 156, 175), QColor(204, 220, 227),
        QColor(154, 186, 200)
    };
    return palette[(hash >> 20u) % palette.size()];
}

void drawMoonChargeCountdown(QPainter& painter, const GameState& state) {
    if (!state.player.charging || !state.player.chargeStartedAtMs) {
        return;
    }

    constexpr qint64 kChargeDurationMs = 2500;
    constexpr int kBoxCount = 5;
    constexpr qreal kBoxSize = 12.0;
    constexpr qreal kBoxGap = 9.0;
    constexpr qreal kPlayerDrawSize = 96.0;
    constexpr qreal kTotalWidth =
        kBoxCount * kBoxSize + (kBoxCount - 1) * kBoxGap;

    const qint64 elapsed = std::clamp(
        state.nowMs - *state.player.chargeStartedAtMs,
        qint64(0), kChargeDurationMs);
    const int filledCount = static_cast<int>(
        elapsed * kBoxCount / kChargeDurationMs);

    const QPointF playerCenter =
        worldToLogical(state.player.pose.worldPosition, state.camera);
    const qreal baseX = playerCenter.x() - kPlayerDrawSize / 2.0 +
                        (kPlayerDrawSize - kTotalWidth) / 2.0;
    const qreal baseY = playerCenter.y() - kPlayerDrawSize / 2.0 - 26.0;

    painter.save();
    for (int index = 0; index < kBoxCount; ++index) {
        const QRectF box(baseX + index * (kBoxSize + kBoxGap),
                         baseY, kBoxSize, kBoxSize);
        if (index < filledCount) {
            painter.fillRect(box, QColor(146, 92, 240));
            painter.setPen(QPen(QColor(Qt::white), 1.0));
        } else {
            painter.setPen(QPen(QColor(152, 72, 234), 1.0));
        }
        painter.drawRect(box);
    }
    painter.restore();
}

QString obstacleImagePath(ObstacleKind kind) {
    switch (kind) {
    case ObstacleKind::Rock:
        return QStringLiteral("character/冰原/item/冰原大石头.png");
    case ObstacleKind::Minecart:
        return QStringLiteral("character/冰原/item/冰原矿车.png");
    case ObstacleKind::BrokenMinecart:
        return QStringLiteral("character/冰原/item/冰原损坏的矿车.png");
    case ObstacleKind::OreWall:
        return QStringLiteral("character/冰原/item/冰原矿石墙壁.png");
    case ObstacleKind::IceWall:
        return QStringLiteral("character/冰原/item/冰原墙壁.png");
    case ObstacleKind::Rail:
        return QStringLiteral("character/冰原/item/冰原铁轨.png");
    case ObstacleKind::Crate:
        return QStringLiteral("character/冰原/item/冰原箱子.png");
    case ObstacleKind::Torch:
        return {};
    }
    return {};
}


// Maintain original aspect ratio for large character sprite canvases.
QSizeF fittedSize(const QSize& source, qreal maxWidth, qreal maxHeight) {
    if (source.width() <= 0 || source.height() <= 0) return {};
    const qreal scale = std::min({qreal(1.0),
                                   maxWidth / source.width(),
                                   maxHeight / source.height()});
    return QSizeF(source.width() * scale, source.height() * scale);
}

std::size_t characterIndex(CharacterId character) {
    return static_cast<std::size_t>(character);
}

const GifClip* characterClipForAction(const CharacterVisualAssets& assets,
                                       ActorAction action) {
    switch (action) {
    case ActorAction::Walk:
    case ActorAction::Dash:
        return assets.walk ? assets.walk : assets.idle;
    case ActorAction::AttackWindup:
    case ActorAction::Attack:
    case ActorAction::Cast:
    case ActorAction::Slam:
        return assets.attack ? assets.attack : assets.idle;
    default:
        return assets.idle;
    }
}

const QImage* characterFrame(const CharacterVisualAssets& assets,
                              const ActorPose& pose, qint64 nowMs, bool dead) {
    if (dead) return assets.death;
    const GifClip* clip = characterClipForAction(assets, pose.action);
    return clip ? &frameAt(*clip, nowMs, pose.actionStartedAtMs) : nullptr;
}

QSizeF effectSize(const EffectView& effect, const QSizeF& fallback) {
    if (effect.worldSize.width() > 0 && effect.worldSize.height() > 0)
        return effect.worldSize;
    if (effect.radius > 0) return QSizeF(effect.radius * 2, effect.radius * 2);
    return fallback;
}

bool isCharacterEffect(EffectKind kind) {
    switch (kind) {
    case EffectKind::DashAfterimage:
    case EffectKind::SunSlash:
    case EffectKind::SunCriticalHalo:
    case EffectKind::SunShield:
    case EffectKind::MoonFireball:
    case EffectKind::MoonWave:
    case EffectKind::MoonCage:
    case EffectKind::LoveRecover:
    case EffectKind::LovePurify:
    case EffectKind::ArmorBreak:
        return true;
    default:
        return false;
    }
}

} // namespace

GameRenderer::GameRenderer(AssetStore& assets) : m_assets(assets) {}

bool GameRenderer::prepare(CharacterId character,
                           const LevelDefinition& level,
                           QString* error) {
    if ((character != CharacterId::Moon &&
         character != CharacterId::Sun &&
         character != CharacterId::Love) ||
        (level.id != LevelId::IcefieldMinimal && level.id != LevelId::Icefield)) {
        if (error) *error = QStringLiteral("Unsupported character or level");
        return false;
    }
    if (level.worldBounds.isEmpty() || level.playableBounds.isEmpty() ||
        !level.worldBounds.contains(level.playableBounds)) {
        if (error) {
            *error = QStringLiteral("Icefield has invalid map boundaries");
        }
        return false;
    }

    // All writes are made to a temporary resource bundle. Cached resources
    // may stay in AssetStore when loading fails, but active references do not
    // change until every required asset has loaded successfully.
    PreparedAssets candidate;
    auto requireGif = [&](const QString& path, const GifClip*& target) {
        QString cause;
        target = m_assets.loadGif(path, &cause);
        if (!target && error) {
            *error = QStringLiteral("Could not load GIF %1: %2").arg(path, cause);
        }
        return target != nullptr;
    };
    auto requireImage = [&](const QString& path, Transparency transparency,
                            const QImage*& target) {
        QString cause;
        target = m_assets.loadImage(path, transparency, &cause);
        if (!target && error) {
            *error = QStringLiteral("Could not load PNG %1: %2").arg(path, cause);
        }
        return target != nullptr;
    };

    if (!requireGif(QStringLiteral("character/月神/月神.gif"), candidate.moonIdle) ||
        !requireGif(QStringLiteral("character/月神/月神行走.gif"), candidate.moonWalk) ||
        !requireImage(QStringLiteral("character/月神/月神死亡.png"),
                      Transparency::Alpha, candidate.moonDeath) ||
        !requireGif(QStringLiteral("character/冰原/矿工/精英矿工待机.gif"),
                    candidate.minerIdle) ||
        !requireGif(QStringLiteral("character/冰原/矿工/精英矿工行走.gif"),
                    candidate.minerWalk) ||
        !requireImage(QStringLiteral("character/冰原/矿工/精英矿工死亡.png"),
                      Transparency::Alpha, candidate.minerDeath) ||
        !requireImage(QStringLiteral("character/爱神/粒子.png"),
                      Transparency::BlackKey, candidate.playerBullet) ||
        !requireImage(QStringLiteral("character/冰原/矿工/矩形子弹_蓝.png"),
                      Transparency::BlackKey, candidate.minerBullet) ||
        !requireImage(QStringLiteral("character/冰原/item/冰原墙壁.png"),
                      Transparency::BlackKey, candidate.iceWall) ||
        !requireImage(QStringLiteral("character/月神/月神瞄准圈.png"),
                      Transparency::BlackKey, candidate.moonRainAimCircle) ||
        !requireImage(QStringLiteral("character/月神/月神箭雨.png"),
                      Transparency::BlackKey, candidate.moonRainArrow)) {
        return false;
    }

    // Preserve the B-02 minimal level's existing optional-asset behavior.
    // The full Icefield level must be render-ready for A-05: assets belonging
    // to enabled wave phases, Moon effects, drops and HUD are mandatory.
    const bool fullIcefield = level.id == LevelId::Icefield;
    const bool needsElite = fullIcefield && level.wave.eliteEnemyCount > 0;
    const bool needsBoss = fullIcefield && level.wave.bossEnabled;
    auto optionalImage = [&](const QString& path, const QImage*& target,
                             Transparency mode = Transparency::BlackKey) {
        target = m_assets.loadImage(path, mode);
    };
    auto optionalGif = [&](const QString& path, const GifClip*& target) {
        target = m_assets.loadGif(path);
    };
    auto imageForStage = [&](const QString& path, const QImage*& target,
                             bool required, Transparency mode = Transparency::BlackKey) {
        if (required) {
            return requireImage(path, mode, target);
        }
        target = m_assets.loadImage(path, mode);
        return true;
    };
    auto gifForStage = [&](const QString& path, const GifClip*& target,
                           bool required) {
        if (required) {
            return requireGif(path, target);
        }
        optionalGif(path, target);
        return true;
    };

    // Moon assets are required by the pre-existing B-02 renderer/tests.
    candidate.characters[characterIndex(CharacterId::Moon)] =
        {candidate.moonIdle, candidate.moonWalk, nullptr, candidate.moonDeath};

    // For minimal Moon fixtures, the other two characters remain optional.
    // Starting Sun/Love must load all of that character's animation assets.
    auto& sun = candidate.characters[characterIndex(CharacterId::Sun)];
    const bool needsSun = character == CharacterId::Sun;
    if (!gifForStage(QStringLiteral("character/太阳神/太阳神.gif"),
                     sun.idle, needsSun) ||
        !gifForStage(QStringLiteral("character/太阳神/太阳神行走.gif"),
                     sun.walk, needsSun) ||
        !gifForStage(QStringLiteral("character/太阳神/阿波罗挥砍.gif"),
                     sun.attack, needsSun) ||
        !imageForStage(QStringLiteral("character/太阳神/太阳神死亡.png"),
                       sun.death, needsSun, Transparency::Alpha)) {
        return false;
    }
    auto& love = candidate.characters[characterIndex(CharacterId::Love)];
    const bool needsLove = character == CharacterId::Love;
    if (!gifForStage(QStringLiteral("character/爱神/爱神.gif"),
                     love.idle, needsLove) ||
        !gifForStage(QStringLiteral("character/爱神/爱神行走.gif"),
                     love.walk, needsLove) ||
        !imageForStage(QStringLiteral("character/爱神/爱神死亡.png"),
                       love.death, needsLove, Transparency::Alpha)) {
        return false;
    }

    candidate.entities.enemies[0] = {candidate.minerIdle, candidate.minerWalk,
                                    nullptr, nullptr, candidate.minerDeath, 96.0};
    candidate.entities.moonIdle = candidate.moonIdle;
    candidate.entities.moonWalk = candidate.moonWalk;
    auto& ape = candidate.entities.enemies[1];
    if (!gifForStage(QStringLiteral("character/冰原/大雪猿/大雪猿待机.gif"), ape.idle, needsElite) ||
        !gifForStage(QStringLiteral("character/冰原/大雪猿/大雪猿行走.gif"), ape.walk, needsElite) ||
        !imageForStage(QStringLiteral("character/冰原/大雪猿/大雪猿死亡.png"), ape.death, needsElite, Transparency::Alpha)) {
        return false;
    }
    ape.drawSize = 128.0;

    auto& boss = candidate.entities.enemies[2];
    if (!gifForStage(QStringLiteral("character/冰原/雪山大猿王/雪山大猿王待机.gif"), boss.idle, needsBoss) ||
        !gifForStage(QStringLiteral("character/冰原/雪山大猿王/雪山大猿王行走.gif"), boss.walk, needsBoss) ||
        !gifForStage(QStringLiteral("character/冰原/雪山大猿王/雪山大猿王怒吼.gif"), boss.roar, needsBoss) ||
        !gifForStage(QStringLiteral("character/冰原/雪山大猿王/雪山大猿王跳.gif"), boss.jump, needsBoss) ||
        !imageForStage(QStringLiteral("character/冰原/雪山大猿王/雪山大猿王死亡.png"), boss.death, needsBoss, Transparency::Alpha)) {
        return false;
    }
    boss.drawSize = 180.0;
    if (!gifForStage(QStringLiteral("state/破防.gif"), candidate.entities.eliteBreak, needsElite)) {
        return false;
    }

    candidate.entities.playerBullet = candidate.playerBullet;
    candidate.entities.minerBullet = candidate.minerBullet;
    optionalImage(QStringLiteral("character/爱神/矩形子弹-黄.png"), candidate.entities.loveBullet);
    optionalImage(QStringLiteral("character/太阳神/太阳神剑气.png"), candidate.entities.sunSwordQi);
    if (!imageForStage(QStringLiteral("character/冰原/雪山大猿王/十字形子弹-敌方.png"),
                       candidate.entities.bossBullet, needsBoss) ||
        !imageForStage(QStringLiteral("character/冰原/雪山大猿王/冰刺.png"),
                       candidate.entities.iceSpike, needsBoss)) {
        return false;
    }

    if (!imageForStage(QStringLiteral("state/status bar/能量.png"),
                       candidate.entities.drops[0], fullIcefield) ||
        !imageForStage(QStringLiteral("state/water/恢复药水.png"),
                       candidate.entities.drops[1], fullIcefield) ||
        !imageForStage(QStringLiteral("state/water/能量药水.png"),
                       candidate.entities.drops[2], fullIcefield) ||
        !imageForStage(QStringLiteral("state/water/生命药水.png"),
                       candidate.entities.drops[3], fullIcefield)) {
        return false;
    }

    if (!imageForStage(QStringLiteral("character/月神/月神火球.png"),
                       candidate.entities.moonFireball, fullIcefield) ||
        !imageForStage(QStringLiteral("character/月神/月神能量波.png"),
                       candidate.entities.moonWave, fullIcefield) ||
        !imageForStage(QStringLiteral("character/月神/月神魔法囚笼.png"),
                       candidate.entities.moonCage, fullIcefield)) {
        return false;
    }
    candidate.entities.sunSlash = sun.attack;
    optionalImage(QStringLiteral("character/太阳神/太阳神能量护盾.png"), candidate.entities.sunShield);
    optionalImage(QStringLiteral("character/太阳神/太阳神暴击光环.png"), candidate.entities.sunHalo);
    optionalImage(QStringLiteral("character/爱神/爱神恢复法阵.png"), candidate.entities.loveRecover);
    optionalImage(QStringLiteral("character/爱神/爱神净化法阵.png"), candidate.entities.lovePurify);
    // B-04 composite skill graphics (optional for legacy minimal asset fixtures).
    optionalImage(QStringLiteral("character/月神/月神火球光环.png"), candidate.moonFireballAura);
    optionalImage(QStringLiteral("character/爱神/十字架.png"), candidate.loveCross,
                  Transparency::Alpha);
    optionalImage(QStringLiteral("character/爱神/粒子.png"), candidate.loveParticle);

    if (!imageForStage(QStringLiteral("state/status bar/生命值.png"),
                       candidate.hud.healthIcon, fullIcefield, Transparency::Alpha) ||
        !imageForStage(QStringLiteral("state/status bar/护甲.png"),
                       candidate.hud.armorIcon, fullIcefield, Transparency::Alpha) ||
        !imageForStage(QStringLiteral("state/status bar/能量.png"),
                       candidate.hud.energyIcon, fullIcefield, Transparency::Alpha) ||
        !imageForStage(QStringLiteral("character/月神/月神魔法弓.png"),
                       candidate.hud.ultimateIcon, fullIcefield, Transparency::Alpha)) {
        return false;
    }

    for (const ObstacleDefinition& obstacle : level.obstacles) {
        const ObstacleKind kind = obstacle.kind;
        if (kind == ObstacleKind::Torch) {
            if (!candidate.torch &&
                !requireGif(QStringLiteral("character/冰原/item/火炬.gif"),
                            candidate.torch)) {
                return false;
            }
            continue;
        }
        if (candidate.obstacles.count(kind)) {
            continue;
        }
        const QString path = obstacleImagePath(kind);
        const QImage* image = nullptr;
        // Rocks and damaged carts contain native alpha plus opaque black details.
        const Transparency mode =
            (kind == ObstacleKind::Rock || kind == ObstacleKind::BrokenMinecart)
                ? Transparency::Alpha : Transparency::BlackKey;
        if (path.isEmpty() ||
            !requireImage(path, mode, image)) {
            if (path.isEmpty() && error) {
                *error = QStringLiteral("Unsupported Icefield obstacle kind");
            }
            return false;
        }
        candidate.obstacles.emplace(kind, image);
    }

    m_preparedAssets = std::move(candidate);
    m_worldBounds = level.worldBounds;
    m_playableBounds = level.playableBounds;
    m_character = character;
    m_levelId = level.id;
    m_isPrepared = true;
    if (error) {
        error->clear();
    }
    return true;
}

void GameRenderer::draw(QPainter& painter,
                        const GameState& state,
                        bool showMinimap) const {
    if (!m_isPrepared || state.levelId != m_levelId ||
        state.player.character != m_character ||
        state.camera.logicalSize.isEmpty()) {
        return;
    }

    painter.save();
    painter.setClipRect(QRectF(QPointF(0, 0), state.camera.logicalSize));
    drawGround(painter, state);
    // The original renders Moon Rain telegraphs and arrows after the map,
    // but before depth-sorted actors and obstacles.
    drawEffects(painter, state);
    drawWorldSorted(painter, state);
    drawHud(painter, state);

    if (showMinimap) {
        MinimapRenderer::draw(
            painter,
            state,
            m_worldBounds,
            m_playableBounds
        );
    }

    painter.restore();
}
void GameRenderer::reset() {
    // No per-game display cache in this minimal implementation: frameAt()
    // uses only GameState::nowMs and each ActorPose::actionStartedAtMs.
    // The prepared resource references must survive reset/restart.
}

void GameRenderer::drawGround(QPainter& painter, const GameState& state) const {
    constexpr int kIceGroundTileSize = 44;
    constexpr int kIceWallThickness = 84;

    const CameraState& camera = state.camera;
    const QRectF viewport(QPointF(0, 0), camera.logicalSize);
    const int mapLeft = static_cast<int>(std::lround(m_worldBounds.left()));
    const int mapTop = static_cast<int>(std::lround(m_worldBounds.top()));
    const int mapRight = static_cast<int>(std::lround(m_worldBounds.right()));
    const int mapBottom = static_cast<int>(std::lround(m_worldBounds.bottom()));
    const int groundLeft = static_cast<int>(std::lround(m_playableBounds.left()));
    const int groundTop = static_cast<int>(std::lround(m_playableBounds.top()));
    const int groundRight = static_cast<int>(std::lround(m_playableBounds.right()));
    const int groundBottom = static_cast<int>(std::lround(m_playableBounds.bottom()));

    // Port of the fixed original level_map_background.cpp:
    // DrawRegions() -> DrawIceGroundPixelStyle() -> DrawIceWallPerimeter().
    painter.fillRect(viewport, QColor(10, 28, 48));
    painter.fillRect(worldRectToLogical(m_playableBounds, camera),
                     QColor(178, 199, 208));

    const int minTileX = floorDiv(groundLeft, kIceGroundTileSize);
    const int minTileY = floorDiv(groundTop, kIceGroundTileSize);
    const int maxTileX = floorDiv(
        groundRight + kIceGroundTileSize - 1, kIceGroundTileSize);
    const int maxTileY = floorDiv(
        groundBottom + kIceGroundTileSize - 1, kIceGroundTileSize);

    for (int tileY = minTileY; tileY <= maxTileY; ++tileY) {
        for (int tileX = minTileX; tileX <= maxTileX; ++tileX) {
            const int worldX = tileX * kIceGroundTileSize;
            const int worldY = tileY * kIceGroundTileSize;
            const int clippedLeft = std::max(worldX, groundLeft);
            const int clippedTop = std::max(worldY, groundTop);
            const int clippedRight = std::min(
                worldX + kIceGroundTileSize, groundRight);
            const int clippedBottom = std::min(
                worldY + kIceGroundTileSize, groundBottom);
            if (clippedLeft >= clippedRight || clippedTop >= clippedBottom) {
                continue;
            }

            const QRectF tileRect(
                clippedLeft - camera.worldTopLeft.x(),
                clippedTop - camera.worldTopLeft.y(),
                clippedRight - clippedLeft,
                clippedBottom - clippedTop);
            const unsigned int hash = hashTile(tileX, tileY);
            painter.fillRect(tileRect, iceGroundTileColor(hash));

            if ((hash & 7u) <= 2u) {
                const int insetX = 5 + static_cast<int>((hash >> 4u) % 10u);
                const int insetY = 5 + static_cast<int>((hash >> 8u) % 10u);
                const int patchWidth = kIceGroundTileSize / 2 +
                    static_cast<int>((hash >> 12u) % 8u);
                const int patchHeight = kIceGroundTileSize / 2 +
                    static_cast<int>((hash >> 16u) % 8u);
                const int patchLeftWorld = worldX + insetX;
                const int patchTopWorld = worldY + insetY;
                const int patchRightWorld = patchLeftWorld + patchWidth;
                const int patchBottomWorld = patchTopWorld + patchHeight;
                const int patchLeft = std::max(patchLeftWorld, groundLeft);
                const int patchTop = std::max(patchTopWorld, groundTop);
                const int patchRight = std::min(patchRightWorld, groundRight);
                const int patchBottom = std::min(patchBottomWorld, groundBottom);
                if (patchLeft < patchRight && patchTop < patchBottom) {
                    painter.fillRect(
                        QRectF(patchLeft - camera.worldTopLeft.x(),
                               patchTop - camera.worldTopLeft.y(),
                               patchRight - patchLeft,
                               patchBottom - patchTop),
                        iceGroundAccentColor(hash));
                }
            }
        }
    }

    // The original tiles the 84x84 ice-wall asset around all four map edges.
    if (m_preparedAssets.iceWall) {
        const int cameraX = static_cast<int>(
            std::floor(camera.worldTopLeft.x()));
        const int cameraY = static_cast<int>(
            std::floor(camera.worldTopLeft.y()));
        const int minWorldX = std::max(mapLeft, cameraX - kIceWallThickness);
        const int maxWorldX = std::min(
            mapRight - kIceWallThickness,
            static_cast<int>(std::ceil(
                camera.worldTopLeft.x() + camera.logicalSize.width() +
                kIceWallThickness)));
        const int minWorldY = std::max(mapTop, cameraY - kIceWallThickness);
        const int maxWorldY = std::min(
            mapBottom - kIceWallThickness,
            static_cast<int>(std::ceil(
                camera.worldTopLeft.y() + camera.logicalSize.height() +
                kIceWallThickness)));
        const int startWorldX = mapLeft +
            floorDiv(minWorldX - mapLeft, kIceWallThickness) *
                kIceWallThickness;
        const int startWorldY = mapTop +
            floorDiv(minWorldY - mapTop, kIceWallThickness) *
                kIceWallThickness;

        const auto drawWallTile = [&](int worldX, int worldY) {
            drawAtWorldCenter(
                painter, *m_preparedAssets.iceWall,
                QPointF(worldX + kIceWallThickness / 2.0,
                        worldY + kIceWallThickness / 2.0),
                QSizeF(kIceWallThickness, kIceWallThickness), camera);
        };

        for (int worldX = startWorldX; worldX <= maxWorldX;
             worldX += kIceWallThickness) {
            if (worldX < mapLeft ||
                worldX > mapRight - kIceWallThickness) {
                continue;
            }
            drawWallTile(worldX, mapTop);
            drawWallTile(worldX, mapBottom - kIceWallThickness);
        }
        for (int worldY = startWorldY; worldY <= maxWorldY;
             worldY += kIceWallThickness) {
            if (worldY < mapTop ||
                worldY > mapBottom - kIceWallThickness) {
                continue;
            }
            drawWallTile(mapLeft, worldY);
            drawWallTile(mapRight - kIceWallThickness, worldY);
        }
    }

    // The original inner ice-region trim and hatching are part of the
    // perimeter treatment, not a grid overlay.
    const qreal innerLeft = m_playableBounds.left() - camera.worldTopLeft.x();
    const qreal innerTop = m_playableBounds.top() - camera.worldTopLeft.y();
    const qreal innerRight = m_playableBounds.right() - camera.worldTopLeft.x();
    const qreal innerBottom = m_playableBounds.bottom() - camera.worldTopLeft.y();
    const qreal innerWidth = innerRight - innerLeft;
    const qreal innerHeight = innerBottom - innerTop;

    painter.fillRect(QRectF(innerLeft - 2.0, innerTop - 10.0,
                            innerWidth + 4.0, 8.0),
                     QColor(214, 229, 236));
    painter.fillRect(QRectF(innerLeft - 2.0, innerBottom + 2.0,
                            innerWidth + 4.0, 8.0),
                     QColor(214, 229, 236));
    painter.fillRect(QRectF(innerLeft - 10.0, innerTop - 2.0,
                            8.0, innerHeight + 4.0),
                     QColor(214, 229, 236));
    painter.fillRect(QRectF(innerRight + 2.0, innerTop - 2.0,
                            8.0, innerHeight + 4.0),
                     QColor(214, 229, 236));

    painter.fillRect(QRectF(innerLeft - 1.0, innerTop - 2.0,
                            innerWidth + 2.0, 10.0),
                     QColor(128, 156, 170));
    painter.fillRect(QRectF(innerLeft - 1.0, innerBottom - 8.0,
                            innerWidth + 2.0, 10.0),
                     QColor(128, 156, 170));
    painter.fillRect(QRectF(innerLeft - 2.0, innerTop - 1.0,
                            10.0, innerHeight + 2.0),
                     QColor(128, 156, 170));
    painter.fillRect(QRectF(innerRight - 8.0, innerTop - 1.0,
                            10.0, innerHeight + 2.0),
                     QColor(128, 156, 170));

    painter.setPen(QPen(QColor(108, 137, 152), 1.0));
    for (qreal x = innerLeft; x < innerRight; x += 52.0) {
        painter.drawLine(QPointF(x, innerTop - 1.0),
                         QPointF(x + 8.0, innerTop + 7.0));
        painter.drawLine(QPointF(x, innerBottom + 1.0),
                         QPointF(x + 8.0, innerBottom - 7.0));
    }
    for (qreal y = innerTop; y < innerBottom; y += 52.0) {
        painter.drawLine(QPointF(innerLeft - 1.0, y),
                         QPointF(innerLeft + 7.0, y + 8.0));
        painter.drawLine(QPointF(innerRight + 1.0, y),
                         QPointF(innerRight - 7.0, y + 8.0));
    }

    painter.setPen(QPen(QColor(142, 169, 182), 1.0));
    painter.drawRect(worldRectToLogical(m_worldBounds, camera));

    // Ground-level rails remain below actors, as in the original draw order.
    for (const ObstacleState& obstacle : state.obstacles) {
        if (obstacle.destroyed ||
            obstacle.definition.kind != ObstacleKind::Rail) {
            continue;
        }
        const auto found =
            m_preparedAssets.obstacles.find(ObstacleKind::Rail);
        if (found != m_preparedAssets.obstacles.end() && found->second) {
            drawAtWorldCenter(
                painter, *found->second,
                obstacle.definition.worldPosition,
                obstacle.definition.size, camera);
        }
    }
}

void GameRenderer::drawEffects(QPainter& painter, const GameState& state) const {
    constexpr qreal kMoonRainAimCircleMinDrawSize = 2.0;
    constexpr qreal kMoonRainAimCircleMaxDrawSize = 420.0;
    constexpr qreal kMoonRainArrowDrawWidth = 42.0;
    constexpr qreal kMoonRainArrowDrawHeight = 84.0;
    constexpr qint64 kMoonRainArrowFallCycleMs = 420;
    constexpr int kMoonRainArrowCount = 28;
    constexpr qreal kMoonRainArrowFallHeight = 210.0;

    for (const EffectView& effect : state.effects) {
        if (effect.kind != EffectKind::MoonCharge &&
            effect.kind != EffectKind::MoonRain) {
            continue;
        }
        if (effect.kind == EffectKind::MoonRain &&
            state.nowMs >= effect.endsAtMs) {
            continue;
        }

        if (effect.radius < 0.0) {
            continue;
        }

        const qreal opacity =
            std::clamp(effect.opacity, qreal(0.0), qreal(1.0));
        const qreal drawSize = std::clamp(
            std::round(effect.radius * 2.0),
            kMoonRainAimCircleMinDrawSize,
            kMoonRainAimCircleMaxDrawSize);

        drawAtWorldCenter(
            painter, *m_preparedAssets.moonRainAimCircle,
            QPointF(std::round(effect.worldPosition.x()),
                    std::round(effect.worldPosition.y())),
            QSizeF(drawSize, drawSize), state.camera,
            false, 0.0, opacity);

        if (effect.kind != EffectKind::MoonRain ||
            effect.radius <= 0.0 ||
            !m_preparedAssets.moonRainArrow) {
            continue;
        }

        const qint64 elapsed =
            std::max<qint64>(0, state.nowMs - effect.startedAtMs);
        constexpr qreal kFullVisualRadius = 165.0;
        constexpr qreal kGoldenAngle = 2.399963229728653;
        const qreal radiusScale = std::clamp(effect.radius / kFullVisualRadius, 0.0, 1.0);
        const int arrowCount = std::max(4, qRound(kMoonRainArrowCount * radiusScale));
        const qreal fallHeight = kMoonRainArrowFallHeight * (0.5 + 0.5 * radiusScale);

        struct RainArrow {
            QPointF target;
            qreal progress;
        };
        std::array<RainArrow, kMoonRainArrowCount> arrows;
        for (int index = 0; index < arrowCount; ++index) {
            // Equal-area rings and golden-angle spacing spread the landing points across the disk.
            const qreal angle = index * kGoldenAngle;
            const qreal ring = std::sqrt((index + 0.5) / arrowCount) * effect.radius * 0.96;
            const qint64 phaseMs = static_cast<qint64>(
                hash01(9001u + static_cast<unsigned int>(index) * 131u) * kMoonRainArrowFallCycleMs);
            const qint64 localMs = (elapsed % kMoonRainArrowFallCycleMs + phaseMs) % kMoonRainArrowFallCycleMs;
            arrows[index] = {
                effect.worldPosition + QPointF(std::cos(angle) * ring, std::sin(angle) * ring),
                static_cast<qreal>(localMs) / kMoonRainArrowFallCycleMs
            };
        }

        std::stable_sort(arrows.begin(), arrows.begin() + arrowCount,
                         [](const RainArrow& left, const RainArrow& right) {
                             return left.target.y() < right.target.y();
                         });
        const qreal effectFade = std::min(1.0, (effect.endsAtMs - state.nowMs) / 120.0);
        for (int index = 0; index < arrowCount; ++index) {
            const RainArrow& arrow = arrows[index];
            const qreal fallProgress = std::min(1.0, arrow.progress / 0.8);
            const qreal fadeIn = std::min(1.0, arrow.progress / 0.18);
            const qreal landingFade = std::min(1.0, (1.0 - arrow.progress) / 0.2);
            const qreal worldY = arrow.target.y() - fallHeight * (1.0 - fallProgress);

            drawAtWorldCenter(
                painter, *m_preparedAssets.moonRainArrow,
                QPointF(std::round(arrow.target.x()), std::round(worldY)),
                QSizeF(kMoonRainArrowDrawWidth, kMoonRainArrowDrawHeight),
                state.camera, false, 0.0, opacity * fadeIn * landingFade * effectFade);
        }
    }
}

void GameRenderer::drawWorldSorted(QPainter& painter,
                                   const GameState& state) const {
    enum class Kind { Obstacle, Attack, Enemy, Player, Drop, Effect };
    struct Item {
        Kind kind;
        std::size_t index;
        qreal depth;
        int spikeIndex = -1;
    };

    std::vector<Item> queue;
    queue.reserve(state.obstacles.size() + state.enemies.size() +
                  state.attacks.size() + state.drops.size() +
                  state.effects.size() * 8 + 1);
    for (std::size_t i = 0; i < state.obstacles.size(); ++i) {
        const ObstacleState& obstacle = state.obstacles[i];
        if (!obstacle.destroyed && obstacle.definition.kind != ObstacleKind::Rail) {
            queue.push_back({Kind::Obstacle, i,
                             obstacle.definition.worldPosition.y() +
                             obstacle.definition.size.height() / 2.0});
        }
    }
    for (std::size_t i = 0; i < state.attacks.size(); ++i) {
        queue.push_back({Kind::Attack, i, state.attacks[i].worldPosition.y()});
    }
    for (std::size_t i = 0; i < state.drops.size(); ++i) {
        if (state.drops[i].active) {
            queue.push_back({Kind::Drop, i, state.drops[i].worldPosition.y()});
        }
    }
    for (std::size_t i = 0; i < state.effects.size(); ++i) {
        const EffectView& effect = state.effects[i];
        if (effect.endsAtMs > 0 && state.nowMs >= effect.endsAtMs) continue;
        if (effect.kind == EffectKind::MoonRain ||
            effect.kind == EffectKind::MoonCharge) continue; // ground layer
        if (effect.kind == EffectKind::IceSpikeRow) {
            const int count = WorldEntityRenderer::visibleSpikeCount(effect);
            for (int spike = 0; spike < count; ++spike) {
                const qreal y = effect.worldPosition.y() +
                                effect.direction.y() * (86.0 * spike);
                queue.push_back({Kind::Effect, i, y, spike});
            }
        } else {
            queue.push_back({Kind::Effect, i, effect.worldPosition.y()});
        }
    }
    for (std::size_t i = 0; i < state.enemies.size(); ++i) {
        const EnemyState& enemy = state.enemies[i];
        if (!enemy.visible) {
            continue;
        }
        queue.push_back({Kind::Enemy, i,
            WorldEntityRenderer::enemyFootDepth(enemy, m_preparedAssets.entities)});
    }
    const ActorPose& pose = state.player.pose;
    const auto& playerAssets = m_preparedAssets.characters[characterIndex(state.player.character)];
    const QImage* playerFrame = characterFrame(playerAssets, pose, state.nowMs,
                                             pose.action == ActorAction::Dead ||
                                             state.player.hp <= 0);
    const qreal playerHeight = playerFrame
        ? fittedSize(playerFrame->size(), 96.0, 96.0).height() : 96.0;
    queue.push_back({Kind::Player, 0,
                     pose.worldPosition.y() + playerHeight * 3.0 / 8.0});
    std::stable_sort(queue.begin(), queue.end(), [](const Item& a, const Item& b) {
        return a.depth < b.depth;
    });

    const CameraState& camera = state.camera;
    for (const Item& item : queue) {
        if (item.kind == Kind::Obstacle) {
            const ObstacleState& obstacle = state.obstacles[item.index];
            if (obstacle.definition.kind == ObstacleKind::Torch) {
                if (m_preparedAssets.torch) {
                    const QImage& frame = frameAt(*m_preparedAssets.torch, state.nowMs, 0);
                    drawAtWorldCenter(painter, frame,
                        obstacle.definition.worldPosition, obstacle.definition.size, camera);
                }
            } else {
                const auto found = m_preparedAssets.obstacles.find(obstacle.definition.kind);
                if (found != m_preparedAssets.obstacles.end() && found->second) {
                    drawAtWorldCenter(painter, *found->second,
                        obstacle.definition.worldPosition, obstacle.definition.size, camera);
                }
            }

        } else if (item.kind == Kind::Player) {
            const ActorPose& playerPose = state.player.pose;
            const bool dead = playerPose.action == ActorAction::Dead ||
                              state.player.hp <= 0;
            const auto& assets = m_preparedAssets.characters[
                characterIndex(state.player.character)];
            const QImage* image = characterFrame(assets, playerPose, state.nowMs, dead);
            if (image) {
                drawAtWorldCenter(painter, *image, playerPose.worldPosition,
                                  fittedSize(image->size(), 96.0, 96.0),
                                  camera, !playerPose.faceRight);
            }
            if (state.player.character == CharacterId::Moon)
                drawMoonChargeCountdown(painter, state);

        } else if (item.kind == Kind::Enemy) {
            WorldEntityRenderer::drawEnemy(
                painter, state, state.enemies[item.index], m_preparedAssets.entities);
        } else if (item.kind == Kind::Attack) {
            const AttackView& attack = state.attacks[item.index];
            if (attack.kind == AttackKind::LoveUltimateBullet &&
                m_preparedAssets.entities.loveBullet) {
                const QImage& image = *m_preparedAssets.entities.loveBullet;
                drawAtWorldCenter(painter, image, attack.worldPosition,
                                  fittedSize(image.size(), 54.0, 36.0),
                                  camera, false, attack.angleDegrees);
            } else {
                WorldEntityRenderer::drawAttack(
                    painter, state, attack, m_preparedAssets.entities);
            }
        } else if (item.kind == Kind::Drop) {
            WorldEntityRenderer::drawDrop(
                painter, state, state.drops[item.index], m_preparedAssets.entities);
        } else if (item.kind == Kind::Effect) {
            const EffectView& effect = state.effects[item.index];
            if (isCharacterEffect(effect.kind)) {
                drawCharacterEffect(painter, state, effect);
            } else {
                // Preserve original B-03 shockwaves and 86px boss ice spikes.
                WorldEntityRenderer::drawEffect(
                    painter, state, effect, m_preparedAssets.entities,
                    item.spikeIndex);
            }
        }
    }
}

void GameRenderer::drawCharacterEffect(QPainter& painter,
                                       const GameState& state,
                                       const EffectView& effect) const {
    if (effect.endsAtMs > 0 && state.nowMs >= effect.endsAtMs) return;
    qreal opacity = std::clamp(effect.opacity, qreal(0.0), qreal(1.0));
    if (effect.phase == EffectPhase::Telegraph) opacity *= 0.65;
    if (effect.phase == EffectPhase::Fading &&
        effect.endsAtMs > effect.startedAtMs) {
        const qreal total = qreal(effect.endsAtMs - effect.startedAtMs);
        const qreal remaining = qreal(effect.endsAtMs - state.nowMs);
        opacity *= std::clamp(remaining / total, qreal(0), qreal(1));
    }
    if (opacity <= 0.001) return;

    const QPointF& at = effect.worldPosition;
    const auto drawImage = [&](const QImage* image, const QSizeF& size,
                               qreal alpha = 1.0) {
        if (image) drawAtWorldCenter(painter, *image, at, size,
                                     state.camera, false,
                                     effect.angleDegrees, opacity * alpha);
    };
    const auto drawClip = [&](const GifClip* clip, const QSizeF& size) {
        if (!clip || clip->frames.empty()) return;
        drawAtWorldCenter(painter,
                          frameAt(*clip, state.nowMs, effect.startedAtMs),
                          at, size, state.camera, false,
                          effect.angleDegrees, opacity);
    };
    const auto& resources = m_preparedAssets.entities;
    switch (effect.kind) {
    case EffectKind::DashAfterimage: {
        const ActorPose pose = effect.actorPose.value_or(state.player.pose);
        const auto& assets = m_preparedAssets.characters[
            characterIndex(state.player.character)];
        const QImage* image = characterFrame(assets, pose, state.nowMs,
                                             pose.action == ActorAction::Dead);
        if (image) {
            drawAtWorldCenter(painter, *image, at,
                              fittedSize(image->size(), 96.0, 96.0),
                              state.camera, !pose.faceRight,
                              effect.angleDegrees, opacity);
        }
        break;
    }
    case EffectKind::SunSlash:
        drawClip(resources.sunSlash, effectSize(effect, QSizeF(112.0, 112.0)));
        break;
    case EffectKind::SunCriticalHalo:
        drawImage(resources.sunHalo, effectSize(effect, QSizeF(128.0, 128.0)));
        break;
    case EffectKind::SunShield:
        drawImage(resources.sunShield, effectSize(effect, QSizeF(112.0, 112.0)));
        break;
    case EffectKind::MoonFireball: {
        const QSizeF size = effectSize(effect, QSizeF(64.0, 64.0));
        drawImage(m_preparedAssets.moonFireballAura,
                  QSizeF(size.width() * 1.45, size.height() * 1.45), 0.8);
        drawImage(resources.moonFireball, size);
        break;
    }
    case EffectKind::MoonWave:
        drawImage(resources.moonWave, effectSize(effect, QSizeF(112.0, 72.0)));
        break;
    case EffectKind::MoonCage:
        drawImage(resources.moonCage, effectSize(effect, QSizeF(144.0, 144.0)));
        break;
    case EffectKind::LoveRecover:
        drawImage(resources.loveRecover, effectSize(effect, QSizeF(128.0, 128.0)));
        drawImage(m_preparedAssets.loveParticle, QSizeF(28.0, 28.0));
        break;
    case EffectKind::LovePurify:
        drawImage(resources.lovePurify, effectSize(effect, QSizeF(128.0, 128.0)));
        drawImage(m_preparedAssets.loveCross, effectSize(effect, QSizeF(52.0, 52.0)));
        break;
    case EffectKind::ArmorBreak:
        drawClip(resources.eliteBreak, effectSize(effect, QSizeF(112.0, 112.0)));
        break;
    default:
        break;
    }
}

void GameRenderer::drawHud(QPainter& painter, const GameState& state) const {
    HudRenderer::draw(painter, state, m_preparedAssets.hud);
}

} // namespace QtPort
