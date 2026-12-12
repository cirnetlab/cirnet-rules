
#pragma once

#include "core_client.h"

#include <QWidget>
#include <functional>

class QSettings;

inline constexpr int ProductInspectionTimeoutMs = 180000;

class VerificationWorkspace : public QWidget {
public:
    using QWidget::QWidget;
    virtual void selectRepository(const QString &path, const QString &revision, const QString &profile) = 0;
    virtual bool isRunning() const = 0;
    std::function<void(QString)> recoveryRequested;
};

QString chooseReportExportPath(QWidget *owner, const QString &title, const QString &filter, const QString &suffix);
bool reportExportOverwritesSource(const QString &destination, const QString &reportPath);

using WorkspaceReply = std::function<void(const QJsonObject &, const QString &)>;
void requestVerification(QWidget *owner, const DashboardConnection &source, const DashboardConnection &target,
                         bool vietnamese, const QString &action, const QJsonObject &request, WorkspaceReply reply);
QWidget *makePlanningWorkspace(const DashboardConnection &connection, bool vietnamese, QWidget *parent);
void focusPlanningRecord(QWidget *workspace, const QString &id);
QWidget *makeProgressView(const DashboardConnection &connection, bool vietnamese, QWidget *parent = nullptr);
void retranslateProgressView(QWidget *view, bool vietnamese);
VerificationWorkspace *makeVerificationWorkspace(const DashboardConnection &connection, bool vietnamese, bool benchmark,
                                                  QSettings &preferences, QWidget *parent);
