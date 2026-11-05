#include "game/game_types.h"

namespace QtPort {
namespace {

// Runtime ResetCamera reads GetCharacterStatusConfig from Final Project/level_map_player_status.cpp.
const CharacterDefinition kCharacterDefinitions[] = {
    {CharacterId::Moon, QStringLiteral("月神"), QStringLiteral("阿尔忒弥斯"), QStringLiteral("武器"),
     QStringLiteral("人物"), 15, 6, 150},
    {CharacterId::Sun, QStringLiteral("太阳神"), QStringLiteral("阿波罗"), QStringLiteral("武器"),
     QStringLiteral("人物"), 5, 8, 100},
    {CharacterId::Love, QStringLiteral("爱神"), QStringLiteral("阿芙洛狄忒"), QStringLiteral("武器"),
     QStringLiteral("人物"), 10, 6, 250},
};

// HP follows SpawnIcefieldNormalWave (level_map_enemy_distribution.cpp) and StartIcefieldBossBattle
// (level_map_enemy_flow.cpp) in the legacy project.
const EnemyDefinition kMinerDefinition{EnemyKind::Miner, EnemyTier::Normal, QStringLiteral("矿工"), 5};
const EnemyDefinition kSnowApeDefinition{EnemyKind::SnowApe, EnemyTier::Elite, QStringLiteral("大雪猿"), 10};
const EnemyDefinition kSnowApeKingDefinition{EnemyKind::SnowApeKing, EnemyTier::Boss, QStringLiteral("雪山大猿王"),
                                             250};

} // namespace

const CharacterDefinition *characterDefinition(CharacterId id) {
    switch (id) {
    case CharacterId::Moon:
        return &kCharacterDefinitions[0];
    case CharacterId::Sun:
        return &kCharacterDefinitions[1];
    case CharacterId::Love:
        return &kCharacterDefinitions[2];
    }
    return nullptr;
}

const EnemyDefinition *enemyDefinition(EnemyKind kind, EnemyTier tier) {
    if (kind == EnemyKind::Miner && tier == EnemyTier::Normal) {
        return &kMinerDefinition;
    }
    if (kind == EnemyKind::SnowApe && tier == EnemyTier::Elite) {
        return &kSnowApeDefinition;
    }
    if (kind == EnemyKind::SnowApeKing && tier == EnemyTier::Boss) {
        return &kSnowApeKingDefinition;
    }
    return nullptr;
}

} // namespace QtPort
