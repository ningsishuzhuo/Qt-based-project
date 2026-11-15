#include "minimap_renderer.h"

#include "game/game_state.h"

#include <QColor>
#include <QPainter>
#include <QPen>

#include <algorithm>

namespace QtPort {
namespace {

constexpr qreal kMapFraction = 3.0 / 4.0;
constexpr qreal kPadding = 18.0;
constexpr qreal kUnitRadius = 3.0;
constexpr qreal kObstacleSize = 4.0;

QPointF markerPosition(const QPointF& world,
                       const QRectF& worldBounds,
                       const QRectF& panel,
                       qreal innerWidth,
                       qreal innerHeight,
                       qreal radius) {
    const qreal x = panel.left() + kPadding +
        (world.x() - worldBounds.left()) * innerWidth / worldBounds.width();
    const qreal y = panel.top() + kPadding +
        (world.y() - worldBounds.top()) * innerHeight / worldBounds.height();
    return QPointF(
        std::clamp(x,
                   panel.left() + kPadding + radius,
                   panel.left() + kPadding + innerWidth - radius),
        std::clamp(y,
                   panel.top() + kPadding + radius,
                   panel.top() + kPadding + innerHeight - radius));
}

} // namespace

void MinimapRenderer::draw(QPainter& painter,
                           const GameState& state,
                           const QRectF& worldBounds,
                           const QRectF& playableBounds) {
    Q_UNUSED(playableBounds);
    if (worldBounds.isEmpty() || state.camera.logicalSize.isEmpty()) {
        return;
    }

    // Port of original level_map_minimap.cpp. No view rectangle or drops:
    // the original map is centered, large, and independent of camera offset.
    const QSizeF screen = state.camera.logicalSize;
    const qreal width = screen.width() * kMapFraction;
    const qreal height = screen.height() * kMapFraction;
    const QRectF panel((screen.width() - width) / 2.0,
                       (screen.height() - height) / 2.0,
                       width, height);
    const qreal innerWidth = width - 2.0 * kPadding;
    const qreal innerHeight = height - 2.0 * kPadding;
    if (innerWidth <= 2.0 * kUnitRadius ||
        innerHeight <= 2.0 * kUnitRadius) return;

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillRect(panel, QColor(0, 0, 0, 168));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(210, 216, 226), 1.0));
    painter.drawRect(panel);

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(245, 248, 255));
    for (const ObstacleState& obstacle : state.obstacles) {
        if (obstacle.destroyed ||
            obstacle.definition.kind == ObstacleKind::Rail) continue;
        const QPointF center = markerPosition(
            obstacle.definition.worldPosition, worldBounds,
            panel, innerWidth, innerHeight, kObstacleSize / 2.0);
        painter.fillRect(QRectF(center.x() - kObstacleSize / 2.0,
                                center.y() - kObstacleSize / 2.0,
                                kObstacleSize, kObstacleSize), QColor(245, 248, 255));
    }

    painter.setBrush(QColor(220, 42, 52));
    for (const EnemyState& enemy : state.enemies) {
        // Visibility limits only affect world rendering; the original map
        // includes every living enemy, with the Boss limited to BossFight.
        if (!enemy.alive || enemy.hp <= 0 ||
            (enemy.tier == EnemyTier::Boss &&
             state.phase != BattlePhase::BossFight)) continue;
        const QPointF center = markerPosition(
            enemy.pose.worldPosition, worldBounds,
            panel, innerWidth, innerHeight, kUnitRadius);
        painter.drawEllipse(center, kUnitRadius, kUnitRadius);
    }

    painter.setBrush(QColor(80, 230, 110));
    const QPointF player = markerPosition(
        state.player.pose.worldPosition, worldBounds,
        panel, innerWidth, innerHeight, kUnitRadius);
    painter.drawEllipse(player, kUnitRadius, kUnitRadius);
    painter.restore();
}

} // namespace QtPort
