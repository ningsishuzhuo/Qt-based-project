#include "render/world_entity_renderer.h"

#include "game/game_state.h"
#include "platform/viewport_transform.h"
#include "render/asset_store.h"
#include "render/sprite_draw.h"

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPen>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace QtPort {
namespace {

constexpr qreal kSpikeSpacing = 86.0;

const EnemySpriteSet& enemySprites(const EnemyState& enemy,
                                   const WorldEntityAssets& assets) {
    const std::size_t index = static_cast<std::size_t>(enemy.kind);
    return assets.enemies[index < assets.enemies.size() ? index : 0];
}

void drawAtWorldCenter(QPainter& painter, const QImage& image,
                       const QPointF& worldPosition, const QSizeF& size,
                       const CameraState& camera, bool mirror = false,
                       qreal rotation = 0.0, qreal opacity = 1.0) {
    if (image.isNull() || size.isEmpty()) return;
    const QPointF at = worldToLogical(worldPosition, camera);
    drawSprite(painter, image, SpriteDraw{
        QRect{}, QRectF(at.x() - size.width() / 2.0,
                        at.y() - size.height() / 2.0,
                        size.width(), size.height()),
        mirror, rotation, std::clamp(opacity, qreal(0), qreal(1))
    });
}

void drawHpBar(QPainter& painter, const QPointF& worldPosition,
               const CameraState& camera, qreal drawSize,
               int hp, int maxHp) {
    if (maxHp <= 0) return;
    const QPointF at = worldToLogical(worldPosition, camera);
    const QRectF bar(at.x() - drawSize / 3.0,
                     at.y() - drawSize / 2.0 - 11.0,
                     drawSize * 2.0 / 3.0, 5.0);
    painter.fillRect(bar, QColor(62, 28, 38));
    painter.fillRect(QRectF(bar.left(), bar.top(),
                            bar.width() * std::clamp(qreal(hp) / maxHp, qreal(0), qreal(1)),
                            bar.height()), QColor(222, 71, 88));
    painter.setPen(QPen(QColor(236, 244, 255), 1.0));
    painter.drawRect(bar);
}

const QImage* activeEnemyFrame(const EnemyState& enemy,
                               const WorldEntityAssets& assets,
                               qint64 nowMs) {
    const EnemySpriteSet& sprites = enemySprites(enemy, assets);
    if (!enemy.alive || enemy.hp <= 0 || enemy.pose.action == ActorAction::Dead) {
        return sprites.death;
    }
    const GifClip* clip = sprites.idle;
    if (enemy.pose.action == ActorAction::Walk && sprites.walk) clip = sprites.walk;
    if (enemy.pose.action == ActorAction::Roar && sprites.roar) clip = sprites.roar;
    if (enemy.pose.action == ActorAction::Jump && sprites.jump) clip = sprites.jump;
    return clip ? &frameAt(*clip, nowMs, enemy.pose.actionStartedAtMs) : nullptr;
}

QPointF spikeWorldPosition(const EffectView& effect, int index) {
    return effect.worldPosition + effect.direction * (kSpikeSpacing * index);
}

} // namespace

qreal WorldEntityRenderer::enemyFootDepth(const EnemyState& enemy,
                                          const WorldEntityAssets& assets) {
    // Original: world Y + (drawHeight * 3) / 8; fixed sizes are 96/128/180.
    return enemy.pose.worldPosition.y() +
           enemySprites(enemy, assets).drawSize * 3.0 / 8.0;
}

void WorldEntityRenderer::drawEnemy(QPainter& painter, const GameState& state,
                                    const EnemyState& enemy,
                                    const WorldEntityAssets& assets) {
    const EnemySpriteSet& sprites = enemySprites(enemy, assets);
    const QImage* frame = activeEnemyFrame(enemy, assets, state.nowMs);
    if (!frame) return; // Never substitute an incorrect enemy sprite.
    drawAtWorldCenter(painter, *frame, enemy.pose.worldPosition,
                      QSizeF(sprites.drawSize, sprites.drawSize), state.camera,
                      !enemy.pose.faceRight);
    if (enemy.alive && enemy.hp > 0) {
        drawHpBar(painter, enemy.pose.worldPosition, state.camera,
                  sprites.drawSize, enemy.hp, enemy.maxHp);
    }
    if (enemy.breakStateActive && enemy.kind == EnemyKind::SnowApe &&
        assets.eliteBreak && !assets.eliteBreak->frames.empty()) {
        const QImage& breakFrame = frameAt(*assets.eliteBreak, state.nowMs,
                                           enemy.pose.actionStartedAtMs);
        drawAtWorldCenter(painter, breakFrame,
                          enemy.pose.worldPosition +
                              QPointF(0.0, -sprites.drawSize / 2.0 + 10.0),
                          QSizeF(56.0, 56.0), state.camera);
    }
}

void WorldEntityRenderer::drawAttack(QPainter& painter, const GameState& state,
                                     const AttackView& attack,
                                     const WorldEntityAssets& assets) {
    const QImage* image = nullptr;
    QSizeF size(30.0, 30.0);
    switch (attack.kind) {
    case AttackKind::PlayerBullet: image = assets.playerBullet; break;
    case AttackKind::LoveBullet: image = assets.loveBullet; break;
    case AttackKind::SunSwordQi:
        image = assets.sunSwordQi;
        size = QSizeF(84.0, 84.0);
        break;
    case AttackKind::MinerBullet:
        image = assets.minerBullet;
        size = QSizeF(34.0, 18.0);
        break;
    case AttackKind::BossCrossBullet:
        image = assets.bossBullet;
        size = QSizeF(44.0, 44.0);
        break;
    }
    if (image) {
        drawAtWorldCenter(painter, *image, attack.worldPosition,
                          size, state.camera, false, attack.angleDegrees);
    }
}

void WorldEntityRenderer::drawDrop(QPainter& painter, const GameState& state,
                                   const DropState& drop,
                                   const WorldEntityAssets& assets) {
    if (!drop.active) return;
    const auto index = static_cast<std::size_t>(drop.kind);
    if (index < assets.drops.size() && assets.drops[index]) {
        // Original: all drop images are drawn 24x24 at their state position.
        drawAtWorldCenter(painter, *assets.drops[index], drop.worldPosition,
                          QSizeF(24.0, 24.0), state.camera);
    }
}

int WorldEntityRenderer::visibleSpikeCount(const EffectView& effect) {
    if (effect.kind != EffectKind::IceSpikeRow || effect.revealedCount < 0 ||
        effect.worldSize.width() < 0.0) return 0;
    // Original loop includes distance=0 and each revealed spacing up to length.
    const int maxByLength = static_cast<int>(effect.worldSize.width() / kSpikeSpacing);
    return std::clamp(effect.revealedCount + 1, 0, maxByLength + 1);
}

void WorldEntityRenderer::drawEffect(QPainter& painter, const GameState& state,
                                     const EffectView& effect,
                                     const WorldEntityAssets& assets,
                                     int spikeIndex) {
    if (effect.endsAtMs > 0 && state.nowMs >= effect.endsAtMs) return;
    const QPointF at = worldToLogical(effect.worldPosition, state.camera);
    if (effect.kind == EffectKind::IceSpikeRow) {
        if (assets.iceSpike && spikeIndex >= 0 &&
            spikeIndex < visibleSpikeCount(effect)) {
            const QPointF tip = worldToLogical(spikeWorldPosition(effect, spikeIndex),
                                                state.camera);
            // Original spike image is 64x36 and its bottom is at world Y.
            drawSprite(painter, *assets.iceSpike, SpriteDraw{
                QRect{}, QRectF(tip.x() - 32.0, tip.y() - 36.0, 64.0, 36.0)});
        }
        return;
    }
    if (effect.kind == EffectKind::Shockwave ||
        effect.kind == EffectKind::EmpoweredShockwave) {
        // The original shockwave is concentric circles, not a placeholder PNG.
        const bool empowered = effect.kind == EffectKind::EmpoweredShockwave;
        const qreal radius = std::max(qreal(1), effect.radius);
        const QColor fill = empowered ? QColor(35, 93, 148, 125)
                                      : QColor(42, 112, 175, 105);
        const QColor edge = empowered ? QColor(83, 195, 255)
                                      : QColor(77, 166, 234);
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawEllipse(at, radius, radius);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(edge, 2.0));
        painter.drawEllipse(at, radius, radius);
        painter.drawEllipse(at, std::max(qreal(1), radius - 9.0),
                            std::max(qreal(1), radius - 9.0));
        if (effect.phase == EffectPhase::Telegraph) {
            painter.setPen(QPen(QColor(175, 226, 255), 1.0));
            painter.drawEllipse(at, radius + 3.0, radius + 3.0);
        }
        painter.restore();
        return;
    }
    if (effect.kind == EffectKind::DashAfterimage && effect.actorPose) {
        const GifClip* clip = effect.actorPose->action == ActorAction::Walk
            ? assets.moonWalk : assets.moonIdle;
        if (clip) {
            const QImage& frame = frameAt(*clip, state.nowMs,
                                           effect.actorPose->actionStartedAtMs);
            drawAtWorldCenter(painter, frame,
                              effect.actorPose->worldPosition,
                              QSizeF(96.0, 96.0), state.camera,
                              !effect.actorPose->faceRight, 0.0,
                              std::clamp(effect.opacity * 0.5, qreal(0), qreal(1)));
        }
        return;
    }
    if (effect.kind == EffectKind::SunSlash && assets.sunSlash) {
        const QImage& frame = frameAt(*assets.sunSlash, state.nowMs, effect.startedAtMs);
        const QSizeF size = effect.worldSize.isEmpty() ? QSizeF(96.0, 96.0)
                                                  : effect.worldSize;
        drawAtWorldCenter(painter, frame, effect.worldPosition, size,
                          state.camera, false, effect.angleDegrees, effect.opacity);
        return;
    }
    const QImage* sprite = nullptr;
    QSizeF defaultSize(96.0, 96.0);
    switch (effect.kind) {
    case EffectKind::MoonFireball: sprite = assets.moonFireball; break;
    case EffectKind::MoonWave: sprite = assets.moonWave; break;
    case EffectKind::MoonCage: sprite = assets.moonCage; break;
    case EffectKind::SunShield: sprite = assets.sunShield; break;
    case EffectKind::SunCriticalHalo: sprite = assets.sunHalo; break;
    case EffectKind::LoveRecover: sprite = assets.loveRecover; break;
    case EffectKind::LovePurify: sprite = assets.lovePurify; break;
    default: return;
    }
    if (sprite) {
        const QSizeF size = effect.worldSize.isEmpty() ? defaultSize : effect.worldSize;
        drawAtWorldCenter(painter, *sprite, effect.worldPosition,
                          size, state.camera, false, effect.angleDegrees,
                          effect.opacity);
    }
}

} // namespace QtPort
