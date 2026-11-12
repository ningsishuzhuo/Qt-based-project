#include "app/game_window.h"

#include <QApplication>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("FinalProjectQt"));
    const bool minimal = app.arguments().contains(QStringLiteral("--minimal"));
    QtPort::GameWindow window(nullptr, minimal ? QtPort::LevelId::IcefieldMinimal : QtPort::LevelId::Icefield);
    window.show();
    return app.exec();
}
