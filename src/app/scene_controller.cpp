#include "scene_controller.h"
#include "game/game_session.h"
#include "game/level/level_controller.h"
#include "render/game_renderer.h"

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

SceneController::SceneController(LevelId launchLevelId, AssetStore *assets)
    : m_assets(assets), m_launchLevelId(isSupportedLevel(launchLevelId) ? launchLevelId : LevelId::Icefield) {}

SceneController::~SceneController() = default;

const GameState *SceneController::gameState() const {
    return m_game ? m_game->state() : nullptr;
}

bool SceneController::startGame(CharacterId character, qint64 nowMs, QString *error) {
    if (!m_assets) {
        if (error) *error = QStringLiteral("A-04 integration requires an AssetStore.");
        return false;
    }
    if (m_launchLevelId != LevelId::IcefieldMinimal || character != CharacterId::Moon) {
        if (error) *error = QStringLiteral("Only Moon with --minimal is currently available.");
        return false;
    }
    auto level = std::make_unique<LevelController>();
    auto game = std::make_unique<GameSession>();
    auto renderer = std::make_unique<GameRenderer>(*m_assets);
    const auto *definition = level->definition(m_launchLevelId);
    SessionOptions options;
    options.character = character;
    if (!definition || !renderer->prepare(character, *definition, error) ||
        !game->initialize(options, *definition, nowMs, error)) return false;
    level->reset(options.randomSeed);
    if (!level->start(*game, nowMs, error)) return false;
    if (!transition(SceneId::Playing, nowMs, error)) return false;
    m_game = std::move(game);
    m_level = std::move(level);
    m_renderer = std::move(renderer);
    m_character = character;
    m_result = {};
    m_firstGameStep = true;
    return true;
}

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
        return startGame(*request.character, nowMs, error);
    case SceneRequestKind::BackToMenu:
        if (!acceptsBack(nowMs)) {
            break;
        }
        return transition(SceneId::MainMenu, nowMs, error);
    case SceneRequestKind::Restart:
        if (m_scene != SceneId::Result || !m_result.returnAllowedAtMs || nowMs < *m_result.returnAllowedAtMs) {
            break;
        }
        return startGame(m_character, nowMs, error);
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
    if (m_scene == SceneId::Playing && m_game) {
        if (m_firstGameStep) {
            input = {};
            m_firstGameStep = false;
        }
        if (!m_game->updateActors(input, nowMs, error) ||
            !m_level->advance(*m_game, nowMs, error) ||
            !m_game->updateCombat(nowMs, error)) {
            m_game->end();
            m_renderer->reset();
            transition(SceneId::MainMenu, nowMs, nullptr);
            return false;
        }
        const GameResult result = m_game->result();
        if (result.outcome != GameOutcome::None) return enterResult(result, nowMs, error);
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
    if (scene == SceneId::MainMenu) {
        if (m_game) m_game->end();
        if (m_renderer) m_renderer->reset();
        m_result = {};
        m_firstGameStep = false;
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
