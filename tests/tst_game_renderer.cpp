#include "game/game_state.h"
#include "game/game_session.h"
#include "game/level/level_controller.h"
#include "platform/input_state.h"
#include "platform/resource_paths.h"
#include "render/asset_store.h"
#include "render/game_renderer.h"
#include "render/minimap_renderer.h"
#include "render/sprite_draw.h"
#include "render/world_entity_renderer.h"
#include "platform/viewport_transform.h"

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QStringList>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include <algorithm>
#include <array>
#include <cstddef>

using namespace QtPort;

namespace {
LevelDefinition minimalLevel() {
    LevelDefinition level;
    level.id = LevelId::IcefieldMinimal;
    level.worldBounds = QRectF(0.0, 0.0, 3200.0, 2400.0);
    level.playableBounds = QRectF(84.0, 84.0, 3032.0, 2232.0);
    level.playerSpawn = QPointF(1600.0, 1200.0);

    ObstacleDefinition rock;
    rock.kind = ObstacleKind::Rock;
    rock.worldPosition = QPointF(1510.0, 1150.0);
    rock.size = QSizeF(62.0, 58.0);
    level.obstacles.push_back(rock);

    ObstacleDefinition rail;
    rail.kind = ObstacleKind::Rail;
    rail.worldPosition = QPointF(1600.0, 1260.0);
    rail.size = QSizeF(90.0, 35.0);
    level.obstacles.push_back(rail);
    return level;
}

GameState sampleSnapshot(const LevelDefinition& level) {
    // Synthetic read-only test snapshot, not an alternative combat state owner.
    GameState state;
    state.nowMs = 480;
    state.levelId = LevelId::IcefieldMinimal;
    state.camera.worldTopLeft = QPointF(1200.0, 900.0);
    state.camera.logicalSize = QSizeF(800.0, 600.0);
    state.player.character = CharacterId::Moon;
    state.player.pose.worldPosition = level.playerSpawn;
    state.player.pose.faceRight = true;
    state.player.pose.action = ActorAction::Walk;
    state.player.pose.actionStartedAtMs = 0;
    state.player.maxHp = 100;
    state.player.hp = 70;

    EnemyState miner;
    miner.id = 1;
    miner.kind = EnemyKind::Miner;
    miner.pose.worldPosition = QPointF(1800.0, 1200.0);
    miner.pose.faceRight = false;
    miner.pose.action = ActorAction::Idle;
    miner.maxHp = 40;
    miner.hp = 25;
    miner.alive = true;
    miner.visible = true;
    state.enemies.push_back(miner);

    AttackView bullet;
    bullet.id = 2;
    bullet.kind = AttackKind::PlayerBullet;
    bullet.worldPosition = QPointF(1700.0, 1200.0);
    bullet.angleDegrees = 0.0;
    state.attacks.push_back(bullet);

    AttackView minerBullet;
    minerBullet.id = 3;
    minerBullet.kind = AttackKind::MinerBullet;
    minerBullet.worldPosition = QPointF(1740.0, 1260.0);
    minerBullet.angleDegrees = 35.0;
    state.attacks.push_back(minerBullet);

    for (const ObstacleDefinition& definition : level.obstacles) {
        ObstacleState obstacle;
        obstacle.definition = definition;
        obstacle.id = static_cast<EntityId>(state.obstacles.size() + 4);
        state.obstacles.push_back(obstacle);
    }
    return state;
}

QImage renderToImage(const GameRenderer& renderer,
                     const GameState& state,
                     bool showMinimap = false) {
    QImage image(800, 600, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(32, 36, 48));
    {
        QPainter painter(&image);
        renderer.draw(painter, state, showMinimap);
    }
    return image;
}

bool startD02Minimal(GameSession& session,
                     LevelController& levels,
                     QString* error) {
    const LevelDefinition* definition =
        levels.definition(LevelId::IcefieldMinimal);
    if (!definition) {
        if (error) {
            *error = QStringLiteral("IcefieldMinimal definition is missing");
        }
        return false;
    }

    SessionOptions options;
    options.character = CharacterId::Moon;
    options.randomSeed = 42;
    if (!session.initialize(options, *definition, 0, error)) {
        return false;
    }
    levels.reset(options.randomSeed);
    return levels.start(session, 0, error);
}

bool runD02Step(GameSession& session,
                LevelController& levels,
                const InputFrame& input,
                qint64 nowMs,
                QString* error) {
    return session.updateActors(input, nowMs, error) &&
           levels.advance(session, nowMs, error) &&
           session.updateCombat(nowMs, error);
}

InputEvent moonAttackEvent(InputEventKind kind,
                           quint64 sequence,
                           const QPointF& logicalPosition,
                           bool insideViewport) {
    return {sequence, kind, InputAction::Attack, false,
            logicalPosition, insideViewport};
}

QPointF firstEnemyLogicalPosition(const GameState& state) {
    if (state.enemies.empty()) {
        return {};
    }
    return state.enemies.front().pose.worldPosition -
           state.camera.worldTopLeft;
}

int changedPixelCount(const QImage& left, const QImage& right) {
    if (left.size() != right.size()) {
        return -1;
    }
    int changed = 0;
    for (int y = 0; y < left.height(); ++y) {
        for (int x = 0; x < left.width(); ++x) {
            if (left.pixel(x, y) != right.pixel(x, y)) {
                ++changed;
            }
        }
    }
    return changed;
}

QString previewPath(const QString& fileName) {
    return QDir::current().filePath(fileName);
}

// Only the resources needed by the full Moon + Icefield renderer. The
// incomplete fixture below intentionally excludes exactly one boss PNG, not
// unrelated menu/audio assets and not the already playable minimal assets.
QStringList fullIcefieldRequiredPaths() {
    return {
        QStringLiteral("character/月神/月神.gif"),
        QStringLiteral("character/月神/月神行走.gif"),
        QStringLiteral("character/月神/月神死亡.png"),
        QStringLiteral("character/冰原/矿工/精英矿工待机.gif"),
        QStringLiteral("character/冰原/矿工/精英矿工行走.gif"),
        QStringLiteral("character/冰原/矿工/精英矿工死亡.png"),
        QStringLiteral("character/爱神/粒子.png"),
        QStringLiteral("character/冰原/矿工/矩形子弹_蓝.png"),
        QStringLiteral("character/冰原/item/冰原墙壁.png"),
        QStringLiteral("character/月神/月神瞄准圈.png"),
        QStringLiteral("character/月神/月神箭雨.png"),
        QStringLiteral("character/冰原/大雪猿/大雪猿待机.gif"),
        QStringLiteral("character/冰原/大雪猿/大雪猿行走.gif"),
        QStringLiteral("character/冰原/大雪猿/大雪猿死亡.png"),
        QStringLiteral("state/破防.gif"),
        QStringLiteral("character/冰原/雪山大猿王/雪山大猿王待机.gif"),
        QStringLiteral("character/冰原/雪山大猿王/雪山大猿王行走.gif"),
        QStringLiteral("character/冰原/雪山大猿王/雪山大猿王怒吼.gif"),
        QStringLiteral("character/冰原/雪山大猿王/雪山大猿王跳.gif"),
        QStringLiteral("character/冰原/雪山大猿王/雪山大猿王死亡.png"),
        QStringLiteral("character/冰原/雪山大猿王/十字形子弹-敌方.png"),
        QStringLiteral("character/冰原/雪山大猿王/冰刺.png"),
        QStringLiteral("state/status bar/能量.png"),
        QStringLiteral("state/water/恢复药水.png"),
        QStringLiteral("state/water/能量药水.png"),
        QStringLiteral("state/water/生命药水.png"),
        QStringLiteral("character/月神/月神火球.png"),
        QStringLiteral("character/月神/月神能量波.png"),
        QStringLiteral("character/月神/月神魔法囚笼.png"),
        QStringLiteral("state/status bar/生命值.png"),
        QStringLiteral("state/status bar/护甲.png"),
        QStringLiteral("character/月神/月神魔法弓.png"),
        QStringLiteral("character/冰原/item/冰原大石头.png"),
        QStringLiteral("character/冰原/item/冰原矿车.png"),
        QStringLiteral("character/冰原/item/冰原损坏的矿车.png"),
        QStringLiteral("character/冰原/item/冰原矿石墙壁.png"),
        QStringLiteral("character/冰原/item/冰原铁轨.png"),
        QStringLiteral("character/冰原/item/冰原箱子.png"),
        QStringLiteral("character/冰原/item/火炬.gif")
    };
}

bool copyAssetsExcept(const QString& destinationRoot,
                      const QString& excludedPath,
                      QString* error) {
    for (const QString& relativePath : fullIcefieldRequiredPaths()) {
        if (relativePath == excludedPath) continue;
        const QString source = ResourcePaths::file(relativePath);
        const QString destination = QDir(destinationRoot).filePath(relativePath);
        if (!QDir().mkpath(QFileInfo(destination).absolutePath()) ||
            !QFile::copy(source, destination)) {
            if (error) {
                *error = QStringLiteral("Cannot prepare test asset %1 -> %2")
                             .arg(source, destination);
            }
            return false;
        }
    }
    return true;
}
} // namespace

