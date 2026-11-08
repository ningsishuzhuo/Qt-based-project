#include "game/level/level_controller.h"
#include "game/game_session.h"
#include "game/level/icefield_layout.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace QtPort {
namespace {
bool fail(QString *error, const QString &message) {
    if (error)
        *error = message;
    return false;
}
bool clearSpawn(const LevelDefinition &level, QPointF p, qreal radius) {
    const QRectF allowed = level.playableBounds.adjusted(radius + 1, radius + 1, -radius - 1, -radius - 1);
    if (!allowed.contains(p))
        return false;
    for (const auto &o : level.obstacles) {
        if (!o.solid)
            continue;
        qreal scale = 0.92;
        switch (o.kind) {
        case ObstacleKind::Rock:
            scale = 0.70;
            break;
        case ObstacleKind::Minecart:
            scale = 0.58;
            break;
        case ObstacleKind::BrokenMinecart:
        case ObstacleKind::Rail:
            scale = 0.56;
            break;
        case ObstacleKind::Torch:
            scale = 0.60;
            break;
        default:
            break;
        }
        const qreal halfW = o.size.width() * scale / 2;
        const qreal halfH = o.size.height() * scale / 2;
        const qreal dx = p.x() - std::clamp(p.x(), o.worldPosition.x() - halfW, o.worldPosition.x() + halfW);
        const qreal dy = p.y() - std::clamp(p.y(), o.worldPosition.y() - halfH, o.worldPosition.y() + halfH);
        if (dx * dx + dy * dy <= radius * radius)
            return false;
    }
    return true;
}
} // namespace

LevelController::LevelController() {
    m_icefield.id = LevelId::Icefield;
    m_icefield.worldBounds = QRectF(0, 0, 3200, 2400);
    m_icefield.playableBounds = QRectF(84, 84, 3032, 2232);
    m_icefield.playerSpawn = QPointF(1600, 1200);
    m_icefield.obstacles = makeIcefieldObstacles();
    m_icefield.wave = {true, 40, 10, 5, 10, 5, 5, 2, 4, 1};
    m_minimal = m_icefield;
    m_minimal.id = LevelId::IcefieldMinimal;
    m_minimal.wave = {false, 1, 0, 1, 1, 0, 5, 2, 4, 1};
    reset(0);
}

const LevelDefinition *LevelController::definition(LevelId id) const {
    switch (id) {
    case LevelId::Icefield:
        return &m_icefield;
    case LevelId::IcefieldMinimal:
        return &m_minimal;
    }
    return nullptr;
}

void LevelController::reset(quint32 randomSeed) { m_random.seed(randomSeed); }

StageCommand LevelController::makeWave(const LevelDefinition &level) {
    StageCommand command;
    if (level.id == LevelId::IcefieldMinimal) {
        command.enemies.push_back({EnemyKind::Miner, EnemyTier::Normal, level.playerSpawn + QPointF(200, 0)});
        return command;
    }
    const auto &wave = level.wave;
    std::vector<int> cells(static_cast<std::size_t>(wave.spawnGridRows * wave.spawnGridColumns));
    std::iota(cells.begin(), cells.end(), 0);
    std::shuffle(cells.begin(), cells.end(), m_random);
    const int cellWidth = static_cast<int>(level.playableBounds.width()) / wave.spawnGridColumns;
    const int cellHeight = static_cast<int>(level.playableBounds.height()) / wave.spawnGridRows;
    for (int i = 0; i < wave.normalEnemyCount + wave.eliteEnemyCount; ++i) {
        const int row = cells[static_cast<std::size_t>(i)] / wave.spawnGridColumns;
        const int col = cells[static_cast<std::size_t>(i)] % wave.spawnGridColumns;
        const int left = static_cast<int>(level.playableBounds.left()) + col * cellWidth;
        const int top = static_cast<int>(level.playableBounds.top()) + row * cellHeight;
        const int right =
            col == wave.spawnGridColumns - 1 ? static_cast<int>(level.playableBounds.right()) : left + cellWidth;
        const int bottom =
            row == wave.spawnGridRows - 1 ? static_cast<int>(level.playableBounds.bottom()) : top + cellHeight;
        const int mx = cellWidth >= 96 ? 28 : 12, my = cellHeight >= 96 ? 28 : 12;
        const bool elite = i < wave.eliteEnemyCount;
        QPointF position;
        for (int attempt = 0; attempt < 512; ++attempt) {
            const int x = std::uniform_int_distribution<int>(left + mx, right - mx)(m_random);
            const int y = std::uniform_int_distribution<int>(top + my, bottom - my)(m_random);
            position = QPointF(x, y);
            if (clearSpawn(level, position, elite ? 56 : 40))
                break;
        }
        // A dense wall patch can fill an entire grid cell. Fall back to another
        // point in the playable area, keeping the result deterministic.
        if (!clearSpawn(level, position, elite ? 56 : 40)) {
            for (int attempt = 0; attempt < 512; ++attempt) {
                const int x = std::uniform_int_distribution<int>(160, 3040)(m_random);
                const int y = std::uniform_int_distribution<int>(160, 2240)(m_random);
                position = QPointF(x, y);
                if (clearSpawn(level, position, elite ? 56 : 40))
                    break;
            }
        }
        command.enemies.push_back(
            {elite ? EnemyKind::SnowApe : EnemyKind::Miner, elite ? EnemyTier::Elite : EnemyTier::Normal, position});
    }
    return command;
}

