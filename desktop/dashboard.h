#pragma once

#include "core_client.h"

#include <QMainWindow>
#include <QVector>

class QAction;
class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSettings;
class QStackedWidget;
class QTableWidget;

class Dashboard final : public QMainWindow {
    Q_OBJECT

public:
    Dashboard(DashboardConnection connection, QSettings &preferences, QWidget *parent = nullptr);

private:
    struct Row {
        QString key;
        QString title;
        QString state;
        QString revision;
        QJsonValue data;
        QString query;
        QString record;
    };

    QString label(const char *english, const char *vietnamese) const;
    void showPage(int page);
    void refresh();
    void showResponse(const QJsonObject &response, const QString &error);
    void showDetails(const QJsonObject &response, const QString &error);
    void addSection(const QJsonObject &section);
    void showRow(int index);
    void openRelated();
    void previewTaskOperation(const QString &query);
    void fillTable();
    QWidget *makeRecords();
    QWidget *makeSettings();
    void applySettings();
    void updateLabels();
    void applyAppearance();
    void showNotice(const QString &message);

    DashboardConnection connection_;
    QSettings &preferences_;
    CoreClient client_;
    CoreClient detailClient_;
    QTimer refreshTimer_;
    QTimer noticeTimer_;
    QVector<Row> rows_;
    QString currentKey_;
    QString observed_;
    bool vietnamese_ = false;
    bool compact_ = false;
    bool light_ = false;
    bool busy_ = false;
    int fontSize_ = 10;

    QFrame *rail_;
    QListWidget *navigation_;
    QLabel *brand_;
    QLabel *heading_;
    QLabel *source_;
    QLabel *status_;
    QLabel *notice_;
    QPushButton *collapse_;
    QPushButton *refresh_;
    QPushButton *related_;
    QPushButton *taskOperations_;
    QAction *handoff_;
    QAction *verification_;
    QStackedWidget *pages_;
    QWidget *statistics_;
    QLabel *metrics_[3];
    QLabel *metricLabels_[3];
    QLineEdit *filter_;
    QTableWidget *table_;
    QPlainTextEdit *detail_;

    QLineEdit *repositoryField_;
    QLineEdit *revisionField_;
    QLineEdit *engineField_;
    QLineEdit *shellField_;
    QLineEdit *profileField_;
    QCheckBox *fixtureField_;
    QCheckBox *autoRefreshField_;
    QComboBox *appearanceField_;
    QComboBox *languageField_;
    QComboBox *textSizeField_;
    QPushButton *apply_;
};
