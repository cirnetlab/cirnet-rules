#include "dashboard_columns.h"

#include <QEvent>
#include <QHeaderView>
#include <QMouseEvent>
#include <QSettings>
#include <QTableView>
#include <QTimer>

#include <utility>

DashboardColumns::DashboardColumns(QTableView *table, QSettings &settings, const QString &key, QList<int> preferred)
    : QObject(table), table_(table), header_(table->horizontalHeader()), settings_(settings),
      key_(key), preferred_(std::move(preferred))
{
    for (const auto &width : settings_.value(key_).toList())
        manual_.append(qBound(0, width.toInt(), 10000));
    manual_.resize(header_->count());

    header_->setStretchLastSection(false);
    header_->setSectionResizeMode(QHeaderView::Interactive);
    header_->setMouseTracking(true);
    header_->viewport()->installEventFilter(this);
    table_->viewport()->installEventFilter(this);
    header_->installEventFilter(this);

    connect(header_, &QHeaderView::geometriesChanged, this, &DashboardColumns::schedule);
    connect(header_, &QHeaderView::sectionCountChanged, this, [this](int, int count) {
        manual_.resize(count);
        schedule();
    });
    connect(table_->model(), &QAbstractItemModel::headerDataChanged, this, [this](Qt::Orientation orientation) {
        if (orientation == Qt::Horizontal) schedule();
    });
    connect(table_->model(), &QAbstractItemModel::modelReset, this, &DashboardColumns::schedule);
    connect(header_, &QHeaderView::sectionResized, this, [this](int column, int, int width) {
        if (!applying_ && pointerDown_ && width > 0 && column < manual_.size()) {
            manual_[column] = width;
            resized_ = true;
        }
    });
    schedule();
}

bool DashboardColumns::eventFilter(QObject *target, QEvent *event)
{
    if (target == header_->viewport()) {
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick)
            pointerDown_ = static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton;
        if (event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::UngrabMouse) {
            pointerDown_ = false;
            if (resized_) saveWidths();
            resized_ = false;
            schedule();
        }
    }
    if (event->type() == QEvent::Resize || event->type() == QEvent::Show
        || event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
        schedule();
    return QObject::eventFilter(target, event);
}

void DashboardColumns::schedule()
{
    if (pending_ || applying_ || pointerDown_) return;
    pending_ = true;
    QTimer::singleShot(0, this, [this] {
        pending_ = false;
        if (!pointerDown_ && table_->isVisible()) allocate();
    });
}

void DashboardColumns::allocate()
{
    QList<int> visible, flexible;
    QList<int> widths(header_->count()), minima(header_->count());
    int total = 0;
    int reducible = 0;
    for (int column = 0; column < header_->count(); ++column) {
        if (header_->isSectionHidden(column)) continue;
        visible.append(column);
        minima[column] = qMax(header_->minimumSectionSize(), header_->sectionSizeHint(column) + 10);
        const int manual = manual_.value(column);
        if (manual > 0) {
            widths[column] = qMax(header_->minimumSectionSize(), manual);
        } else {
            flexible.append(column);
            widths[column] = qMax(minima[column], preferred_.value(column, header_->defaultSectionSize()));
            reducible += widths[column] - minima[column];
        }
        total += widths[column];
    }

    const int spare = table_->viewport()->width() - total;
    if (spare > 0 && !visible.isEmpty()) {
        const auto &recipients = flexible.isEmpty() ? visible : flexible;
        int weight = 0;
        for (int column : recipients) weight += widths[column];
        int remaining = spare;
        for (int column : recipients) {
            const int share = remaining * widths[column] / weight;
            weight -= widths[column];
            remaining -= share;
            widths[column] += share;
        }
    } else if (spare < 0 && reducible > 0) {
        int remaining = qMin(-spare, reducible);
        for (int column : flexible) {
            if (reducible == 0) break;
            const int capacity = widths[column] - minima[column];
            const int share = remaining * capacity / reducible;
            remaining -= share;
            reducible -= capacity;
            widths[column] -= share;
        }
    }

    applying_ = true;
    for (int column : visible) {
        if (header_->sectionSize(column) != widths[column])
            header_->resizeSection(column, widths[column]);
    }
    applying_ = false;
}

void DashboardColumns::fitContents()
{
    applying_ = true;
    table_->resizeColumnsToContents();
    applying_ = false;
    for (int column = 0; column < header_->count(); ++column) {
        if (!header_->isSectionHidden(column))
            manual_[column] = qMax(header_->sectionSize(column), header_->sectionSizeHint(column) + 10);
    }
    saveWidths();
    schedule();
}

void DashboardColumns::saveWidths()
{
    QVariantList entries;
    for (int width : manual_) entries.append(width);
    settings_.setValue(key_, entries);
}
