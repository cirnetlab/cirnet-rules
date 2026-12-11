#include "dashboard.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QSettings>

#include <memory>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setStyle("Fusion");
    QCoreApplication::setOrganizationName("CIRNETLAB");
    QCoreApplication::setApplicationName("CIRNET Dashboard");

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption repository("repository", "Trusted CIRNET Testing checkout", "path");
    const QCommandLineOption revision("revision", "Exact CIRNET Testing source commit", "sha");
    const QCommandLineOption engine("engine", "Trusted cirnet-task executable", "path");
    const QCommandLineOption shell("pwsh", "Trusted PowerShell 7.2+ executable", "path");
    const QCommandLineOption profile("profile", "Local read-only evidence and binding profile", "path");
    const QCommandLineOption settings("settings", "Use the selected local INI settings file", "path");
    const QCommandLineOption fixture("fixture", "Use the explicitly selected isolated fixture");
    const QCommandLineOption installed("installed", "Use the managed application bridge");
    const QCommandLineOption isolatedAuthoring("isolated-authoring", "Allow staged authoring in an explicitly selected originless Git workspace");
    const QCommandLineOption verificationStorage("verification-storage", "Local independent verification evidence directory", "path");
    parser.addOptions({repository, revision, engine, shell, profile, settings, fixture, installed, isolatedAuthoring,
                       verificationStorage});
    parser.process(app);

    auto preferences = parser.isSet(settings)
        ? std::make_unique<QSettings>(parser.value(settings), QSettings::IniFormat)
        : std::make_unique<QSettings>();
    const auto value = [&](const QCommandLineOption &option) {
        return parser.isSet(option) ? parser.value(option) : preferences->value(option.names().first()).toString();
    };
    DashboardConnection configuration{value(repository), value(revision), value(engine), value(shell),
                                      value(profile), parser.isSet(fixture),
                                      parser.isSet(installed), parser.isSet(isolatedAuthoring), parser.value(verificationStorage)};
    Dashboard window(configuration, *preferences);
    window.show();
    return app.exec();
}
