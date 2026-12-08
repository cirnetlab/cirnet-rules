#pragma once

#include "core_client.h"

#include <QList>
#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

class DashboardSettings final : public QWidget {
    Q_OBJECT

public:
    DashboardSettings(const DashboardConnection &connection, bool light, bool vietnamese,
                      int fontSize, bool autoRefresh, QWidget *parent = nullptr);
    ~DashboardSettings() override;
    void retranslate(bool vietnamese);

signals:
    void applyRequested(const DashboardConnection &connection, bool light, bool vietnamese,
                        int fontSize, bool autoRefresh);

private:
    enum class Message {
        None, NoSuggestions, SuggestionsUsed, InvalidRepository, InvalidRevision,
        InvalidEngine, InvalidShell, InvalidProfile, GitMissing, ResolvingHead, HeadUnavailable,
        HeadTimedOut, HeadResolved
    };

    template<class T>
    void caption(T *widget, const char *english, const char *vietnamese);
    QString text(const char *english, const char *vietnamese) const;
    void showMessage(Message message);
    void useSuggestions();
    void resolveHead();
    void runGit(bool verifyRoot);
    void collectGitOutput(QProcess *process);
    void stopGit();
    void apply();

    QList<std::function<void(bool)>> captions_;
    DashboardConnection appliedConnection_;
    QLineEdit *repository_ = nullptr;
    QLineEdit *revision_ = nullptr;
    QLineEdit *engine_ = nullptr;
    QLineEdit *shell_ = nullptr;
    QLineEdit *profile_ = nullptr;
    QCheckBox *fixture_ = nullptr;
    QCheckBox *autoRefresh_ = nullptr;
    QComboBox *language_ = nullptr;
    QComboBox *textSize_ = nullptr;
    QPushButton *light_ = nullptr;
    QPushButton *resolveHead_ = nullptr;
    QPushButton *useSuggestions_ = nullptr;
    QPushButton *apply_ = nullptr;
    QLabel *status_ = nullptr;

    bool vietnamese_ = false;
    Message message_ = Message::None;
    QString inferredRevision_;
    QString gitProgram_;
    QString lookupRepository_;
    QProcess *git_ = nullptr;
    QTimer lookupTimer_;
    QByteArray gitOutput_;
    qsizetype gitErrorBytes_ = 0;
};
