#include "audio/audio_service.h"

#include "platform/resource_paths.h"

#include <QAudioOutput>
#include <QDebug>
#include <QFileInfo>
#include <QMediaPlayer>
#include <QUrl>

#include <algorithm>

namespace QtPort {

namespace {

constexpr int kVolumeMin = 0;
constexpr int kVolumeMax = 10;
constexpr int kVolumeBaselineLevel = 5;
constexpr int kOutputVolumeMax = 1000;

bool isBackgroundTrack(MusicTrack track) {
    return track == MusicTrack::MainMenu
        || track == MusicTrack::CharacterSelect;
}

int trackBaselineVolume(MusicTrack track) {
    switch (track) {
    case MusicTrack::NormalBattle:
        return 940;
    case MusicTrack::MainMenu:
    case MusicTrack::CharacterSelect:
    case MusicTrack::BossBattle:
        return 880;
    case MusicTrack::None:
        return 0;
    }

    return 0;
}

QString trackResourcePath(MusicTrack track) {
    switch (track) {
    case MusicTrack::MainMenu:
        return ResourcePaths::file(QStringLiteral("music/大厅.mp3"));
    case MusicTrack::CharacterSelect:
        return ResourcePaths::file(QStringLiteral("music/角色选择.mp3"));
    case MusicTrack::NormalBattle:
        return ResourcePaths::file(QStringLiteral("music/普通战.mp3"));
    case MusicTrack::BossBattle:
        return ResourcePaths::file(QStringLiteral("music/boss战.mp3"));
    case MusicTrack::None:
        return {};
    }

    return {};
}

} // namespace

class AudioService::Impl final {
public:
    explicit Impl(AudioService *owner)
        : audioOutput(new QAudioOutput(owner))
        , player(new QMediaPlayer(owner)) {
        player->setAudioOutput(audioOutput);
        player->setLoops(QMediaPlayer::Infinite);

        QObject::connect(
            player,
            &QMediaPlayer::errorOccurred,
            owner,
            [this, owner](QMediaPlayer::Error, const QString &errorString) {
                const QString absolutePath =
                    QFileInfo(currentPath).absoluteFilePath();

                const QString reason = errorString.isEmpty()
                    ? QStringLiteral("Unknown multimedia playback error")
                    : errorString;

                qWarning().noquote()
                    << QStringLiteral("Audio playback failed: %1 (%2)")
                           .arg(absolutePath, reason);

                currentTrack = MusicTrack::None;
                applyVolume();

                emit owner->errorOccurred(absolutePath, reason);
            });
    }

    void applyVolume() {
        if (currentTrack == MusicTrack::None) {
            audioOutput->setVolume(0.0f);
            return;
        }

        const int level = isBackgroundTrack(currentTrack)
            ? volumeSettings.background
            : volumeSettings.battle;

        const int baseline = trackBaselineVolume(currentTrack);
        const int scaled = baseline * level / kVolumeBaselineLevel;
        const int output = std::clamp(scaled, 0, kOutputVolumeMax);

        audioOutput->setVolume(
            static_cast<float>(output) / kOutputVolumeMax);
    }

    QAudioOutput *audioOutput = nullptr;
    QMediaPlayer *player = nullptr;

    VolumeSettings volumeSettings;
    MusicTrack currentTrack = MusicTrack::None;
    QString currentPath;
};

AudioService::AudioService(QObject *parent)
    : QObject(parent)
    , m_impl(std::make_unique<Impl>(this)) {
}

AudioService::~AudioService() {
    stop();
}

bool AudioService::play(MusicTrack track, QString *error) {
    if (error) {
        error->clear();
    }

    if (track == MusicTrack::None) {
        stop();
        return true;
    }

    // 同一曲目重复通知时不重新启动播放器。
    if (m_impl->currentTrack == track) {
        m_impl->applyVolume();
        return true;
    }

    const QString path = trackResourcePath(track);
    if (path.isEmpty()) {
        if (error) {
            *error = QStringLiteral("Invalid music track");
        }
        return false;
    }

    const QString absolutePath = QFileInfo(path).absoluteFilePath();

    if (!QFileInfo::exists(absolutePath)) {
        const QString reason =
            QStringLiteral("Audio resource does not exist");

        if (error) {
            *error = QStringLiteral("%1: %2").arg(absolutePath, reason);
        }

        qWarning().noquote()
            << QStringLiteral("Audio resource does not exist: %1")
                   .arg(absolutePath);

        stop();
        return false;
    }

    m_impl->player->stop();
    m_impl->currentTrack = MusicTrack::None;
    m_impl->currentPath = absolutePath;

    m_impl->player->setSource(QUrl::fromLocalFile(absolutePath));

    m_impl->currentTrack = track;
    m_impl->applyVolume();
    m_impl->player->play();

    return true;
}

VolumeSettings AudioService::volumes() const {
    return m_impl->volumeSettings;
}

void AudioService::adjustVolume(VolumeChannel channel, int delta) {
    switch (channel) {
    case VolumeChannel::Background: {
        const qint64 level =
            static_cast<qint64>(m_impl->volumeSettings.background) + delta;

        m_impl->volumeSettings.background =
            static_cast<int>(std::clamp(
                level,
                static_cast<qint64>(kVolumeMin),
                static_cast<qint64>(kVolumeMax)));
        break;
    }

    case VolumeChannel::Battle: {
        const qint64 level =
            static_cast<qint64>(m_impl->volumeSettings.battle) + delta;

        m_impl->volumeSettings.battle =
            static_cast<int>(std::clamp(
                level,
                static_cast<qint64>(kVolumeMin),
                static_cast<qint64>(kVolumeMax)));
        break;
    }
    }

    m_impl->applyVolume();
}

void AudioService::stop() {
    if (!m_impl) {
        return;
    }

    m_impl->player->stop();
    m_impl->player->setSource(QUrl{});

    m_impl->currentTrack = MusicTrack::None;
    m_impl->currentPath.clear();

    m_impl->applyVolume();
}

} // namespace QtPort
