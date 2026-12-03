#include "menu_painter.h"

#include "render/asset_store.h"
#include "render/sprite_draw.h"

#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QLinearGradient>
#include <QPainter>
#include <QPen>

#include <algorithm>
#include <vector>

namespace QtPort {
namespace {

constexpr qreal kWindowWidth = 800.0;
constexpr qreal kWindowHeight = 600.0;
constexpr qreal kMenuButtonWidths[] = {178.0, 178.0, 164.0};
constexpr qreal kMenuButtonHeights[] = {60.0, 60.0, 56.0};
constexpr qreal kMenuButtonSpacing = 12.0;

constexpr QRectF kPortraitRect(40.0, 58.0, 400.0, 500.0);
constexpr QRectF kNameRect(506.0, 66.0, 246.0, 104.0);
constexpr QRectF kSubtitleRect(506.0, 164.0, 246.0, 62.0);
constexpr QRectF kWeaponLabelRect(495.0, 238.0, 82.0, 46.0);
constexpr QRectF kPersonLabelRect(659.0, 238.0, 82.0, 46.0);
constexpr QRectF kWeaponIconRect(468.0, 300.0, 136.0, 136.0);
constexpr QRectF kPersonIconRect(632.0, 300.0, 136.0, 136.0);

constexpr qreal kCharacterActionY = 480.0;
constexpr qreal kNavButtonWidth = 142.0;
constexpr qreal kNavButtonHeight = 44.0;
constexpr qreal kConfirmButtonWidth = 188.0;
constexpr qreal kConfirmButtonHeight = 48.0;

constexpr QColor kTextColor(208, 222, 244);
constexpr QColor kHoverTextColor(255, 255, 255);
constexpr QColor kTextShadow(36, 54, 90);
constexpr QColor kHoverTextShadow(98, 128, 182);
constexpr QColor kPanelLine(44, 54, 80);
constexpr QColor kPanelInnerLine(30, 42, 68);

const QString kCharacterPortraitPaths[] = {
    QStringLiteral("character/月神/月神立绘 .png"),
    QStringLiteral("character/太阳神/太阳神立绘.png"),
    QStringLiteral("character/爱神/爱神立绘.png")
};

const QString kCharacterIconPaths[] = {
    QStringLiteral("character/月神/月相.png"),
    QStringLiteral("character/太阳神/太阳神巨剑.png"),
    QStringLiteral("character/爱神/十字架.png")
};

const QString kCharacterGifPaths[] = {
    QStringLiteral("character/月神/月神.gif"),
    QStringLiteral("character/太阳神/太阳神.gif"),
    QStringLiteral("character/爱神/爱神.gif")
};

int characterIndex(CharacterId id) {
    switch (id) {
    case CharacterId::Moon:
        return 0;
    case CharacterId::Sun:
        return 1;
    case CharacterId::Love:
        return 2;
    }
    return -1;
}

QFont makeFont(
    const QString& family,
    int pixelSize,
    QFont::Weight weight = QFont::Normal) {
    QFont font(family.isEmpty() ? QStringLiteral("sans-serif") : family);
    font.setPixelSize(pixelSize);
    font.setWeight(weight);
    return font;
}

void drawShadowText(
    QPainter& painter,
    const QRectF& rect,
    const QString& text,
    const QFont& font,
    const QColor& foreground,
    const QColor& shadow,
    Qt::Alignment alignment = Qt::AlignCenter) {
    painter.save();
    painter.setFont(font);
    painter.setPen(shadow);
    painter.drawText(rect.translated(2.0, 2.0), alignment, text);
    painter.setPen(foreground);
    painter.drawText(rect, alignment, text);
    painter.restore();
}

void drawPanelBackground(QPainter& painter) {
    QLinearGradient gradient(0.0, 0.0, 0.0, kWindowHeight);
    gradient.setColorAt(0.0, QColor(7, 11, 22));
    gradient.setColorAt(1.0, QColor(2, 5, 12));
    painter.fillRect(
        QRectF(0.0, 0.0, kWindowWidth, kWindowHeight), gradient);

    painter.setPen(QPen(kPanelLine, 1.0));
    painter.drawRect(QRectF(18.0, 18.0, 764.0, 564.0));

    painter.setPen(QPen(kPanelInnerLine, 1.0));
    painter.drawLine(QPointF(458.0, 46.0), QPointF(458.0, 560.0));
}

void drawActionText(
    QPainter& painter,
    const QRectF& rect,
    const QString& text,
    const QString& fontFamily,
    bool hovered,
    int fontSize = 28) {
    drawShadowText(
        painter,
        rect,
        text,
        makeFont(fontFamily, fontSize),
        hovered ? kHoverTextColor : kTextColor,
        hovered ? kHoverTextShadow : kTextShadow);
}

void drawIconFrame(QPainter& painter, const QRectF& rect) {
    painter.save();

    painter.setPen(QPen(QColor(26, 40, 68), 1.0));
    painter.drawRect(rect.adjusted(-2.0, -2.0, 2.0, 2.0));

    painter.setPen(QPen(QColor(12, 20, 36), 1.0));
    painter.drawRect(rect.adjusted(1.0, 1.0, 5.0, 5.0));

    painter.restore();
}

} // namespace

QImage detail::removeMenuButtonBackground(const QImage& source) {
    QImage result = source.convertToFormat(QImage::Format_ARGB32);
    const int width = result.width();
    const int height = result.height();
    if (width == 0 || height == 0) return result;

    std::vector<unsigned char> background(width * height, 0);
    std::vector<int> queue;
    auto visit = [&](int x, int y) {
        const int index = y * width + x;
        if (background[index]) return;
        const QRgb pixel = result.pixel(x, y);
        const int low = std::min({qRed(pixel), qGreen(pixel), qBlue(pixel)});
        const int high = std::max({qRed(pixel), qGreen(pixel), qBlue(pixel)});
        const bool matches = low >= 250 && high - low <= 3;
        if (qAlpha(pixel) == 0 || matches) {
            background[index] = 1;
            queue.push_back(index);
        }
    };
    for (int x = 0; x < width; ++x) { visit(x, 0); visit(x, height - 1); }
    for (int y = 0; y < height; ++y) { visit(0, y); visit(width - 1, y); }
    for (size_t i = 0; i < queue.size(); ++i) {
        const int x = queue[i] % width, y = queue[i] / width;
        if (x > 0) visit(x - 1, y);
        if (x + 1 < width) visit(x + 1, y);
        if (y > 0) visit(x, y - 1);
        if (y + 1 < height) visit(x, y + 1);
    }
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int index = y * width + x;
            const QRgb pixel = result.pixel(x, y);
            if (background[index]) {
                result.setPixel(x, y, qRgba(qRed(pixel), qGreen(pixel), qBlue(pixel), 0));
            } else if (((x > 0 && background[index - 1]) ||
                        (x + 1 < width && background[index + 1]) ||
                        (y > 0 && background[index - width]) ||
                        (y + 1 < height && background[index + width]))) {
                const int low = std::min({qRed(pixel), qGreen(pixel), qBlue(pixel)});
                const int high = std::max({qRed(pixel), qGreen(pixel), qBlue(pixel)});
                if (low >= 245 && high - low <= 3) {
                    result.setPixel(x, y, qRgba(qRed(pixel), qGreen(pixel), qBlue(pixel),
                                                  qAlpha(pixel) * (250 - low) / 5));
                }
            }
        }
    }
    return result;
}