class GameRendererTest final : public QObject {
    Q_OBJECT
private slots:
    void minimalSnapshotDrawAndRepeat();
    void moonChargeAndRainRenderFromD02SessionState();
    void icefieldGroundAndBoundaryMatchOriginalAtCenterAndEdge();
    void failedPrepareKeepsPreviouslyPreparedScene();
    void minimapToggleIsReadOnly();
    void minimapMatchesOriginalCameraIndependence();
    void shockwaveRenderDoesNotChangeCombatState();
    void eliteBossProjectilesSpikesDropsRenderReadOnly();
    void fullIcefieldPrepareSucceeds();
    void missingFullIcefieldAssetPreservesPreviousScene();
    void iceSpikeExpansionMatchesOriginalEndpoints();
    void resetDoesNotRetainPreviousGameEffects();
    void allCharactersCanPrepareAndDraw();
    void deathSpritesPreserveOpaqueBlackPixels();
};

void GameRendererTest::minimalSnapshotDrawAndRepeat() {
    AssetStore assets;
    GameRenderer renderer(assets);
    const LevelDefinition level = minimalLevel();
    QString error;
    QVERIFY2(renderer.prepare(CharacterId::Moon, level, &error), qPrintable(error));
    QVERIFY(error.isEmpty());

    const GameState state = sampleSnapshot(level);
    QCOMPARE(worldToLogical(state.player.pose.worldPosition, state.camera),
             QPointF(400.0, 300.0));

    const QImage first = renderToImage(renderer, state);
    QVERIFY(!first.isNull());
    QImage untouched(800, 600, QImage::Format_ARGB32_Premultiplied);
    untouched.fill(QColor(32, 36, 48));
    QVERIFY2(first != untouched, "Renderer did not draw anything to the offscreen image");

    const QImage second = renderToImage(renderer, state);
    QVERIFY2(first == second, "Drawing same snapshot twice produced different pixels");
    QCOMPARE(state.nowMs, qint64(480));
    QCOMPARE(state.player.hp, 70);
    QCOMPARE(state.player.pose.worldPosition, QPointF(1600.0, 1200.0));
    QCOMPARE(state.enemies.size(), std::size_t(1));
    QCOMPARE(state.enemies.front().hp, 25);
    QCOMPARE(state.attacks.size(), std::size_t(2));
    QCOMPARE(state.obstacles.size(), std::size_t(2));
    QVERIFY(state.enemies.front().alive);
    QVERIFY(!state.obstacles.front().destroyed);

    const QString outputPath = QDir::current().filePath(QStringLiteral("b02_icefield_minimal.png"));
    QVERIFY2(first.save(outputPath), qPrintable(outputPath));
    qInfo().noquote() << "B-02 offscreen preview:" << outputPath;
}

