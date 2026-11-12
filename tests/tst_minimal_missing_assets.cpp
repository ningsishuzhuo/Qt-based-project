#include "app/scene_controller.h"
#include "render/asset_store.h"

#include <QtTest>

using namespace QtPort;

class MissingAssetsTest final : public QObject {
    Q_OBJECT

  private slots:
    void failedPreparationKeepsSelection() {
        AssetStore assets;
        SceneController controller(LevelId::IcefieldMinimal, &assets);
        QString error;
        QVERIFY(controller.step({}, 1800, &error));
        QVERIFY(controller.request({SceneRequestKind::OpenCharacterSelect, {}}, 1800, &error));
        QVERIFY(!controller.request({SceneRequestKind::StartGame, CharacterId::Moon}, 1800, &error));
        QVERIFY2(!error.isEmpty(), "Missing assets must report the failed resource.");
        QVERIFY(error.contains(QStringLiteral("assets")));
        QCOMPARE(controller.scene(), SceneId::CharacterSelect);
        QVERIFY(!controller.gameState());
        QVERIFY(!controller.renderer());
        QVERIFY(!controller.request({SceneRequestKind::StartGame, CharacterId::Moon}, 1800, &error));
        QCOMPARE(controller.scene(), SceneId::CharacterSelect);
    }
};

QTEST_MAIN(MissingAssetsTest)
#include "tst_minimal_missing_assets.moc"
