#pragma once

class QPainter;
class QImage;

namespace QtPort {

struct GameState;

struct HudAssets {
    const QImage* healthIcon = nullptr;
    const QImage* armorIcon = nullptr;
    const QImage* energyIcon = nullptr;
    const QImage* ultimateIcon = nullptr;
};

class HudRenderer final {
public:
    // Presentation only: never modifies the game state.
    // Coordinates are in the 800x600 logical viewport.
    static void draw(QPainter& painter, const GameState& state,
                     const HudAssets& assets);
};

} // namespace QtPort
