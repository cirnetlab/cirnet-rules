#include "dashboard.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QSettings>
#include <QTimer>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("CIRNETLAB");
    QCoreApplication::setApplicationName("CIRNET Dashboard");

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption repository("repository", "Trusted cirnet-rules checkout", "path");
    const QCommandLineOption revision("revision", "Exact Rules snapshot", "sha");
    const QCommandLineOption engine("engine", "Trusted cirnet-task executable", "path");
    const QCommandLineOption shell("pwsh", "Trusted PowerShell 7.2+ executable", "path");
    const QCommandLineOption profile("profile", "Local read-only evidence and binding profile", "path");
    const QCommandLineOption fixture("fixture", "Use the explicitly selected isolated fixture");
    parser.addOptions({repository, revision, engine, shell, profile, fixture});
    parser.process(app);

    QSettings preferences;
    const auto value = [&](const QCommandLineOption &option) {
        return parser.isSet(option) ? parser.value(option) : preferences.value(option.names().first()).toString();
    };
    DashboardConnection configuration{value(repository), value(revision), value(engine), value(shell),
                                      value(profile), parser.isSet(fixture)};
    Dashboard window(configuration, preferences);
    window.show();
    return app.exec();
}