MenuPainter::MenuPainter(AssetStore& assets)
    : m_assets(assets) {
}

bool MenuPainter::load(QString* error) {
    if (error) {
        error->clear();
    }

    QString loadError;

    m_background = m_assets.loadImage(
        QStringLiteral("UI/UI1.png"), Transparency::Alpha, &loadError);

    if (!m_background) {
        if (error) {
            *error = loadError;
        }
        return false;
    }

    const QString normalPaths[] = {
        QStringLiteral("UI/start_1.png"),
        QStringLiteral("UI/settings_1.png"),
        QStringLiteral("UI/character_1.png")
    };

    const QString hoverPaths[] = {
        QStringLiteral("UI/start_2.png"),
        QStringLiteral("UI/settings_2.png"),
        QStringLiteral("UI/character_2.png")
    };

    for (int i = 0; i < 3; ++i) {
        const QImage* normal = m_assets.loadImage(
            normalPaths[i], Transparency::Alpha, &loadError);

        if (!normal) {
            if (error) {
                *error = loadError;
            }
            return false;
        }

        m_menuButtons[i] = detail::removeMenuButtonBackground(*normal);

        const QImage* hover = m_assets.loadImage(
            hoverPaths[i], Transparency::Alpha, &loadError);

        if (!hover) {
            if (error) {
                *error = loadError;
            }
            return false;
        }

        // Black in the hover artwork is also part of the lettering.
        // Preserve it until foreground and background can be distinguished.
        m_menuHoverButtons[i] = *hover;

        m_portraits[i] = m_assets.loadImage(
            kCharacterPortraitPaths[i], Transparency::Alpha, &loadError);

        if (!m_portraits[i]) {
            if (error) {
                *error = loadError;
            }
            return false;
        }

        m_characterIcons[i] = m_assets.loadImage(
            kCharacterIconPaths[i], Transparency::Alpha, &loadError);

        if (!m_characterIcons[i]) {
            if (error) {
                *error = loadError;
            }
            return false;
        }

        m_characterGifs[i] = m_assets.loadGif(
            kCharacterGifPaths[i], &loadError);

        if (!m_characterGifs[i]) {
            if (error) {
                *error = loadError;
            }
            return false;
        }
    }

    const int fontId = m_assets.loadFont(
        QStringLiteral("Type.ttf"), &loadError);

    if (fontId < 0) {
        if (error) {
            *error = loadError;
        }
        return false;
    }

    const QStringList families =
        QFontDatabase::applicationFontFamilies(fontId);

    if (!families.isEmpty()) {
        m_fontFamily = families.front();
    }

    m_loaded = true;
    return true;
}

