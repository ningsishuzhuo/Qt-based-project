#include "game/game_state.h"
#include "game/game_session.h"
#include "game/level/level_controller.h"
#include "platform/input_state.h"
#include "render/asset_store.h"
#include "render/game_renderer.h"
#include "platform/viewport_transform.h"

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QImage>
#include <QPainter>
#include <QtTest/QtTest>

#include <algorithm>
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

QImage renderToImage(const GameRenderer& renderer, const GameState& state) {
    QImage image(800, 600, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(32, 36, 48));
    {
        QPainter painter(&image);
        renderer.draw(painter, state, false);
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
} // namespace

class GameRendererTest final : public QObject {
    Q_OBJECT
private slots:
    void minimalSnapshotDrawAndRepeat();
    void moonChargeAndRainRenderFromD02SessionState();
    void icefieldGroundAndBoundaryMatchOriginalAtCenterAndEdge();
    void failedPrepareKeepsPreviouslyPreparedScene();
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
    QCOMPARE(centerImage.pixelColor(80, 100), QColor(188, 206, 214));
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
    QCOMPARE(edgeImage.pixelColor(80, 120), QColor(214, 229, 236));
    QCOMPARE(edgeImage.pixelColor(86, 120), QColor(128, 156, 170));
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

void GameRendererTest::failedPrepareKeepsPreviouslyPreparedScene() {
    AssetStore assets;
    GameRenderer renderer(assets);
    const LevelDefinition level = minimalLevel();
    QString error;
    QVERIFY2(renderer.prepare(CharacterId::Moon, level, &error), qPrintable(error));
    const GameState state = sampleSnapshot(level);
    const QImage before = renderToImage(renderer, state);

    QVERIFY(!renderer.prepare(CharacterId::Sun, level, &error));
    QVERIFY2(!error.isEmpty(), "Failed prepare must report a reason");
    QVERIFY2(renderToImage(renderer, state) == before,
             "Failed prepare changed the previously prepared renderer");

    renderer.reset();
    QVERIFY2(renderToImage(renderer, state) == before,
             "reset() lost cross-game prepared assets");
}

QTEST_MAIN(GameRendererTest)
#include "tst_game_renderer.moc"
