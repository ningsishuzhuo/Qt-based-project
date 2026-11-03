#pragma once

#include <QString>

namespace QtPort::ResourcePaths {

// All callers use a path relative to assets, independent of working directory.
QString root();
QString file(const QString& relativePath);

} // namespace QtPort::ResourcePaths
