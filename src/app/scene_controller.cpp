#include "scene_controller.h"

namespace QtPort {
namespace {

constexpr qint64 kLogoDurationMs = 1800;

bool isSupportedLevel(LevelId level) { return level == LevelId::Icefield || level == LevelId::IcefieldMinimal; }

bool isSupportedCharacter(CharacterId character) {
    return character == CharacterId::Moon || character == CharacterId::Sun || character == CharacterId::Love;
}

bool hasUnexpectedCharacter(const SceneRequest &request) {
    return request.kind != SceneRequestKind::StartGame && request.character.has_value();
}

} // namespace

SceneController::SceneController(LevelId launchLevelId)
    : m_launchLevelId(isSupportedLevel(launchLevelId) ? launchLevelId : LevelId::Icefield) {}

bool SceneController::request(const SceneRequest &request, qint64 nowMs, QString *error) {
    if (error) {
        error->clear();
    }
    if (nowMs < 0 || (m_lastStepMs >= 0 && nowMs < m_lastStepMs)) {
        if (error) {
            *error = QStringLiteral("Scene time must be a non-negative monotonic millisecond value.");
        }
        return false;
    }
    if (hasUnexpectedCharacter(request)) {
        if (error) {
            *error = QStringLiteral("Only StartGame may carry a character ID.");
        }
        return false;
    }

    switch (request.kind) {
    case SceneRequestKind::OpenCharacterSelect:
        if (m_scene != SceneId::MainMenu) {
            break;
        }
        return transition(SceneId::CharacterSelect, nowMs, error);
    case SceneRequestKind::OpenSettings:
        if (m_scene != SceneId::MainMenu) {
            break;
        }
        return transition(SceneId::Settings, nowMs, error);
    case SceneRequestKind::StartGame:
        if (m_scene != SceneId::CharacterSelect || !request.character.has_value() ||
            !isSupportedCharacter(*request.character)) {
            break;
        }
        if (error) {
            *error = QStringLiteral("Starting a game is unavailable until A-04 "
                                    "integrates a prepared session.");
        }
        return false;
    case SceneRequestKind::BackToMenu:
        if (!acceptsBack(nowMs)) {
            break;
        }
        return transition(SceneId::MainMenu, nowMs, error);
    case SceneRequestKind::Restart:
        if (m_scene != SceneId::Result || !m_result.returnAllowedAtMs || nowMs < *m_result.returnAllowedAtMs) {
            break;
        }
        if (error) {
            *error = QStringLiteral("Restart is unavailable until A-04 integrates a prepared session.");
        }
        return false;
    case SceneRequestKind::Quit:
        m_quitRequested = true;
        return true;
    }

    if (error) {
        *error = QStringLiteral("Scene request is invalid for the current scene.");
    }
    return false;
}

bool SceneController::enterResult(const GameResult &result, qint64 nowMs, QString *error) {
    if (error) {
        error->clear();
    }
    if (m_scene != SceneId::Playing || result.outcome == GameOutcome::None || !result.finishedAtMs ||
        !result.returnAllowedAtMs || *result.finishedAtMs < 0 || *result.finishedAtMs > nowMs ||
        *result.returnAllowedAtMs < *result.finishedAtMs || (m_lastStepMs >= 0 && nowMs < m_lastStepMs)) {
        if (error) {
            *error = QStringLiteral("A valid completed game and monotonic result time are required.");
        }
        return false;
    }
    if (!transition(SceneId::Result, nowMs, error)) {
        return false;
    }
    m_result = result;
    return true;
}

bool SceneController::step(InputFrame input, qint64 nowMs, QString *error) {
    if (error) {
        error->clear();
    }
    if (nowMs < 0 || (m_lastStepMs >= 0 && nowMs <= m_lastStepMs)) {
        if (error) {
            *error = QStringLiteral("Scene steps require strictly increasing "
                                    "non-negative millisecond values.");
        }
        return false;
    }
    m_lastStepMs = nowMs;

    for (const InputEvent &event : input.events) {
        if (!event.keyboard || event.kind != InputEventKind::Pressed) {
            continue;
        }
        const SceneId sceneBefore = m_scene;
        if (!handleKeyboardEvent(event, nowMs, error)) {
            return false;
        }
        if (m_quitRequested || m_scene != sceneBefore) {
            return true;
        }
    }

    if (m_scene == SceneId::Logo &&
        nowMs - m_sceneEnteredAtMs >= kLogoDurationMs) {
        if (m_logoQuitPending) {
            m_quitRequested = true;
        } else {
            return transition(SceneId::MainMenu, nowMs, error);
        }
    }
    return true;
}

bool SceneController::transition(SceneId scene, qint64 nowMs, QString *error) {
    if (nowMs < m_sceneEnteredAtMs) {
        if (error) {
            *error = QStringLiteral("Scene time cannot move backward.");
        }
        return false;
    }
    m_scene = scene;
    m_sceneEnteredAtMs = nowMs;
    return true;
}

bool SceneController::handleKeyboardEvent(const InputEvent &event, qint64 nowMs, QString *error) {
    if (m_scene == SceneId::Logo) {
        if (event.action == InputAction::Quit) {
            m_quitRequested = true;
            return true;
        }
        if (event.action == InputAction::Back) {
            m_logoQuitPending = true;
        }
        return true;
    }

    if (m_scene == SceneId::Result) {
        if (m_result.returnAllowedAtMs && nowMs >= *m_result.returnAllowedAtMs) {
            return transition(SceneId::MainMenu, nowMs, error);
        }
        if (event.action == InputAction::Quit) {
            m_quitRequested = true;
            return true;
        }
        if (event.action == InputAction::Back) {
            return transition(SceneId::MainMenu, nowMs, error);
        }
        return true;
    }

    if (event.action == InputAction::Quit) {
        m_quitRequested = true;
        return true;
    }
    if (event.action != InputAction::Back) {
        return true;
    }

    if (m_scene == SceneId::MainMenu) {
        m_quitRequested = true;
        return true;
    }
    return transition(SceneId::MainMenu, nowMs, error);
}

bool SceneController::acceptsBack(qint64 nowMs) const {
    if (m_scene == SceneId::MainMenu) {
        return false;
    }
    if (m_scene == SceneId::Logo) {
        return nowMs - m_sceneEnteredAtMs >= kLogoDurationMs;
    }
    if (m_scene == SceneId::Result) {
        return m_result.returnAllowedAtMs && nowMs >= *m_result.returnAllowedAtMs;
    }
    return true;
}

} // namespace QtPort