void GameRendererTest::moonChargeAndRainRenderFromD02SessionState() {
    AssetStore assets;
    GameRenderer renderer(assets);
    LevelController levels;
    const LevelDefinition* level =
        levels.definition(LevelId::IcefieldMinimal);
    QVERIFY(level);

    QString error;
    QVERIFY2(renderer.prepare(CharacterId::Moon, *level, &error),
             qPrintable(error));

    GameSession session;
    QVERIFY2(startD02Minimal(session, levels, &error), qPrintable(error));
    QVERIFY(session.state());
    QVERIFY(!session.state()->enemies.empty());

    const QPointF target = firstEnemyLogicalPosition(*session.state());
    InputFrame press;
    press.heldActions.insert(InputAction::Attack);
    press.events.push_back(
        moonAttackEvent(InputEventKind::Pressed, 1, target, true));
    QVERIFY2(runD02Step(session, levels, press, 0, &error),
             qPrintable(error));

    for (qint64 nowMs = 30; nowMs < 1020; nowMs += 30) {
        InputFrame held;
        held.heldActions.insert(InputAction::Attack);
        QVERIFY2(runD02Step(session, levels, held, nowMs, &error),
                 qPrintable(error));
    }

    const GameState* chargeState = session.state();
    QVERIFY(chargeState);
    QVERIFY(chargeState->player.charging);
    const auto charge = std::find_if(
        chargeState->effects.cbegin(), chargeState->effects.cend(),
        [](const EffectView& effect) {
            return effect.kind == EffectKind::MoonCharge;
        });
    QVERIFY(charge != chargeState->effects.cend());
    QVERIFY(charge->radius > 0.0);
    QCOMPARE(charge->worldPosition,
             target + chargeState->camera.worldTopLeft);

    const qreal chargeRadius = charge->radius;
    const std::size_t chargeEnemyCount = chargeState->enemies.size();
    const int chargePlayerHp = chargeState->player.hp;
    const QImage chargeImage = renderToImage(renderer, *chargeState);
    QVERIFY2(renderToImage(renderer, *chargeState) == chargeImage,
             "Repeated MoonCharge drawing must be deterministic");
    QCOMPARE(chargeState->player.hp, chargePlayerHp);
    QCOMPARE(chargeState->enemies.size(), chargeEnemyCount);
    QCOMPARE(charge->radius, chargeRadius);
    GameState withoutCharge = *chargeState;
    withoutCharge.effects.erase(
        std::remove_if(
            withoutCharge.effects.begin(), withoutCharge.effects.end(),
            [](const EffectView& effect) {
                return effect.kind == EffectKind::MoonCharge;
            }),
        withoutCharge.effects.end());
    // Keep all other D-02 fields unchanged. In particular, preserve
    // player.charging so the comparison isolates the MoonCharge effect
    // rather than merely the player's countdown boxes.
    const QImage noChargeImage = renderToImage(renderer, withoutCharge);
    QVERIFY2(changedPixelCount(chargeImage, noChargeImage) > 20,
             "A real D-02 MoonCharge state must change rendered pixels");
    QVERIFY2(chargeImage.save(previewPath(QStringLiteral("b02_moon_charge.png"))),
             "Could not save the MoonCharge regression preview");

    InputFrame release;
    release.events.push_back(
        moonAttackEvent(InputEventKind::Released, 2,
                        QPointF(-10.0, -10.0), false));
    QVERIFY2(runD02Step(session, levels, release, 1020, &error),
             qPrintable(error));

    const GameState* rainState = session.state();
    QVERIFY(rainState);
    QVERIFY(!rainState->player.charging);
    const auto rain = std::find_if(
        rainState->effects.cbegin(), rainState->effects.cend(),
        [](const EffectView& effect) {
            return effect.kind == EffectKind::MoonRain;
        });
    QVERIFY(rain != rainState->effects.cend());
    QVERIFY(rain->radius > 0.0);
    QCOMPARE(rain->worldPosition,
             target + rainState->camera.worldTopLeft);
    QCOMPARE(rain->startedAtMs, qint64(1020));

    const qreal rainRadius = rain->radius;
    const std::size_t rainEnemyCount = rainState->enemies.size();
    const int rainPlayerHp = rainState->player.hp;
    const QImage rainImage = renderToImage(renderer, *rainState);
    QVERIFY2(renderToImage(renderer, *rainState) == rainImage,
             "Repeated MoonRain drawing must be deterministic");
    QCOMPARE(rainState->player.hp, rainPlayerHp);
    QCOMPARE(rainState->enemies.size(), rainEnemyCount);
    QCOMPARE(rain->radius, rainRadius);
    GameState withoutRain = *rainState;
    withoutRain.effects.erase(
        std::remove_if(
            withoutRain.effects.begin(), withoutRain.effects.end(),
            [](const EffectView& effect) {
                return effect.kind == EffectKind::MoonRain;
            }),
        withoutRain.effects.end());
    const QImage noRainImage = renderToImage(renderer, withoutRain);
    QVERIFY2(changedPixelCount(rainImage, noRainImage) > 100,
             "A real D-02 MoonRain state must render its aim circle and arrow burst");
    // Compare against the same aim circle without arrows across a complete fall cycle.
    GameState sampledRain = *rainState;
    const auto rainIndex = std::distance(rainState->effects.cbegin(), rain);
    constexpr qreal fullRadius = 165.0;
    const QPoint center = rainImage.rect().center();
    sampledRain.effects[rainIndex].worldPosition = QPointF(center) + sampledRain.camera.worldTopLeft;
    sampledRain.effects[rainIndex].radius = fullRadius;
    GameState circleOnly = sampledRain;
    circleOnly.effects[rainIndex].kind = EffectKind::MoonCharge;
    const int innerExtent = qFloor(fullRadius * 0.65);
    const int horizontalGap = qCeil(fullRadius * 0.24);
    // The previous shared landing Y plus half the sprite height could not reach this far down.
    const int lowerGap = qCeil(fullRadius * 0.46);
    std::array<int, 4> quadrantPixels{};
    for (qint64 offsetMs = 0; offsetMs < 420; offsetMs += 30) {
        sampledRain.nowMs = circleOnly.nowMs = rain->startedAtMs + offsetMs;
        const QImage arrows = renderToImage(renderer, sampledRain);
        const QImage circle = renderToImage(renderer, circleOnly);
        for (int y = -innerExtent; y <= innerExtent; ++y) {
            for (int x = -innerExtent; x <= innerExtent; ++x) {
                if (std::abs(x) < horizontalGap || (y > -horizontalGap && y < lowerGap)) {
                    continue;
                }
                const QPoint pixel = center + QPoint(x, y);
                if (arrows.pixel(pixel) != circle.pixel(pixel)) {
                    ++quadrantPixels[(y > 0 ? 2 : 0) + (x > 0 ? 1 : 0)];
                }
            }
        }
    }
    for (int pixels : quadrantPixels) {
        QVERIFY2(pixels > 100, "MoonRain arrows must reach away from the center in all four quadrants");
    }
    QVERIFY2(rainImage.save(previewPath(QStringLiteral("b02_moon_rain.png"))),
             "Could not save the MoonRain regression preview");
}

