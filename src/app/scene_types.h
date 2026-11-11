#pragma once

#include "audio/audio_types.h"
#include "game/game_types.h"

#include <QtGlobal>

#include <optional>

namespace QtPort {

enum class SceneId { Logo, MainMenu, CharacterSelect, Settings, Playing, Result };
enum class SceneRequestKind { OpenCharacterSelect, OpenSettings, StartGame, BackToMenu, Restart, Quit };

struct SceneRequest {
    SceneRequestKind kind = SceneRequestKind::BackToMenu;
    std::optional<CharacterId> character;
};

struct UiContext {
    SceneId scene = SceneId::Logo;
    qint64 sceneEnteredAtMs = 0;
    qint64 nowMs = 0;
    GameResult result;
    VolumeSettings volumes;
};

} // namespace QtPort