QRectF MenuPainter::mainMenuButtonRect(int index) {
    if (index < 0 || index >= 3) {
        return {};
    }

    qreal totalHeight = 0.0;

    for (int i = 0; i < 3; ++i) {
        totalHeight += kMenuButtonHeights[i];
    }

    totalHeight += 2.0 * kMenuButtonSpacing;

    const qreal centeredY = (kWindowHeight - totalHeight) / 2.0;
    qreal currentY = std::max(250.0, centeredY);

    for (int i = 0; i < index; ++i) {
        currentY += kMenuButtonHeights[i] + kMenuButtonSpacing;
    }

    return QRectF(
        (kWindowWidth - kMenuButtonWidths[index]) / 2.0,
        currentY,
        kMenuButtonWidths[index],
        kMenuButtonHeights[index]);
}

QRectF MenuPainter::characterActionRect(int index) {
    const qreal centerX = 618.0;

    if (index == 0) {
        return QRectF(
            centerX - kNavButtonWidth - 16.0,
            kCharacterActionY,
            kNavButtonWidth,
            kNavButtonHeight);
    }

    if (index == 1) {
        return QRectF(
            centerX + 16.0,
            kCharacterActionY,
            kNavButtonWidth,
            kNavButtonHeight);
    }

    if (index == 2) {
        return QRectF(
            centerX - kConfirmButtonWidth / 2.0,
            kCharacterActionY + kNavButtonHeight + 8.0,
            kConfirmButtonWidth,
            kConfirmButtonHeight);
    }

    return {};
}

QRectF MenuPainter::settingsActionRect(int index) {
    if (index == 0) {
        return QRectF(28.0, 24.0, 140.0, 50.0);
    }

    if (index == 1) {
        return QRectF(30.0, 528.0, 190.0, 50.0);
    }

    if (index == 2) {
        return QRectF(580.0, 528.0, 190.0, 50.0);
    }

    return {};
}

QRectF MenuPainter::settingsVolumeButtonRect(int index) {
    constexpr qreal buttonW = 52.0;
    constexpr qreal buttonH = 52.0;
    constexpr qreal centerX = 400.0;
    constexpr qreal controlY = 382.0;
    constexpr qreal lineStep = 68.0;

    if (index < 0 || index >= 4) {
        return {};
    }

    const qreal rowY = (index < 2)
        ? controlY - lineStep * 2.0
        : controlY;

    const qreal x = (index % 2 == 0)
        ? centerX - 130.0
        : centerX + 78.0;

    return QRectF(x, rowY, buttonW, buttonH);
}