void GameRendererTest::icefieldGroundAndBoundaryMatchOriginalAtCenterAndEdge() {
    AssetStore assets;
    GameRenderer renderer(assets);
    LevelDefinition level = minimalLevel();
    level.obstacles.clear();

    QString error;
    QVERIFY2(renderer.prepare(CharacterId::Moon, level, &error),
             qPrintable(error));

    GameState center;
    center.nowMs = 0;
    center.levelId = LevelId::IcefieldMinimal;
    center.camera.worldTopLeft = QPointF(1200.0, 900.0);
    center.camera.logicalSize = QSizeF(800.0, 600.0);
    center.player.character = CharacterId::Moon;
    center.player.pose.worldPosition = QPointF(1600.0, 1200.0);
    center.player.maxHp = 15;
    center.player.hp = 15;

    const QImage centerImage = renderToImage(renderer, center);
    // World (1210, 946) lies in original tile (27, 21). Its hash selects
    // palette entry 2, and the original hash does not add an accent patch.
    QCOMPARE(centerImage.pixelColor(10, 46), QColor(166, 190, 201));
    // These two samples lie exactly on the old 80 px grid lines. DrawGrid()
    // in the fixed original is empty, so they must remain untouched tile colors.
    QCOMPARE(centerImage.pixelColor(80, 180), QColor(188, 206, 214));
    QCOMPARE(centerImage.pixelColor(10, 60), QColor(166, 190, 201));
    QVERIFY2(centerImage.save(previewPath(QStringLiteral("b02_icefield_center.png"))),
             "Could not save the Icefield center regression preview");

    GameState edge = center;
    edge.camera.worldTopLeft = QPointF(0.0, 0.0);
    edge.player.pose.worldPosition = QPointF(1600.0, 1200.0);
    const QImage edgeImage = renderToImage(renderer, edge);

    const QColor voidColor(10, 28, 48);
    int visibleWallPixels = 0;
    // The top-left 84 px perimeter is tiled with the original ice-wall asset.
    // Ignore its last 10 rows, where the original inner trim overlaps it.
    for (int y = 0; y < 74; ++y) {
        for (int x = 336; x < 420; ++x) {
            if (edgeImage.pixelColor(x, y) != voidColor) {
                ++visibleWallPixels;
            }
        }
    }
    QVERIFY2(visibleWallPixels > 100,
             "The original outer ice-wall perimeter must be visible at the map edge");
    QCOMPARE(edgeImage.pixelColor(80, 200), QColor(214, 229, 236));
    QCOMPARE(edgeImage.pixelColor(86, 200), QColor(128, 156, 170));
    QVERIFY2(edgeImage.save(previewPath(QStringLiteral("b02_icefield_edge.png"))),
             "Could not save the Icefield edge regression preview");

    GameState farEdge = center;
    farEdge.camera.worldTopLeft = QPointF(2400.0, 1800.0);
    const QImage farEdgeImage = renderToImage(renderer, farEdge);
    int visibleFarWallPixels = 0;
    for (int y = 0; y < 48; ++y) {
        for (int x = 730; x < 800; ++x) {
            if (farEdgeImage.pixelColor(x, y) != voidColor) {
                ++visibleFarWallPixels;
            }
        }
    }
    for (int y = 530; y < 600; ++y) {
        for (int x = 730; x < 800; ++x) {
            if (farEdgeImage.pixelColor(x, y) != voidColor) {
                ++visibleFarWallPixels;
            }
        }
    }
    QVERIFY2(visibleFarWallPixels > 100,
             "The right and bottom ice-wall perimeter must be visible at the far map edge");
    QCOMPARE(farEdgeImage.pixelColor(722, 300), QColor(214, 229, 236));
    QCOMPARE(farEdgeImage.pixelColor(712, 300), QColor(128, 156, 170));
    QCOMPARE(farEdgeImage.pixelColor(300, 522), QColor(214, 229, 236));
    QCOMPARE(farEdgeImage.pixelColor(300, 512), QColor(128, 156, 170));
    QVERIFY2(farEdgeImage.save(previewPath(QStringLiteral("b02_icefield_far_edge.png"))),
             "Could not save the far-edge regression preview");
}

