#include "dashboard.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFormLayout>
#include <QFrame>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <array>
#include <utility>

namespace {
struct Page {
    const char *query;
    const char *english;
    const char *vietnamese;
    const char *icon;
};

constexpr std::array pages{
    Page{"Overview","Overview","Tổng quan","◈"},
    Page{"Repositories","Repositories","Kho mã","▣"},
    Page{"Roadmap","Roadmap","Lộ trình","◇"},
    Page{"Tasks","Tasks","Nhiệm vụ","☷"},
    Page{"Agents","Agents","Agent","◎"},
    Page{"Continuity","Continuity","Tiếp nối","↻"},
    Page{"Quality","Testing & Quality","Kiểm thử và chất lượng","✓"},
    Page{"Benchmark","Benchmark","Đo lường","▥"},
    Page{"Evidence","Reports & Evidence","Báo cáo và bằng chứng","≡"},
    Page{"Rules","Rules & Skills","Quy tắc và kỹ năng","§"},
    Page{"Archive","Archive","Lưu trữ","□"},
    Page{"Settings","Settings","Cài đặt","⚙"},
};

QString firstText(const QJsonObject &object, std::initializer_list<const char *> keys)
{
    for (const auto key : keys) {
        const auto text = object.value(key).toString();
        if (!text.isEmpty())
            return text;
    }
    return {};
}

QString readable(const QJsonValue &value)
{
    if (value.isObject())
        return QString::fromUtf8(QJsonDocument(value.toObject()).toJson());
    if (value.isArray())
        return QString::fromUtf8(QJsonDocument(value.toArray()).toJson());
    return value.toVariant().toString();
}

QLabel *plainLabel(const char *name = "")
{
    auto *label = new QLabel;
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    return label;
}
}

