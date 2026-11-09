#include "game_renderer.h"

#include "game/game_state.h"
#include "platform/viewport_transform.h"
#include "render/asset_store.h"
#include "render/sprite_draw.h"

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPen>
#include <QSize>

#include <algorithm>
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
                       qreal rotationDegrees = 0.0) {
    if (image.isNull() || logicalSize.isEmpty()) {
        return;
    }
    const QPointF center = worldToLogical(worldCenter, camera);
    const QRectF destination(center.x() - logicalSize.width() / 2.0,
                             center.y() - logicalSize.height() / 2.0,
                             logicalSize.width(), logicalSize.height());
    drawSprite(painter, image,
               SpriteDraw{QRect{}, destination, mirrorX, rotationDegrees, 1.0});
}

QRectF worldRectToLogical(const QRectF& rect, const CameraState& camera) {
    return QRectF(worldToLogical(rect.topLeft(), camera), rect.size());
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
                      Transparency::BlackKey, candidate.minerBullet)) {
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
    const CameraState& camera = state.camera;
    const QRectF viewport(QPointF(0, 0), camera.logicalSize);
    // DrawRegions / DrawGrid equivalent with Qt primitives. Palette and
    // spacing require final comparison with original level_map_core.cpp.
    painter.fillRect(viewport, QColor(11, 20, 31));
    painter.fillRect(worldRectToLogical(m_worldBounds, camera), QColor(35, 56, 72));
    painter.fillRect(worldRectToLogical(m_playableBounds, camera), QColor(46, 70, 84));

    // Ground-level rails go below actors rather than participating in depth
    // sorting with standing obstacles.
    for (const ObstacleState& obstacle : state.obstacles) {
        if (obstacle.destroyed || obstacle.definition.kind != ObstacleKind::Rail) {
            continue;
        }
        const auto found = m_preparedAssets.obstacles.find(ObstacleKind::Rail);
        if (found != m_preparedAssets.obstacles.end() && found->second) {
            drawAtWorldCenter(painter, *found->second,
                obstacle.definition.worldPosition, obstacle.definition.size,
                camera);
        }
    }
    constexpr qreal kGridSize = 80.0;
    painter.setPen(QPen(QColor(129, 167, 185, 38), 1.0));
    const qreal left = camera.worldTopLeft.x();
    const qreal top = camera.worldTopLeft.y();
    const qreal right = left + camera.logicalSize.width();
    const qreal bottom = top + camera.logicalSize.height();
    for (qreal x = std::floor(left / kGridSize) * kGridSize;
         x <= right; x += kGridSize) {
        const qreal sx = x - left;
        painter.drawLine(QPointF(sx, 0), QPointF(sx, viewport.height()));
    }
    for (qreal y = std::floor(top / kGridSize) * kGridSize;
         y <= bottom; y += kGridSize) {
        const qreal sy = y - top;
        painter.drawLine(QPointF(0, sy), QPointF(viewport.width(), sy));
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
