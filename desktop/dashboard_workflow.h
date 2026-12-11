
#pragma once

#include "core_client.h"

class QDialog;
class QSettings;
class QWidget;

QDialog *makePlanningDialog(const DashboardConnection &connection, bool vietnamese, QWidget *parent);
QWidget *makeProgressView(const DashboardConnection &connection, bool vietnamese, QWidget *parent = nullptr);
QDialog *makeVerificationDialog(const DashboardConnection &connection, bool vietnamese, bool benchmark,
                                QSettings &preferences, QWidget *parent, bool showHistory = false);
