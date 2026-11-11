#include "game_renderer.h"

#include "game/game_state.h"
#include "platform/viewport_transform.h"
#include "render/asset_store.h"
#include "render/sprite_draw.h"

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

// Maintain image aspect ratio; never enlarge a small source sprite.
// These caps protect the 800x600 minimal scene from unusually large source
// canvases; exact original display sizes still need a B-02 visual comparison.
QSizeF fittedSize(const QSize& source, qreal maxWidth, qreal maxHeight) {
    if (source.width() <= 0 || source.height() <= 0) {
        return {};
    }
    const qreal scale = std::min({qreal(1),
                                  maxWidth / qreal(source.width()),
                                  maxHeight / qreal(source.height())});
    return QSizeF(source.width() * scale, source.height() * scale);
}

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

void drawHpBar(QPainter& painter, qreal left, qreal top,
               qreal width, qreal height, int hp, int maxHp) {
    const qreal ratio = maxHp > 0
        ? std::clamp(qreal(hp) / qreal(maxHp), qreal(0), qreal(1))
        : qreal(0);
    const QRectF outline(left, top, width, height);
    painter.fillRect(outline, QColor(62, 28, 38));
    painter.fillRect(QRectF(left, top, width * ratio, height),
                     QColor(222, 71, 88));
    painter.setPen(QPen(QColor(236, 244, 255), 1.0));
    painter.drawRect(outline);
}

} // namespace

GameRenderer::GameRenderer(AssetStore& assets) : m_assets(assets) {}

