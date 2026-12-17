#include <QApplication>
#include <QStringList>

#include "serverwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ChatServer"));

    int port = 8888;
    bool autoStart = false;
    QString logFile;

    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        const QString a = args.at(i);
        if (a == QLatin1String("--port") && i + 1 < args.size())
            port = args.at(++i).toInt();
        else if (a == QLatin1String("--autostart"))
            autoStart = true;
        else if (a == QLatin1String("--log-file") && i + 1 < args.size())
            logFile = args.at(++i);
    }

    ServerWindow window;
    if (!logFile.isEmpty())
        window.setLogFile(logFile);
    window.show();

    if (autoStart)
        window.autoStart(static_cast<quint16>(port));

    return app.exec();
}