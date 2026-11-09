#include "game/game_state.h"
#include "render/asset_store.h"
#include "render/game_renderer.h"
#include "platform/viewport_transform.h"

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QImage>
#include <QPainter>
#include <QtTest/QtTest>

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
} // namespace

class GameRendererTest final : public QObject {
    Q_OBJECT
private slots:
    void minimalSnapshotDrawAndRepeat();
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
