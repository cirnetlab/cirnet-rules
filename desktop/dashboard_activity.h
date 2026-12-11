#pragma once

#include "core_client.h"

#include <QWidget>
#include <QJsonArray>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QStandardItemModel;
class QTableView;

class DashboardActivity final : public QWidget {
public:
    DashboardActivity(DashboardConnection source, bool vietnamese, bool monitor, QWidget *parent);
    void setRepository(const QString &path, const QString &revision);
    void retranslate(bool vietnamese);
    void refresh();
    void setPlanObservation(const QJsonObject &observation);

private:
    QString text(const char *en, const char *vi) const;
    QJsonObject selected() const;
    void drawRuns(const QJsonArray &runs);
    void command(const QString &action);
    void updateActions();

    DashboardConnection source_, target_;
    bool vietnamese_, monitor_, busy_ = false, queued_ = false;
    int offset_ = 0, nextOffset_ = -1;
    QJsonArray runs_;
    QLabel *state_, *summary_, *plans_ = nullptr, *benchmarkTrend_ = nullptr;
    QLineEdit *search_;
    QComboBox *kind_, *verdict_, *period_, *baseline_ = nullptr;
    QPushButton *refresh_, *previous_, *next_, *inspect_ = nullptr, *export_ = nullptr, *compare_ = nullptr;
    QTableView *table_;
    QStandardItemModel *model_;
    QPlainTextEdit *detail_ = nullptr;
    QWidget *chart_ = nullptr;
};
