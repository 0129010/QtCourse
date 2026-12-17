#include <QApplication>
#include <QStringList>

#include "clientwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ChatClient"));

    QString nick;
    QString host = QStringLiteral("127.0.0.1");
    int port = 8888;
    bool autoJoin = false;
    QString planText;

    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        const QString a = args.at(i);
        if (a == QLatin1String("--nick") && i + 1 < args.size())
            nick = args.at(++i);
        else if (a == QLatin1String("--host") && i + 1 < args.size())
            host = args.at(++i);
        else if (a == QLatin1String("--port") && i + 1 < args.size())
            port = args.at(++i).toInt();
        else if (a == QLatin1String("--auto"))
            autoJoin = true;
        else if (a == QLatin1String("--plan") && i + 1 < args.size())
            planText = args.at(++i);
    }

    ClientWindow window;
    window.show();

    if (autoJoin || !nick.isEmpty()) {
        QStringList steps;
        if (!planText.isEmpty())
            steps = planText.split(QLatin1Char(';'), QString::SkipEmptyParts);
        window.applyDemo(nick, host, port, steps);
    }

    return app.exec();
}