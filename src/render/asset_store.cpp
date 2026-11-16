#include "asset_store.h"

#include "../platform/resource_paths.h"

#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QImageReader>

#include <algorithm>
#include <utility>

namespace QtPort {

namespace {

void setError(QString* error, const QString& message) {
    if (error) {
        *error = message;
    }
}

void clearError(QString* error) {
    if (error) {
        error->clear();
    }
}

QImage applyTransparency(QImage image, Transparency mode) {
    if (mode == Transparency::Opaque) {
        image = image.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < image.height(); ++y) {
            auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                line[x] = qRgba(
                    qRed(line[x]),
                    qGreen(line[x]),
                    qBlue(line[x]),
                    255);
            }
        }
        return image;
    }

    if (mode == Transparency::BlackKey) {
        image = image.convertToFormat(QImage::Format_ARGB32);

        for (int y = 0; y < image.height(); ++y) {
            auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));

            for (int x = 0; x < image.width(); ++x) {
                const QRgb pixel = line[x];

                if (qRed(pixel) == 0 &&
                    qGreen(pixel) == 0 &&
                    qBlue(pixel) == 0) {
                    line[x] = qRgba(0, 0, 0, 0);
                }
            }
        }
    }

    return image;
}

} // namespace

AssetStore::AssetStore(QString assetRoot)
    : assetRoot_(std::move(assetRoot)) {}

QString AssetStore::resolvePath(const QString& relativePath) const {
    return assetRoot_.isEmpty()
        ? ResourcePaths::file(relativePath)
        : QDir(assetRoot_).filePath(relativePath);
}

AssetStore::~AssetStore() {
    clear();
}

bool AssetStore::ImageKey::operator<(const ImageKey& other) const {
    if (path < other.path) {
        return true;
    }

    if (other.path < path) {
        return false;
    }

    return static_cast<int>(transparency) <
           static_cast<int>(other.transparency);
}

const QImage* AssetStore::loadImage(
    const QString& relativePath,
    Transparency mode,
    QString* error) {

    clearError(error);

    const ImageKey key{relativePath, mode};

    const auto cached = images_.find(key);
    if (cached != images_.end()) {
        return &cached->second;
    }

    const QString absolutePath =
        resolvePath(relativePath);

    QImageReader reader(absolutePath);

    if (!reader.canRead()) {
        setError(
            error,
            QStringLiteral("Failed to read image: %1 (%2)")
                .arg(absolutePath, reader.errorString()));
        return nullptr;
    }

    QImage image = reader.read();

    if (image.isNull()) {
        setError(
            error,
            QStringLiteral("Failed to decode image: %1 (%2)")
                .arg(absolutePath, reader.errorString()));
        return nullptr;
    }

    image = applyTransparency(std::move(image), mode);

    auto [it, inserted] =
        images_.emplace(key, std::move(image));
    Q_UNUSED(inserted);

    return &it->second;
}

const GifClip* AssetStore::loadGif(
    const QString& relativePath,
    QString* error) {

    clearError(error);

    const auto cached = gifs_.find(relativePath);
    if (cached != gifs_.end()) {
        return &cached->second;
    }

    const QString absolutePath =
        resolvePath(relativePath);

    QImageReader reader(absolutePath);

    if (!reader.canRead()) {
        setError(
            error,
            QStringLiteral("Failed to read GIF: %1 (%2)")
                .arg(absolutePath, reader.errorString()));
        return nullptr;
    }

    if (!reader.supportsAnimation()) {
        setError(
            error,
            QStringLiteral("Image format does not support animation: %1")
                .arg(absolutePath));
        return nullptr;
    }

    const int expectedFrameCount = reader.imageCount();
    if (expectedFrameCount <= 0) {
        setError(
            error,
            QStringLiteral("Failed to determine GIF frame count: %1 (%2)")
                .arg(absolutePath, reader.errorString()));
        return nullptr;
    }

    GifClip clip;
    clip.frames.reserve(static_cast<std::size_t>(expectedFrameCount));
    clip.delaysMs.reserve(static_cast<std::size_t>(expectedFrameCount));

    // QImageReader::read() advances to the next frame for animated formats.
    // Do not call jumpToNextImage() after read(), or a frame can be skipped.
    for (int frameIndex = 0; frameIndex < expectedFrameCount; ++frameIndex) {
        QImage frame = reader.read();

        if (frame.isNull()) {
            setError(
                error,
                QStringLiteral("Failed to decode GIF frame %1 of %2: %3 (%4)")
                    .arg(frameIndex + 1)
                    .arg(expectedFrameCount)
                    .arg(absolutePath, reader.errorString()));
            return nullptr;
        }

        int delay = reader.nextImageDelay();
        if (delay <= 0) {
            delay = 100;
        }

        // Preserve the existing minimum-delay policy.
        delay = std::max(delay, 40);

        clip.frames.push_back(std::move(frame));
        clip.delaysMs.push_back(delay);
    }

    if (clip.frames.empty() ||
        clip.frames.size() != clip.delaysMs.size()) {
        setError(
            error,
            QStringLiteral("Failed to decode GIF frames: %1")
                .arg(absolutePath));
        return nullptr;
    }

    auto [it, inserted] =
        gifs_.emplace(relativePath, std::move(clip));
    Q_UNUSED(inserted);

    return &it->second;
}

int AssetStore::loadFont(
    const QString& relativePath,
    QString* error) {

    clearError(error);

    const auto cached = fonts_.find(relativePath);
    if (cached != fonts_.end()) {
        return cached->second;
    }

    const QString absolutePath =
        resolvePath(relativePath);

    const int fontId =
        QFontDatabase::addApplicationFont(absolutePath);

    if (fontId < 0) {
        setError(
            error,
            QStringLiteral("Failed to load font: %1")
                .arg(absolutePath));
        return -1;
    }

    fonts_.emplace(relativePath, fontId);
    registeredFontIds_.insert(fontId);

    return fontId;
}

void AssetStore::clear() {
    images_.clear();
    gifs_.clear();
    fonts_.clear();

    for (const int fontId : registeredFontIds_) {
        QFontDatabase::removeApplicationFont(fontId);
    }

    registeredFontIds_.clear();
}

const QImage& frameAt(
    const GifClip& clip,
    qint64 nowMs,
    qint64 startedAtMs) {

    static const QImage emptyFrame;

    if (clip.frames.empty()) {
        return emptyFrame;
    }

    const std::size_t frameCount =
        std::min(clip.frames.size(), clip.delaysMs.size());

    if (frameCount == 0) {
        return clip.frames.front();
    }

    qint64 totalDuration = 0;

    for (std::size_t i = 0; i < frameCount; ++i) {
        totalDuration += std::max(1, clip.delaysMs[i]);
    }

    if (totalDuration <= 0) {
        return clip.frames.front();
    }

    qint64 elapsed = std::max<qint64>(0, nowMs - startedAtMs);
    elapsed %= totalDuration;

    qint64 accumulated = 0;

    for (std::size_t i = 0; i < frameCount; ++i) {
        accumulated += std::max(1, clip.delaysMs[i]);

        if (elapsed < accumulated) {
            return clip.frames[i];
        }
    }

    return clip.frames[frameCount - 1];
}

} // namespace QtPort
