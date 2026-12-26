#include <QApplication>
#include <clocale>
#include "MainWindow.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");

    app.setApplicationName("QWave");
    app.setOrganizationName("QWaveProject");

    MainWindow w;
    w.show();
    return app.exec();
}