Dashboard::Dashboard(DashboardConnection connection, QSettings &preferences, QWidget *parent)
    : QMainWindow(parent), connection_(std::move(connection)), preferences_(preferences)
{
    vietnamese_ = preferences_.value("vietnamese", false).toBool();
    light_ = preferences_.value("light", false).toBool();
    compact_ = preferences_.value("compact", false).toBool();
    fontSize_ = qBound(9, preferences_.value("fontSize", 10).toInt(), 12);
    setWindowTitle("CIRNET Dashboard");
    resize(1260, 800);
    setMinimumSize(760, 520);

    auto *root = new QWidget;
    root->setObjectName("canvas");
    auto *layout = new QHBoxLayout(root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    setCentralWidget(root);

    rail_ = new QFrame;
    rail_->setObjectName("rail");
    auto *side = new QVBoxLayout(rail_);
    side->setContentsMargins(12, 19, 12, 15);
    side->setSpacing(14);
    auto *identity = new QHBoxLayout;
    brand_ = plainLabel("brand");
    brand_->setText("CIRNET");
    collapse_ = new QPushButton;
    collapse_->setObjectName("collapse");
    collapse_->setFixedWidth(34);
    identity->addWidget(brand_, 1);
    identity->addWidget(collapse_);
    side->addLayout(identity);
    navigation_ = new QListWidget;
    navigation_->setObjectName("navigation");
    navigation_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    side->addWidget(navigation_, 1);
    for (size_t i = 0; i < pages.size(); ++i)
        navigation_->addItem(new QListWidgetItem);
    layout->addWidget(rail_);

    auto *content = new QWidget;
    auto *main = new QVBoxLayout(content);
    main->setContentsMargins(24, 18, 24, 16);
    main->setSpacing(11);
    layout->addWidget(content, 1);
    auto *top = new QHBoxLayout;
    heading_ = plainLabel("heading");
    refresh_ = new QPushButton;
    refresh_->setObjectName("refresh");
    refresh_->setMinimumWidth(104);
    top->addWidget(heading_, 1);
    top->addWidget(refresh_);
    main->addLayout(top);
    source_ = plainLabel("source");
    source_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    status_ = plainLabel("availability");
    notice_ = plainLabel("notice");
    for (auto *message : {source_, status_, notice_}) {
        message->setWordWrap(true);
        main->addWidget(message);
    }
    pages_ = new QStackedWidget;
    pages_->addWidget(makeRecords());
    pages_->addWidget(makeSettings());
    main->addWidget(pages_, 1);

    connect(collapse_, &QPushButton::clicked, this, [this] {
        compact_ = !compact_;
        preferences_.setValue("compact", compact_);
        updateLabels();
    });
    connect(new QShortcut(QKeySequence("Ctrl+B"), this), &QShortcut::activated, collapse_, &QPushButton::click);
    connect(new QShortcut(QKeySequence::Refresh, this), &QShortcut::activated, refresh_, &QPushButton::click);
    connect(new QShortcut(QKeySequence::Find, this), &QShortcut::activated, filter_, qOverload<>(&QWidget::setFocus));
    connect(navigation_, &QListWidget::currentRowChanged, this, &Dashboard::showPage);
    connect(refresh_, &QPushButton::clicked, this, [this] {
        if (busy_) {
            client_.cancel();
            showResponse({}, label("Refresh cancelled.", "Đã hủy làm mới."));
        } else {
            refresh();
        }
    });
    connect(&client_, &CoreClient::completed, this, &Dashboard::showResponse);
    connect(&detailClient_, &CoreClient::completed, this, &Dashboard::showDetails);
    refreshTimer_.setInterval(60000);
    connect(&refreshTimer_, &QTimer::timeout, this, [this] {
        if (isVisible() && isActiveWindow() && !isMinimized())
            refresh();
    });
    if (autoRefreshField_->isChecked())
        refreshTimer_.start();
    noticeTimer_.setSingleShot(true);
    connect(&noticeTimer_, &QTimer::timeout, notice_, &QWidget::hide);
    updateLabels();
    applyAppearance();
    navigation_->setCurrentRow(0);
}

QWidget *Dashboard::makeRecords()
{
    auto *records = new QWidget;
    auto *body = new QVBoxLayout(records);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(11);
    statistics_ = new QWidget;
    auto *summary = new QHBoxLayout(statistics_);
    summary->setContentsMargins(0, 0, 0, 0);
    summary->setSpacing(12);
    for (int i = 0; i < 3; ++i) {
        auto *card = new QFrame;
        card->setObjectName("card");
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(14, 9, 14, 9);
        metricLabels_[i] = plainLabel("metricLabel");
        metrics_[i] = plainLabel("metric");
        cardLayout->addWidget(metricLabels_[i]);
        cardLayout->addWidget(metrics_[i]);
        summary->addWidget(card, 1);
    }
    body->addWidget(statistics_);
    filter_ = new QLineEdit;
    filter_->setObjectName("filter");
    filter_->setClearButtonEnabled(true);
    body->addWidget(filter_);
    auto *split = new QSplitter(Qt::Horizontal);
    split->setChildrenCollapsible(false);
    table_ = new QTableWidget(0, 2);
    table_->setObjectName("records");
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setAlternatingRowColors(true);
    table_->setShowGrid(false);
    table_->setWordWrap(false);
    table_->verticalHeader()->hide();
    table_->verticalHeader()->setDefaultSectionSize(34);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    split->addWidget(table_);
    auto *right = new QWidget;
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(4, 0, 0, 0);
    detail_ = new QPlainTextEdit;
    detail_->setObjectName("detail");
    detail_->setReadOnly(true);
    rightLayout->addWidget(detail_, 1);
    related_ = new QPushButton;
    related_->setObjectName("related");
    auto *operations = new QHBoxLayout;
    taskOperations_ = new QPushButton;
    taskOperations_->setObjectName("taskOperations");
    auto *menu = new QMenu(taskOperations_);
    handoff_ = menu->addAction(QString{});
    handoff_->setObjectName("previewHandoff");
    verification_ = menu->addAction(QString{});
    verification_->setObjectName("previewVerification");
    taskOperations_->setMenu(menu);
    connect(handoff_, &QAction::triggered, this, [this] { previewTaskOperation("TaskHandoff"); });
    connect(verification_, &QAction::triggered, this, [this] { previewTaskOperation("TaskVerification"); });
    operations->addStretch();
    operations->addWidget(related_);
    operations->addWidget(taskOperations_);
    rightLayout->addLayout(operations);
    split->addWidget(right);
    split->setSizes({560, 400});
    body->addWidget(split, 1);
    connect(filter_, &QLineEdit::textChanged, this, &Dashboard::fillTable);
    connect(table_, &QTableWidget::currentCellChanged, this, [this](int row) { showRow(row); });
    connect(table_, &QTableWidget::cellDoubleClicked, this, [this](int) { openRelated(); });
    connect(related_, &QPushButton::clicked, this, &Dashboard::openRelated);
    return records;
}

QString Dashboard::label(const char *english, const char *vietnamese) const
{
    return QString::fromUtf8(vietnamese_ ? vietnamese : english);
}

QWidget *Dashboard::makeSettings()
{
    auto *settings = new QWidget;
    auto *layout = new QVBoxLayout(settings);
    layout->setContentsMargins(0, 16, 0, 0);
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    repositoryField_ = new QLineEdit(connection_.repository);
    revisionField_ = new QLineEdit(connection_.revision);
    engineField_ = new QLineEdit(connection_.engine);
    shellField_ = new QLineEdit(connection_.shell);
    profileField_ = new QLineEdit(connection_.profile);
    fixtureField_ = new QCheckBox;
    fixtureField_->setChecked(connection_.fixture);
    autoRefreshField_ = new QCheckBox;
    autoRefreshField_->setChecked(preferences_.value("autoRefresh", true).toBool());
    appearanceField_ = new QComboBox;
    appearanceField_->addItems({"Dark", "Light"});
    appearanceField_->setCurrentIndex(light_ ? 1 : 0);
    languageField_ = new QComboBox;
    languageField_->addItems({"English", "Tiếng Việt"});
    languageField_->setCurrentIndex(vietnamese_ ? 1 : 0);
    textSizeField_ = new QComboBox;
    textSizeField_->addItems({"9 pt", "10 pt", "11 pt", "12 pt"});
    textSizeField_->setCurrentIndex(fontSize_ - 9);
    const auto field = [form](const char *english, const char *vietnamese, QWidget *target) {
        auto *caption = plainLabel();
        caption->setProperty("english", QString::fromUtf8(english));
        caption->setProperty("vietnamese", QString::fromUtf8(vietnamese));
        caption->setBuddy(target);
        form->addRow(caption, target);
    };
    field("Rules checkout","Kho Rules",repositoryField_);
    field("Rules revision","Revision Rules",revisionField_);
    field("Task Engine executable","Tệp thực thi Task Engine",engineField_);
    field("PowerShell executable","Tệp thực thi PowerShell",shellField_);
    field("Local evidence and bindings profile","Hồ sơ bằng chứng và liên kết cục bộ",profileField_);
    field("Isolated fixture mode","Chế độ dữ liệu thử nghiệm cô lập",fixtureField_);
    field("Auto-refresh active view","Tự làm mới màn hình đang mở",autoRefreshField_);
    field("Appearance","Giao diện",appearanceField_);
    field("Language","Ngôn ngữ",languageField_);
    field("Text size","Cỡ chữ",textSizeField_);
    layout->addLayout(form);
    apply_ = new QPushButton;
    connect(apply_, &QPushButton::clicked, this, &Dashboard::applySettings);
    layout->addWidget(apply_, 0, Qt::AlignRight);
    layout->addStretch(1);
    return settings;
}

void Dashboard::applySettings()
{
    connection_ = {repositoryField_->text().trimmed(), revisionField_->text().trimmed(),
                   engineField_->text().trimmed(), shellField_->text().trimmed(),
                   profileField_->text().trimmed(), fixtureField_->isChecked(), connection_.installed};
    const bool automatic = autoRefreshField_->isChecked();
    if (automatic)
        refreshTimer_.start();
    else
        refreshTimer_.stop();
    vietnamese_ = languageField_->currentIndex() == 1;
    light_ = appearanceField_->currentIndex() == 1;
    fontSize_ = textSizeField_->currentIndex() + 9;
    // Fixture mode always requires an explicit selection for the current session.
    if (!connection_.fixture) {
        preferences_.setValue("profile", connection_.profile);
        preferences_.setValue("repository", connection_.repository);
        preferences_.setValue("revision", connection_.revision);
        preferences_.setValue("engine", connection_.engine);
        preferences_.setValue("pwsh", connection_.shell);
    }
    preferences_.setValue("vietnamese", vietnamese_);
    preferences_.setValue("autoRefresh", automatic);
    preferences_.setValue("light", light_);
    preferences_.setValue("fontSize", fontSize_);
    updateLabels();
    applyAppearance();
    navigation_->setCurrentRow(0);
}

void Dashboard::updateLabels()
{
    rail_->setFixedWidth(compact_ ? 62 : 218);
    brand_->setVisible(!compact_);
    collapse_->setText(compact_ ? "»" : "«");
    collapse_->setToolTip(compact_ ? label("Expand sidebar", "Mở rộng thanh bên")
                                   : label("Collapse sidebar", "Thu gọn thanh bên"));
    collapse_->setAccessibleName(collapse_->toolTip());
    for (int index = 0; index < navigation_->count(); ++index) {
        const auto &page = pages.at(index);
        const auto title = label(page.english, page.vietnamese);
        auto *item = navigation_->item(index);
        item->setText(QString::fromUtf8(page.icon) + (compact_ ? QString{} : "   " + title));
        item->setData(Qt::AccessibleTextRole, title);
        item->setToolTip(title);
    }
    filter_->setPlaceholderText(label("Filter by ID, title or state", "Lọc theo mã, tên hoặc trạng thái"));
    filter_->setAccessibleName(filter_->placeholderText());
    table_->setHorizontalHeaderLabels({label("Record", "Hồ sơ"), label("State", "Trạng thái")});
    refresh_->setText(busy_ ? label("Cancel refresh", "Hủy làm mới") : label("Refresh", "Làm mới"));
    apply_->setText(label("Apply settings", "Áp dụng cài đặt"));
    taskOperations_->setText(label("Preview task action", "Xem trước thao tác"));
    handoff_->setText(label("Agent handoff", "Bàn giao Agent"));
    verification_->setText(label("Verification and evidence", "Kiểm chứng và bằng chứng"));
    appearanceField_->setItemText(0, label("Dark", "Tối"));
    appearanceField_->setItemText(1, label("Light", "Sáng"));
    metricLabels_[0]->setText(label("Context records", "Hồ sơ Context"));
    metricLabels_[1]->setText(label("Tasks", "Nhiệm vụ"));
    metricLabels_[2]->setText(label("Ready tasks", "Nhiệm vụ sẵn sàng"));
    for (auto *caption : pages_->widget(1)->findChildren<QLabel *>()) {
        const auto translated = caption->property(vietnamese_ ? "vietnamese" : "english").toString();
        if (!translated.isEmpty())
            caption->setText(translated);
    }
}

void Dashboard::showPage(int page)
{
    if (page < 0)
        return;
    client_.cancel();
    detailClient_.cancel();
    busy_ = false;
    observed_.clear();
    currentKey_.clear();
    rows_.clear();
    filter_->clear();
    fillTable();
    for (auto *metric : metrics_)
        metric->setText("—");
    const auto &descriptor = pages.at(page);
    heading_->setText(label(descriptor.english, descriptor.vietnamese));
    const bool settings = page == static_cast<int>(pages.size()) - 1;
    pages_->setCurrentIndex(settings ? 1 : 0);
    statistics_->setVisible(page == 0);
    for (auto *element : {static_cast<QWidget *>(refresh_), static_cast<QWidget *>(source_), static_cast<QWidget *>(status_)})
        element->setVisible(!settings);
    notice_->hide();
    if (!settings)
        refresh();
}

void Dashboard::refresh()
{
    const int page = navigation_->currentRow();
    if (busy_ || page < 0 || pages_->currentIndex() != 0)
        return;
    detailClient_.cancel();
    busy_ = true;
    refresh_->setText(label("Cancel refresh", "Hủy làm mới"));
    source_->setText((connection_.fixture ? label("ISOLATED FIXTURE", "DỮ LIỆU THỬ NGHIỆM")
                                          : label("Committed Context · staged read-only", "Context đã commit · chỉ đọc"))
                     + "   |   " + connection_.revision);
    status_->setText(observed_.isEmpty()
                     ? label("Loading Management Core data…", "Đang tải dữ liệu Management Core…")
                     : label("Refreshing. Showing the previous observation…", "Đang làm mới. Hiển thị dữ liệu đã quan sát…"));
    client_.request(connection_, QString::fromLatin1(pages.at(page).query));
}

void Dashboard::showResponse(const QJsonObject &response, const QString &error)
{
    busy_ = false;
    refresh_->setText(label("Refresh", "Làm mới"));
    if (!error.isEmpty()) {
        status_->setText(observed_.isEmpty() ? error : label("Stale · ", "Dữ liệu cũ · ") + error);
        showNotice(error);
        return;
    }
    notice_->hide();
    observed_ = response.value("observedUtc").toString();
    if (navigation_->currentRow() == 0) {
        for (auto *metric : metrics_)
            metric->setText("—");
    }
    if (connection_.fixture) {
        for (const auto &entry : response.value("sections").toArray()) {
            const auto data = entry.toObject().value("data").toObject();
            const auto generation = firstText(data, {"revision", "managementRevision"});
            if (!generation.isEmpty()) {
                source_->setText(label("ISOLATED FIXTURE", "DỮ LIỆU THỬ NGHIỆM") + "   |   " + generation);
                break;
            }
        }
    }
    rows_.clear();
    bool hasUnavailable = false;
    for (const auto &entry : response.value("sections").toArray()) {
        const auto section = entry.toObject();
        hasUnavailable |= section.value("status").toString() != "PASS";
        addSection(section);
    }
    fillTable();
    const auto time = QDateTime::fromString(observed_, Qt::ISODateWithMs).toLocalTime().toString(Qt::ISODate);
    status_->setText(label("Observed ", "Đã quan sát ") + (time.isEmpty() ? observed_ : time)
                     + (rows_.isEmpty() ? label(" · No records available", " · Chưa có hồ sơ")
                        : hasUnavailable ? label(" · Some data is unavailable", " · Một số dữ liệu chưa có") : QString{}));
}

void Dashboard::showDetails(const QJsonObject &response, const QString &error)
{
    if (!error.isEmpty()) {
        detail_->setPlainText(error);
        showNotice(error);
        return;
    }
    QStringList details;
    for (const auto &entry : response.value("sections").toArray()) {
        const auto section = entry.toObject();
        const auto data = section.value("data");
        const auto document = data.toObject();
        if (document.value("text").isString()) {
            details << document.value("path").toString()
                    << QStringLiteral("SHA-256  ") + document.value("sha256").toString()
                    << document.value("text").toString();
        } else if (data.isUndefined()) {
            details << section.value("status").toString() << section.value("reason").toString();
        } else {
            details << section.value("id").toString() << readable(data);
        }
    }
    detail_->setPlainText(details.join("\n\n"));
}

void Dashboard::addSection(const QJsonObject &section)
{
    const auto group = section.value("id").toString();
    const auto payload = section.value("data");
    const auto envelope = payload.toObject();
    const auto data = envelope.contains("result") && envelope.contains("schemaVersion")
                      ? envelope.value("result") : payload;
    const auto object = data.toObject();
    const auto sectionState = section.value("status").toString();

    const auto add = [&](QString title, QJsonValue item, QString state, QString query = {}, QString record = {}) {
        if (title.isEmpty())
            title = group;
        const auto recordObject = item.toObject();
        auto revision = firstText(recordObject, {"sourceRevision", "head"});
        if (revision.isEmpty())
            revision = recordObject.value("provenance").toObject().value("candidate").toObject().value("revision").toString();
        if (revision.isEmpty())
            revision = firstText(envelope, {"revision", "managementRevision"});
        if (revision.isEmpty())
            revision = firstText(object, {"candidate", "revision"});
        if (revision.isEmpty())
            revision = connection_.revision;
        rows_.append({group + "|" + (record.isEmpty() ? title : record), title, state, revision, item, query, record});
    };
    if (sectionState != "PASS") {
        add(group, section.value("reason"), sectionState);
        return;
    }
    if (group == "Validation") {
        constexpr std::array keys{"recordCount", "taskCount", "readyCount"};
        for (int i = 0; i < 3; ++i) {
            const auto number = object.value(keys[i]);
            metrics_[i]->setText(number.isDouble() ? QString::number(number.toInt()) : "—");
        }
    }

    const auto addItem = [&](const QJsonValue &item) {
        const auto row = item.toObject();
        auto id = firstText(row, {"id", "TaskId", "path", "checkId", "name"});
        if (id.isEmpty())
            id = firstText(row.value("record").toObject(), {"id"});
        if (id.isEmpty())
            id = firstText(row.value("milestone").toObject().value("record").toObject(), {"id"});
        if (id.isEmpty())
            id = firstText(row.value("roadmap").toObject(), {"id"});
        auto title = firstText(row, {"title", "name", "label"});
        if (title.isEmpty())
            title = id;
        const auto state = firstText(row, {"state", "status", "Status", "applicability", "availability"});
        QString query, record;
        if (group == "Tasks") {
            query = "Task";
            record = id;
        } else if (group == "Technical references" || group == "Imported records" || id.endsWith(".md")) {
            query = "Document";
            record = id;
        }
        add(title, item, state, query, record);
    };
    if (data.isArray()) {
        const auto array = data.toArray();
        if (array.isEmpty())
            add(group, label("No records available.", "Chưa có hồ sơ."), "NOT_RUN");
        for (const auto &item : array)
            addItem(item);
        return;
    }

    const auto legacy = object.value("legacyReference");
    if (legacy.isObject())
        addItem(legacy);
    if (group == "Task Continuity") {
        const auto discovery = object.value("discovery").toObject();
        const auto verification = object.value("verification").toObject();
        add(group, discovery, firstText(discovery, {"Status"}));
        for (const auto &candidate : discovery.value("Candidates").toArray()) {
            const auto id = candidate.toObject().value("TaskId").toString();
            const auto checkpoint = candidate.toObject().value("CheckpointId").toString();
            add(id, candidate, {}, "Continuity", id + "@" + checkpoint);
        }
        if (!verification.isEmpty())
            add(label("Checkpoint verification", "Kiểm chứng checkpoint"), verification,
                verification.value("Status").toString());
        return;
    }
    if (group == "Benchmark evidence") {
        for (const auto domain : {"software", "agent"}) {
            const auto evidence = object.value(domain);
            const auto title = QString(domain) == "software"
                ? label("Software performance", "Hiệu năng phần mềm") : label("AI Agent evaluation", "Đánh giá AI Agent");
            const auto result = evidence.toObject();
            QStringList states;
            for (const auto key : {"measurementStatus", "mode", "status"}) {
                const auto value = result.value(key).toString();
                if (!value.isEmpty())
                    states.append(value);
            }
            add(title, evidence, states.isEmpty() ? "NOT_RUN" : states.join(" · "));
        }
        return;
    }
    if (group == "Quality report" || group == "Evidence report" || group == "Quality verdict") {
        add(label("Technical verification", "Kiểm chứng kỹ thuật"), object.value("technical"),
            firstText(object.value("technical").toObject(), {"technicalVerdict"}));
        add(label("Acceptance readiness", "Mức sẵn sàng nghiệm thu"), object.value("acceptance"),
            firstText(object.value("acceptance").toObject(), {"state"}));
        for (const auto &check : object.value("checks").toArray())
            addItem(check);
    }
    for (const auto key : {"records", "repositories", "tools"}) {
        for (const auto &item : object.value(key).toArray())
            addItem(item);
    }
    auto state = firstText(object, {"state", "status", "availability"});
    if (group == "Execution" && object.value("selected").isNull())
        state = label("No eligible task", "Chưa có nhiệm vụ đủ điều kiện");
    if (group == "Execution") {
        for (const auto &task : object.value("tasks").toArray()) {
            const auto row = task.toObject();
            add(row.value("title").toString(), row, row.value("state").toString(), "Task", row.value("id").toString());
        }
    }
    add(group, data, state);
}

void Dashboard::fillTable()
{
    const auto query = filter_->text().trimmed();
    const QSignalBlocker blocked(table_);
    table_->setRowCount(0);
    int selected = -1;
    for (qsizetype index = 0; index < rows_.size(); ++index) {
        const auto &item = rows_.at(index);
        if (!query.isEmpty() && !(item.title + " " + item.state + " " + item.record)
                                  .contains(query, Qt::CaseInsensitive))
            continue;
        const int row = table_->rowCount();
        table_->insertRow(row);
        auto *name = new QTableWidgetItem(item.title);
        name->setData(Qt::UserRole, index);
        name->setToolTip(item.title);
        table_->setItem(row, 0, name);
        table_->setItem(row, 1, new QTableWidgetItem(item.state.isEmpty() ? "—" : item.state));
        if (item.key == currentKey_)
            selected = row;
    }
    if (selected < 0 && table_->rowCount() > 0)
        selected = 0;
    table_->setCurrentCell(selected, 0);
    showRow(selected);
}

void Dashboard::showRow(int index)
{
    detailClient_.cancel();
    const auto *name = index < 0 ? nullptr : table_->item(index, 0);
    if (!name) {
        detail_->setPlainText(observed_.isEmpty() ? QString{} : label("No matching records.", "Không có hồ sơ phù hợp."));
        related_->hide();
        taskOperations_->hide();
        return;
    }
    const auto &row = rows_.at(name->data(Qt::UserRole).toLongLong());
    currentKey_ = row.key;
    detail_->setPlainText(row.title + "\n" + row.revision + "\n\n" +
                          (row.data.isNull() || row.data.isUndefined()
                           ? label("No evidence available.", "Chưa có bằng chứng.") : readable(row.data)));
    related_->setText(label("Open source details", "Mở chi tiết nguồn"));
    related_->setVisible(!row.query.isEmpty());
    taskOperations_->setVisible(!connection_.fixture && row.query == "Task"
                                && row.data.toObject().value("executionSha256").isString());
}

void Dashboard::openRelated()
{
    const auto *item = table_->item(table_->currentRow(), 0);
    if (!item)
        return;
    const auto &row = rows_.at(item->data(Qt::UserRole).toLongLong());
    if (!row.query.isEmpty()) {
        detail_->setPlainText(label("Loading source details…", "Đang tải chi tiết nguồn…"));
        const auto record = connection_.fixture && row.query == "Task"
                            ? row.record + "@" + row.revision : row.record;
        detailClient_.request(connection_, row.query, record);
    }
}

void Dashboard::previewTaskOperation(const QString &query)
{
    const auto *item = table_->item(table_->currentRow(), 0);
    if (!item || connection_.fixture)
        return;
    const auto &row = rows_.at(item->data(Qt::UserRole).toLongLong());
    const auto digest = row.data.toObject().value("executionSha256").toString();
    if (row.query != "Task" || digest.isEmpty())
        return;
    detail_->setPlainText(label("Loading task preview…", "Đang tải bản xem trước…"));
    detailClient_.request(connection_, query, row.record + "@" + digest);
}

void Dashboard::showNotice(const QString &message)
{
    notice_->setText(message);
    notice_->show();
    noticeTimer_.start(10000);
}

void Dashboard::applyAppearance()
{
    QFont font = QApplication::font();
    font.setPointSize(fontSize_);
    setFont(font);
    const QString canvas = light_ ? "#f4f6f9" : "#11151c";
    const QString panel = light_ ? "#ffffff" : "#1a202b";
    const QString rail = light_ ? "#e7edf6" : "#171d27";
    const QString line = light_ ? "#cbd5e3" : "#2d394c";
    const QString text = light_ ? "#172235" : "#e7edf8";
    const QString muted = light_ ? "#40536d" : "#a7b7cf";
    const QString focus = light_ ? "#2459a3" : "#8eb6ff";
    const QString selected = light_ ? "#d7e6ff" : "#283e60";
    setStyleSheet(QString(R"(
        QWidget { color: %5; }
        QMainWindow, QWidget#canvas { background: %1; }
        QFrame#rail { background: %3; border-right: 1px solid %4; }
        QLabel#brand { font-size: 19px; font-weight: 750; padding-left: 7px; }
        QLabel#heading { font-size: 27px; font-weight: 720; }
        QLabel#source, QLabel#metricLabel { color: %6; }
        QLabel#availability, QLabel#notice, QFrame#card {
            padding: 5px; background: %2; border: 1px solid %4; border-radius: 8px;
        }
        QLabel#availability, QLabel#notice { padding: 8px 12px; }
        QLabel#notice { border-color: %7; }
        QLabel#metric { font-size: 22px; font-weight: 700; }
        QListWidget#navigation { background: transparent; border: none; font-size: 14px; }
        QListWidget#navigation::item { min-height: 35px; border-radius: 6px; padding-left: 8px; }
        QListWidget::item:hover { background: %2; }
        QListWidget::item:selected, QTableWidget::item:selected { background: %8; color: %5; }
        QLineEdit, QTableWidget, QPlainTextEdit, QComboBox, QPushButton, QMenu {
            background: %2; border: 1px solid %4; border-radius: 6px; padding: 7px;
            selection-background-color: %8; selection-color: %5;
        }
        QTableWidget { alternate-background-color: %3; padding: 0; }
        QHeaderView::section { background: %3; border: 0; border-bottom: 1px solid %4; padding: 8px; }
        QPushButton:hover, QMenu::item:selected { background: %8; }
        QLineEdit:focus, QPlainTextEdit:focus, QComboBox:focus, QPushButton:focus,
        QListWidget::item:focus, QTableWidget:focus { border: 1px solid %7; }
        QSplitter::handle { background: %4; }
        QSplitter::handle:hover { background: %7; }
    )").arg(canvas, panel, rail, line, text, muted, focus, selected));
}