void MenuPainter::drawMainMenu(
    QPainter& painter,
    const QPointF& pointerLogical) const {
    if (!m_loaded) {
        return;
    }

    painter.save();

    painter.fillRect(
        QRectF(0.0, 0.0, kWindowWidth, kWindowHeight),
        QColor(32, 36, 48));

    drawSprite(
        painter,
        *m_background,
        SpriteDraw{{}, QRectF(0.0, 0.0, kWindowWidth, kWindowHeight)});

    for (int i = 0; i < 3; ++i) {
        const QRectF rect = mainMenuButtonRect(i);
        const bool hovered = rect.contains(pointerLogical);

        const QImage* image = hovered
            ? &m_menuHoverButtons[i]
            : &m_menuButtons[i];

        if (image) {
            QRectF destination = rect;

            if (hovered) {
                destination = rect.adjusted(
                    -rect.width() * 0.02,
                    -rect.height() * 0.02,
                    rect.width() * 0.02,
                    rect.height() * 0.02);
            }

            drawSprite(
                painter,
                *image,
                SpriteDraw{{}, destination});
        }
    }

    painter.restore();
}

void MenuPainter::drawCharacterSelect(
    QPainter& painter,
    CharacterId selectedCharacter,
    qint64 nowMs,
    qint64 characterAnimationStartedAtMs,
    const QPointF& pointerLogical) const {
    if (!m_loaded) {
        return;
    }

    const int index = characterIndex(selectedCharacter);

    if (index < 0 ||
        !m_portraits[index] ||
        !m_characterIcons[index] ||
        !m_characterGifs[index]) {
        return;
    }

    const CharacterDefinition* definition =
        characterDefinition(selectedCharacter);

    if (!definition) {
        return;
    }

    painter.save();

    drawPanelBackground(painter);

    drawSprite(
        painter,
        *m_portraits[index],
        SpriteDraw{{}, kPortraitRect});

    drawShadowText(
        painter, kNameRect, definition->displayName,
        makeFont(m_fontFamily, 74),
        QColor(246, 250, 255), QColor(30, 48, 80));

    drawShadowText(
        painter, kSubtitleRect, definition->subtitle,
        makeFont(m_fontFamily, 34),
        QColor(228, 238, 250), QColor(26, 40, 72));

    drawShadowText(
        painter, kWeaponLabelRect, definition->weaponLabel,
        makeFont(m_fontFamily, 30),
        QColor(236, 244, 255), QColor(34, 52, 84));

    drawShadowText(
        painter, kPersonLabelRect, definition->personLabel,
        makeFont(m_fontFamily, 30),
        QColor(236, 244, 255), QColor(34, 52, 84));

    drawIconFrame(painter, kWeaponIconRect);

    drawSprite(
        painter,
        *m_characterIcons[index],
        SpriteDraw{{}, kWeaponIconRect});

    drawIconFrame(painter, kPersonIconRect);

    const QImage& gifFrame = frameAt(
        *m_characterGifs[index],
        nowMs,
        characterAnimationStartedAtMs);

    drawSprite(
        painter,
        gifFrame,
        SpriteDraw{{}, kPersonIconRect});

    drawActionText(
        painter,
        characterActionRect(0),
        QStringLiteral("上一角色"),
        m_fontFamily,
        characterActionRect(0).contains(pointerLogical));

    drawActionText(
        painter,
        characterActionRect(1),
        QStringLiteral("下一角色"),
        m_fontFamily,
        characterActionRect(1).contains(pointerLogical));

    drawActionText(
        painter,
        characterActionRect(2),
        QStringLiteral("我已选好"),
        m_fontFamily,
        characterActionRect(2).contains(pointerLogical));

    painter.restore();
}

