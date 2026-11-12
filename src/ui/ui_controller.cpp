#include "ui_controller.h"

#include "render/asset_store.h"

#include <QColor>
#include <QFont>
#include <QPainter>

#include <algorithm>
#include <array>
#include <utility>

namespace QtPort {
namespace {

constexpr std::array<CharacterId, 3> kCharacters = {
    CharacterId::Moon,
    CharacterId::Sun,
    CharacterId::Love
};

bool sameVolumes(const VolumeSettings& left, const VolumeSettings& right) {
    return left.background == right.background &&
           left.battle == right.battle;
}

bool isMouseAttackEvent(const InputEvent& event, InputEventKind kind) {
    return !event.keyboard &&
           event.kind == kind &&
           event.action.has_value() &&
           *event.action == InputAction::Attack;
}

CharacterId adjacentCharacter(CharacterId current, int direction) {
    const auto it = std::find(
        kCharacters.begin(),
        kCharacters.end(),
        current);

    const int currentIndex = it == kCharacters.end()
        ? 0
        : static_cast<int>(std::distance(kCharacters.begin(), it));

    const int count = static_cast<int>(kCharacters.size());
    const int nextIndex = (currentIndex + direction + count) % count;

    return kCharacters[static_cast<std::size_t>(nextIndex)];
}

} // namespace

UiController::UiController(
    AssetStore& assets,
    VolumeAdjuster volumeAdjuster)
    : m_painter(assets),
      m_volumeAdjuster(std::move(volumeAdjuster)) {
}

bool UiController::load(QString* error) {
    return m_painter.load(error);
}

void UiController::enter(SceneId scene, qint64 nowMs) {
    m_activeScene = scene;
    m_hasEntered = true;

    m_hoveredHit = MenuHit::None;
    m_pressedHit = MenuHit::None;
    m_pointerLogical = QPointF(-1.0, -1.0);
    m_pointerInside = false;

    if (scene == SceneId::CharacterSelect) {
        if (!characterDefinition(m_selectedCharacter)) {
            m_selectedCharacter = CharacterId::Moon;
        }

        clearRequestError();
        m_characterAnimationStartedAtMs = nowMs;
    } else if (scene == SceneId::Settings) {
        m_settingsPanel = SettingsPanel::Controls;
    }
}

void UiController::leave(SceneId scene) {
    if (!m_hasEntered || m_activeScene != scene) {
        return;
    }

    m_hoveredHit = MenuHit::None;
    m_pressedHit = MenuHit::None;
    m_pointerLogical = QPointF(-1.0, -1.0);
    m_pointerInside = false;
    m_errorMessage.clear();

    m_hasEntered = false;
}

std::vector<SceneRequest> UiController::update(
    const UiContext& context) {

    ensureEntered(context);
    synchronizeVolumes(context.volumes);

    // Scene transitions, including the Logo transition, are owned
    // by SceneController rather than UiController.
    return {};
}

std::vector<SceneRequest> UiController::handleInput(
    const InputFrame& input,
    const UiContext& context) {

    ensureEntered(context);
    synchronizeVolumes(context.volumes);

    m_pointerLogical = input.pointerLogical;
    m_pointerInside = input.pointerInside;

    m_hoveredHit = input.pointerInside
        ? hitTest(context.scene, input.pointerLogical)
        : MenuHit::None;

    std::vector<SceneRequest> requests;

    for (const InputEvent& event : input.events) {
        if (event.kind == InputEventKind::FocusLost) {
            m_pressedHit = MenuHit::None;
            continue;
        }

        if (isMouseAttackEvent(event, InputEventKind::Pressed)) {
            m_pressedHit = event.insideViewport
                ? hitTest(context.scene, event.logicalPosition)
                : MenuHit::None;

            continue;
        }

        if (!isMouseAttackEvent(event, InputEventKind::Released)) {
            continue;
        }

        const MenuHit releasedHit = event.insideViewport
            ? hitTest(context.scene, event.logicalPosition)
            : MenuHit::None;

        const MenuHit clickedHit =
            m_pressedHit != MenuHit::None &&
            m_pressedHit == releasedHit
                ? releasedHit
                : MenuHit::None;

        m_pressedHit = MenuHit::None;

        if (clickedHit == MenuHit::None) {
            continue;
        }

        const std::optional<SceneRequest> request =
            activate(clickedHit, context.nowMs);

        if (request.has_value()) {
            requests.push_back(*request);

            // A scene request consumes the rest of this input frame.
            // This prevents multiple requests from one click frame.
            break;
        }
    }

    return requests;
}

void UiController::draw(
    QPainter& painter,
    const UiContext& context) const {

    switch (context.scene) {
    case SceneId::MainMenu:
        m_painter.drawMainMenu(
            painter,
            m_pointerInside
                ? m_pointerLogical
                : QPointF(-1.0, -1.0));
        break;

    case SceneId::CharacterSelect:
        m_painter.drawCharacterSelect(
            painter,
            m_selectedCharacter,
            context.nowMs,
            m_characterAnimationStartedAtMs,
            m_pointerInside
                ? m_pointerLogical
                : QPointF(-1.0, -1.0));

        if (!m_errorMessage.isEmpty()) {
            painter.save();

            QFont font = painter.font();
            font.setPointSize(16);
            font.setBold(true);

            painter.setFont(font);
            painter.setPen(QColor(255, 80, 80));

            painter.drawText(
                QRectF(40.0, 535.0, 720.0, 40.0),
                Qt::AlignCenter,
                m_errorMessage);

            painter.restore();
        }
        break;

    case SceneId::Settings: {
        const VolumeSettings volumes = m_hasVolumeContext
            ? m_volumes
            : context.volumes;

        m_painter.drawSettings(
            painter,
            m_settingsPanel,
            volumes.background,
            volumes.battle,
            m_pointerInside
                ? m_pointerLogical
                : QPointF(-1.0, -1.0));

        break;
    }

    case SceneId::Logo:
    case SceneId::Playing:
    case SceneId::Result:
        // These scenes are rendered by the application or other modules.
        break;
    }
}

void UiController::setRequestError(const QString& error) {
    m_errorMessage = error;
}

void UiController::clearRequestError() {
    m_errorMessage.clear();
}

MenuHit UiController::hitTest(
    SceneId scene,
    const QPointF& pointerLogical) const {

    switch (scene) {
    case SceneId::MainMenu:
        return m_painter.hitTestMainMenu(pointerLogical);

    case SceneId::CharacterSelect:
        return m_painter.hitTestCharacterSelect(pointerLogical);

    case SceneId::Settings:
        return m_painter.hitTestSettings(
            pointerLogical,
            m_settingsPanel);

    case SceneId::Logo:
    case SceneId::Playing:
    case SceneId::Result:
        return MenuHit::None;
    }

    return MenuHit::None;
}

std::optional<SceneRequest> UiController::activate(
    MenuHit hit,
    qint64 nowMs) {

    switch (hit) {
    case MenuHit::OpenCharacterSelect:
        return SceneRequest{
            SceneRequestKind::OpenCharacterSelect,
            std::nullopt
        };

    case MenuHit::OpenSettings:
        return SceneRequest{
            SceneRequestKind::OpenSettings,
            std::nullopt
        };

    case MenuHit::PreviousCharacter:
        m_selectedCharacter = adjacentCharacter(
            m_selectedCharacter,
            -1);

        m_characterAnimationStartedAtMs = nowMs;
        clearRequestError();
        break;

    case MenuHit::NextCharacter:
        m_selectedCharacter = adjacentCharacter(
            m_selectedCharacter,
            1);

        m_characterAnimationStartedAtMs = nowMs;
        clearRequestError();
        break;

    case MenuHit::ConfirmCharacter:
        if (!characterDefinition(m_selectedCharacter)) {
            setRequestError(
                QStringLiteral("Invalid character selection."));
            break;
        }

        clearRequestError();

        // All defined characters go through the same scene request entry.
        // SceneController decides whether the selected character is ready.
        return SceneRequest{
            SceneRequestKind::StartGame,
            m_selectedCharacter
        };

    case MenuHit::SettingsBack:
        return SceneRequest{
            SceneRequestKind::BackToMenu,
            std::nullopt
        };

    case MenuHit::SettingsPreviousPage:
    case MenuHit::SettingsNextPage:
        m_settingsPanel =
            m_settingsPanel == SettingsPanel::Controls
                ? SettingsPanel::Volume
                : SettingsPanel::Controls;
        break;

    case MenuHit::BackgroundVolumeDown:
        adjustVolume(VolumeChannel::Background, -1);
        break;

    case MenuHit::BackgroundVolumeUp:
        adjustVolume(VolumeChannel::Background, 1);
        break;

    case MenuHit::GameVolumeDown:
        adjustVolume(VolumeChannel::Battle, -1);
        break;

    case MenuHit::GameVolumeUp:
        adjustVolume(VolumeChannel::Battle, 1);
        break;

    case MenuHit::None:
        break;
    }

    return std::nullopt;
}

void UiController::synchronizeVolumes(
    const VolumeSettings& contextVolumes) {

    // Keep local UI feedback when no audio service is connected.
    // Once the owner publishes a changed value, its context becomes authoritative.
    if (!m_hasVolumeContext ||
        !sameVolumes(contextVolumes, m_lastContextVolumes)) {

        m_volumes = contextVolumes;
        m_lastContextVolumes = contextVolumes;
        m_hasVolumeContext = true;
    }
}

void UiController::adjustVolume(
    VolumeChannel channel,
    int delta) {

    int* value = channel == VolumeChannel::Background
        ? &m_volumes.background
        : &m_volumes.battle;

    *value = std::clamp(*value + delta, 0, 10);

    if (m_volumeAdjuster) {
        m_volumeAdjuster(channel, delta);
    }
}

void UiController::ensureEntered(const UiContext& context) {
    if (!m_hasEntered || m_activeScene != context.scene) {
        enter(context.scene, context.sceneEnteredAtMs);
    }
}

} // namespace QtPort