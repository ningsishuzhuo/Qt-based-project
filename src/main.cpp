#include "app/game_window.h"

#include <QApplication>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("FinalProjectQt"));
    QtPort::GameWindow window;
    window.show();
    return app.exec();
}