void MenuPainter::drawSettings(
    QPainter& painter,
    SettingsPanel panel,
    int backgroundVolume,
    int gameVolume,
    const QPointF& pointerLogical) const {
    if (!m_loaded) {
        return;
    }

    painter.save();

    drawPanelBackground(painter);

    const QString title = (panel == SettingsPanel::Controls)
        ? QStringLiteral("操作")
        : QStringLiteral("音量");

    drawShadowText(
        painter,
        QRectF(0.0, 18.0, kWindowWidth, 102.0),
        title,
        makeFont(m_fontFamily, 74),
        QColor(236, 244, 255),
        QColor(36, 54, 90));

    if (panel == SettingsPanel::Controls) {
        const QString lines[] = {
            QStringLiteral("W A S D：移动"),
            QStringLiteral("鼠标左键：攻击"),
            QStringLiteral("Q / Shift：释放角色大招"),
            QStringLiteral("Tab：显示地图"),
            QStringLiteral("空格：冲刺 / 加速"),
            QStringLiteral("ESC：返回主菜单")
        };

        for (int i = 0; i < 6; ++i) {
            drawShadowText(
                painter,
                QRectF(90.0, 112.0 + i * 68.0, 620.0, 56.0),
                lines[i],
                makeFont(QStringLiteral("sans-serif"), 28),
                QColor(220, 232, 248),
                QColor(12, 20, 36));
        }
    } else {
        const int values[] = {
            backgroundVolume,
            gameVolume
        };

        const QRectF labelRects[] = {
            QRectF(180.0, 178.0, 440.0, 56.0),
            QRectF(180.0, 314.0, 440.0, 56.0)
        };

        const QString labels[] = {
            QStringLiteral("背景音量"),
            QStringLiteral("游戏音量")
        };

        for (int row = 0; row < 2; ++row) {
            drawShadowText(
                painter,
                labelRects[row],
                labels[row],
                makeFont(QStringLiteral("sans-serif"), 28),
                QColor(220, 232, 248),
                QColor(12, 20, 36));

            const int minusIndex = row * 2;
            const int plusIndex = minusIndex + 1;

            drawActionText(
                painter,
                settingsVolumeButtonRect(minusIndex),
                QStringLiteral("－"),
                m_fontFamily,
                settingsVolumeButtonRect(minusIndex).contains(pointerLogical),
                38);

            drawActionText(
                painter,
                settingsVolumeButtonRect(plusIndex),
                QStringLiteral("＋"),
                m_fontFamily,
                settingsVolumeButtonRect(plusIndex).contains(pointerLogical),
                38);

            const QRectF minusRect =
                settingsVolumeButtonRect(minusIndex);

            const QRectF valueRect(
                366.0,
                minusRect.top(),
                68.0,
                52.0);

            drawShadowText(
                painter,
                valueRect,
                QString::number(values[row]),
                makeFont(QStringLiteral("sans-serif"), 28),
                QColor(236, 244, 255),
                QColor(12, 20, 36));
        }
    }

    drawActionText(
        painter,
        settingsActionRect(0),
        QStringLiteral("返回"),
        m_fontFamily,
        settingsActionRect(0).contains(pointerLogical),
        32);

    drawActionText(
        painter,
        settingsActionRect(1),
        QStringLiteral("上一项"),
        m_fontFamily,
        settingsActionRect(1).contains(pointerLogical),
        32);

    drawActionText(
        painter,
        settingsActionRect(2),
        QStringLiteral("下一项"),
        m_fontFamily,
        settingsActionRect(2).contains(pointerLogical),
        32);

    painter.restore();
}

MenuHit MenuPainter::hitTestMainMenu(
    const QPointF& pointerLogical) const {
    if (mainMenuButtonRect(0).contains(pointerLogical)) {
        return MenuHit::OpenCharacterSelect;
    }

    if (mainMenuButtonRect(1).contains(pointerLogical)) {
        return MenuHit::OpenSettings;
    }

    if (mainMenuButtonRect(2).contains(pointerLogical)) {
        return MenuHit::OpenCharacterSelect;
    }

    return MenuHit::None;
}

MenuHit MenuPainter::hitTestCharacterSelect(
    const QPointF& pointerLogical) const {
    for (int i = 0; i < 3; ++i) {
        if (characterActionRect(i).contains(pointerLogical)) {
            return (i == 0)
                ? MenuHit::PreviousCharacter
                : (i == 1)
                    ? MenuHit::NextCharacter
                    : MenuHit::ConfirmCharacter;
        }
    }

    return MenuHit::None;
}

MenuHit MenuPainter::hitTestSettings(
    const QPointF& pointerLogical,
    SettingsPanel panel) const {
    for (int i = 0; i < 3; ++i) {
        if (settingsActionRect(i).contains(pointerLogical)) {
            return (i == 0)
                ? MenuHit::SettingsBack
                : (i == 1)
                    ? MenuHit::SettingsPreviousPage
                    : MenuHit::SettingsNextPage;
        }
    }

    if (panel == SettingsPanel::Volume) {
        for (int i = 0; i < 4; ++i) {
            if (settingsVolumeButtonRect(i).contains(pointerLogical)) {
                switch (i) {
                case 0:
                    return MenuHit::BackgroundVolumeDown;
                case 1:
                    return MenuHit::BackgroundVolumeUp;
                case 2:
                    return MenuHit::GameVolumeDown;
                case 3:
                    return MenuHit::GameVolumeUp;
                default:
                    break;
                }
            }
        }
    }

    return MenuHit::None;
}

} // namespace QtPort