#include "audio/audio_service.h"

#include <QtTest>

#include <limits>

class AudioServiceTest final : public QObject {
    Q_OBJECT

private slots:
    void constructorSetsDefaultVolumes() {
        QtPort::AudioService audio;

        const QtPort::VolumeSettings volumes = audio.volumes();

        QCOMPARE(volumes.background, 5);
        QCOMPARE(volumes.battle, 5);
    }

    void adjustVolumeClampsValues() {
        QtPort::AudioService audio;

        audio.adjustVolume(QtPort::VolumeChannel::Background, -10);
        audio.adjustVolume(QtPort::VolumeChannel::Battle, 20);

        const QtPort::VolumeSettings volumes = audio.volumes();

        QCOMPARE(volumes.background, 0);
        QCOMPARE(volumes.battle, 10);
    }

    void volumeChannelsAreIndependent() {
        QtPort::AudioService audio;

        audio.adjustVolume(QtPort::VolumeChannel::Background, -2);

        const QtPort::VolumeSettings volumes = audio.volumes();

        QCOMPARE(volumes.background, 3);
        QCOMPARE(volumes.battle, 5);
    }

    void adjustVolumeChangesAndClampsValues() {
        QtPort::AudioService audio;

        audio.adjustVolume(QtPort::VolumeChannel::Background, 2);
        audio.adjustVolume(QtPort::VolumeChannel::Battle, -2);

        QtPort::VolumeSettings volumes = audio.volumes();

        QCOMPARE(volumes.background, 7);
        QCOMPARE(volumes.battle, 3);

        audio.adjustVolume(QtPort::VolumeChannel::Background, 100);
        audio.adjustVolume(QtPort::VolumeChannel::Battle, -100);

        volumes = audio.volumes();

        QCOMPARE(volumes.background, 10);
        QCOMPARE(volumes.battle, 0);
    }

    void adjustVolumeHandlesIntegerLimits() {
        QtPort::AudioService audio;

        audio.adjustVolume(
            QtPort::VolumeChannel::Background,
            std::numeric_limits<int>::max());

        audio.adjustVolume(
            QtPort::VolumeChannel::Battle,
            std::numeric_limits<int>::min());

        QtPort::VolumeSettings volumes = audio.volumes();

        QCOMPARE(volumes.background, 10);
        QCOMPARE(volumes.battle, 0);

        audio.adjustVolume(
            QtPort::VolumeChannel::Background,
            std::numeric_limits<int>::min());

        audio.adjustVolume(
            QtPort::VolumeChannel::Battle,
            std::numeric_limits<int>::max());

        volumes = audio.volumes();

        QCOMPARE(volumes.background, 0);
        QCOMPARE(volumes.battle, 10);
    }

    // Verifies that all original music resource paths are accepted.
    // This does not verify asynchronous media loading or MP3 decoding.
    void originalMusicResourcePathsAreAccepted() {
        QtPort::AudioService audio;

        const QtPort::MusicTrack tracks[] = {
            QtPort::MusicTrack::MainMenu,
            QtPort::MusicTrack::CharacterSelect,
            QtPort::MusicTrack::NormalBattle,
            QtPort::MusicTrack::BossBattle
        };

        for (const QtPort::MusicTrack track : tracks) {
            QString error;
            QVERIFY2(audio.play(track, &error), qPrintable(error));
            audio.stop();
        }
    }

    void playNoneStopsPlayback() {
        QtPort::AudioService audio;

        QVERIFY(audio.play(QtPort::MusicTrack::None));
    }

    void stopCanBeCalledRepeatedly() {
        QtPort::AudioService audio;

        audio.stop();
        audio.stop();
    }

    void invalidTrackReturnsError() {
        QtPort::AudioService audio;
        QString error;

        const bool accepted =
            audio.play(static_cast<QtPort::MusicTrack>(999), &error);

        QVERIFY(!accepted);
        QVERIFY(!error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(AudioServiceTest)

#include "tst_audio_service.moc"
