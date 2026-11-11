#pragma once
#include "game/level/level_definition.h"
#include <QString>
#include <random>

namespace QtPort {
class GameSession;
class LevelController final {
  public:
    LevelController();
    const LevelDefinition *definition(LevelId id) const;
    void reset(quint32 randomSeed);
    bool start(GameSession &game, qint64 nowMs, QString *error);
    bool advance(GameSession &game, qint64 nowMs, QString *error);

  private:
    StageCommand makeWave(const LevelDefinition &level);
    LevelDefinition m_icefield;
    LevelDefinition m_minimal;
    std::mt19937 m_random;
};
} // namespace QtPort
