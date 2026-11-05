#pragma once

#include <QImage>
#include <QString>

#include <map>
#include <set>
#include <vector>

namespace QtPort {

enum class Transparency {
    Alpha,
    BlackKey,
    Opaque
};

struct GifClip {
    std::vector<QImage> frames;
    std::vector<int> delaysMs;
};

class AssetStore {
public:
    AssetStore() = default;
    ~AssetStore();

    AssetStore(const AssetStore&) = delete;
    AssetStore& operator=(const AssetStore&) = delete;

    const QImage* loadImage(
        const QString& relativePath,
        Transparency mode,
        QString* error = nullptr);

    const GifClip* loadGif(
        const QString& relativePath,
        QString* error = nullptr);

    int loadFont(
        const QString& relativePath,
        QString* error = nullptr);

    void clear();

private:
    struct ImageKey {
        QString path;
        Transparency transparency;

        bool operator<(const ImageKey& other) const;
    };

    std::map<ImageKey, QImage> images_;
    std::map<QString, GifClip> gifs_;
    std::map<QString, int> fonts_;
    std::set<int> registeredFontIds_;
};

const QImage& frameAt(
    const GifClip& clip,
    qint64 nowMs,
    qint64 startedAtMs);

} // namespace QtPort