#pragma once

#include <QString>
#include <QtGlobal>

#include <optional>

namespace QtPort {

enum class CharacterId { Moon = 0, Sun = 1, Love = 2 };
enum class EnemyKind { Miner = 0, SnowApe = 1, SnowApeKing = 2 };
enum class EnemyTier { Boss = 0, Elite = 1, Normal = 2 };
enum class LevelId { Icefield, IcefieldMinimal };
enum class BattlePhase { Ready, NormalFight, BossFight };
enum class GameOutcome { None, Defeat, Victory };

using EntityId = quint64;

struct RuntimeFlags {
    bool infinitePlayerEnergy = false;
    bool startNormalBattleWithSixEnemies = false;
    bool showAuxiliaryHudText = false;
};

struct SessionOptions {
    CharacterId character = CharacterId::Moon;
    quint32 randomSeed = 0;
    RuntimeFlags flags;
};

struct GameResult {
    GameOutcome outcome = GameOutcome::None;
    std::optional<qint64> finishedAtMs;
    std::optional<qint64> returnAllowedAtMs;
};

struct CharacterDefinition {
    CharacterId id = CharacterId::Moon;
    QString displayName;
    QString subtitle;
    QString weaponLabel;
    QString personLabel;
    int maxHp = 0;
    int maxArmor = 0;
    int maxEnergy = 0;
};

struct EnemyDefinition {
    EnemyKind kind = EnemyKind::Miner;
    EnemyTier tier = EnemyTier::Normal;
    QString displayName;
    int maxHp = 0;
};

// Returned definitions are immutable and live for the process lifetime; unsupported values return nullptr.
const CharacterDefinition *characterDefinition(CharacterId id);
const EnemyDefinition *enemyDefinition(EnemyKind kind, EnemyTier tier);

} // namespace QtPort
