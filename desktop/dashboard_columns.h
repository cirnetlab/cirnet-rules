#pragma once

#include <QList>
#include <QObject>
#include <QString>

class QHeaderView;
class QSettings;
class QTableView;

class DashboardColumns final : public QObject {
public:
    DashboardColumns(QTableView *table, QSettings &settings, const QString &key, QList<int> preferred = {});
    void fitContents();

protected:
    bool eventFilter(QObject *target, QEvent *event) override;

private:
    void schedule();
    void allocate();
    void saveWidths();

    QTableView *table_;
    QHeaderView *header_;
    QSettings &settings_;
    QString key_;
    QList<int> preferred_;
    QList<int> manual_;
    bool pending_ = false;
    bool applying_ = false;
    bool pointerDown_ = false;
    bool resized_ = false;
};
