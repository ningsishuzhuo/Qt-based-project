#pragma once

namespace QtPort {

enum class MusicTrack { None, MainMenu, CharacterSelect, NormalBattle, BossBattle };
enum class VolumeChannel { Background, Battle };

struct VolumeSettings {
    int background = 5;
    int battle = 5;
};

} // namespace QtPort
