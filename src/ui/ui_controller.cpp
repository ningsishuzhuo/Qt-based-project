#include "ui_controller.h"

#include "render/asset_store.h"

#include <QColor>
#include <QFont>
#include <QPainter>

#include <algorithm>
#include <utility>

namespace QtPort {
namespace {

constexpr qint64 kLogoDurationMs = 1800;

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

} // namespace

UiController::UiController(AssetStore& assets, VolumeAdjuster volumeAdjuster)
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

        m_errorMessage.clear();
        m_characterAnimationStartedAtMs = nowMs;
    } else if (scene == SceneId::Settings) {
        m_settingsPanel = SettingsPanel::Controls;
    } else if (scene == SceneId::Logo) {
        m_logoReturnRequested = false;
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

std::vector<SceneRequest> UiController::update(const UiContext& context) {
    ensureEntered(context);
    synchronizeVolumes(context.volumes);

    if (context.scene == SceneId::Logo &&
        !m_logoReturnRequested &&
        context.nowMs >= context.sceneEnteredAtMs &&
        context.nowMs - context.sceneEnteredAtMs >= kLogoDurationMs) {
        m_logoReturnRequested = true;

        return {{
            SceneRequestKind::BackToMenu,
            std::nullopt
        }};
    }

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

            // A scene transition/request consumes the rest of this input frame.
            // This prevents duplicate scene requests.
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

        // Display the unsupported-character message without changing pages.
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
        // Logo and battle/result rendering are owned by the application/other UI work.
        break;
    }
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
        m_selectedCharacter = static_cast<CharacterId>(
            (static_cast<int>(m_selectedCharacter) + 2) % 3);

        m_characterAnimationStartedAtMs = nowMs;
        m_errorMessage.clear();
        break;

    case MenuHit::NextCharacter:
        m_selectedCharacter = static_cast<CharacterId>(
            (static_cast<int>(m_selectedCharacter) + 1) % 3);

        m_characterAnimationStartedAtMs = nowMs;
        m_errorMessage.clear();
        break;

    case MenuHit::ConfirmCharacter:
        if (m_selectedCharacter == CharacterId::Moon) {
            m_errorMessage.clear();

            return SceneRequest{
                SceneRequestKind::StartGame,
                CharacterId::Moon
            };
        }

        if (m_selectedCharacter == CharacterId::Sun) {
            m_errorMessage = QStringLiteral(
                "当前阶段暂不支持 Sun 角色，请选择 Moon。");
        } else if (m_selectedCharacter == CharacterId::Love) {
            m_errorMessage = QStringLiteral(
                "当前阶段暂不支持 Love 角色，请选择 Moon。");
        }

        break;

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