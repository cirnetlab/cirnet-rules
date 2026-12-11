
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
};

using WorkspaceReply = std::function<void(const QJsonObject &, const QString &)>;
void requestVerification(QWidget *owner, const DashboardConnection &source, const DashboardConnection &target,
                         bool vietnamese, const QString &action, const QJsonObject &request, WorkspaceReply reply);
QWidget *makePlanningWorkspace(const DashboardConnection &connection, bool vietnamese, QWidget *parent);
QWidget *makeProgressView(const DashboardConnection &connection, bool vietnamese, QWidget *parent = nullptr);
VerificationWorkspace *makeVerificationWorkspace(const DashboardConnection &connection, bool vietnamese, bool benchmark,
                                                  QSettings &preferences, QWidget *parent);
