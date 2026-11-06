#pragma once

#include "game/game_types.h"

#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include <optional>
#include <vector>

namespace QtPort {

enum class ObstacleKind { Rock, Minecart, BrokenMinecart, OreWall, IceWall, Rail, Crate, Torch };
enum class StageAction { InitialNormal, EnterBoss };

struct ObstacleDefinition {
    ObstacleKind kind = ObstacleKind::Rock;
    QPointF worldPosition;
    QSizeF size;
    bool solid = true;
    bool destructible = false;
    int initialHp = 0;
};

struct WaveDefinition {
    bool bossEnabled = true;
    int normalEnemyCount = 0;
    int eliteEnemyCount = 0;
    int spawnGridRows = 1;
    int spawnGridColumns = 1;
    int bossSwitchAliveThreshold = 0;
    int normalVisibleLimit = 0;
    int eliteVisibleLimit = 0;
    int normalVisibleLimitWithBoss = 0;
    int eliteVisibleLimitWithBoss = 0;
};

struct LevelDefinition {
    LevelId id = LevelId::Icefield;
    QRectF worldBounds;
    QRectF playableBounds;
    QPointF playerSpawn;
    std::vector<ObstacleDefinition> obstacles;
    WaveDefinition wave;
};

struct EnemySpawn {
    EnemyKind kind = EnemyKind::Miner;
    EnemyTier tier = EnemyTier::Normal;
    QPointF worldPosition;
};

struct StageCommand {
    StageAction action = StageAction::InitialNormal;
    std::vector<EnemySpawn> enemies;
    std::optional<EnemySpawn> boss;
};

} // namespace QtPort
