#pragma once

#include "audio/audio_types.h"

#include <QObject>
#include <QString>

#include <memory>

namespace QtPort {

class AudioService final : public QObject {
    Q_OBJECT

public:
    explicit AudioService(QObject *parent = nullptr);
    ~AudioService() override;

    AudioService(const AudioService &) = delete;
    AudioService &operator=(const AudioService &) = delete;

    AudioService(AudioService &&) = delete;
    AudioService &operator=(AudioService &&) = delete;

    bool play(MusicTrack track, QString *error = nullptr);

    VolumeSettings volumes() const;
    void adjustVolume(VolumeChannel channel, int delta);

    void stop();

signals:
    void errorOccurred(const QString &absolutePath, const QString &reason);

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace QtPort