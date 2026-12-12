#include "dashboard_search.h"
#include "dashboard_workflow.h"

#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QShortcut>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

DashboardSearch::DashboardSearch(QWidget *parent) : QWidget(parent)
{
    setObjectName("workspaceSearchPanel");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *controls = new QHBoxLayout;
    query_ = new QLineEdit;
    query_->setObjectName("workspaceSearchInput");
    query_->setClearButtonEnabled(true);
    query_->setMaxLength(160);
    close_ = new QPushButton;
    close_->setObjectName("workspaceSearchClose");
    controls->addWidget(query_, 1);
    controls->addWidget(close_);
    layout->addLayout(controls);
    results_ = new QListWidget;
    results_->setObjectName("workspaceSearchResults");
    results_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    results_->setUniformItemSizes(true);
    results_->setMinimumHeight(88);
    results_->setMaximumHeight(174);
    layout->addWidget(results_);
    feedback_ = new QLabel;
    feedback_->setObjectName("meta");
    feedback_->setWordWrap(true);
    layout->addWidget(feedback_);

    debounce_ = new QTimer(this);
    debounce_->setInterval(280);
    debounce_->setSingleShot(true);
    connect(query_, &QLineEdit::textChanged, this, [this] {
        ++runGeneration_;
        runUnavailable_ = false;
        runs_.clear();
        rebuild();
        debounce_->start();
    });
    connect(debounce_, &QTimer::timeout, this, &DashboardSearch::search);
    connect(close_, &QPushButton::clicked, this, &DashboardSearch::dismiss);
    connect(query_, &QLineEdit::returnPressed, this, [this] { finish(results_->currentRow()); });
    connect(results_, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) { finish(results_->row(item)); });
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &DashboardSearch::dismiss);
    for (const auto &[key, direction] : {qMakePair(Qt::Key_Down, 1), qMakePair(Qt::Key_Up, -1)}) {
        auto *move = new QShortcut(QKeySequence(key), query_);
        move->setContext(Qt::WidgetShortcut);
        connect(move, &QShortcut::activated, this, [this, direction] {
            if (results_->count()) results_->setCurrentRow(qBound(0, results_->currentRow() + direction, results_->count() - 1));
        });
    }
    hide();
}

void DashboardSearch::setContext(const DashboardConnection &source, const DashboardConnection &target)
{
    const bool changedSource = source_.repository != source.repository || source_.revision != source.revision ||
        source_.engine != source.engine || source_.shell != source.shell ||
        source_.profile != source.profile || source_.fixture != source.fixture;
    if (changedSource) {
        for (auto *reader : std::as_const(readers_)) reader->cancel();
        catalog_.clear();
        plans_.clear();
        prepared_.clear();
        pending_.clear();
        unavailable_.clear();
    }
    if (changedSource || target_.repository != target.repository || target_.revision != target.revision) {
        ++runGeneration_;
        runUnavailable_ = false;
        runs_.clear();
        if (isVisible()) debounce_->start();
    }
    source_ = source;
    target_ = target;
}

QString DashboardSearch::text(const char *en, const char *vi) const
{
    return QString::fromUtf8(vietnamese_ ? vi : en);
}

void DashboardSearch::setPages(const QList<QPair<QString, QString>> &pages, bool vietnamese)
{
    vietnamese_ = vietnamese;
    pages_.clear();
    for (const auto &[route, title] : pages) pages_.append({route, {}, title, {}});
    query_->setPlaceholderText(text("Find pages, plans, task IDs, documents or runs", "Tìm trang, kế hoạch, ID nhiệm vụ, tài liệu hoặc lượt chạy"));
    query_->setAccessibleName(query_->placeholderText());
    close_->setText(text("Close search", "Đóng tìm kiếm"));
    results_->setAccessibleName(text("Global search results", "Kết quả tìm kiếm toàn cục"));
    if (isVisible()) rebuild();
}