void GameRendererTest::minimapToggleIsReadOnly() {
    AssetStore assets;
    GameRenderer renderer(assets);

    const LevelDefinition level = minimalLevel();

    QString error;
    QVERIFY2(
        renderer.prepare(CharacterId::Moon, level, &error),
        qPrintable(error)
    );

    const GameState state = sampleSnapshot(level);

    const int originalHp = state.player.hp;
    const std::size_t originalEnemyCount = state.enemies.size();
    const std::size_t originalAttackCount = state.attacks.size();
    const std::size_t originalObstacleCount = state.obstacles.size();

    // The only difference between these renders is showMinimap.
    const QImage hidden = renderToImage(renderer, state, false);
    const QImage shown = renderToImage(renderer, state, true);

    QVERIFY(!hidden.isNull());
    QVERIFY(!shown.isNull());

    QVERIFY2(
        changedPixelCount(hidden, shown) > 200,
        "showMinimap must visibly change the rendered image"
    );

    // Rendering the same snapshot must be deterministic.
    const QImage shownAgain = renderToImage(renderer, state, true);

    QVERIFY2(
        shown == shownAgain,
        "Minimap rendering must be deterministic"
    );

    // Rendering must never advance or alter combat state.
    QCOMPARE(state.player.hp, originalHp);
    QCOMPARE(state.enemies.size(), originalEnemyCount);
    QCOMPARE(state.attacks.size(), originalAttackCount);
    QCOMPARE(state.obstacles.size(), originalObstacleCount);

    QVERIFY2(
        shown.save(previewPath(QStringLiteral("b03_minimap.png"))),
        "Could not save minimap preview"
    );
}

