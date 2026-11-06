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

    // D-02 implements actor updates; do not call until that implementation is available.
    bool updateActors(const InputFrame &input, qint64 nowMs, QString *error);

    // D-01 implementation: validates and atomically applies a stage command.
    bool applyStage(const StageCommand &command, qint64 nowMs, QString *error);

    // D-02 and subsequent tasks implement combat updates.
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
