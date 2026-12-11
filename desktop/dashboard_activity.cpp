#include "dashboard_activity.h"

#include "dashboard_workflow.h"

#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QMouseEvent>
#include <QMap>
#include <algorithm>
#include <iterator>
#include <utility>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStandardItemModel>
#include <QTableView>
#include <QTimer>
#include <QToolTip>
#include <QVBoxLayout>

namespace {
QString pretty(const QJsonObject &value)
{
    return QString::fromUtf8(QJsonDocument(value).toJson());
}

class ActivityChart final : public QWidget {
public:
    explicit ActivityChart(QWidget *parent) : QWidget(parent)
    {
        setMinimumHeight(104);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setMouseTracking(true);
    }

    void setData(const QJsonArray &rows)
    {
        QMap<QString, QMap<QString, int>> groups;
        for (const auto &row : rows) {
            const auto report = row.toObject();
            const auto date = report.value("completedAt").toString().left(10);
            if (!date.isEmpty() && report.value("kind") != "software-benchmark")
                ++groups[date][report.value("status").toString()];
        }
        days_ = groups;
        setVisible(!days_.isEmpty());
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto ink = palette().color(QPalette::Text);
        const int widthPer = qMax(1, (width() - 24) / qMax<int>(1, days_.size()));
        int max = 1;
        for (const auto &day : days_) {
            int total = 0;
            for (int count : day) total += count;
            max = qMax(max, total);
        }
        p.setPen(palette().color(QPalette::Mid));
        p.drawLine(12, height() - 24, width() - 12, height() - 24);
        const QMap<QString,QColor> colors{{"PASS", QColor("#16836f")}, {"FAIL", QColor("#c34458")},
            {"BLOCKED", QColor("#c28623")}, {"CANCELLED", QColor("#677d9b")}, {"NOT_RUN", QColor("#617587")}};
        int group = 0;
        for (auto day = days_.cbegin(); day != days_.cend(); ++day, ++group) {
            int bottom = height() - 25;
            const int left = 12 + group * widthPer;
            for (auto status = day->cbegin(); status != day->cend(); ++status) {
                const int bar = qMax(2, (height() - 36) * status.value() / max);
                const QRect rect(left + 3, bottom - bar, qMax(3, widthPer - 7), bar);
                p.fillRect(rect, colors.value(status.key(), palette().color(QPalette::Highlight)));
                bottom -= bar;
            }
            if (widthPer > 50 || group == 0 || group == days_.size() - 1) {
                p.setPen(ink);
                p.drawText(QRect(left, height() - 20, qMax(45, widthPer), 17), Qt::AlignCenter, day.key().right(5));
            }
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const int widthPer = qMax(1, (width() - 24) / qMax<int>(1, days_.size()));
        const int group = (event->position().x() - 12) / widthPer;
        if (days_.isEmpty() || group < 0 || group >= days_.size()) return;
        const auto day = std::next(days_.cbegin(), group);
        QStringList tooltip{day.key()};
        for (auto status = day->cbegin(); status != day->cend(); ++status)
            tooltip << status.key() + ": " + QString::number(status.value());
        QToolTip::showText(event->globalPosition().toPoint(), tooltip.join("\n"), this);
    }

private:
    QMap<QString,QMap<QString,int>> days_;
};

QString csvCell(QString value)
{
    // Spreadsheet applications can otherwise interpret an untrusted string as a formula.
    if (!value.isEmpty() && QStringLiteral("=+-@\t\r\n").contains(value.front()))
        value.prepend('\'');
    return '"' + value.replace('"', "\"\"") + '"';
}
}

DashboardActivity::DashboardActivity(DashboardConnection source, bool vietnamese, bool monitor, QWidget *parent)
    : QWidget(parent), source_(std::move(source)), target_(source_), vietnamese_(vietnamese), monitor_(monitor)
{
    setObjectName(monitor ? "monitoringActivity" : "reportLibrary");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *filters = new QHBoxLayout;
    search_ = new QLineEdit;
    search_->setClearButtonEnabled(true);
    search_->setObjectName("activitySearch");
    kind_ = new QComboBox;
    kind_->setObjectName("activityKind");
    verdict_ = new QComboBox;
    verdict_->setObjectName("activityVerdict");
    period_ = new QComboBox;
    period_->setObjectName("activityPeriod");
    refresh_ = new QPushButton;
    refresh_->setObjectName("activityRefresh");
    filters->addWidget(search_, 1);
    filters->addWidget(kind_);
    filters->addWidget(verdict_);
    filters->addWidget(period_);
    filters->addWidget(refresh_);
    layout->addLayout(filters);
    state_ = new QLabel;
    state_->setObjectName("activityState");
    state_->setWordWrap(true);
    layout->addWidget(state_);
    summary_ = new QLabel;
    summary_->setObjectName("panelTitle");
    summary_->setWordWrap(true);
    layout->addWidget(summary_);
    if (monitor_) {
        plans_ = new QLabel;
        plans_->setWordWrap(true);
        plans_->setTextFormat(Qt::PlainText);
        plans_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(plans_);
        chart_ = new ActivityChart(this);
        chart_->hide();
        layout->addWidget(chart_);
        benchmarkTrend_ = new QLabel;
        benchmarkTrend_->setObjectName("benchmarkTrend");
        benchmarkTrend_->setWordWrap(true);
        benchmarkTrend_->setTextFormat(Qt::PlainText);
        benchmarkTrend_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(benchmarkTrend_);
    }
    auto *split = new QSplitter(Qt::Vertical);
    table_ = new QTableView;
    table_->setObjectName("activityRuns");
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(monitor ? QAbstractItemView::SingleSelection : QAbstractItemView::ExtendedSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSortingEnabled(true);
    table_->setAlternatingRowColors(true);
    table_->verticalHeader()->hide();
    table_->horizontalHeader()->setStretchLastSection(true);
    model_ = new QStandardItemModel(0, 7, table_);
    table_->setModel(model_);
    split->addWidget(table_);
    if (!monitor_) {
        detail_ = new QPlainTextEdit;
        detail_->setObjectName("activityDetail");
        detail_->setReadOnly(true);
        detail_->setTabChangesFocus(true);
        split->addWidget(detail_);
    }
    layout->addWidget(split, 1);

    auto *actions = new QHBoxLayout;
    previous_ = new QPushButton;
    next_ = new QPushButton;
    actions->addWidget(previous_);
    actions->addWidget(next_);
    actions->addStretch();
    if (!monitor_) {
        baseline_ = new QComboBox;
        inspect_ = new QPushButton;
        compare_ = new QPushButton;
        export_ = new QPushButton;
        actions->addWidget(baseline_);
        actions->addWidget(inspect_);
        actions->addWidget(compare_);
        actions->addWidget(export_);
        connect(inspect_, &QPushButton::clicked, this, [this] { command("Status"); });
        connect(compare_, &QPushButton::clicked, this, [this] { command("Compare"); });
        connect(export_, &QPushButton::clicked, this, [this] { command("Export"); });
        connect(table_, &QTableView::doubleClicked, this, [this] { command("Status"); });
        connect(baseline_, &QComboBox::currentIndexChanged, this, [this] { updateActions(); });
    }
    auto *debounce = new QTimer(this);
    debounce->setInterval(350);
    debounce->setSingleShot(true);
    connect(search_, &QLineEdit::textChanged, debounce, qOverload<>(&QTimer::start));
    connect(debounce, &QTimer::timeout, this, [this] { offset_ = 0; refresh(); });
    for (auto *option : {kind_, verdict_, period_})
        connect(option, &QComboBox::currentIndexChanged, this, [this] { offset_ = 0; refresh(); });
    connect(refresh_, &QPushButton::clicked, this, [this] { refresh(); });
    connect(previous_, &QPushButton::clicked, this, [this] { offset_ = qMax(0, offset_ - 40); refresh(); });
    connect(next_, &QPushButton::clicked, this, [this] { if (nextOffset_ >= 0) { offset_ = nextOffset_; refresh(); } });
    connect(table_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this] {
        if (baseline_) {
            const QSignalBlocker block(baseline_);
            baseline_->clear();
            const auto row = selected();
            const auto key = row.value("benchmark").toObject().value("compatibilityKey").toString();
            for (const auto &item : runs_) {
                const auto entry = item.toObject();
                if (!key.isEmpty() && row.value("runId") != entry.value("runId") &&
                    row.value("repository") == entry.value("repository") &&
                    entry.value("benchmark").toObject().value("compatibilityKey") == key)
                    baseline_->addItem(entry.value("runId").toString().left(12), entry.value("runId").toString());
            }
        }
        updateActions();
    });
    retranslate(vietnamese);
    updateActions();
}

QString DashboardActivity::text(const char *en, const char *vi) const
{
    return QString::fromUtf8(vietnamese_ ? vi : en);
}

void DashboardActivity::retranslate(bool vietnamese)
{
    vietnamese_ = vietnamese;
    const auto replace = [](QComboBox *field, const QList<QPair<QString, QString>> &options) {
        const QSignalBlocker block(field);
        const auto old = field->currentData();
        field->clear();
        for (const auto &[title, key] : options) field->addItem(title, key);
        field->setCurrentIndex(qMax(0, field->findData(old)));
    };
    search_->setPlaceholderText(text("Search workload or run ID", "Tìm phép kiểm hoặc ID lượt chạy"));
    search_->setAccessibleName(search_->placeholderText());
    replace(kind_, {{text("All workloads", "Mọi phép kiểm"), {}}, {text("Tests", "Kiểm thử"), "test"},
        {text("Analysis", "Phân tích"), "analysis"}, {text("Benchmarks", "Đo kiểm"), "software-benchmark"}});
    replace(verdict_, {{text("All results", "Mọi kết quả"), {}}, {"PASS", "PASS"}, {"FAIL", "FAIL"}, {"BLOCKED", "BLOCKED"},
        {"NOT_RUN", "NOT_RUN"}, {"CANCELLED", "CANCELLED"}});
    replace(period_, {{text("Any date", "Mọi ngày"), {}}, {text("Last 7 days", "7 ngày qua"), "7"},
        {text("Last 30 days", "30 ngày qua"), "30"}});
    refresh_->setText(text("Refresh runs", "Làm mới lượt chạy"));
    previous_->setText(text("Previous", "Trang trước"));
    next_->setText(text("Next", "Trang sau"));
    model_->setHorizontalHeaderLabels({text("Workload", "Phép kiểm"), text("Result", "Kết quả"),
        text("State", "Trạng thái"), text("Started", "Bắt đầu"), text("Elapsed", "Thời lượng"),
        text("Repository", "Kho mã"), text("Run ID", "ID lượt chạy")});
    if (baseline_) {
        baseline_->setAccessibleName(text("Compatible baseline", "Mốc đo tương thích"));
        inspect_->setText(text("Inspect", "Kiểm tra"));
        compare_->setText(text("Compare", "So sánh"));
        export_->setText(text("Export", "Xuất"));
    }
}

void DashboardActivity::setRepository(const QString &path, const QString &revision)
{
    if (target_.repository == path && target_.revision == revision) return;
    target_.repository = path;
    target_.revision = revision;
    offset_ = 0;
    runs_ = {};
    drawRuns(runs_);
    if (detail_) detail_->clear();
    if (isVisible()) refresh();
}

QJsonObject DashboardActivity::selected() const
{
    const auto index = table_->currentIndex();
    return index.isValid() ? model_->index(index.row(), 0).data(Qt::UserRole).toJsonObject() : QJsonObject{};
}

void DashboardActivity::updateActions()
{
    const auto selection = selected();
    const bool completed = !selection.value("reportPath").toString().isEmpty();
    previous_->setEnabled(!busy_ && offset_ > 0);
    next_->setEnabled(!busy_ && nextOffset_ >= 0);
    if (!inspect_) return;
    inspect_->setEnabled(!busy_ && !selection.isEmpty());
    export_->setEnabled(!busy_ && completed);
    compare_->setEnabled(!busy_ && completed && baseline_->count());
}

void DashboardActivity::refresh()
{
    if (busy_) { queued_ = true; return; }
    if (target_.repository.isEmpty()) return;
    busy_ = true;
    updateActions();
    state_->setText(text("Reading local run evidence…", "Đang đọc bằng chứng lượt chạy…"));
    QJsonObject request{{"limit", 40}, {"offset", offset_}};
    const auto kind = kind_->currentData().toString();
    const auto status = verdict_->currentData().toString();
    if (!kind.isEmpty()) request.insert("kind", kind);
    if (!status.isEmpty()) request.insert("status", status);
    if (!search_->text().trimmed().isEmpty()) request.insert("search", search_->text().trimmed());
    const int days = period_->currentData().toInt();
    if (days) request.insert("from", QDateTime::currentDateTimeUtc().addDays(-days).toString(Qt::ISODate));
    const auto path = target_.repository;
    const auto revision = target_.revision;
    requestVerification(this, source_, target_, vietnamese_, "Activity", request, [this, path, revision](const auto &response, const auto &error) {
        busy_ = false;
        if (path == target_.repository && revision == target_.revision) {
            const auto result = response.value("result").toObject();
            if (response.value("status") == "PASS") {
                runs_ = result.value("runs").toArray();
                nextOffset_ = result.value("nextOffset").toInt(-1);
                drawRuns(runs_);
                state_->setText(runs_.isEmpty() ? text("No matching local runs.", "Chưa có lượt chạy cục bộ phù hợp.")
                    : text("%1 local matches · %2", "%1 lượt chạy cục bộ · %2")
                        .arg(result.value("total").toInt()).arg(result.value("observedAt").toString()));
                if (result.value("truncated").toBool())
                    state_->setText(state_->text() + text(" · Index limit reached", " · Đạt giới hạn đọc"));
            } else {
                const auto reason = error.isEmpty() ? response.value("reason").toString(response.value("status").toString()) : error;
                state_->setText((runs_.isEmpty() ? text("Unavailable · ", "Không khả dụng · ")
                                              : text("Previous observation · ", "Quan sát trước · ")) + reason);
            }
        }
        updateActions();
        if (std::exchange(queued_, false)) refresh();
    });

}

void DashboardActivity::drawRuns(const QJsonArray &runs)
{
    const auto keep = selected().value("runId");
    table_->setSortingEnabled(false);
    model_->removeRows(0, model_->rowCount());
    int active = 0, passed = 0, decided = 0;
    for (const auto &entry : runs) {
        auto run = entry.toObject();
        const auto state = run.value("state").toString();
        const auto verdict = run.value("status").toString();
        const bool current = state == "Running" || state == "Cancelling";
        active += current;
        if (!current && run.value("kind") == "test" && (verdict == "PASS" || verdict == "FAIL")) {
            ++decided;
            passed += verdict == "PASS";
        }
        const auto progress = run.value("totalSteps").toInt();
        const auto label = current && progress > 0
            ? state + QStringLiteral(" · %1/%2").arg(run.value("completedSteps").toInt()).arg(progress) : state;
        const auto started = QDateTime::fromString(run.value("startedAt").toString(), Qt::ISODateWithMs);
        const auto duration = run.value("durationMs");
        const auto elapsed = duration.isDouble() ? QString::number(duration.toDouble() / 1000, 'f', 1) + " s"
            : current && started.isValid() ? QString::number(started.secsTo(QDateTime::currentDateTimeUtc())) + " s" : QString{};
        const QStringList values{run.value("checkId").toString(), current ? QString{} : verdict, label,
            started.isValid() ? started.toLocalTime().toString("yyyy-MM-dd HH:mm") : QString{}, elapsed,
            QFileInfo(run.value("repository").toString()).fileName(), run.value("runId").toString()};
        QList<QStandardItem *> row;
        for (const auto &value : values) {
            auto *item = new QStandardItem(value);
            item->setToolTip(value);
            row << item;
        }
        row.first()->setData(run, Qt::UserRole);
        model_->appendRow(row);
    }
    table_->setSortingEnabled(true);
    for (int row = 0; row < model_->rowCount(); ++row) {
        const auto index = model_->index(row, 0);
        if (index.data(Qt::UserRole).toJsonObject().value("runId") == keep) {
            table_->setCurrentIndex(index);
            break;
        }
    }
    if (!monitor_) return;
    summary_->setText(text("Active in view: %1    ·    Test pass rate in view: %2",
                           "Đang chạy trong trang: %1    ·    Tỷ lệ kiểm thử đạt trong trang: %2").arg(active)
                      .arg(decided ? QStringLiteral("%1% (%2/%3)").arg(100 * passed / decided).arg(passed).arg(decided)
                                   : text("Unavailable", "Chưa có số liệu")));
    static_cast<ActivityChart *>(chart_)->setData(runs);
    struct BenchmarkPoint {
        QString completed;
        QString workload;
        QString runId;
        double medianMs;
    };
    QMap<QString, QList<BenchmarkPoint>> comparable;
    for (const auto &item : runs) {
        const auto row = item.toObject();
        const auto benchmark = row.value("benchmark").toObject();
        const auto key = benchmark.value("compatibilityKey").toString();
        const auto completed = row.value("completedAt").toString();
        const auto median = benchmark.value("medianMs").toDouble();
        if (row.value("status") == "PASS" && benchmark.value("measurementStatus") == "MEASURED" &&
            !key.isEmpty() && !completed.isEmpty() && median > 0) {
            const auto series = row.value("repository").toString() + QChar(10) + key;
            comparable[series].append({completed, row.value("checkId").toString(),
                                       row.value("runId").toString(), median});
        }
    }
    QString latest;
    QString trend;
    QString tooltip;
    for (auto &series : comparable) {
        if (series.size() < 2) continue;
        std::sort(series.begin(), series.end(), [](const auto &first, const auto &second) {
            return first.completed < second.completed;
        });
        const auto &candidate = series.constLast();
        if (candidate.completed <= latest) continue;
        latest = candidate.completed;
        const auto &baseline = series.at(series.size() - 2);
        trend = text("%1 p50: %2 → %3 ms (%4%)", "%1 p50: %2 → %3 ms (%4%)")
            .arg(candidate.workload).arg(baseline.medianMs, 0, 'f', 3).arg(candidate.medianMs, 0, 'f', 3)
            .arg((candidate.medianMs / baseline.medianMs - 1) * 100, 0, 'f', 1);
        tooltip = baseline.completed + " · " + baseline.runId + QChar(10)
            + candidate.completed + " · " + candidate.runId;
    }
    benchmarkTrend_->setText(trend.isEmpty()
        ? text("Benchmark trend requires two compatible measurements in view.",
               "Cần hai phép đo tương thích trong trang để hiển thị xu hướng.") : trend);
    benchmarkTrend_->setToolTip(tooltip);
}

void DashboardActivity::setPlanObservation(const QJsonObject &observation)
{
    if (!plans_) return;
    const auto result = observation.value("data").toObject();
    if (observation.value("status") != "PASS" || !result.value("activePlans").isDouble()) {
        plans_->setText(text("Current plans unavailable", "Kế hoạch hiện tại không khả dụng"));
        return;
    }
    QStringList lines{text("Active plans: %1   ·   Blocked: %2   ·   Technically verified: %3",
                           "Kế hoạch đang làm: %1   ·   Bị chặn: %2   ·   Đã kiểm chứng kỹ thuật: %3")
        .arg(result.value("activePlans").toInt()).arg(result.value("blockedPlans").toInt())
        .arg(result.value("technicallyVerifiedPlans").toInt())};
    lines << text("Roadmap criteria passed: %1/%2   ·   Owner acceptance unavailable",
                  "Tiêu chí lộ trình đạt: %1/%2   ·   Chưa có dữ liệu nghiệm thu")
        .arg(result.value("criteriaPassed").toInt()).arg(result.value("criteriaTotal").toInt());
    for (const auto &item : result.value("roadmapProgress").toArray()) {
        if (lines.size() >= 5) break;
        const auto group = item.toObject();
        lines << QStringLiteral("%1 · %2/%3").arg(group.value("title").toString())
            .arg(group.value("criteriaPassed").toInt()).arg(group.value("criteriaTotal").toInt());
    }
    for (const auto &item : result.value("progress").toArray()) {
        if (lines.size() >= 8) break;
        const auto progress = item.toObject();
        if (progress.value("status") != "blocked") continue;
        lines << QStringLiteral("%1 · %2").arg(progress.value("planId").toString(),
                                               progress.value("summary").toString());
    }
    plans_->setText(lines.join(QChar(10)));
}

void DashboardActivity::command(const QString &action)
{
    const auto row = selected();
    if (row.isEmpty() || busy_ || !detail_) return;
    if (action == "Export" && table_->selectionModel()->selectedRows().size() > 1) {
        const auto path = QFileDialog::getSaveFileName(this, text("Export selected run summaries", "Xuất tóm tắt lượt đã chọn"),
                                                       {}, text("CSV (*.csv)", "CSV (*.csv)"));
        if (path.isEmpty()) return;
        QSaveFile file(path);
        QByteArray csv("workload,result,state,started,repository,run_id\n");
        for (const auto &index : table_->selectionModel()->selectedRows()) {
            const auto item = index.data(Qt::UserRole).toJsonObject();
            QStringList cells;
            for (const auto *key : {"checkId", "status", "state", "startedAt", "repository", "runId"})
                cells << csvCell(item.value(key).toString());
            csv += (cells.join(',') + '\n').toUtf8();
        }
        detail_->setPlainText(file.open(QIODevice::WriteOnly) && file.write(csv) == csv.size() && file.commit()
            ? text("Run summaries exported.", "Đã xuất tóm tắt các lượt chạy.")
            : text("Could not write the export.", "Không thể ghi bản xuất."));
        return;
    }
    auto runTarget = target_;
    runTarget.repository = row.value("repository").toString();
    runTarget.revision = row.value("revision").toString();
    QJsonObject request{{"runId", row.value("runId")}};
    if (action == "Compare") {
        if (!baseline_->count()) return;
        request.insert("baselineRunId", baseline_->currentData().toString());
    }
    busy_ = true;
    updateActions();
    requestVerification(this, source_, runTarget, vietnamese_, action, request, [this, action](const auto &reply, const auto &error) {
        busy_ = false;
        const auto result = reply.value("result").toObject();
        if (action == "Export" && reply.value("status") == "PASS") {
            const auto path = QFileDialog::getSaveFileName(this, text("Export run report", "Xuất báo cáo lượt chạy"),
                                                           {}, text("JSON (*.json)", "JSON (*.json)"));
            if (!path.isEmpty()) {
                QSaveFile file(path);
                const auto content = QJsonDocument(result.value("report").toObject()).toJson();
                detail_->setPlainText(file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.commit()
                    ? text("Run report exported.", "Đã xuất báo cáo lượt chạy.")
                    : text("Could not write the export.", "Không thể ghi bản xuất."));
            }
        } else {
            detail_->setPlainText(error.isEmpty() ? pretty(reply) : error);
        }
        updateActions();
        if (std::exchange(queued_, false)) refresh();
    });
}
