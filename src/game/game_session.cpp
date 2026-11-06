#include "game/game_session.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <new>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

namespace QtPort {

struct GameSession::SessionData {
    GameState state;
    LevelDefinition level;
    RuntimeFlags flags;
    EntityId nextEntityId = 1;
    std::mt19937 randomEngine;
};

namespace {

constexpr qreal kLogicalWidth = 800.0;
constexpr qreal kLogicalHeight = 600.0;
constexpr std::size_t kMaxAliveNormalBattleEnemies = 6;
// Ported from the legacy level_map_constants.h collision radii and level_map_obstacle_collision.cpp.
constexpr qreal kMinerObstacleRadius = 40.0;
constexpr qreal kSnowApeObstacleRadius = 56.0;
constexpr qreal kSnowApeKingObstacleRadius = 74.0;
constexpr qreal kSpawnPushOutEpsilon = 1.0;
constexpr int kMaxSpawnPushOutIterations = 10;

bool isFinite(qreal value) { return std::isfinite(static_cast<double>(value)); }

bool isFinitePoint(const QPointF &point) { return isFinite(point.x()) && isFinite(point.y()); }

bool isFiniteRect(const QRectF &rect) {
    return isFinite(rect.x()) && isFinite(rect.y()) && isFinite(rect.width()) && isFinite(rect.height()) &&
           isFinite(rect.x() + rect.width()) && isFinite(rect.y() + rect.height());
}

bool isSupportedLevelId(LevelId id) { return id == LevelId::Icefield || id == LevelId::IcefieldMinimal; }

bool isSupportedObstacleKind(ObstacleKind kind) {
    switch (kind) {
    case ObstacleKind::Rock:
    case ObstacleKind::Minecart:
    case ObstacleKind::BrokenMinecart:
    case ObstacleKind::OreWall:
    case ObstacleKind::IceWall:
    case ObstacleKind::Rail:
    case ObstacleKind::Crate:
    case ObstacleKind::Torch:
        return true;
    }
    return false;
}

bool validateLevel(const LevelDefinition &level, QString *error) {
    if (!isSupportedLevelId(level.id)) {
        if (error) {
            *error = QStringLiteral("Unsupported level ID.");
        }
        return false;
    }
    if (!isFiniteRect(level.worldBounds) || !level.worldBounds.isValid() || !isFiniteRect(level.playableBounds) ||
        !level.playableBounds.isValid() || !level.worldBounds.contains(level.playableBounds)) {
        if (error) {
            *error = QStringLiteral("Level bounds must be finite, positive, and nested.");
        }
        return false;
    }
    if (!isFinitePoint(level.playerSpawn) || !level.playableBounds.contains(level.playerSpawn)) {
        if (error) {
            *error = QStringLiteral("Player spawn must be finite and inside the playable bounds.");
        }
        return false;
    }

    const WaveDefinition &wave = level.wave;
    const qint64 totalEnemyCount = static_cast<qint64>(wave.normalEnemyCount) + wave.eliteEnemyCount;
    const qint64 gridCellCount = static_cast<qint64>(wave.spawnGridRows) * wave.spawnGridColumns;
    if (wave.normalEnemyCount < 0 || wave.eliteEnemyCount < 0 || wave.spawnGridRows <= 0 ||
        wave.spawnGridColumns <= 0 || totalEnemyCount > gridCellCount || wave.bossSwitchAliveThreshold < 0 ||
        wave.normalVisibleLimit < 0 || wave.eliteVisibleLimit < 0 || wave.normalVisibleLimitWithBoss < 0 ||
        wave.eliteVisibleLimitWithBoss < 0) {
        if (error) {
            *error = QStringLiteral("Wave counts, grid, threshold, or visibility limits are invalid.");
        }
        return false;
    }

    for (const ObstacleDefinition &obstacle : level.obstacles) {
        const QRectF obstacleBounds(obstacle.worldPosition.x() - obstacle.size.width() / 2.0,
                                    obstacle.worldPosition.y() - obstacle.size.height() / 2.0, obstacle.size.width(),
                                    obstacle.size.height());
        if (!isSupportedObstacleKind(obstacle.kind) || !isFinitePoint(obstacle.worldPosition) ||
            !isFinite(obstacle.size.width()) || !isFinite(obstacle.size.height()) || obstacle.size.width() <= 0.0 ||
            obstacle.size.height() <= 0.0 || !isFiniteRect(obstacleBounds) || obstacle.initialHp < 0 ||
            (obstacle.destructible && obstacle.initialHp == 0) || !level.worldBounds.contains(obstacleBounds)) {
            if (error) {
                *error = QStringLiteral("Level contains an invalid obstacle definition.");
            }
            return false;
        }
    }
    return true;
}

QPointF cameraTopLeftFor(const QRectF &worldBounds, const QPointF &playerPosition) {
    const qreal maxX = worldBounds.x() + worldBounds.width() - kLogicalWidth;
    const qreal maxY = worldBounds.y() + worldBounds.height() - kLogicalHeight;
    const qreal centeredX = playerPosition.x() - kLogicalWidth / 2.0;
    const qreal centeredY = playerPosition.y() - kLogicalHeight / 2.0;
    const qreal x =
        worldBounds.width() <= kLogicalWidth ? worldBounds.x() : std::clamp(centeredX, worldBounds.x(), maxX);
    const qreal y =
        worldBounds.height() <= kLogicalHeight ? worldBounds.y() : std::clamp(centeredY, worldBounds.y(), maxY);
    return {x, y};
}

bool takeEntityId(EntityId &nextId, EntityId &id) {
    if (nextId == 0) {
        return false;
    }
    id = nextId;
    nextId = nextId == std::numeric_limits<EntityId>::max() ? 0 : nextId + 1;
    return true;
}

bool isSpawnInsideLevel(const EnemySpawn &spawn, const LevelDefinition &level) {
    return enemyDefinition(spawn.kind, spawn.tier) != nullptr && isFinitePoint(spawn.worldPosition) &&
           level.playableBounds.contains(spawn.worldPosition);
}

qreal enemyObstacleRadius(EnemyKind kind) {
    switch (kind) {
    case EnemyKind::Miner:
        return kMinerObstacleRadius;
    case EnemyKind::SnowApe:
        return kSnowApeObstacleRadius;
    case EnemyKind::SnowApeKing:
        return kSnowApeKingObstacleRadius;
    }
    return 0.0;
}

qreal obstacleCollisionScale(ObstacleKind kind) {
    // Kind-specific scales mirror Final Project/level_map_obstacle_collision.cpp.
    switch (kind) {
    case ObstacleKind::IceWall:
    case ObstacleKind::OreWall:
    case ObstacleKind::Crate:
        return 0.92;
    case ObstacleKind::Rock:
        return 0.70;
    case ObstacleKind::Minecart:
        return 0.58;
    case ObstacleKind::BrokenMinecart:
    case ObstacleKind::Rail:
        return 0.56;
    case ObstacleKind::Torch:
        return 0.60;
    }
    return 1.0;
}

struct ObstacleAabb {
    qreal minX = 0.0;
    qreal maxX = 0.0;
    qreal minY = 0.0;
    qreal maxY = 0.0;
};

ObstacleAabb obstacleCollisionBounds(const ObstacleDefinition &obstacle) {
    const qreal scale = obstacleCollisionScale(obstacle.kind);
    const qreal halfWidth = obstacle.size.width() * scale / 2.0;
    const qreal halfHeight = obstacle.size.height() * scale / 2.0;
    return {obstacle.worldPosition.x() - halfWidth, obstacle.worldPosition.x() + halfWidth,
            obstacle.worldPosition.y() - halfHeight, obstacle.worldPosition.y() + halfHeight};
}

bool obstacleBlocks(const ObstacleState &obstacle) {
    return obstacle.definition.solid && !(obstacle.definition.destructible && obstacle.destroyed);
}

bool circleIntersectsObstacle(const QPointF &position, qreal radius, const ObstacleState &obstacle) {
    if (!obstacleBlocks(obstacle)) {
        return false;
    }
    const ObstacleAabb bounds = obstacleCollisionBounds(obstacle.definition);
    const qreal nearestX = std::clamp(position.x(), bounds.minX, bounds.maxX);
    const qreal nearestY = std::clamp(position.y(), bounds.minY, bounds.maxY);
    const qreal dx = position.x() - nearestX;
    const qreal dy = position.y() - nearestY;
    return dx * dx + dy * dy <= radius * radius;
}

bool resolveSpawnOutsideObstacles(QPointF &position, EnemyKind kind, const GameState &state,
                                  const QRectF &playableBounds) {
    const qreal radius = enemyObstacleRadius(kind);

    for (int iteration = 0; iteration < kMaxSpawnPushOutIterations; ++iteration) {
        const ObstacleState *hitObstacle = nullptr;
        ObstacleAabb hitBounds;
        for (const ObstacleState &obstacle : state.obstacles) {
            if (!circleIntersectsObstacle(position, radius, obstacle)) {
                continue;
            }
            hitObstacle = &obstacle;
            hitBounds = obstacleCollisionBounds(obstacle.definition);
            break;
        }

        if (hitObstacle == nullptr) {
            return playableBounds.contains(position);
        }

        const qreal nearestX = std::clamp(position.x(), hitBounds.minX, hitBounds.maxX);
        const qreal nearestY = std::clamp(position.y(), hitBounds.minY, hitBounds.maxY);
        const qreal pushX = position.x() - nearestX;
        const qreal pushY = position.y() - nearestY;
        const qreal distanceSquared = pushX * pushX + pushY * pushY;
        if (distanceSquared > 0.0001) {
            const qreal distance = std::sqrt(distanceSquared);
            const qreal overlap = radius - distance + kSpawnPushOutEpsilon;
            if (overlap > 0.0) {
                position += QPointF(pushX / distance * overlap, pushY / distance * overlap);
            }
            continue;
        }

        const qreal distanceToLeft = std::fabs(position.x() - hitBounds.minX);
        const qreal distanceToRight = std::fabs(hitBounds.maxX - position.x());
        const qreal distanceToTop = std::fabs(position.y() - hitBounds.minY);
        const qreal distanceToBottom = std::fabs(hitBounds.maxY - position.y());
        qreal minimumDistance = distanceToLeft;
        enum class PushDirection { Left, Right, Top, Bottom };
        PushDirection direction = PushDirection::Left;
        if (distanceToRight < minimumDistance) {
            minimumDistance = distanceToRight;
            direction = PushDirection::Right;
        }
        if (distanceToTop < minimumDistance) {
            minimumDistance = distanceToTop;
            direction = PushDirection::Top;
        }
        if (distanceToBottom < minimumDistance) {
            direction = PushDirection::Bottom;
        }

        const qreal offset = radius + kSpawnPushOutEpsilon;
        switch (direction) {
        case PushDirection::Left:
            position.setX(hitBounds.minX - offset);
            break;
        case PushDirection::Right:
            position.setX(hitBounds.maxX + offset);
            break;
        case PushDirection::Top:
            position.setY(hitBounds.minY - offset);
            break;
        case PushDirection::Bottom:
            position.setY(hitBounds.maxY + offset);
            break;
        }
    }

    return playableBounds.contains(position) &&
           std::none_of(state.obstacles.cbegin(), state.obstacles.cend(), [&](const ObstacleState &obstacle) {
               return circleIntersectsObstacle(position, radius, obstacle);
           });
}

bool validateWaveEnemies(const std::vector<EnemySpawn> &spawns, const LevelDefinition &level, QString *error) {
    qint64 normalCount = 0;
    qint64 eliteCount = 0;
    for (const EnemySpawn &spawn : spawns) {
        if (!isSpawnInsideLevel(spawn, level)) {
            if (error) {
                *error = QStringLiteral("Stage contains an unsupported enemy or spawn point.");
            }
            return false;
        }
        if (spawn.tier == EnemyTier::Normal) {
            ++normalCount;
        } else if (spawn.tier == EnemyTier::Elite) {
            ++eliteCount;
        } else {
            if (error) {
                *error = QStringLiteral("Wave enemies must use normal or elite tiers.");
            }
            return false;
        }
    }

    if (normalCount != level.wave.normalEnemyCount || eliteCount != level.wave.eliteEnemyCount) {
        if (error) {
            *error = QStringLiteral("Stage enemy counts do not match the level definition.");
        }
        return false;
    }
    return true;
}

bool validateStage(const StageCommand &command, const GameState &state, const LevelDefinition &level, QString *error) {
    if (command.action == StageAction::InitialNormal) {
        if (state.phase != BattlePhase::Ready || command.boss.has_value()) {
            if (error) {
                *error = QStringLiteral("Initial normal stage is not valid for the current phase or command.");
            }
            return false;
        }
        return validateWaveEnemies(command.enemies, level, error);
    }

    if (command.action == StageAction::EnterBoss) {
        if (!level.wave.bossEnabled || state.phase != BattlePhase::NormalFight || !command.boss.has_value() ||
            command.boss->kind != EnemyKind::SnowApeKing || command.boss->tier != EnemyTier::Boss ||
            !isSpawnInsideLevel(*command.boss, level)) {
            if (error) {
                *error = QStringLiteral("Boss stage is disabled or its phase, boss, or spawn point is invalid.");
            }
            return false;
        }
        return validateWaveEnemies(command.enemies, level, error);
    }

    if (error) {
        *error = QStringLiteral("Unsupported stage action.");
    }
    return false;
}

EnemyState makeEnemyState(const EnemySpawn &spawn, qint64 nowMs, EntityId id) {
    const EnemyDefinition *definition = enemyDefinition(spawn.kind, spawn.tier);
    EnemyState enemy;
    enemy.id = id;
    enemy.kind = spawn.kind;
    enemy.tier = spawn.tier;
    enemy.pose.worldPosition = spawn.worldPosition;
    enemy.pose.actionStartedAtMs = nowMs;
    enemy.hp = definition->maxHp;
    enemy.maxHp = definition->maxHp;
    enemy.alive = true;
    // Screen eligibility depends on D's later per-frame visibility rules and is not guessed at stage creation.
    enemy.visible = false;
    return enemy;
}

void setPreparationError(QString *error) {
    if (error) {
        *error = QStringLiteral("Unable to prepare game session state.");
    }
}

} // namespace

GameSession::GameSession() = default;
GameSession::~GameSession() = default;
GameSession::GameSession(GameSession &&) noexcept = default;
GameSession &GameSession::operator=(GameSession &&) noexcept = default;

bool GameSession::initialize(const SessionOptions &options, const LevelDefinition &level, qint64 nowMs,
                             QString *error) {
    if (error) {
        error->clear();
    }
    if (nowMs < 0) {
        if (error) {
            *error = QStringLiteral("Session time must be a non-negative monotonic millisecond value.");
        }
        return false;
    }

    const CharacterDefinition *definition = characterDefinition(options.character);
    if (!definition) {
        if (error) {
            *error = QStringLiteral("Unsupported character ID.");
        }
        return false;
    }
    if (!validateLevel(level, error)) {
        return false;
    }

    try {
        auto candidate = std::make_unique<SessionData>();
        candidate->level = level;
        candidate->flags = options.flags;
        candidate->randomEngine.seed(options.randomSeed);
        candidate->state.nowMs = nowMs;
        candidate->state.levelId = level.id;
        candidate->state.phase = BattlePhase::Ready;
        candidate->state.camera.logicalSize = QSizeF(kLogicalWidth, kLogicalHeight);
        candidate->state.camera.worldTopLeft = cameraTopLeftFor(level.worldBounds, level.playerSpawn);
        candidate->state.player.character = definition->id;
        candidate->state.player.pose.worldPosition = level.playerSpawn;
        candidate->state.player.pose.actionStartedAtMs = nowMs;
        candidate->state.player.hp = definition->maxHp;
        candidate->state.player.maxHp = definition->maxHp;
        candidate->state.player.armor = definition->maxArmor;
        candidate->state.player.maxArmor = definition->maxArmor;
        candidate->state.player.maxEnergy = definition->maxEnergy;
        candidate->state.player.energy = static_cast<float>(definition->maxEnergy);

        candidate->state.obstacles.reserve(level.obstacles.size());
        for (const ObstacleDefinition &obstacle : level.obstacles) {
            EntityId id = 0;
            if (!takeEntityId(candidate->nextEntityId, id)) {
                if (error) {
                    *error = QStringLiteral("Session entity ID space is exhausted.");
                }
                return false;
            }
            candidate->state.obstacles.push_back({id, obstacle, obstacle.initialHp, false});
        }

        // One pointer swap commits the complete candidate; the previous session remains alive until then.
        m_session.swap(candidate);
        return true;
    } catch (const std::bad_alloc &) {
        setPreparationError(error);
        return false;
    } catch (const std::length_error &) {
        setPreparationError(error);
        return false;
    }
}

bool GameSession::applyStage(const StageCommand &command, qint64 nowMs, QString *error) {
    if (error) {
        error->clear();
    }
    if (!m_session) {
        if (error) {
            *error = QStringLiteral("Cannot apply a stage before session initialization.");
        }
        return false;
    }
    if (nowMs < m_session->state.nowMs) {
        if (error) {
            *error = QStringLiteral("Stage time cannot move backwards.");
        }
        return false;
    }
    if (!validateStage(command, m_session->state, m_session->level, error)) {
        return false;
    }

    try {
        if (command.boss.has_value() && command.enemies.size() == std::numeric_limits<std::size_t>::max()) {
            if (error) {
                *error = QStringLiteral("Stage contains too many enemy spawns.");
            }
            return false;
        }
        const std::size_t newEnemyCount = command.enemies.size() + (command.boss.has_value() ? 1U : 0U);
        std::vector<EnemyState> newEnemies;
        newEnemies.reserve(newEnemyCount);
        EntityId nextEntityId = m_session->nextEntityId;

        const auto appendSpawn = [&](const EnemySpawn &spawn) -> bool {
            EntityId id = 0;
            if (!takeEntityId(nextEntityId, id)) {
                return false;
            }
            newEnemies.push_back(makeEnemyState(spawn, nowMs, id));
            return true;
        };

        for (const EnemySpawn &spawn : command.enemies) {
            if (!appendSpawn(spawn)) {
                if (error) {
                    *error = QStringLiteral("Session entity ID space is exhausted.");
                }
                return false;
            }
        }
        if (command.boss && !appendSpawn(*command.boss)) {
            if (error) {
                *error = QStringLiteral("Session entity ID space is exhausted.");
            }
            return false;
        }

        for (EnemyState &enemy : newEnemies) {
            QPointF correctedPosition = enemy.pose.worldPosition;
            if (!resolveSpawnOutsideObstacles(correctedPosition, enemy.kind, m_session->state,
                                              m_session->level.playableBounds)) {
                if (error) {
                    *error = QStringLiteral("Enemy spawn cannot be resolved outside obstacles and playable bounds.");
                }
                return false;
            }
            enemy.pose.worldPosition = correctedPosition;
        }

        if (command.action == StageAction::InitialNormal && m_session->flags.startNormalBattleWithSixEnemies &&
            newEnemies.size() > kMaxAliveNormalBattleEnemies) {
            std::vector<std::size_t> indices(newEnemies.size());
            for (std::size_t index = 0; index < indices.size(); ++index) {
                indices[index] = index;
            }
            const QPointF playerPosition = m_session->state.player.pose.worldPosition;
            const auto distanceSquared = [&newEnemies, &playerPosition](std::size_t index) {
                const QPointF delta = newEnemies[index].pose.worldPosition - playerPosition;
                return delta.x() * delta.x() + delta.y() * delta.y();
            };
            std::stable_sort(indices.begin(), indices.end(), [&distanceSquared](std::size_t left, std::size_t right) {
                return distanceSquared(left) < distanceSquared(right);
            });
            std::vector<bool> alive(newEnemies.size(), false);
            for (std::size_t index = 0; index < kMaxAliveNormalBattleEnemies; ++index) {
                alive[indices[index]] = true;
            }
            for (std::size_t index = 0; index < newEnemies.size(); ++index) {
                if (!alive[index]) {
                    newEnemies[index].alive = false;
                    newEnemies[index].visible = false;
                    newEnemies[index].hp = 0;
                }
            }
        }

        std::vector<EnemyState> candidateEnemies;
        if (command.action == StageAction::InitialNormal) {
            candidateEnemies = m_session->state.enemies;
        } else {
            const auto bossCount = static_cast<std::size_t>(
                std::count_if(m_session->state.enemies.cbegin(), m_session->state.enemies.cend(),
                              [](const EnemyState &enemy) { return enemy.tier == EnemyTier::Boss; }));
            if (bossCount > candidateEnemies.max_size() - newEnemies.size()) {
                if (error) {
                    *error = QStringLiteral("Stage contains too many enemy states.");
                }
                return false;
            }
            candidateEnemies.reserve(bossCount + newEnemies.size());
            for (const EnemyState &enemy : m_session->state.enemies) {
                if (enemy.tier == EnemyTier::Boss) {
                    candidateEnemies.push_back(enemy);
                }
            }
        }
        if (newEnemies.size() > candidateEnemies.max_size() - candidateEnemies.size()) {
            if (error) {
                *error = QStringLiteral("Stage contains too many enemy states.");
            }
            return false;
        }
        candidateEnemies.reserve(candidateEnemies.size() + newEnemies.size());
        candidateEnemies.insert(candidateEnemies.end(), std::make_move_iterator(newEnemies.begin()),
                                std::make_move_iterator(newEnemies.end()));
        // All allocations and validation are complete. The following commit operations do not allocate.
        m_session->state.enemies.swap(candidateEnemies);
        m_session->state.phase =
            command.action == StageAction::InitialNormal ? BattlePhase::NormalFight : BattlePhase::BossFight;
        m_session->state.nowMs = nowMs;
        m_session->nextEntityId = nextEntityId;
        return true;
    } catch (const std::bad_alloc &) {
        setPreparationError(error);
        return false;
    } catch (const std::length_error &) {
        setPreparationError(error);
        return false;
    }
}

const GameState *GameSession::state() const { return m_session ? &m_session->state : nullptr; }

GameResult GameSession::result() const { return m_session ? m_session->state.result : GameResult{}; }

void GameSession::end() { m_session.reset(); }

} // namespace QtPort