bool GameRenderer::prepare(CharacterId character,
                           const LevelDefinition& level,
                           QString* error) {
    if (character != CharacterId::Moon || level.id != LevelId::IcefieldMinimal) {
        if (error) {
            *error = QStringLiteral("B-02 only supports Moon / IcefieldMinimal");
        }
        return false;
    }
    if (level.worldBounds.isEmpty() || level.playableBounds.isEmpty() ||
        !level.worldBounds.contains(level.playableBounds)) {
        if (error) {
            *error = QStringLiteral("IcefieldMinimal has invalid map boundaries");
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
                      Transparency::BlackKey, candidate.moonDeath) ||
        !requireGif(QStringLiteral("character/冰原/矿工/精英矿工待机.gif"),
                    candidate.minerIdle) ||
        !requireGif(QStringLiteral("character/冰原/矿工/精英矿工行走.gif"),
                    candidate.minerWalk) ||
        !requireImage(QStringLiteral("character/冰原/矿工/精英矿工死亡.png"),
                      Transparency::BlackKey, candidate.minerDeath) ||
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
        if (path.isEmpty() ||
            !requireImage(path, Transparency::BlackKey, image)) {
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
    // B-02 has no minimap content yet. B-03/B-04 will extend draw() without
    // moving it into another window or drawing loop.
    Q_UNUSED(showMinimap);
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
    constexpr qreal kMoonRainArrowSpawnTopOffset = 210.0;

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
        const qreal startY =
            effect.worldPosition.y() - effect.radius -
            kMoonRainArrowSpawnTopOffset;
        const qreal endY =
            effect.worldPosition.y() + effect.radius * 0.15;
        const qreal fallDistance = endY - startY;
        if (fallDistance <= 1.0) {
            continue;
        }

        for (int index = 0; index < kMoonRainArrowCount; ++index) {
            const unsigned int seedBase =
                9001u + static_cast<unsigned int>(index) * 131u;
            const qreal angle =
                hash01(seedBase + 3u) * 6.2831853;
            const qreal ring =
                std::sqrt(hash01(seedBase + 5u)) *
                effect.radius * 0.96;
            const qreal worldX =
                effect.worldPosition.x() + std::cos(angle) * ring;
            const qint64 phaseOffset = static_cast<qint64>(
                hash01(seedBase + 7u) *
                static_cast<float>(kMoonRainArrowFallCycleMs));
            const qint64 local =
                (elapsed + phaseOffset) % kMoonRainArrowFallCycleMs;
            const qreal t =
                static_cast<qreal>(local) /
                static_cast<qreal>(kMoonRainArrowFallCycleMs);
            const qreal worldY = startY + fallDistance * t;

            drawAtWorldCenter(
                painter, *m_preparedAssets.moonRainArrow,
                QPointF(std::round(worldX), std::round(worldY)),
                QSizeF(kMoonRainArrowDrawWidth, kMoonRainArrowDrawHeight),
                state.camera, false, 0.0, opacity);
        }
    }
}

void GameRenderer::drawWorldSorted(QPainter& painter,
                                   const GameState& state) const {
    enum class Kind { Obstacle, Attack, Enemy, Player };
    struct Item {
        Kind kind;
        std::size_t index;
        qreal depth;
    };

    std::vector<Item> queue;
    queue.reserve(state.obstacles.size() + state.enemies.size() +
                  state.attacks.size() + 1);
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
    for (std::size_t i = 0; i < state.enemies.size(); ++i) {
        const EnemyState& enemy = state.enemies[i];
        if (!enemy.visible) {
            continue;
        }
        // Original code sorts actors by a rendered foot position. Use the
        // published center plus a display-height foot offset, not the
        // collision shape; exact constants require original-image comparison.
        const bool dead = !enemy.alive || enemy.pose.action == ActorAction::Dead;
        const GifClip* clip = enemy.pose.action == ActorAction::Walk
            ? m_preparedAssets.minerWalk : m_preparedAssets.minerIdle;
        const QImage* frame = dead ? m_preparedAssets.minerDeath
            : (clip ? &frameAt(*clip, state.nowMs, enemy.pose.actionStartedAtMs) : nullptr);
        const qreal height = frame ? fittedSize(frame->size(), 96.0, 108.0).height() : 0.0;
        queue.push_back({Kind::Enemy, i, enemy.pose.worldPosition.y() + height * 3.0 / 8.0});
    }
    const ActorPose& pose = state.player.pose;
    const bool playerDead = pose.action == ActorAction::Dead || state.player.hp <= 0;
    const GifClip* playerClip = (pose.action == ActorAction::Walk || pose.action == ActorAction::Dash)
        ? m_preparedAssets.moonWalk : m_preparedAssets.moonIdle;
    const QImage* playerFrame = playerDead ? m_preparedAssets.moonDeath
        : (playerClip ? &frameAt(*playerClip, state.nowMs, pose.actionStartedAtMs) : nullptr);
    const qreal playerHeight = playerFrame
        ? fittedSize(playerFrame->size(), 96.0, 96.0).height() : 0.0;
    queue.push_back({Kind::Player, 0, pose.worldPosition.y() + playerHeight * 3.0 / 8.0});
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
            const bool walking = playerPose.action == ActorAction::Walk ||
                                playerPose.action == ActorAction::Dash;

            const QImage* image = nullptr;

            if (dead) {
                image = m_preparedAssets.moonDeath;
            } else {
                const GifClip* clip = walking ? m_preparedAssets.moonWalk
                                            : m_preparedAssets.moonIdle;
                if (clip) {
                    image = &frameAt(*clip, state.nowMs,
                                    playerPose.actionStartedAtMs);
                }
            }

            if (image) {
                drawAtWorldCenter(
                    painter,
                    *image,
                    playerPose.worldPosition,
                    fittedSize(image->size(), 96.0, 96.0),
                    camera,
                    !playerPose.faceRight
                );
            }
            drawMoonChargeCountdown(painter, state);

        } else if (item.kind == Kind::Enemy) {
            const EnemyState& enemy = state.enemies[item.index];
            // The minimal level only spawns one normal Miner. Other enemy
            // kinds are deliberately not substituted with an incorrect sprite.
            if (enemy.kind != EnemyKind::Miner) {
                continue;
            }
            const bool dead = !enemy.alive || enemy.pose.action == ActorAction::Dead;
            const bool walking = enemy.pose.action == ActorAction::Walk;
            const QImage* image = nullptr;
            if (dead) {
                image = m_preparedAssets.minerDeath;
            } else {
                const GifClip* clip = walking ? m_preparedAssets.minerWalk
                                              : m_preparedAssets.minerIdle;
                if (clip) {
                    image = &frameAt(*clip, state.nowMs, enemy.pose.actionStartedAtMs);
                }
            }
            if (image) {
                const QSizeF size = fittedSize(image->size(), 96.0, 108.0);
                drawAtWorldCenter(painter, *image, enemy.pose.worldPosition,
                    size, camera, !enemy.pose.faceRight);
                if (enemy.alive && enemy.maxHp > 0) {
                    const QPointF center = worldToLogical(enemy.pose.worldPosition, camera);
                    drawHpBar(painter, center.x() - 22.0,
                              center.y() - size.height() / 2.0 - 9.0,
                              44.0, 4.0, enemy.hp, enemy.maxHp);
                }
            }
        } else if (item.kind == Kind::Attack) {
            const AttackView& attack = state.attacks[item.index];
            const QImage* image = nullptr;
            switch (attack.kind) {
            case AttackKind::PlayerBullet:
                image = m_preparedAssets.playerBullet;
                break;
            case AttackKind::MinerBullet:
                image = m_preparedAssets.minerBullet;
                break;
            default:
                // Other kinds are outside B-02's supported configuration.
                break;
            }
            if (image) {
                drawAtWorldCenter(painter, *image, attack.worldPosition,
                    fittedSize(image->size(), 32.0, 32.0), camera,
                    false, attack.angleDegrees);
            }
        }
    }
}

void GameRenderer::drawHud(QPainter& painter, const GameState& state) const {
    painter.save();
    QFont hudFont(QStringLiteral("Arial"));
    hudFont.setPixelSize(14);
    painter.setFont(hudFont);
    painter.fillRect(QRectF(12.0, 12.0, 248.0, 42.0),
                     QColor(13, 24, 37, 220));
    painter.setPen(Qt::white);
    painter.drawText(QRectF(16.0, 20.0, 42.0, 24.0),
                     Qt::AlignCenter, QStringLiteral("HP"));
    drawHpBar(painter, 65.0, 25.0, 180.0, 16.0,
              state.player.hp, state.player.maxHp);
    painter.setPen(Qt::white);
    painter.drawText(QRectF(65.0, 25.0, 180.0, 16.0), Qt::AlignCenter,
        QStringLiteral("%1 / %2").arg(state.player.hp).arg(state.player.maxHp));
    painter.restore();
}

} // namespace QtPort
