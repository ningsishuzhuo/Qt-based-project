#pragma once

#include "app/scene_types.h"
#include "platform/input_state.h"

#include <QString>

namespace QtPort {

class SceneController final {
  public:
    explicit SceneController(LevelId launchLevelId = LevelId::Icefield);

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

    LevelId m_launchLevelId;
    SceneId m_scene = SceneId::Logo;
    qint64 m_sceneEnteredAtMs = 0;
    qint64 m_lastStepMs = -1;
    bool m_quitRequested = false;
    bool m_logoQuitPending = false;
    GameResult m_result;
};

} // namespace QtPort
