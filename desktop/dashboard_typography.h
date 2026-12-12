#pragma once

#include <QEvent>
#include <QPlainTextEdit>
#include <QTextDocument>

inline bool dashboardFontEvent(QEvent::Type type)
{
    return type == QEvent::Polish || type == QEvent::FontChange || type == QEvent::StyleChange;
}

class DashboardCodeView final : public QPlainTextEdit {
public:
    DashboardCodeView()
    {
        setProperty("dashboardCode", true);
    }

protected:
    bool event(QEvent *event) override
    {
        const bool handled = QPlainTextEdit::event(event);
        if (dashboardFontEvent(event->type()))
            document()->setDefaultFont(font());
        return handled;
    }
};
