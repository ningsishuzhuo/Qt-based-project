#pragma once

#include "game/game_state.h"

#include <QString>
#include <memory>

namespace QtPort {

struct InputFrame;

class GameSession final {
  public:
    GameSession();
    ~GameSession();
    GameSession(const GameSession &) = delete;
    GameSession &operator=(const GameSession &) = delete;
    GameSession(GameSession &&) noexcept;
    GameSession &operator=(GameSession &&) noexcept;

    // Builds and validates a replacement session before commit; failure preserves the current session.
    bool initialize(const SessionOptions &options, const LevelDefinition &level, qint64 nowMs, QString *error);

    // Consumes one ordered input frame and performs the actor/input half of a logical step.
    bool updateActors(const InputFrame &input, qint64 nowMs, QString *error);

    // D-01 implementation: validates and atomically applies a stage command.
    bool applyStage(const StageCommand &command, qint64 nowMs, QString *error);

    // Completes the logical step after any LevelController::advance call at the same timestamp.
    bool updateCombat(qint64 nowMs, QString *error);

    // The pointer is borrowed and remains valid only until the next writable call on this session.
    const GameState *state() const;
    GameResult result() const;
    // Idempotently releases all state owned by this session.
    void end();

  private:
    struct SessionData;
    std::unique_ptr<SessionData> m_session;
};

} // namespace QtPort
