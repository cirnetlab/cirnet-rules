#pragma once

#include <QJsonObject>
#include <QObject>
#include <QProcessEnvironment>

#include <optional>

struct DashboardCommand {
    QString program;
    QStringList arguments;
    QString directory;
    QByteArray input;
    std::optional<QProcessEnvironment> environment;
    int timeoutMs = 0;
    qsizetype outputLimit = 2 * 1024 * 1024;
    qsizetype diagnosticLimit = 16 * 1024;
    bool parseJson = false;
    bool terminateOnOverflow = true;
};

struct DashboardCommandResult {
    enum class Failure { None, FailedToStart, TimedOut, OutputLimit, Crashed };

    QByteArray output;
    QByteArray diagnostics;
    QJsonObject json;
    QString detail;
    int exitCode = -1;
    Failure failure = Failure::None;
};

class DashboardProcess final : public QObject {
    Q_OBJECT

public:
    DashboardProcess(DashboardCommand command, QObject *owner);

signals:
    void completed(const DashboardCommandResult &result);
};
