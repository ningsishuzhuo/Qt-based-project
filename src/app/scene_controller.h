#pragma once

#include "app/scene_types.h"
#include "platform/input_state.h"

#include <QString>
#include <memory>

namespace QtPort {

class AssetStore;
class GameSession;
class LevelController;
class GameRenderer;
struct GameState;

class SceneController final {
  public:
    explicit SceneController(LevelId launchLevelId = LevelId::Icefield, AssetStore *assets = nullptr);
    ~SceneController();
    const GameState *gameState() const;
    const GameRenderer *renderer() const { return m_renderer.get(); }
    GameResult result() const { return m_result; }

    SceneId scene() const { return m_scene; }
    qint64 sceneEnteredAtMs() const { return m_sceneEnteredAtMs; }
    bool quitRequested() const { return m_quitRequested; }

    bool request(const SceneRequest &request, qint64 nowMs, QString *error = nullptr);
    bool step(InputFrame input, qint64 nowMs, QString *error = nullptr);
    // A-04 calls this after D commits an actual battle outcome.
    bool enterResult(const GameResult &result, qint64 nowMs, QString *error = nullptr);

  private:
    friend struct SceneControllerTestAccess;
    bool transition(SceneId scene, qint64 nowMs, QString *error);
    bool handleKeyboardEvent(const InputEvent &event, qint64 nowMs, QString *error);
    bool acceptsBack(qint64 nowMs) const;

    bool startGame(CharacterId character, qint64 nowMs, QString *error);
    AssetStore *m_assets;
    std::unique_ptr<GameSession> m_game;
    std::unique_ptr<LevelController> m_level;
    std::unique_ptr<GameRenderer> m_renderer;
    CharacterId m_character = CharacterId::Moon;
    LevelId m_launchLevelId;
    SceneId m_scene = SceneId::Logo;
    qint64 m_sceneEnteredAtMs = 0;
    qint64 m_lastStepMs = -1;
    bool m_quitRequested = false;
    bool m_logoQuitPending = false;
    bool m_firstGameStep = false;
    GameResult m_result;
};

} // namespace QtPort
