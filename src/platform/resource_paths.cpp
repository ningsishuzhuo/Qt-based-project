#include "resource_paths.h"

#include <QCoreApplication>
#include <QDir>

namespace QtPort::ResourcePaths {

QString root() {
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("assets"));
}

QString file(const QString& relativePath) {
    return QDir(root()).filePath(relativePath);
}

} // namespace QtPort::ResourcePaths