void GameRendererTest::minimapMatchesOriginalCameraIndependence() {
    const LevelDefinition level = minimalLevel();
    GameState state = sampleSnapshot(level);

    // Original displays living enemies on the map even when world rendering
    // limits their visibility. Camera motion must not move their markers.
    state.enemies.front().visible = false;
    const GameState before = state;

    auto drawMap = [&](const GameState& snapshot) {
        QImage image(800, 600, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        MinimapRenderer::draw(painter, snapshot, level.worldBounds,
                              level.playableBounds);
        return image;
    };

    const QImage first = drawMap(state);
    state.camera.worldTopLeft = QPointF(300.0, 120.0);
    const QImage moved = drawMap(state);
    QCOMPARE(first, moved);

    // A 600x450 panel centered in the logical 800x600 viewport; there is
    // no always-visible bottom-right miniature panel in the original.
    QVERIFY(first.pixelColor(100, 75).alpha() > 0);
    QCOMPARE(first.pixelColor(20, 20).alpha(), 0);
    QCOMPARE(state.enemies.size(), before.enemies.size());
    QCOMPARE(state.enemies.front().hp, before.enemies.front().hp);
    QCOMPARE(state.player.hp, before.player.hp);
}

void GameRendererTest::shockwaveRenderDoesNotChangeCombatState() {
    AssetStore assets;
    GameRenderer renderer(assets);
    const LevelDefinition level = minimalLevel();
    QString error;
    QVERIFY2(renderer.prepare(CharacterId::Moon, level, &error),
             qPrintable(error));

    GameState state = sampleSnapshot(level);
    const QImage withoutWave = renderToImage(renderer, state);

    EffectView wave;
    wave.id = 99;
    wave.kind = EffectKind::Shockwave;
    wave.phase = EffectPhase::Active;
    wave.worldPosition = QPointF(1500.0, 1220.0);
    wave.radius = 48.0;
    wave.endsAtMs = 1000;
    state.effects.push_back(wave);
    const GameState original = state;

    const QImage withWave = renderToImage(renderer, state);
    QVERIFY2(changedPixelCount(withoutWave, withWave) > 100,
             "Active shockwave must be visible at its world position");
    QCOMPARE(renderToImage(renderer, state), withWave);
    QCOMPARE(state.enemies.size(), original.enemies.size());
    QCOMPARE(state.attacks.size(), original.attacks.size());
    QCOMPARE(state.effects.size(), original.effects.size());
    QCOMPARE(state.effects.front().radius, original.effects.front().radius);
    QCOMPARE(state.player.hp, original.player.hp);
}

void GameRendererTest::eliteBossProjectilesSpikesDropsRenderReadOnly() {
    AssetStore assets;
    GameRenderer renderer(assets);
    const LevelDefinition level = minimalLevel();
    QString error;
    QVERIFY2(renderer.prepare(CharacterId::Moon, level, &error),
             qPrintable(error));

    // The playable --minimal level does not spawn elites or a Boss. Exercise
    // only the rendering interface with synthetic read-only state, without
    // introducing a second combat system or changing level wave counts.
    GameState state = sampleSnapshot(level);
    state.phase = BattlePhase::BossFight;
    state.enemies.clear();
    state.attacks.clear();
    state.obstacles.clear();
    const QImage baseline = renderToImage(renderer, state);

    EnemyState elite;
    elite.id = 101;
    elite.kind = EnemyKind::SnowApe;
    elite.tier = EnemyTier::Elite;
    elite.pose.worldPosition = QPointF(1390.0, 1170.0);
    elite.pose.action = ActorAction::Walk;
    elite.alive = true;
    elite.visible = true;
    elite.hp = 35;
    elite.maxHp = 50;
    elite.breakStateActive = true;
    state.enemies.push_back(elite);
    const QImage withElite = renderToImage(renderer, state);
    QVERIFY2(changedPixelCount(baseline, withElite) > 100,
             "Elite SnowApe must use its original sprite");

    EnemyState boss;
    boss.id = 102;
    boss.kind = EnemyKind::SnowApeKing;
    boss.tier = EnemyTier::Boss;
    boss.pose.worldPosition = QPointF(1800.0, 1300.0);
    boss.pose.action = ActorAction::Roar;
    boss.alive = true;
    boss.visible = true;
    boss.hp = 200;
    boss.maxHp = 300;
    state.enemies.push_back(boss);
    const QImage withBoss = renderToImage(renderer, state);
    QVERIFY2(changedPixelCount(withElite, withBoss) > 100,
             "Boss Roar animation must use its original GIF");

    AttackView bossBullet;
    bossBullet.id = 103;
    bossBullet.kind = AttackKind::BossCrossBullet;
    bossBullet.worldPosition = QPointF(1550.0, 1050.0);
    bossBullet.angleDegrees = 45.0;
    state.attacks.push_back(bossBullet);
    const QImage withBullet = renderToImage(renderer, state);
    QVERIFY2(changedPixelCount(withBoss, withBullet) > 20,
             "Boss cross bullet must use its original texture");

    EffectView spikes;
    spikes.id = 104;
    spikes.kind = EffectKind::IceSpikeRow;
    spikes.phase = EffectPhase::Active;
    spikes.worldPosition = QPointF(1320.0, 1420.0);
    spikes.direction = QPointF(1.0, 0.0);
    spikes.worldSize = QSizeF(430.0, 86.0);
    spikes.revealedCount = 3;
    spikes.endsAtMs = 2500;
    state.effects.push_back(spikes);
    const QImage withSpikes = renderToImage(renderer, state);
    QVERIFY2(changedPixelCount(withBullet, withSpikes) > 50,
             "Four revealed IceSpike sprites must be visible");

    for (int i = 0; i < 4; ++i) {
        DropState drop;
        drop.id = static_cast<EntityId>(105 + i);
        drop.kind = static_cast<DropKind>(i);
        drop.worldPosition = QPointF(1350.0 + i * 70.0, 1000.0);
        drop.active = true;
        state.drops.push_back(drop);
    }
    const GameState beforeDraw = state;
    const QImage complete = renderToImage(renderer, state);
    QVERIFY2(changedPixelCount(withSpikes, complete) > 50,
             "Four original drop icons must be visible");
    QCOMPARE(renderToImage(renderer, state), complete);

    QCOMPARE(state.enemies.size(), beforeDraw.enemies.size());
    QCOMPARE(state.enemies[0].hp, beforeDraw.enemies[0].hp);
    QCOMPARE(state.enemies[1].hp, beforeDraw.enemies[1].hp);
    QCOMPARE(state.attacks.size(), beforeDraw.attacks.size());
    QCOMPARE(state.effects.size(), beforeDraw.effects.size());
    QCOMPARE(state.drops.size(), beforeDraw.drops.size());
    QCOMPARE(state.player.hp, beforeDraw.player.hp);
    QCOMPARE(state.player.energy, beforeDraw.player.energy);

    QVERIFY2(complete.save(previewPath(QStringLiteral("b03_full_entities.png"))),
             "Could not save synthetic Elite/Boss/effects preview");
}

void GameRendererTest::failedPrepareKeepsPreviouslyPreparedScene() {
    AssetStore assets;
    GameRenderer renderer(assets);
    const LevelDefinition level = minimalLevel();
    QString error;
    QVERIFY2(renderer.prepare(CharacterId::Moon, level, &error), qPrintable(error));
    const GameState state = sampleSnapshot(level);
    const QImage before = renderToImage(renderer, state);

    LevelDefinition invalidLevel = level;
    invalidLevel.worldBounds = QRectF();
    QVERIFY(!renderer.prepare(CharacterId::Sun, invalidLevel, &error));
    QVERIFY2(!error.isEmpty(), "Failed prepare must report a reason");
    QVERIFY2(renderToImage(renderer, state) == before,
             "Failed prepare changed the previously prepared renderer");

    renderer.reset();
    QVERIFY2(renderToImage(renderer, state) == before,
             "reset() lost cross-game prepared assets");
}

void GameRendererTest::fullIcefieldPrepareSucceeds() {
    LevelController levels;
    const LevelDefinition* level = levels.definition(LevelId::Icefield);
    QVERIFY(level);
    QVERIFY(level->id == LevelId::Icefield);
    QVERIFY(level->wave.bossEnabled);
    QVERIFY(level->wave.eliteEnemyCount > 0);
    QVERIFY(!level->obstacles.empty());

    AssetStore assets;
    GameRenderer renderer(assets);
    QString error;
    QVERIFY2(renderer.prepare(CharacterId::Moon, *level, &error),
             qPrintable(error));
    QVERIFY(error.isEmpty());

    GameState state = sampleSnapshot(*level);
    state.levelId = LevelId::Icefield;
    state.obstacles.clear();
    for (const ObstacleDefinition& definition : level->obstacles) {
        ObstacleState obstacle;
        obstacle.definition = definition;
        obstacle.id = static_cast<EntityId>(state.obstacles.size() + 1);
        state.obstacles.push_back(obstacle);
    }
    const auto originalObstacleCount = state.obstacles.size();
    const QImage first = renderToImage(renderer, state);
    QCOMPARE(renderToImage(renderer, state), first);
    QVERIFY(first.pixelColor(400, 300) != QColor(32, 36, 48));
    QCOMPARE(state.obstacles.size(), originalObstacleCount);
}

void GameRendererTest::missingFullIcefieldAssetPreservesPreviousScene() {
    LevelController levels;
    const LevelDefinition* full = levels.definition(LevelId::Icefield);
    const LevelDefinition* minimal = levels.definition(LevelId::IcefieldMinimal);
    QVERIFY(full);
    QVERIFY(minimal);

    const QString missing =
        QStringLiteral("character/冰原/雪山大猿王/冰刺.png");
    QTemporaryDir incompleteAssets;
    QVERIFY(incompleteAssets.isValid());
    QString fixtureError;
    QVERIFY2(copyAssetsExcept(incompleteAssets.path(), missing, &fixtureError),
             qPrintable(fixtureError));
    QVERIFY(!QFileInfo::exists(QDir(incompleteAssets.path()).filePath(missing)));

    AssetStore assets(incompleteAssets.path());
    GameRenderer renderer(assets);
    QString error;
    QVERIFY2(renderer.prepare(CharacterId::Moon, *minimal, &error),
             qPrintable(error));
    const GameState oldState = sampleSnapshot(*minimal);
    const QImage before = renderToImage(renderer, oldState);

    QVERIFY(!renderer.prepare(CharacterId::Moon, *full, &error));
    QVERIFY2(error.contains(missing), qPrintable(error));
    QVERIFY2(error.contains(incompleteAssets.path()), qPrintable(error));
    QVERIFY2(error.contains(QStringLiteral("Failed to read image")),
             qPrintable(error));
    QCOMPARE(renderToImage(renderer, oldState), before);
    renderer.reset();
    QCOMPARE(renderToImage(renderer, oldState), before);

    // The same reduced asset set is valid when the full-level wave config
    // explicitly disables its boss phase. Required art follows configuration.
    LevelDefinition withoutBoss = *full;
    withoutBoss.wave.bossEnabled = false;
    QVERIFY2(renderer.prepare(CharacterId::Moon, withoutBoss, &error),
             qPrintable(error));
    QVERIFY(error.isEmpty());
}

void GameRendererTest::iceSpikeExpansionMatchesOriginalEndpoints() {
    EffectView row;
    row.kind = EffectKind::IceSpikeRow;
    row.worldSize = QSizeF(4.0 * 86.0, 86.0);

    // Original: for (d = 0; d <= min(revealedCount * 86, length); d += 86).
    // revealedCount tracks intervals, not the number of painted images.
    row.revealedCount = 0;
    QCOMPARE(WorldEntityRenderer::visibleSpikeCount(row), 1); // start
    row.revealedCount = 2;
    QCOMPARE(WorldEntityRenderer::visibleSpikeCount(row), 3); // expanding
    row.revealedCount = 4;
    QCOMPARE(WorldEntityRenderer::visibleSpikeCount(row), 5); // end included
    row.revealedCount = 20;
    QCOMPARE(WorldEntityRenderer::visibleSpikeCount(row), 5); // clamped

    row.worldSize.setWidth(2.5 * 86.0);
    row.revealedCount = 0;
    QCOMPARE(WorldEntityRenderer::visibleSpikeCount(row), 1);
    row.revealedCount = 1;
    QCOMPARE(WorldEntityRenderer::visibleSpikeCount(row), 2);
    row.revealedCount = 20;
    QCOMPARE(WorldEntityRenderer::visibleSpikeCount(row), 3);

    row.worldSize.setWidth(0.5 * 86.0);
    QCOMPARE(WorldEntityRenderer::visibleSpikeCount(row), 1);
    row.worldSize.setWidth(-1.0);
    QCOMPARE(WorldEntityRenderer::visibleSpikeCount(row), 0);
}

void GameRendererTest::resetDoesNotRetainPreviousGameEffects() {
    AssetStore assets;
    GameRenderer renderer(assets);

    const LevelDefinition level = minimalLevel();
    QString error;

    QVERIFY2(
        renderer.prepare(CharacterId::Moon, level, &error),
        qPrintable(error)
    );

    // A snapshot without temporary effects.
    GameState cleanState = sampleSnapshot(level);
    cleanState.effects.clear();

    const QImage cleanImage = renderToImage(renderer, cleanState);

    // Simulate a dash afterimage from the previous game.
    GameState oldState = cleanState;

    EffectView afterimage;
    afterimage.kind = EffectKind::DashAfterimage;
    afterimage.phase = EffectPhase::Fading;
    afterimage.worldPosition =
        cleanState.camera.worldTopLeft + QPointF(520.0, 350.0);
    afterimage.actorPose = cleanState.player.pose;
    afterimage.opacity = 0.8;
    afterimage.startedAtMs = cleanState.nowMs;
    afterimage.endsAtMs = cleanState.nowMs + 500;

    oldState.effects.push_back(afterimage);

    const QImage oldImage = renderToImage(renderer, oldState);

    QVERIFY2(
        changedPixelCount(oldImage, cleanImage) > 20,
        "Dash afterimage should be visible before reset"
    );

    // Reset must not preserve effects in a renderer-side cache.
    renderer.reset();

    const QImage restartedImage =
        renderToImage(renderer, cleanState);

    QVERIFY2(
        restartedImage == cleanImage,
        "Renderer retained a visual effect from the previous game"
    );
}

void GameRendererTest::allCharactersCanPrepareAndDraw() {
    AssetStore assets;
    GameRenderer renderer(assets);
    const LevelDefinition level = minimalLevel();
    QString error;
    for (const CharacterId id : {CharacterId::Moon, CharacterId::Sun,
                                 CharacterId::Love}) {
        QVERIFY2(renderer.prepare(id, level, &error), qPrintable(error));
        GameState snapshot = sampleSnapshot(level);
        snapshot.player.character = id;
        const GameState before = snapshot;
        const QImage image = renderToImage(renderer, snapshot);
        GameState withoutPlayer = snapshot;
        withoutPlayer.player.pose.worldPosition = QPointF(-1000.0, -1000.0);
        QVERIFY2(changedPixelCount(image, renderToImage(renderer, withoutPlayer)) > 20,
                 "Selected character sprite was not rendered");

        GameState dead = snapshot;
        dead.player.pose.action = ActorAction::Dead;
        QVERIFY2(changedPixelCount(image, renderToImage(renderer, dead)) > 20,
                 "Selected character death image was not rendered");

        GameState withSkill = snapshot;
        EffectView effect;
        effect.kind = id == CharacterId::Moon ? EffectKind::MoonFireball
                    : id == CharacterId::Sun ? EffectKind::SunShield
                    : EffectKind::LovePurify;
        effect.worldPosition = QPointF(1820.0, 1320.0);
        effect.worldSize = QSizeF(120.0, 120.0);
        effect.startedAtMs = snapshot.nowMs;
        effect.endsAtMs = snapshot.nowMs + 500;
        withSkill.effects.push_back(effect);
        QVERIFY2(changedPixelCount(image, renderToImage(renderer, withSkill)) > 20,
                 "Selected character skill effect was not rendered");

        QCOMPARE(snapshot.player.character, before.player.character);
        QCOMPARE(renderToImage(renderer, snapshot), image);
    }
}

void GameRendererTest::deathSpritesPreserveOpaqueBlackPixels() {
    // Each original death PNG contains transparent regions and opaque black
    // outline pixels. Black-keying it erases those outlines.
    struct DeathCase {
        CharacterId character;
        QString path;
    };
    const DeathCase cases[] = {
        {CharacterId::Moon, QStringLiteral("character/月神/月神死亡.png")},
        {CharacterId::Sun, QStringLiteral("character/太阳神/太阳神死亡.png")},
        {CharacterId::Love, QStringLiteral("character/爱神/爱神死亡.png")}
    };

    AssetStore assets;
    GameRenderer renderer(assets);
    const LevelDefinition level = minimalLevel();
    QString error;

    for (const DeathCase& deathCase : cases) {
        QVERIFY2(renderer.prepare(deathCase.character, level, &error),
                 qPrintable(error));
        const QImage* source = assets.loadImage(deathCase.path,
                                                Transparency::Alpha, &error);
        QVERIFY2(source != nullptr, qPrintable(error));
        QVERIFY(!source->isNull());

        bool containsOpaqueBlack = false;
        bool containsTransparency = false;
        for (int y = 0; y < source->height(); ++y) {
            for (int x = 0; x < source->width(); ++x) {
                const QColor color = source->pixelColor(x, y);
                containsOpaqueBlack |= color == QColor(0, 0, 0, 255);
                containsTransparency |= color.alpha() < 255;
            }
        }
        QVERIFY2(containsOpaqueBlack, "Test asset has no opaque black outline");
        QVERIFY2(containsTransparency, "Test asset has no native transparency");

        GameState state = sampleSnapshot(level);
        state.player.character = deathCase.character;
        state.player.pose.action = ActorAction::Dead;
        state.player.pose.faceRight = true;
        state.enemies.clear();
        state.attacks.clear();
        state.obstacles.clear();

        const QImage actual = renderToImage(renderer, state);
        GameState withoutPlayer = state;
        withoutPlayer.player.pose.worldPosition = QPointF(-1000.0, -1000.0);
        QImage expected = renderToImage(renderer, withoutPlayer);
        {
            QPainter painter(&expected);
            // All three native death sprites are square and rendered at 96x96.
            drawSprite(painter, *source,
                       SpriteDraw{QRect{}, QRectF(352.0, 252.0, 96.0, 96.0)});
        }
        QVERIFY2(actual.copy(352, 252, 96, 96) ==
                     expected.copy(352, 252, 96, 96),
                 "GameRenderer lost the original death sprite alpha/outline");
    }
}

QTEST_MAIN(GameRendererTest)
#include "tst_game_renderer.moc"