void DashboardSearch::observePlans(const QJsonObject &observation)
{
    plans_.clear();
    if (observation.value("status") == "PASS") {
        for (const auto &row : observation.value("data").toObject().value("planMetrics").toArray()) {
            const auto plan = row.toObject();
            const auto id = plan.value("id").toString();
            if (!id.isEmpty()) plans_.append({"Roadmap", id, plan.value("title").toString(id), plan.value("repository").toString()});
        }
    }
    if (isVisible()) rebuild();
}

void DashboardSearch::open()
{
    show();
    query_->setFocus(Qt::ShortcutFocusReason);
    query_->selectAll();
    rebuild();
    if (!query_->text().trimmed().isEmpty()) debounce_->start();
}

void DashboardSearch::dismiss()
{
    debounce_->stop();
    for (auto *reader : std::as_const(readers_)) reader->cancel();
    pending_.clear();
    for (const auto &route : std::as_const(unavailable_)) prepared_.remove(route);
    unavailable_.clear();
    ++runGeneration_;
    hide();
    if (dismissed) dismissed();
}

void DashboardSearch::search()
{
    const auto term = query_->text().trimmed();
    if (term.isEmpty() || !isVisible() || source_.repository.isEmpty() || source_.engine.isEmpty() ||
        source_.shell.isEmpty() || source_.revision.isEmpty()) return;
    const QStringList routes = source_.fixture ? QStringList{"Tasks"} : QStringList{"Tasks", "Rules", "Archive"};
    for (const auto &key : routes) {
        if (pending_.contains(key) || prepared_.contains(key)) continue;
        auto *&reader = readers_[key];
        if (!reader) {
            reader = new CoreClient(this);
            connect(reader, &CoreClient::completed, this, [this, key](const auto &reply, const auto &error) {
                readSource(key, reply, error);
            });
        }
        pending_.insert(key);
        reader->request(source_, key);
    }
    if (!runPending_ && !source_.fixture && !target_.repository.isEmpty() && !target_.revision.isEmpty()) {
        const auto generation = ++runGeneration_;
        runPending_ = true;
        requestVerification(this, source_, target_, vietnamese_, "Activity", {{"search", term}, {"limit", 30}},
            [this, generation](const auto &reply, const auto &error) {
                runPending_ = false;
                if (generation != runGeneration_) {
                    if (isVisible() && !debounce_->isActive())
                        QTimer::singleShot(0, this, &DashboardSearch::search);
                    return;
                }
                runUnavailable_ = !error.isEmpty() || reply.value("status") != "PASS";
                runs_.clear();
                for (const auto &row : reply.value("result").toObject().value("runs").toArray()) {
                    const auto run = row.toObject();
                    const auto id = run.value("runId").toString();
                    if (!id.isEmpty()) runs_.append({"Evidence", id, run.value("checkId").toString(id),
                        QFileInfo(run.value("repository").toString()).fileName() + " · " + run.value("status").toString()
                            + " · " + run.value("revision").toString()});
                }
                rebuild();
            });
    }
    rebuild();
}

void DashboardSearch::readSource(const QString &query, const QJsonObject &reply, const QString &error)
{
    if (!pending_.remove(query)) return;
    prepared_.insert(query);
    QList<Match> records;
    bool readable = false;
    if (error.isEmpty()) {
        const auto expected = query == "Tasks" ? "Tasks" : query == "Rules" ? "Technical references" : "Imported records";
        for (const auto &item : reply.value("sections").toArray()) {
            const auto section = item.toObject();
            if (section.value("id") != expected || section.value("status") != "PASS") continue;
            readable = true;
            auto value = section.value("data");
            if (value.toObject().contains("schemaVersion") && value.toObject().contains("result"))
                value = value.toObject().value("result");
            const auto rows = value.isArray() ? value.toArray() : QJsonArray{value};
            for (const auto &row : rows) {
                const auto record = row.toObject();
                const auto path = record.value("path").toString();
                const auto id = record.value("id").toString(path);
                if (!id.isEmpty()) records.append({query, id, record.value("title").toString(path.isEmpty() ? id : path),
                                                   record.value("state").toString()});
            }
        }
    }
    catalog_.insert(query, records);
    if (!readable) unavailable_.insert(query);
    rebuild();
}

