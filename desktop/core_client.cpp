#include "core_client.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace {
constexpr qsizetype responseLimit = 2 * 1024 * 1024;
constexpr qsizetype diagnosticLimit = 16 * 1024;

bool localAbsolute(const QString &path)
{
    const auto normalized = QDir::fromNativeSeparators(path);
    return QDir::isAbsolutePath(normalized) && !normalized.startsWith("//")
        && !normalized.contains(QRegularExpression(QStringLiteral("[\\x00-\\x1f]")));
}
}

CoreClient::CoreClient(QObject *parent, int timeoutMs) : QObject(parent)
{
    timer_.setSingleShot(true);
    timer_.setInterval(timeoutMs);
    connect(&timer_, &QTimer::timeout, this, [this] {
        fail(tr("The requested data timed out."));
    });
}

CoreClient::~CoreClient()
{
    if (process_) {
        process_->disconnect(this);
        process_->kill();
        process_->waitForFinished(1500);
    }
}

void CoreClient::cancel()
{
    timer_.stop();
    auto *process = process_;
    process_ = nullptr;
    if (process) {
        process->disconnect(this);
        if (process->state() == QProcess::NotRunning) {
            process->deleteLater();
        } else {
            connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                    process, &QObject::deleteLater);
            process->kill();
        }
    }
    output_.clear();
    errorBytes_ = 0;
}

void CoreClient::fail(QString message)
{
    cancel();
    emit completed({}, message);
}

void CoreClient::collect(QProcess *process)
{
    const auto bytes = process->readAllStandardOutput();
    errorBytes_ += process->readAllStandardError().size();
    if (bytes.size() > responseLimit - output_.size() || errorBytes_ > diagnosticLimit) {
        fail(tr("The backend response exceeds the display limit."));
        return;
    }
    output_.append(bytes);
}

void CoreClient::request(const DashboardConnection &connection, const QString &query, const QString &record)
{
    cancel();
    const auto repository = QDir::toNativeSeparators(QDir::cleanPath(connection.repository));
    const auto applicationRoot = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("..");
    const auto bridgeRoot = connection.installed ? applicationRoot : repository;
    if (connection.installed && !QFileInfo(QDir(applicationRoot).filePath("operational.json")).isFile()) {
        fail(tr("The installed Dashboard manifest is unavailable."));
        return;
    }
    const auto script = QDir(bridgeRoot).absoluteFilePath(QStringLiteral("desktop/read-core.ps1"));
    static const QRegularExpression revisionPattern(QStringLiteral("\\A[a-f0-9]{40}\\z"));
    if (!localAbsolute(connection.repository) || !localAbsolute(connection.shell)
        || !localAbsolute(connection.engine)
        || (!connection.profile.isEmpty() && !localAbsolute(connection.profile))
        || !QFileInfo(script).isFile() || !QFileInfo(connection.shell).isExecutable()
        || !revisionPattern.match(connection.revision).hasMatch()) {
        fail(tr("Set trusted local tool paths, the CIRNET Testing checkout and an exact source revision in Settings."));
        return;
    }

    QStringList arguments{"-NoLogo", "-NoProfile", "-NonInteractive", "-File", script,
                          "-Query", query, "-Repository", repository, "-Revision", connection.revision,
                          "-Engine", connection.engine};
    if (!connection.profile.isEmpty())
        arguments << "-Profile" << connection.profile;
    if (!record.isEmpty())
        arguments << "-Record" << record;
    if (connection.fixture)
        arguments << "-FixtureMode";

    auto *process = new QProcess(this);
    process_ = process;
    process->setProgram(connection.shell);
    process->setArguments(arguments);
    process->setWorkingDirectory(repository);
    process->setStandardInputFile(QProcess::nullDevice());
#if defined(Q_OS_WIN)
    process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= 0x08000000; // CREATE_NO_WINDOW
    });
#endif
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] { collect(process); });
    connect(process, &QProcess::readyReadStandardError, this, [this, process] { collect(process); });
    connect(process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            fail(tr("The configured PowerShell could not start."));
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, process, connection, repository, query, record](int exit, QProcess::ExitStatus status) {
        collect(process);
        if (process_ != process)
            return;
        if (status != QProcess::NormalExit || exit != 0) {
            fail(tr("The backend process failed (exit %1).").arg(exit));
            return;
        }
        const auto response = QJsonDocument::fromJson(output_).object();
        if (response.value("schemaVersion").toInt(-1) != 1 || !response.value("sections").isArray()
            || response.value("repository").toString() != repository
            || response.value("revision").toString() != connection.revision
            || response.value("query").toString() != query || response.value("record").toString() != record
            || response.value("mode").toString() != (connection.fixture ? "fixture" : "actual")
            || response.value("observedUtc").toString().isEmpty()) {
            fail(tr("The backend returned malformed, unsupported or mismatched data."));
            return;
        }
        for (const auto &entry : response.value("sections").toArray()) {
            const auto section = entry.toObject();
            const auto statusText = section.value("status").toString();
            if (section.value("id").toString().isEmpty()
                || !QStringList{"PASS", "FAIL", "BLOCKED", "NOT_RUN"}.contains(statusText)) {
                fail(tr("The backend returned an invalid data section."));
                return;
            }
        }
        cancel();
        emit completed(response, {});
    });
    timer_.start();
    process->start();
}
