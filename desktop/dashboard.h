#pragma once

#include "core_client.h"

#include <QHash>
#include <QMainWindow>
#include <QSet>
#include <QStringList>
#include <QVector>

class DashboardSettings;
class QAction;
class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QResizeEvent;
class QScrollArea;
class QSettings;
class QSplitter;
class QStackedWidget;
class QTableWidget;
class QTextBrowser;

class Dashboard final : public QMainWindow {
    Q_OBJECT

public:
    Dashboard(DashboardConnection connection, QSettings &preferences, QWidget *parent = nullptr);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    struct Record {
        QString id;
        QString title;
        QString state;
        QString revision;
        QJsonObject data;
    };

    enum class RequestState { idle, loading, stale, unavailable };
    QString label(const char *english, const char *vietnamese) const;
    QString pageKey() const;
    bool usesRecords() const;
    bool hasConnection() const;
    QWidget *makeRecordWorkspace();
    void showPage(int index);
    void navigate(const QString &query);
    void updateChrome();
    void adaptLayout();
    void applyAppearance();
    void applySettings(const DashboardConnection &connection, bool light, bool vietnamese,
                       int fontSize, bool automatic);
    void refresh();
    void requestNext();
    void stopRefresh();
    void receivePage(const QJsonObject &response, const QString &error);
    void renderPage();
    void readRecords();
    void fillRecords();
    void selectRecord(int row);
    const Record *selectedRecord() const;
    void openRecord();
    void previewTaskOperation(const QString &query);
    void requestDetail(const QString &query, const QString &record, bool modal = false);
    void receiveDetail(const QJsonObject &response, const QString &error);
    void showNotice(const QString &message);

    DashboardConnection connection_;
    QSettings &preferences_;
    CoreClient client_;
    CoreClient detailClient_;
    QTimer refreshTimer_;
    QTimer noticeTimer_;
    QHash<QString,QJsonObject> responses_;
    QStringList requests_;
    QSet<QString> homeObservations_;
    bool homeSupportingUnavailable_ = false;
    QString activeQuery_;
    QString failure_;
    QString recordsUnavailable_;
    RequestState requestState_ = RequestState::idle;
    QVector<Record> records_;
    QVector<int> visibleRecords_;
    QString selectedId_;
    QString inspectedId_;
    QString inspectedRevision_;
    QJsonObject inspectedData_;
    bool vietnamese_ = false;
    bool compact_ = false;
    bool light_ = true;
    bool inspectorHidden_ = false;
    bool detailModal_ = false;
    bool taskPreview_ = false;
    int fontSize_ = 10;

    QFrame *rail_;
    QLabel *brand_;
    QListWidget *navigation_;
    QLabel *heading_;
    QLabel *source_;
    QLabel *status_;
    QLabel *notice_;
    QPushButton *collapse_;
    QPushButton *refresh_;
    QStackedWidget *surface_ = nullptr;
    QScrollArea *dataPage_;
    DashboardSettings *settings_;
    QWidget *recordsPage_;
    QSplitter *recordsSplit_ = nullptr;
    QStackedWidget *recordLists_;
    QLineEdit *filter_;
    QComboBox *stateFilter_;
    QLabel *recordCount_;
    QTableWidget *table_;
    QListWidget *documents_;
    QWidget *inspector_;
    QLabel *recordHeading_;
    QLabel *recordMeta_;
    QTextBrowser *detail_;
    QPushButton *related_;
    QPushButton *taskOperations_;
    QPushButton *inspectorToggle_;
    QAction *handoff_;
    QAction *verification_;
};