bool LevelController::start(GameSession &game, qint64 nowMs, QString *error) {
    if (error)
        error->clear();
    const GameState *state = game.state();
    if (!state || state->phase != BattlePhase::Ready)
        return fail(error, QStringLiteral("Session is not ready for its initial stage."));
    const LevelDefinition *level = definition(state->levelId);
    if (!level)
        return fail(error, QStringLiteral("Unsupported level."));
    auto saved = m_random;
    auto command = makeWave(*level);
    for (const auto &enemy : command.enemies) {
        if (!clearSpawn(*level, enemy.worldPosition, enemy.tier == EnemyTier::Elite ? 56 : 40)) {
            m_random = saved;
            return fail(error, QStringLiteral("Unable to find an unobstructed enemy spawn."));
        }
    }
    if (!game.applyStage(command, nowMs, error)) {
        m_random = saved;
        return false;
    }
    return true;
}

bool LevelController::advance(GameSession &game, qint64 nowMs, QString *error) {
    if (error)
        error->clear();
    const GameState *state = game.state();
    if (!state)
        return fail(error, QStringLiteral("Session is not initialized."));
    const LevelDefinition *level = definition(state->levelId);
    if (!level)
        return fail(error, QStringLiteral("Unsupported level."));
    if (state->result.outcome != GameOutcome::None || state->phase != BattlePhase::NormalFight ||
        !level->wave.bossEnabled)
        return true;
    const auto alive = std::count_if(state->enemies.begin(), state->enemies.end(), [](const EnemyState &enemy) {
        return enemy.tier != EnemyTier::Boss && enemy.alive && enemy.hp > 0;
    });
    if (alive >= level->wave.bossSwitchAliveThreshold)
        return true;
    // Original SnowApeKing draw size is 180 and its region padding is 64.
    constexpr qreal kBossDrawHalfSize = 90.0;
    constexpr qreal kBossRegionPadding = 64.0;
    constexpr qreal kBossSpawnInset = kBossDrawHalfSize + kBossRegionPadding;
    const QRectF visible = QRectF(state->camera.worldTopLeft, state->camera.logicalSize)
                               .intersected(level->playableBounds)
                               .adjusted(kBossSpawnInset, kBossSpawnInset, -kBossSpawnInset, -kBossSpawnInset);
    if (!visible.isValid())
        return fail(error, QStringLiteral("Camera viewport is too small for the boss."));
    auto saved = m_random;
    auto command = makeWave(*level);
    for (const auto &enemy : command.enemies) {
        if (!clearSpawn(*level, enemy.worldPosition, enemy.tier == EnemyTier::Elite ? 56 : 40)) {
            m_random = saved;
            return fail(error, QStringLiteral("Unable to find an unobstructed enemy spawn."));
        }
    }
    command.action = StageAction::EnterBoss;
    QPointF bossPosition;
    for (int attempt = 0; attempt < 512; ++attempt) {
        const qreal x = std::uniform_real_distribution<qreal>(visible.left(), visible.right())(m_random);
        const qreal y = std::uniform_real_distribution<qreal>(visible.top(), visible.bottom())(m_random);
        bossPosition = QPointF(x, y);
        if (clearSpawn(*level, bossPosition, 74))
            break;
    }
    if (!clearSpawn(*level, bossPosition, 74)) {
        m_random = saved;
        return fail(error, QStringLiteral("Unable to find an unobstructed boss spawn inside the viewport."));
    }
    command.boss = EnemySpawn{EnemyKind::SnowApeKing, EnemyTier::Boss, bossPosition};
    if (!game.applyStage(command, nowMs, error)) {
        m_random = saved;
        return false;
    }
    return true;
}
} // namespace QtPort
