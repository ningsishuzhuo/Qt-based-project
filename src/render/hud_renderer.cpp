#include "render/hud_renderer.h"

#include "game/game_state.h"

#include <QColor>
#include <QFont>
#include <QImage>
#include <QPainter>
#include <QPen>

#include <algorithm>

namespace QtPort {
namespace {

constexpr qreal kHudLeft = 14.0;
constexpr qreal kHudTop = 12.0;
constexpr qreal kIconSize = 34.0;
constexpr qreal kRowHeight = 40.0;
constexpr qreal kUltimateSize = 58.0;
constexpr qint64 kUltimateCooldownMs = 20000;
constexpr qint64 kMoonUltimateVisualDurationMs = 10000;

void drawHudIcon(QPainter& painter, const QImage* icon,
                 qreal y, const QColor& fallback, bool circle) {
    const QRectF destination(kHudLeft, y, kIconSize, kIconSize);
    if (icon && !icon->isNull()) {
        painter.drawImage(destination, *icon);
        return;
    }
    // Matches the original's asset-load fallback, not a permanent placeholder.
    painter.setPen(Qt::NoPen);
    painter.setBrush(fallback);
    if (circle) painter.drawEllipse(destination);
    else painter.drawRect(destination);
}

void drawValue(QPainter& painter, const QString& value, qreal y,
               const QColor& color) {
    QFont font(QStringLiteral("SimHei"));
    font.setPixelSize(24);
    painter.setFont(font);
    painter.setPen(color);
    painter.drawText(QRectF(kHudLeft + kIconSize + 10.0, y,
                            160.0, kIconSize),
                     Qt::AlignLeft | Qt::AlignVCenter, value);
}

QImage grayIcon(const QImage& color) {
    QImage gray = color.convertToFormat(QImage::Format_ARGB32);
    for (int row = 0; row < gray.height(); ++row) {
        auto* pixels = reinterpret_cast<QRgb*>(gray.scanLine(row));
        for (int col = 0; col < gray.width(); ++col) {
            const QRgb pixel = pixels[col];
            const int shade = qGray(pixel);
            pixels[col] = qRgba(shade, shade, shade, qAlpha(pixel));
        }
    }
    return gray;
}

void drawUltimate(QPainter& painter, const GameState& state,
                  const QImage* icon) {
    if (!icon || icon->isNull()) return;
    const QRectF slot(state.camera.logicalSize.width() - 24.0 - kUltimateSize,
                      18.0, kUltimateSize, kUltimateSize);

    // Prepare the 58x58 variants only when the source image changes.
    // cacheKey() also changes if the image is modified in place, so this
    // remains valid across AssetStore reloads without holding source pointers.
    struct IconVariants {
        qint64 sourceKey = 0;
        QImage colored;
        QImage grayscale;
    };
    static thread_local IconVariants variants;
    const qint64 sourceKey = icon->cacheKey();
    if (variants.sourceKey != sourceKey || variants.colored.isNull()) {
        variants.colored = icon->scaled(int(kUltimateSize), int(kUltimateSize),
                                        Qt::IgnoreAspectRatio,
                                        Qt::FastTransformation);
        variants.grayscale = grayIcon(variants.colored);
        variants.sourceKey = sourceKey;
    }
    painter.drawImage(slot, variants.grayscale);

    qreal colorRatio = 1.0;
    const PlayerState& player = state.player;
    if (player.ultimateActive && player.ultimateEndsAtMs) {
        // Original active skill gradually grays out the icon from top to bottom.
        const qint64 remaining = std::max<qint64>(0,
            *player.ultimateEndsAtMs - state.nowMs);
        colorRatio = std::clamp(qreal(remaining) /
                                    kMoonUltimateVisualDurationMs,
                                qreal(0), qreal(1));
    } else if (player.ultimateReadyAtMs > state.nowMs) {
        // Original cooldown fills the colored portion from bottom to top.
        colorRatio = std::clamp(
            1.0 - qreal(player.ultimateReadyAtMs - state.nowMs) /
                      kUltimateCooldownMs, qreal(0), qreal(1));
    }
    if (colorRatio > 0.0) {
        painter.save();
        painter.setClipRect(QRectF(slot.left(),
                                   slot.bottom() - slot.height() * colorRatio,
                                   slot.width(), slot.height() * colorRatio));
        painter.drawImage(slot, variants.colored);
        painter.restore();
    }
}

} // namespace

void HudRenderer::draw(QPainter& painter, const GameState& state,
                       const HudAssets& assets) {
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    const PlayerState& player = state.player;

    drawHudIcon(painter, assets.healthIcon, kHudTop,
                QColor(220, 42, 52), true);
    drawHudIcon(painter, assets.armorIcon, kHudTop + kRowHeight,
                QColor(190, 196, 206), false);
    drawHudIcon(painter, assets.energyIcon, kHudTop + 2 * kRowHeight,
                QColor(98, 210, 255), true);

    drawValue(painter, QStringLiteral("%1/%2").arg(player.hp)
                  .arg(player.maxHp), kHudTop, QColor(255, 248, 248));
    drawValue(painter, QStringLiteral("%1/%2").arg(player.armor)
                  .arg(player.maxArmor), kHudTop + kRowHeight,
              QColor(248, 252, 255));
    drawValue(painter, QStringLiteral("%1/%2")
                  .arg(static_cast<int>(player.energy))
                  .arg(player.maxEnergy), kHudTop + 2 * kRowHeight,
              QColor(248, 252, 255));

    drawUltimate(painter, state, assets.ultimateIcon);
    painter.restore();
}

} // namespace QtPort