void DashboardSearch::rebuild()
{
    const auto term = query_->text().trimmed();
    QString previousRoute, previousId;
    if (const int row = results_->currentRow(); row >= 0 && row < matches_.size()) {
        previousRoute = matches_.at(row).route;
        previousId = matches_.at(row).id;
    }
    matches_.clear();
    QList<Match> all = pages_;
    if (!term.isEmpty()) {
        all += plans_;
        all += runs_;
        for (const auto &section : std::as_const(catalog_)) all += section;
    }
    const auto score = [&term](const Match &entry) {
        if (term.isEmpty() || entry.id.compare(term, Qt::CaseInsensitive) == 0) return 0;
        if (entry.title.startsWith(term, Qt::CaseInsensitive) || entry.id.startsWith(term, Qt::CaseInsensitive)) return 1;
        return 2;
    };
    for (const auto &candidate : std::as_const(all)) {
        if (term.isEmpty() || (candidate.title + " " + candidate.id + " " + candidate.extra + " " + candidate.route)
                            .contains(term, Qt::CaseInsensitive))
            matches_.append(candidate);
    }
    std::stable_sort(matches_.begin(), matches_.end(), [&](const auto &a, const auto &b) {
        if (score(a) != score(b)) return score(a) < score(b);
        return QString::compare(a.title, b.title, Qt::CaseInsensitive) < 0;
    });
    const int count = matches_.size();
    if (matches_.size() > 80) matches_.resize(80);
    results_->clear();
    int current = 0;
    for (int i = 0; i < matches_.size(); ++i) {
        const auto &entry = matches_.at(i);
        QString context;
        if (!entry.id.isEmpty()) {
            for (const auto &page : std::as_const(pages_))
                if (page.route == entry.route) { context = page.title; break; }
            if (entry.id != entry.title) context += " · " + entry.id;
        }
        auto *item = new QListWidgetItem(context.isEmpty() ? entry.title : entry.title + "  —  " + context, results_);
        item->setToolTip(item->text() + (entry.extra.isEmpty() ? QString{} : "\n" + entry.extra));
        if (entry.route == previousRoute && entry.id == previousId) current = i;
    }
    if (results_->count()) results_->setCurrentRow(current);
    if (!term.isEmpty() && (!pending_.isEmpty() || runPending_)) {
        feedback_->setText(text("Reading pinned records and local runs…", "Đang đọc hồ sơ đã ghim và lượt chạy cục bộ…"));
    } else if (count > matches_.size()) {
        feedback_->setText(text("Showing the first %1 matches. Refine the search.", "Đang hiện %1 kết quả đầu tiên. Hãy thu hẹp truy vấn.").arg(matches_.size()));
    } else if (matches_.isEmpty()) {
        feedback_->setText(unavailable_.isEmpty() && !runUnavailable_ ? text("No matching records.", "Chưa có hồ sơ phù hợp.")
            : text("No matches in available sources. Some sources failed.", "Không có kết quả trong nguồn khả dụng. Có nguồn đọc lỗi."));
    } else if (!term.isEmpty() && (!unavailable_.isEmpty() || runUnavailable_)) {
        feedback_->setText(text("Some sources are unavailable.", "Một số nguồn không khả dụng."));
    } else {
        feedback_->clear();
    }
}

void DashboardSearch::finish(int row)
{
    if (row < 0 || row >= matches_.size()) return;
    const auto match = matches_.at(row);
    dismiss();
    if (activated) activated(match.route, match.id);
}
