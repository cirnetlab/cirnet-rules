#pragma once

#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QTimer>

struct DashboardConnection {
    QString repository;
    QString revision;
    QString engine;
    QString shell;
    QString profile;
    bool fixture = false;
    bool installed = false;
    bool isolatedAuthoring = false;
    QString verificationStorage;
};

class CoreClient final : public QObject {
    Q_OBJECT

public:
    explicit CoreClient(QObject *parent = nullptr, int timeoutMs = 45000);
    ~CoreClient() override;
    void request(const DashboardConnection &connection, const QString &query, const QString &record = {});
    void cancel();

signals:
    void completed(const QJsonObject &response, const QString &error);

private:
    void collect(QProcess *process);
    void fail(QString message);

    QProcess *process_ = nullptr;
    QTimer timer_;
    QByteArray output_;
    qsizetype errorBytes_ = 0;
};
