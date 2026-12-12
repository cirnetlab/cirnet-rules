
#include "dashboard_workflow.h"
#include "dashboard_columns.h"
#include "dashboard_typography.h"
#include "dashboard_process.h"
#include "dashboard_icons.h"
#include "dashboard_registry.h"
#include <QResizeEvent>

#include <QCheckBox>
#include <QAbstractButton>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QToolButton>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMessageBox>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QTableWidget>
#include <QTreeWidget>
#include <QHeaderView>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QSpinBox>
#include <QTabWidget>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>

namespace {

struct Copy {
    bool vietnamese;
    QHash<QString, QString> *translations = nullptr;
    QString operator()(const char *en, const char *vi) const {
        const auto english = QString::fromUtf8(en);
        const auto localized = QString::fromUtf8(vi);
        if (translations) translations->insert(english, localized);
        return vietnamese ? localized : english;
    }
};

void translateControls(QWidget *root, const QHash<QString, QString> &translations, bool vietnamese)
{
    QHash<QString, QString> labels;
    for (auto item = translations.cbegin(); item != translations.cend(); ++item)
        labels.insert(vietnamese ? item.key() : item.value(), vietnamese ? item.value() : item.key());
    const auto translate = [&labels](const QString &value) { return labels.value(value, value); };
    for (auto *button : root->findChildren<QAbstractButton *>()) button->setText(translate(button->text()));
    for (auto *label : root->findChildren<QLabel *>()) label->setText(translate(label->text()));
    for (auto *edit : root->findChildren<QLineEdit *>()) edit->setPlaceholderText(translate(edit->placeholderText()));
    for (auto *tabs : root->findChildren<QTabWidget *>())
        for (int i = 0; i < tabs->count(); ++i) tabs->setTabText(i, translate(tabs->tabText(i)));
    for (auto *widget : root->findChildren<QWidget *>())
        if (!widget->accessibleName().isEmpty()) widget->setAccessibleName(translate(widget->accessibleName()));
}

QString pretty(const QJsonObject &data)
{
    return QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Indented));
}

QLabel *caption(const QString &text, const char *role = "meta")
{
    auto *label = new QLabel(text);
    label->setObjectName(role);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

QFrame *card(QVBoxLayout *parent)
{
    auto *frame = new QFrame;
    frame->setObjectName("panel");
    parent->addWidget(frame);
    return frame;
}

QPushButton *button(QBoxLayout *layout, const QString &text, const char *name, bool primary = false)
{
    auto *control = new QPushButton(text);
    control->setObjectName(name);
    control->setProperty("primary", primary);
    layout->addWidget(control);
    return control;
}

QPlainTextEdit *textArea(bool readOnly, const char *name, bool code = false)
{
    auto *area = readOnly || code ? new DashboardCodeView : new QPlainTextEdit;
    area->setObjectName(name);
    area->setReadOnly(readOnly);
    area->setTabChangesFocus(true);
    return area;
}

bool localAbsolute(const QString &path)
{
    const auto value = QDir::fromNativeSeparators(path);
    return QDir::isAbsolutePath(value) && !value.startsWith("//")
        && !value.contains(QRegularExpression(QStringLiteral("[\\x00-\\x1f]")));
}

enum class Workflow { planning, verification };
using Reply = std::function<void(const QJsonObject &, const QString &)>;

void invoke(QWidget *owner, const DashboardConnection &source, const Copy &copy, Workflow workflow,
            const QString &action, const QJsonObject &input, const QString &engine, Reply reply,
            const DashboardConnection &target = {}, const QString &profile = {})
{
    const bool planning = workflow == Workflow::planning;
    const auto &selection = planning ? source : target;
    const auto root = source.installed ? QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("..")
                                       : source.repository;
    const auto script = QDir(root).absoluteFilePath(planning ? "scripts/development-plan.ps1"
                                                           : "scripts/run-verification.ps1");
    if (source.fixture || !localAbsolute(source.repository) || !localAbsolute(selection.repository) || !localAbsolute(source.shell)
        || !QFileInfo(source.shell).isExecutable() || !QFileInfo(script).isFile()
        || (source.installed && !QFileInfo(QDir(root).filePath("operational.json")).isFile())) {
        reply({}, copy("This workflow requires a trusted workspace and the corresponding local script.",
                       "Luồng này cần không gian làm việc đáng tin cậy và tập lệnh cục bộ tương ứng."));
        return;
    }
    const auto deliver = [owner = QPointer<QWidget>(owner), reply = std::move(reply)]
                         (const QJsonObject &response, const QString &error) {
        if (owner) reply(response, error);
    };
    DashboardCommand command;
    command.program = source.shell;
    if (action != "Run" && action != "Publish") {
        const bool readsProductInputs = !profile.isEmpty() && (action == "Discover" || action == "Preview");
        command.timeoutMs = readsProductInputs ? ProductInspectionTimeoutMs : 45000;
    }
    QStringList args{"-NoLogo", "-NoProfile", "-NonInteractive", "-File", script,
                     "-Action", action, "-Repository", QDir::toNativeSeparators(selection.repository)};
    if (planning && source.isolatedAuthoring)
        args << "-Isolated";
    if (!planning) {
        args << "-Revision" << selection.revision;
        if (!engine.isEmpty())
            args << "-Engine" << QDir::toNativeSeparators(engine);
        if (!source.verificationStorage.isEmpty())
            args << "-StorageRoot" << QDir::toNativeSeparators(source.verificationStorage);
        if (!profile.isEmpty())
            args << "-ProductProfile" << QDir::toNativeSeparators(profile);
    }
    command.arguments = args;
    command.directory = root;
    command.input = QJsonDocument(input).toJson(QJsonDocument::Compact);
    command.diagnosticLimit = command.outputLimit;
    command.parseJson = true;
    command.terminateOnOverflow = false;
    // A view change must not interrupt an authorized operation.
    auto *process = new DashboardProcess(std::move(command), QCoreApplication::instance());
    QObject::connect(process, &DashboardProcess::completed, process,
                     [process, copy, deliver](const DashboardCommandResult &result) {
        process->deleteLater();
        using Failure = DashboardCommandResult::Failure;
        if (result.failure == Failure::FailedToStart) {
            deliver({}, copy("Could not start the selected PowerShell.", "Không thể chạy PowerShell đã chọn."));
            return;
        }
        if (result.failure == Failure::TimedOut) {
            deliver({}, copy("The workflow inspection timed out.", "Hết thời gian kiểm tra luồng thao tác."));
            return;
        }
        if (result.failure == Failure::OutputLimit) {
            deliver({}, copy("The workflow response exceeds the display limit.", "Kết quả vượt giới hạn hiển thị."));
            return;
        }
        const auto &response = result.json;
        const auto status = response.value("status").toString();
        const QStringList statuses{"PASS", "FAIL", "BLOCKED", "NOT_RUN", "CANCELLED", "RUNNING"};
        if (result.failure != Failure::None || response.value("schemaVersion").toInt() != 1
            || !statuses.contains(status)) {
            deliver({}, copy("The workflow response was unavailable or invalid (exit %1).",
                             "Kết quả của luồng không khả dụng hoặc không hợp lệ (mã thoát %1).").arg(result.exitCode));
        } else {
            deliver(response, {});
        }
    });
}

QString responseMessage(const QJsonObject &response, const QString &error)
{
    if (!error.isEmpty())
        return error;
    const auto status = response.value("status").toString();
    const auto reason = response.value("reason").toString(response.value("result").toObject().value("reason").toString());
    return reason.isEmpty() ? status : status + "  ·  " + reason;
}

using Fields = QList<QPair<QString, QString>>;

class PlanScopeEditor final : public QScrollArea {
public:
    PlanScopeEditor(const Copy &copy, QSettings &preferences, QWidget *parent) : QScrollArea(parent)
    {
        setWidgetResizable(true);
        setFrameShape(QFrame::NoFrame);
        viewport()->setObjectName("dashboardViewport");
        viewport()->setAttribute(Qt::WA_StyledBackground);
        auto *content = new QWidget;
        content->setObjectName("dashboardContent");
        content->setAttribute(Qt::WA_StyledBackground);
        auto *layout = new QVBoxLayout(content);
        auto *form = new QFormLayout;
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        scope_ = new QComboBox;
        scope_->setObjectName("planScope");
        scope_->addItem(copy("Organization", "Tổ chức"), "organization");
        scope_->addItem(copy("Repository", "Kho mã"), "repository");
        form->addRow(copy("Scope", "Phạm vi"), scope_);
        connect(scope_, &QComboBox::currentIndexChanged, this, [this] { notify(); });
        const Fields fields{{"repository", copy("Repository name", "Tên kho mã")},
            {"revision", copy("Exact revision", "Revision đầy đủ")}, {"priority", copy("Priority", "Ưu tiên")},
            {"checkpointKey", copy("Checkpoint key", "Khóa checkpoint")},
            {"specificationPath", copy("Specification path", "Đường dẫn đặc tả")}};
        for (const auto &[key, title] : fields) {
            auto *field = new QLineEdit;
            field->setObjectName("planField-" + key);
            form->addRow(title, field);
            lines_.insert(key, field);
            connect(field, &QLineEdit::textChanged, this, [this] { notify(); });
        }
        const Fields lists{{"paths", copy("Implementation paths", "Đường dẫn triển khai")},
            {"dependencies", copy("Dependency IDs", "ID phụ thuộc")}, {"references", copy("Reference files", "Tệp tham chiếu")},
            {"specification", copy("Specification", "Đặc tả")}};
        for (const auto &[key, title] : lists) {
            auto *field = textArea(false, "", key == "specification");
            field->setObjectName("planField-" + key);
            field->setMaximumHeight(86);
            if (key != "specification")
                field->setPlaceholderText(copy("One per line", "Mỗi mục một dòng"));
            areas_.insert(key, field);
            form->addRow(title, field);
            connect(field, &QPlainTextEdit::textChanged, this, [this] { notify(); });
        }
        layout->addLayout(form);
        const auto makeTable = [this, &copy, &preferences, layout](const QString &name, const QString &title, const QStringList &headers) {
            layout->addWidget(caption(title, "panelTitle"));
            auto *table = new QTableWidget(0, headers.size());
            table->setObjectName(name);
            table->setAccessibleName(title);
            table->setMinimumHeight(130);
            layout->addWidget(table);
            table->setHorizontalHeaderLabels(headers);
            auto *header = table->horizontalHeader();
            header->setSectionsClickable(true);
            for (int column = 0; column < headers.size(); ++column)
                table->horizontalHeaderItem(column)->setToolTip(headers.at(column));
            auto *columns = new DashboardColumns(table, preferences, "workspace/columns/" + name, {45, 300, 175});
            header->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(header, &QHeaderView::customContextMenuRequested, table, [&copy, header, table, columns](const QPoint &point) {
                QMenu menu(table);
                auto *fit = menu.addAction(copy("Fit columns to contents", "Vừa độ rộng theo nội dung"));
                if (menu.exec(header->mapToGlobal(point)) == fit) columns->fitContents();
            });
            auto *actions = new QHBoxLayout;
            auto *add = button(actions, copy("Add row", "Thêm dòng"), "");
            auto *remove = button(actions, copy("Remove selected row", "Xóa dòng đã chọn"), "");
            rowActions_.append({add, remove});
            actions->addStretch();
            layout->addLayout(actions);
            connect(add, &QPushButton::clicked, table, [table] {
                const auto row = table->rowCount();
                table->insertRow(row);
                auto *item = new QTableWidgetItem;
                table->setItem(row, 0, item);
                table->editItem(item);
            });
            connect(remove, &QPushButton::clicked, table, [this, table] {
                if (const int row = table->currentRow(); row >= 0) {
                    table->removeRow(row);
                    notify();
                }
            });
            connect(table, &QTableWidget::itemChanged, this, [this] { notify(); });
            return table;
        };
        requirements_ = makeTable("planRequirements", copy("Requirements", "Yêu cầu"),
                                  {"ID", copy("Requirement", "Nội dung yêu cầu")});
        criteria_ = makeTable("planCriteria", copy("Acceptance criteria", "Tiêu chí nghiệm thu"),
                             {"ID", copy("Criterion", "Nội dung tiêu chí"), copy("Requirement IDs (comma separated)", "ID yêu cầu (phân cách bằng dấu phẩy)")});
        setWidget(content);
    }

    void load(const QJsonObject &record)
    {
        scope_->setCurrentIndex(qMax(0, scope_->findData(record.value("scope").toString())));
        for (auto i = lines_.cbegin(); i != lines_.cend(); ++i) i.value()->setText(record.value(i.key()).toString());
        for (auto i = areas_.cbegin(); i != areas_.cend(); ++i) {
            const auto value = record.value(i.key());
            QStringList items;
            for (const auto &entry : value.toArray()) items << entry.toString();
            i.value()->setPlainText(value.isArray() ? items.join('\n') : value.toString());
        }
        loadRows(requirements_, record.value("requirements").toArray());
        loadRows(criteria_, record.value("acceptanceCriteria").toArray());
    }

    void setEditable(bool editing)
    {
        scope_->setEnabled(editing);
        for (auto *line : std::as_const(lines_)) line->setReadOnly(!editing);
        for (auto *area : std::as_const(areas_)) area->setReadOnly(!editing);
        for (auto *table : {requirements_, criteria_})
            table->setEditTriggers(editing ? QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed
                                          : QAbstractItemView::NoEditTriggers);
        for (auto *action : std::as_const(rowActions_)) action->setEnabled(editing);
    }

    QJsonObject value() const
    {
        QJsonObject result{{"scope", scope_->currentData().toString()}};
        for (auto i = lines_.cbegin(); i != lines_.cend(); ++i)
            if (!i.value()->text().trimmed().isEmpty()) result.insert(i.key(), i.value()->text().trimmed());
        for (auto i = areas_.cbegin(); i != areas_.cend(); ++i) {
            const auto value = i.value()->toPlainText();
            if (i.key() == "specification") result.insert(i.key(), value);
            else result.insert(i.key(), items(value, '\n'));
        }
        result.insert("requirements", rows(requirements_));
        result.insert("acceptanceCriteria", rows(criteria_));
        return result;
    }

    std::function<void()> changed;

private:
    void notify() { if (changed) changed(); }

    static QJsonArray items(const QString &value, QChar separator)
    {
        QJsonArray result;
        for (const auto &entry : value.split(separator))
            if (!entry.trimmed().isEmpty()) result.append(entry.trimmed());
        return result;
    }

    static void loadRows(QTableWidget *table, const QJsonArray &entries)
    {
        table->clearContents();
        table->setRowCount(entries.size());
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto entry = entries.at(row).toObject();
            table->setItem(row, 0, new QTableWidgetItem(entry.value("id").toString()));
            table->setItem(row, 1, new QTableWidgetItem(entry.value("text").toString()));
            if (table->columnCount() == 3) {
                QStringList links;
                for (const auto &id : entry.value("requirementIds").toArray()) links << id.toString();
                table->setItem(row, 2, new QTableWidgetItem(links.join(", ")));
            }
        }
    }

    static QJsonArray rows(const QTableWidget *table)
    {
        QJsonArray result;
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto cell = [table, row](int column) {
                const auto *item = table->item(row, column);
                return item ? item->text() : QString{};
            };
            const auto id = cell(0).trimmed();
            const auto description = cell(1);
            const auto links = table->columnCount() == 3 ? items(cell(2), ',') : QJsonArray{};
            if (id.isEmpty() && description.trimmed().isEmpty() && links.isEmpty()) continue;
            QJsonObject entry{{"id", id}, {"text", description}};
            if (table->columnCount() == 3) entry.insert("requirementIds", links);
            result.append(entry);
        }
        return result;
    }

    QComboBox *scope_;
    QHash<QString, QLineEdit *> lines_;
    QHash<QString, QPlainTextEdit *> areas_;
    QTableWidget *requirements_;
    QTableWidget *criteria_;
    QList<QPushButton *> rowActions_;
};

class PlanningWorkspace final : public QWidget {
public:
    PlanningWorkspace(const DashboardConnection &source, Copy copy, QSettings &preferences, QWidget *parent)
        : QWidget(parent), source_(source), copy_(copy)
    {
        copy_.translations = &translations_;
        setObjectName("planningWorkspace");
        auto *root = new QVBoxLayout(this);
        root->addWidget(caption(copy_("Working planning records", "Hồ sơ kế hoạch đang làm việc"), "panelTitle"));
        root->addWidget(caption(copy_("Edits are saved to the selected Git worktree. The imported Context stays read-only.",
                                      "Thay đổi được lưu vào worktree Git đã chọn. Bản nhập Context được giữ ở chế độ chỉ đọc.")));
        auto *toolbar = new QHBoxLayout;
        lifecycleView_ = new QComboBox;
        lifecycleView_->setObjectName("planLifecycleView");
        lifecycleView_->setAccessibleName(copy_("Planning record view", "Danh sách hồ sơ kế hoạch"));
        lifecycleView_->addItem(copy_("Working records", "Đang làm việc"), false);
        lifecycleView_->addItem(copy_("Archived and deleted", "Đã lưu trữ và đã xóa"), true);
        toolbar->addWidget(lifecycleView_);
        catalog_ = new QComboBox;
        catalog_->setObjectName("planCatalog");
        catalog_->setAccessibleName(copy_("Planning records", "Hồ sơ kế hoạch"));
        catalog_->setPlaceholderText(copy_("Select a planning record", "Chọn hồ sơ kế hoạch"));
        toolbar->addWidget(catalog_, 1);
        open_ = button(toolbar, copy_("Open", "Mở"), "planOpen");
        add_ = button(toolbar, copy_("New", "Thêm"), "planNew");
        reload_ = button(toolbar, copy_("Refresh catalog", "Làm mới danh mục"), "planReload");
        root->addLayout(toolbar);
        status_ = caption({});
        status_->setObjectName("planStatus");
        root->addWidget(status_);

        auto *tabs = new QTabWidget;
        auto *general = new QWidget;
        auto *form = new QFormLayout(general);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        id_ = new QLineEdit;
        id_->setObjectName("planId");
        title_ = new QLineEdit;
        title_->setObjectName("planTitle");
        kind_ = new QComboBox;
        kind_->setObjectName("planKind");
        for (const auto &[value, label] : Fields{{"roadmap", copy_("Roadmap", "Lộ trình")},
                 {"milestone", copy_("Milestone", "Mốc")}, {"plan", copy_("Development plan", "Kế hoạch phát triển")}})
            kind_->addItem(label, value);
        parent_ = new QLineEdit;
        parent_->setObjectName("planParent");
        parent_->setPlaceholderText(copy_("Optional parent record ID", "ID hồ sơ cấp trên (tùy chọn)"));
        order_ = new QLineEdit;
        order_->setObjectName("planOrder");
        order_->setPlaceholderText(copy_("Optional sequence number", "Số thứ tự (tùy chọn)"));
        state_ = new QComboBox;
        state_->setObjectName("planState");
        state_->addItem(copy_("Draft", "Bản nháp"), "draft");
        state_->addItem(copy_("Approved scope", "Phạm vi đã duyệt"), "approved");
        description_ = textArea(false, "planDescription");
        form->addRow(copy_("Record ID", "ID hồ sơ"), id_);
        form->addRow(copy_("Title", "Tiêu đề"), title_);
        form->addRow(copy_("Type", "Loại"), kind_);
        form->addRow(copy_("Parent", "Cấp trên"), parent_);
        form->addRow(copy_("Order", "Thứ tự"), order_);
        form->addRow(copy_("Planning status", "Trạng thái kế hoạch"), state_);
        form->addRow(copy_("Description", "Mô tả"), description_);
        tabs->addTab(general, copy_("Details", "Chi tiết"));

        scopeEditor_ = new PlanScopeEditor(copy_, preferences, tabs);
        tabs->addTab(scopeEditor_, copy_("Scope and criteria", "Phạm vi và tiêu chí"));
        history_ = textArea(true, "planHistory");
        tabs->addTab(history_, copy_("History and evidence", "Lịch sử và bằng chứng"));
        auto *sync = new QWidget;
        auto *syncLayout = new QVBoxLayout(sync);
        syncState_ = caption(copy_("Refresh to read the latest local Git state.", "Làm mới để đọc trạng thái Git cục bộ."));
        syncState_->setObjectName("planningSyncStatus");
        syncLayout->addWidget(syncState_);
        pending_ = new QListWidget;
        pending_->setObjectName("planningPendingRecords");
        pending_->setAccessibleName(copy_("Records to include in the publication commit", "Hồ sơ sẽ đưa vào commit công bố"));
        pending_->setMaximumHeight(140);
        syncLayout->addWidget(pending_);
        pending_->hide();
        syncEmpty_ = caption(copy_("No local planning changes to select.", "Không có thay đổi kế hoạch cục bộ để chọn."));
        syncEmpty_->setObjectName("planningSyncEmpty");
        syncEmpty_->hide();
        syncLayout->addWidget(syncEmpty_);
        auto *syncActions = new QHBoxLayout;
        syncRefresh_ = button(syncActions, copy_("Refresh local Git state", "Làm mới trạng thái Git cục bộ"), "planningSyncRefresh");
        syncCommit_ = button(syncActions, copy_("Preview master commit", "Xem trước commit vào master"), "planningPreviewCommit");
        syncPush_ = button(syncActions, copy_("Preview push to master", "Xem trước push lên master"), "planningPreviewPush");
        syncActions->addStretch();
        syncLayout->addLayout(syncActions);
        auto *details = new QToolButton;
        details->setObjectName("planningGitDetails");
        details->setCheckable(true);
        details->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        setDashboardDisclosureIcon(details, false);
        details->setText(copy_("Git details", "Chi tiết Git"));
        syncLayout->addWidget(details, 0, Qt::AlignLeft);
        syncDetails_ = textArea(true, "planningPublicationPreview");
        syncLayout->addWidget(syncDetails_, 1);
        syncDetails_->hide();
        connect(details, &QToolButton::toggled, this, [this, details](bool expanded) {
            setDashboardDisclosureIcon(details, expanded);
            syncDetails_->setVisible(expanded);
        });
        connect(syncCommit_, &QPushButton::clicked, details, [details] { details->setChecked(true); });
        connect(syncPush_, &QPushButton::clicked, details, [details] { details->setChecked(true); });
        auto *applyRow = new QHBoxLayout;
        applyRow->addStretch();
        syncApply_ = button(applyRow, copy_("Apply reviewed preview", "Áp dụng bản xem trước đã duyệt"), "planningApplyPublication", true);
        syncLayout->addLayout(applyRow);
        syncLayout->addStretch(1);
        const int syncIndex = tabs->addTab(sync, copy_("Git synchronization", "Đồng bộ Git"));
        connect(tabs, &QTabWidget::currentChanged, this, [this, syncIndex](int index) {
            if (index == syncIndex && !busy_)
                synchronize("SyncStatus");
        });
        connect(syncRefresh_, &QPushButton::clicked, this, [this] { synchronize("SyncStatus"); });
        connect(pending_, &QListWidget::itemChanged, this, [this] {
            syncPreview_ = {};
            syncControls();
        });
        connect(syncCommit_, &QPushButton::clicked, this, [this] {
            auto ids = selectedRecords();
            if (!ids.isEmpty())
                synchronize("PreviewPublication", {{"operation", "commit"}, {"recordIds", ids}});
        });
        connect(syncPush_, &QPushButton::clicked, this, [this] {
            synchronize("PreviewPublication", {{"operation", "push"}});
        });
        connect(syncApply_, &QPushButton::clicked, this, [this] {
            const auto operation = syncPreview_.value("operation").toString();
            const auto question = operation == "push"
                ? copy_("Push the exact reviewed commits to origin/master?", "Push đúng các commit đã duyệt lên origin/master?")
                : copy_("Commit only the reviewed planning records on master?", "Commit đúng hồ sơ kế hoạch đã duyệt vào master?");
            if (QMessageBox::question(this, copy_("Confirm Git operation", "Xác nhận thao tác Git"), question,
                                      QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes) {
                QJsonObject request{{"operation", operation}, {"fingerprint", syncPreview_.value("fingerprint")}, {"confirmOwner", true}};
                if (operation == "commit")
                    request.insert("recordIds", syncPreview_.value("recordIds"));
                synchronize("Publish", request);
            }
        });
        roadmapTree_ = new QTreeWidget;
        roadmapTree_->setObjectName("roadmapTree");
        roadmapTree_->setHeaderLabel(copy_("Roadmap", "Cây lộ trình"));
        roadmapTree_->setMinimumWidth(170);
        auto *workspace = new QSplitter(Qt::Horizontal);
        workspace->setChildrenCollapsible(false);
        workspace->addWidget(roadmapTree_);
        workspace->addWidget(tabs);
        workspace->setSizes({220, 780});
        workspace->setStretchFactor(1, 1);
        root->addWidget(workspace, 1);
        tabs_ = tabs;
        connect(roadmapTree_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
            if (item) catalog_->setCurrentIndex(catalog_->findData(item->data(0, Qt::UserRole)));
        });
        roadmapTree_->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(roadmapTree_, &QWidget::customContextMenuRequested, this, &PlanningWorkspace::showRoadmapMenu);
        connect(lifecycleView_, &QComboBox::currentIndexChanged, this, [this] { rebuildRoadmap(); controls(); });
        connect(roadmapTree_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
            if (item && !busy_) focusRecord(item->data(0, Qt::UserRole).toString());
        });
        connect(catalog_, &QComboBox::currentIndexChanged, this, [this] {
            const auto id = catalog_->currentData().toString();
            if (auto *node = treeNodes_.value(id); node && node != roadmapTree_->currentItem())
                roadmapTree_->setCurrentItem(node);
        });

        auto *footer = new QHBoxLayout;
        footer->addStretch();
        edit_ = button(footer, copy_("Edit Plan", "Chỉnh sửa kế hoạch"), "planEdit");
        review_ = button(footer, copy_("Review latest revision", "Rà soát bản mới nhất"), "planReviewConflict");
        save_ = button(footer, copy_("Save Changes", "Lưu thay đổi"), "planSave", true);
        approve_ = button(footer, copy_("Approve Changes", "Duyệt thay đổi"), "planApprove");
        root->addLayout(footer);
        connect(tabs, &QTabWidget::currentChanged, this, [this, syncIndex](int index) {
            showEditorActions_ = index != syncIndex;
            controls();
        });
        connect(edit_, &QPushButton::clicked, this, [this] {
            editing_ = true;
            tabs_->setCurrentIndex(0);
            controls();
            title_->setFocus();
        });
        connect(review_, &QPushButton::clicked, this, [this] { reviewLatest(); });
        connect(approve_, &QPushButton::clicked, this, [this] { saveRecord(true); });
        connect(reload_, &QPushButton::clicked, this, [this] { call("List", {}); });
        connect(add_, &QPushButton::clicked, this, [this] { newRecord(); });
        connect(open_, &QPushButton::clicked, this, [this] {
            const auto selected = catalog_->currentData().toString();
            if (!selected.isEmpty() && confirmDiscard())
                call("Read", {{"id", selected}});
        });
        connect(save_, &QPushButton::clicked, this, [this] { saveRecord(false); });
        const auto edited = [this] {
            if (!updating_) {
                dirty_ = true;
                controls();
            }
        };
        for (auto *field : {id_, title_, parent_, order_})
            connect(field, &QLineEdit::textEdited, this, edited);
        for (auto *field : {kind_, state_})
            connect(field, &QComboBox::currentIndexChanged, this, edited);
        connect(description_, &QPlainTextEdit::textChanged, this, edited);
        scopeEditor_->changed = edited;
        showRecord({});
        call("List", {});
    }

    void retranslate(bool vietnamese) {
        if (copy_.vietnamese == vietnamese) return;
        copy_.vietnamese = vietnamese;
        translateControls(this, translations_, vietnamese);
        lifecycleView_->setItemText(0, copy_("Working records", "Đang làm việc"));
        lifecycleView_->setItemText(1, copy_("Archived and deleted", "Đã lưu trữ và đã xóa"));
        rebuildRoadmap();
    }

    void focusRecord(const QString &id, bool edit = false) {
        if (busy_) {
            requestedRecord_ = id;
            return;
        }
        if (const auto index = catalog_->findData(id); index >= 0 && confirmDiscard()) {
            catalog_->setCurrentIndex(index);
            tabs_->setCurrentIndex(0);
            call("Read", {{"id", id}}, edit);
        }
    }

private:
    void openRequestedRecord() {
        const auto id = std::exchange(requestedRecord_, QString{});
        if (!id.isEmpty())
            focusRecord(id);
    }

    bool confirmDiscard() {
        return !dirty_ || QMessageBox::question(this, copy_("Discard unsaved edits?", "Bỏ thay đổi chưa lưu?"),
                    copy_("The saved planning record will be kept.", "Hồ sơ kế hoạch đã lưu sẽ được giữ lại."),
                    QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Discard;
    }

    QString lifecycleName(const QString &state) const {
        if (state == "archived") return copy_("Archived", "Đã lưu trữ");
        if (state == "deleted") return copy_("Deleted", "Đã xóa");
        return copy_("Active", "Đang làm việc");
    }

    void newRecord(const QString &parentId = {}, const QString &childKind = {}) {
        if (busy_ || !confirmDiscard()) return;
        basis_ = catalogBasis_;
        showRecord({});
        if (!parentId.isEmpty()) {
            kind_->setCurrentIndex(kind_->findData(childKind));
            parent_->setText(parentId);
            dirty_ = true;
        }
        tabs_->setCurrentIndex(0);
        controls();
        id_->setFocus();
    }

    void showRoadmapMenu(const QPoint &position) {
        const auto *item = roadmapTree_->itemAt(position);
        if (busy_ || !item) return;
        const auto id = item->data(0, Qt::UserRole).toString();
        const auto record = planningRecords_.value(id);
        const auto kind = record.value("kind").toString();
        const auto active = record.value("lifecycle").toString("active") == "active";
        QMenu menu(roadmapTree_);
        menu.setObjectName("roadmapContextMenu");
        const auto addAction = [&menu](const QString &label, const char *name) {
            auto *action = menu.addAction(label);
            action->setObjectName(name);
            return action;
        };
        connect(addAction(copy_("Open", "Mở"), "roadmapOpen"), &QAction::triggered, &menu,
                [this, id] { focusRecord(id); });
        if (active) {
            connect(addAction(copy_("Edit", "Chỉnh sửa"), "roadmapEdit"), &QAction::triggered, &menu,
                    [this, id] { focusRecord(id, true); });
            if (kind != "plan") {
                connect(addAction(copy_("Add child", "Thêm hồ sơ con"), "roadmapAddChild"), &QAction::triggered, &menu,
                        [this, id, kind] { newRecord(id, kind == "roadmap" ? "milestone" : "plan"); });
            }
            menu.addSeparator();
            connect(addAction(copy_("Archive", "Lưu trữ"), "roadmapArchive"), &QAction::triggered, &menu,
                    [this, id] { previewLifecycle(id, "Archive"); });
            connect(addAction(copy_("Delete", "Xóa mềm"), "roadmapDelete"), &QAction::triggered, &menu,
                    [this, id] { previewLifecycle(id, "Delete"); });
        } else {
            connect(addAction(copy_("Restore", "Khôi phục"), "roadmapRestore"), &QAction::triggered, &menu,
                    [this, id] { previewLifecycle(id, "Restore"); });
        }
        menu.exec(roadmapTree_->viewport()->mapToGlobal(position));
    }

    void previewLifecycle(const QString &id, const QString &operation) {
        busy_ = true;
        controls();
        status_->setText(copy_("Checking affected records…", "Đang kiểm tra hồ sơ bị ảnh hưởng…"));
        invoke(this, source_, copy_, Workflow::planning, "PreviewLifecycle", {{"id", id}, {"operation", operation}}, {},
               [this, id, operation](const auto &reply, const auto &error) {
            busy_ = false;
            controls();
            if (reply.value("status") != "PASS") {
                status_->setText(responseMessage(reply, error));
                return;
            }
            const auto result = reply.value("result").toObject();
            const auto blocked = !result.value("canApply").toBool();
            const auto title = operation == "Archive" ? copy_("Archive planning record", "Lưu trữ hồ sơ kế hoạch")
                : operation == "Delete" ? copy_("Soft-delete planning record", "Xóa mềm hồ sơ kế hoạch")
                                        : copy_("Restore planning record", "Khôi phục hồ sơ kế hoạch");
            const auto basis = result.value("basis").toString();
            if (basis.isEmpty() || result.value("id") != id) {
                status_->setText(copy_("The lifecycle preview could not be verified.", "Không xác minh được bản xem trước."));
                return;
            }
            const auto scope = copy_("%1 (%2), revision %3  ·  %4 → %5", "%1 (%2), phiên bản %3  ·  %4 → %5")
                .arg(result.value("title").toString(), id, QString::number(result.value("revisionNumber").toInt()),
                     lifecycleName(result.value("lifecycle").toString()), lifecycleName(result.value("targetLifecycle").toString()));
            QStringList blockers;
            for (const auto &item : result.value("blockers").toArray()) {
                const auto record = item.toObject();
                const auto relationship = record.value("relationship").toString();
                const auto label = relationship == "child" ? copy_("Active child", "Hồ sơ con đang hoạt động")
                    : relationship == "dependent" ? copy_("Active dependent", "Hồ sơ phụ thuộc đang hoạt động")
                    : relationship == "parent" ? copy_("Inactive parent", "Hồ sơ cha chưa khôi phục")
                                               : copy_("Inactive dependency", "Hồ sơ được tham chiếu chưa khôi phục");
                blockers.append(QStringLiteral("%1 · %2 (%3)").arg(label, record.value("title").toString(),
                                                                   record.value("id").toString()));
            }
            const auto outcome = blockers.isEmpty()
                ? copy_("This action is unavailable for the current state.", "Thao tác không khả dụng ở trạng thái hiện tại.")
                : copy_("%1 related record(s) block this action.", "Có %1 hồ sơ liên quan đang chặn thao tác.").arg(blockers.size());
            QMessageBox dialog(blocked ? QMessageBox::Warning : QMessageBox::Question, title, scope,
                               blocked ? QMessageBox::Ok : QMessageBox::Yes | QMessageBox::Cancel, this);
            dialog.setObjectName("roadmapLifecycleConfirmation");
            dialog.setTextFormat(Qt::PlainText);
            dialog.setDefaultButton(blocked ? QMessageBox::Ok : QMessageBox::Cancel);
            dialog.setInformativeText(blocked ? outcome + (blockers.isEmpty() ? QString{} : "\n" + blockers.first())
                : copy_("Only this record changes. Earlier revisions and evidence remain available.",
                        "Chỉ hồ sơ này thay đổi. Lịch sử phiên bản và bằng chứng vẫn có thể xem."));
            if (!blockers.isEmpty()) dialog.setDetailedText(blockers.join('\n'));
            status_->setText(blocked ? outcome : scope);
            if (dialog.exec() == QMessageBox::Yes && confirmDiscard())
                call(operation, {{"id", id}, {"basis", basis}, {"confirmOwner", true}});
        });
    }

    void rebuildRoadmap() {
        const QSignalBlocker lock(roadmapTree_);
        const QSignalBlocker selection(catalog_);
        const auto previous = catalog_->currentData().toString();
        catalog_->clear();
        roadmapTree_->clear();
        treeNodes_.clear();
        auto records = planningRecords_.values();
        std::sort(records.begin(), records.end(), [](const auto &a, const auto &b) {
            const int left = a.value("order").toInt();
            const int right = b.value("order").toInt();
            return left != right ? left < right : a.value("id").toString() < b.value("id").toString();
        });
        const bool inactiveView = lifecycleView_->currentData().toBool();
        for (const auto &record : records) {
            const auto lifecycle = record.value("lifecycle").toString("active");
            if (inactiveView == (lifecycle == "active")) continue;
            const auto id = record.value("id").toString();
            const auto title = record.value("title").toString(id) + (inactiveView ? "  ·  " + lifecycleName(lifecycle) : QString{});
            auto *node = new QTreeWidgetItem(QStringList{title});
            node->setData(0, Qt::UserRole, id);
            node->setToolTip(0, id + " · " + record.value("kind").toString() + " · " + lifecycleName(lifecycle));
            treeNodes_.insert(id, node);
            catalog_->addItem(id + "  ·  " + title, id);
        }
        for (const auto &record : records) {
            const auto id = record.value("id").toString();
            auto *node = treeNodes_.value(id);
            auto *parent = treeNodes_.value(record.value("parentId").toString());
            if (!node) continue;
            if (parent && node != parent) parent->addChild(node);
            else roadmapTree_->addTopLevelItem(node);
        }
        if (catalog_->count()) catalog_->setCurrentIndex(qMax(0, catalog_->findData(previous)));
        roadmapTree_->expandToDepth(1);
        roadmapTree_->setCurrentItem(treeNodes_.value(catalog_->currentData().toString()));
    }

    void showRecord(QJsonObject record, const QString &lifecycle = "active") {
        loaded_ = record;
        loadedActive_ = lifecycle == "active";
        editing_ = loadedActive_ && (record.value("kind") != "plan" || record.value("status") != "approved");
        needsReview_ = false;
        loadFields(std::move(record));
        originalForm_ = draftRecord();
        history_->clear();
        dirty_ = false;
    }

    void loadFields(QJsonObject record) {
        updating_ = true;
        id_->setText(record.take("id").toString());
        id_->setReadOnly(!id_->text().isEmpty());
        title_->setText(record.take("title").toString());
        kind_->setCurrentIndex(qMax(0, kind_->findData(record.take("kind").toString())));
        kind_->setEnabled(id_->text().isEmpty());
        parent_->setText(record.take("parentId").toString());
        const auto order = record.take("order");
        order_->setText(order.isDouble() ? QString::number(order.toInt()) : QString{});
        state_->setCurrentIndex(qMax(0, state_->findData(record.take("status").toString())));
        description_->setPlainText(record.take("description").toString());
        scopeEditor_->load(record);
        updating_ = false;
    }

    QJsonObject draftRecord() const {
        auto record = scopeEditor_->value();
        record.insert("id", id_->text().trimmed());
        record.insert("title", title_->text().trimmed());
        record.insert("kind", kind_->currentData().toString());
        record.insert("status", state_->currentData().toString());
        record.insert("description", description_->toPlainText());
        record.insert("parentId", parent_->text().trimmed().isEmpty() ? QJsonValue(QJsonValue::Null)
                                                                     : QJsonValue(parent_->text().trimmed()));
        bool integer = false;
        const auto order = order_->text().trimmed().toInt(&integer);
        if (integer) record.insert("order", order);
        else if (!order_->text().trimmed().isEmpty()) record.insert("order", order_->text().trimmed());
        else record.remove("order");
        return record;
    }

    void saveRecord(bool approve) {
        if (!editing_ || needsReview_ || basis_.isEmpty()
            || (approve && (dirty_ || loaded_.value("status") != "draft"))) return;
        auto record = draftRecord();
        if (record.value("order").isString()) {
            status_->setText(copy_("Order must be an integer.", "Thứ tự phải là số nguyên."));
            return;
        }
        const bool plan = record.value("kind") == "plan";
        if (plan) record.insert("status", approve ? "approved" : "draft");
        const auto title = approve ? copy_("Approve this revision?", "Duyệt phiên bản này?")
                                   : copy_("Confirm owner edit", "Xác nhận sửa với quyền chủ dự án");
        const auto message = plan && !approve
            ? copy_("Save this revision as a draft in the selected worktree? Approval is a separate action.",
                    "Lưu phiên bản này dưới dạng bản nháp trong worktree đã chọn? Bạn có thể duyệt sau.")
            : copy_("Save this exact change to the selected worktree?", "Lưu đúng thay đổi này vào worktree đã chọn?");
        if (QMessageBox::question(this, title, message, QMessageBox::Save | QMessageBox::Cancel,
                                  QMessageBox::Cancel) != QMessageBox::Save) return;
        call("Save", {{"basis", basis_}, {"confirmOwner", true}, {"record", record}});
    }

    void reviewLatest() {
        if (!needsReview_ || busy_) return;
        const auto draft = draftRecord();
        if (draft.value("order").isString()) {
            status_->setText(copy_("Order must be an integer.", "Thứ tự phải là số nguyên."));
            return;
        }
        busy_ = true;
        controls();
        const auto id = loaded_.value("id").toString();
        const bool creating = id.isEmpty();
        invoke(this, source_, copy_, Workflow::planning, creating ? "List" : "Read",
               creating ? QJsonObject{{"includeInactive", true}} : QJsonObject{{"id", id}}, {},
               [this, draft, creating](const auto &reply, const auto &error) {
            busy_ = false;
            controls();
            if (reply.value("status") != "PASS") {
                status_->setText(responseMessage(reply, error));
                return;
            }
            const auto result = reply.value("result").toObject();
            if (creating) {
                for (const auto &item : result.value("records").toArray()) {
                    if (item.toObject().value("id") != draft.value("id")) continue;
                    status_->setText(copy_("That ID now exists. Choose another ID and review again. Your draft is still open.",
                                          "ID này đã tồn tại. Chọn ID khác rồi rà soát lại. Bản nháp vẫn được giữ."));
                    return;
                }
            } else {
                const auto latest = result.value("record").toObject();
                if (latest.isEmpty()) return;
                if (result.value("lifecycle").toString("active") != "active") {
                    status_->setText(copy_("Restore the inactive record before saving. Your draft is preserved.",
                                          "Hãy khôi phục hồ sơ trước khi lưu. Bản nháp vẫn được giữ."));
                    return;
                }
                auto merged = latest;
                auto keys = draft.keys();
                keys.append(originalForm_.keys());
                keys.removeDuplicates();
                QJsonObject conflictingLatest, conflictingDraft;
                for (const auto &key : std::as_const(keys)) {
                    const auto local = draft.value(key);
                    if (local == originalForm_.value(key)) continue;
                    const auto current = latest.value(key);
                    if (current != loaded_.value(key) && current != local) {
                        conflictingLatest.insert(key, current.isUndefined() ? QJsonValue(QJsonValue::Null) : current);
                        conflictingDraft.insert(key, local.isUndefined() ? QJsonValue(QJsonValue::Null) : local);
                    }
                    if (local.isUndefined()) merged.remove(key);
                    else merged.insert(key, local);
                }
                if (!conflictingLatest.isEmpty()) {
                    QMessageBox review(QMessageBox::Warning, copy_("Concurrent plan edits", "Kế hoạch đã được chỉnh sửa đồng thời"),
                        copy_("Both revisions changed the fields shown in Details. Keep your changes in the draft or cancel to retain the original draft.",
                              "Cả hai phiên bản đã đổi các trường ở phần Chi tiết. Giữ thay đổi của bạn trong bản nháp hoặc hủy để giữ nguyên bản nháp."), {}, this);
                    review.setTextFormat(Qt::PlainText);
                    review.setDetailedText(pretty({{"latest", conflictingLatest}, {"draft", conflictingDraft}}));
                    auto *keep = review.addButton(copy_("Keep my edits", "Giữ phần tôi sửa"), QMessageBox::AcceptRole);
                    review.addButton(QMessageBox::Cancel);
                    review.setDefaultButton(QMessageBox::Cancel);
                    review.exec();
                    if (review.clickedButton() != keep) return;
                }
                loaded_ = latest;
                loadFields(latest);
                originalForm_ = draftRecord();
                loadFields(merged);
            }
            basis_ = catalogBasis_ = result.value("basis").toString();
            needsReview_ = basis_.isEmpty();
            dirty_ = true;
            status_->setText(copy_("Draft retained against the latest revision. Review before saving.",
                                  "Đã giữ bản nháp trên phiên bản mới nhất. Rà soát trước khi lưu."));
            controls();
        });
    }

    QJsonArray selectedRecords() const {
        QJsonArray selections;
        for (int index = 0; index < pending_->count(); ++index) {
            const auto *item = pending_->item(index);
            if (item->checkState() == Qt::Checked)
                selections.append(item->text());
        }
        return selections;
    }

    void syncControls() {
        syncRefresh_->setEnabled(!busy_);
        pending_->setEnabled(!busy_);
        syncCommit_->setEnabled(!busy_ && syncCanCommit_ && !selectedRecords().isEmpty());
        syncPush_->setEnabled(!busy_ && syncCanPush_);
        syncApply_->setEnabled(!busy_ && !syncPreview_.value("fingerprint").toString().isEmpty());
    }

    void synchronize(const QString &action, const QJsonObject &request = {}) {
        busy_ = true;
        syncPreview_ = {};
        controls();
        syncState_->setText(copy_("Reading Git synchronization state…", "Đang đọc trạng thái đồng bộ Git…"));
        invoke(this, source_, copy_, Workflow::planning, action, request, {},
               [this, action](const QJsonObject &response, const QString &error) {
            busy_ = false;
            const auto result = response.value("result").toObject();
            const auto observed = response.value("status") == "PASS";
            if (action == "SyncStatus" || action == "Publish") {
                const QSignalBlocker blocker(pending_);
                pending_->clear();
                syncCanCommit_ = observed && result.value("canCommit").toBool();
                syncCanPush_ = observed && result.value("canPush").toBool();
                for (const auto &id : result.value("pendingRecordIds").toArray()) {
                    auto *item = new QListWidgetItem(id.toString(), pending_);
                    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                    item->setCheckState(Qt::Checked);
                }
                pending_->setVisible(pending_->count() > 0);
                syncEmpty_->setVisible(observed && pending_->count() == 0);
            }
            if (action == "PreviewPublication" && observed)
                syncPreview_ = result;
            const auto state = result.value("state").toString();
            const QHash<QString, QString> states{
                {"local", copy_("Local", "Cục bộ")}, {"modified", copy_("Modified", "Đã sửa")},
                {"committed", copy_("Committed", "Đã commit")}, {"published", copy_("Published", "Đã công bố")},
                {"conflicting", copy_("Conflicting", "Xung đột")},
                {"behind", copy_("Behind origin/master", "Đi sau origin/master")},
                {"other-branch", copy_("Outside master", "Ngoài nhánh master")}
            };
            QStringList stateDetails{states.value(state, state)};
            for (const auto *field : {"reason", "commitBlocker", "pushBlocker"}) {
                const auto message = result.value(field).toString();
                if (!message.isEmpty())
                    stateDetails.append(message);
            }
            syncState_->setText(!observed || state.isEmpty() ? responseMessage(response, error) : stateDetails.join("  ·  "));
            syncDetails_->setPlainText(result.isEmpty() ? syncState_->text() : pretty(result));
            if (action == "Publish" && observed) {
                basis_.clear();
                catalogBasis_.clear();
                needsReview_ = editing_ && (!loaded_.isEmpty() || dirty_);
                status_->setText(copy_("Git state changed. Review the latest revision before saving more edits.",
                                       "Trạng thái Git đã đổi. Rà soát phiên bản mới nhất trước khi lưu sửa đổi."));
            }
            controls();
            openRequestedRecord();
        });
    }

    void controls() {
        syncControls();
        // Preserve access to history and tab navigation while a request is pending.
        const bool plan = kind_->currentData() == "plan";
        tabs_->widget(0)->setEnabled(!busy_ && editing_);
        tabs_->widget(1)->setEnabled(!busy_);
        scopeEditor_->setEditable(editing_);
        state_->setEnabled(!plan);
        catalog_->setEnabled(!busy_);
        roadmapTree_->setEnabled(!busy_);
        lifecycleView_->setEnabled(!busy_);
        open_->setEnabled(!busy_ && catalog_->count() > 0);
        add_->setEnabled(!busy_ && !lifecycleView_->currentData().toBool());
        reload_->setEnabled(!busy_);
        const bool writable = !busy_ && !basis_.isEmpty() && !needsReview_;
        edit_->setVisible(showEditorActions_ && loadedActive_ && !editing_);
        edit_->setEnabled(writable);
        review_->setVisible(showEditorActions_ && needsReview_);
        review_->setEnabled(!busy_);
        const bool hasEditableRecord = editing_ && (!loaded_.isEmpty() || !lifecycleView_->currentData().toBool());
        save_->setVisible(showEditorActions_ && hasEditableRecord);
        save_->setEnabled(writable && hasEditableRecord);
        approve_->setVisible(showEditorActions_ && plan && editing_);
        approve_->setEnabled(writable && !dirty_ && loaded_.value("status") == "draft");
        approve_->setToolTip(copy_("Save the draft before approving its revision.", "Lưu bản nháp trước khi duyệt phiên bản."));
    }

    void call(const QString &action, const QJsonObject &request, bool edit = false, const QString &notice = {}) {
        busy_ = true;
        controls();
        status_->setText(copy_("Reading planning records…", "Đang đọc hồ sơ kế hoạch…"));
        auto query = request;
        if (action == "List") query.insert("includeInactive", true);
        invoke(this, source_, copy_, Workflow::planning, action, query, {}, [this, action, edit, notice](const auto &response, const auto &error) {
            busy_ = false;
            const auto result = response.value("result").toObject();
            status_->setText(responseMessage(response, error));
            if (response.value("status") == "PASS") {
                // Refreshing the catalog must not rebase an unsaved draft.
                catalogBasis_ = result.value("basis").toString();
                if (action != "List" || (!dirty_ && id_->text().isEmpty()))
                    basis_ = catalogBasis_;
                status_->setToolTip(basis_);
                status_->setText(copy_("Working snapshot · %1", "Snapshot đang làm việc · %1").arg(basis_.left(12)));
                if (action == "List") {
                    planningRecords_.clear();
                    for (const auto &item : result.value("records").toArray()) {
                        const auto record = item.toObject();
                        const auto id = record.value("id").toString();
                        planningRecords_.insert(id, record);
                    }
                    rebuildRoadmap();
                    if (!notice.isEmpty()) status_->setText(notice);
                    else if (!catalog_->count()) {
                        status_->setText(lifecycleView_->currentData().toBool()
                            ? copy_("No archived or deleted records.", "Chưa có hồ sơ lưu trữ hoặc đã xóa.")
                            : copy_("No working records. Select New to create one.",
                                    "Chưa có hồ sơ đang làm việc. Chọn Thêm để tạo hồ sơ."));
                    }
                } else if (action == "Read" || action == "Save") {
                    const auto lifecycle = result.value("lifecycle").toString("active");
                    showRecord(result.value("record").toObject(), lifecycle);
                    if (!loadedActive_) {
                        tabs_->setCurrentIndex(2);
                        status_->setText(lifecycleName(lifecycle));
                    } else if (edit) {
                        editing_ = true;
                        tabs_->setCurrentIndex(0);
                        title_->setFocus();
                    }
                    history_->setPlainText(pretty({{"record", result.value("recordMeta")}, {"history", result.value("history")},
                                                   {"amendment", result.value("amendment")}, {"progress", result.value("progress")},
                                                   {"affectedEvidence", result.value("affectedEvidence")}}));
                    if (action == "Save") {
                        const auto id = id_->text();
                        planningRecords_.insert(id, result.value("record").toObject());
                        rebuildRoadmap();
                        catalog_->setCurrentIndex(catalog_->findData(id));
                        status_->setText(copy_("Saved · %1", "Đã lưu · %1").arg(basis_));
                    }
                } else {
                    showRecord({});
                    const auto record = result.value("record").toObject();
                    const auto message = copy_("%1 · %2", "%1 · %2")
                        .arg(record.value("title").toString(), lifecycleName(result.value("lifecycle").toString()));
                    call("List", {}, false, message);
                    return;
                }
            } else if (action == "Save" && response.value("status") == "BLOCKED"
                       && response.value("reason").toString().contains("basis changed", Qt::CaseInsensitive)) {
                needsReview_ = true;
                dirty_ = true;
                status_->setText(copy_("The plan source changed. Your draft is preserved. Review the latest revision before saving.",
                                      "Nguồn kế hoạch đã đổi. Bản nháp được giữ lại. Hãy rà soát phiên bản mới nhất trước khi lưu."));
            }
            controls();
            openRequestedRecord();
        });
    }

    DashboardConnection source_;
    Copy copy_;
    QHash<QString, QString> translations_;
    QString requestedRecord_;
    QString basis_;
    QString catalogBasis_;
    QJsonObject loaded_, originalForm_;
    bool editing_ = true, needsReview_ = false, showEditorActions_ = true;
    bool loadedActive_ = true;
    bool busy_ = false;
    bool dirty_ = false;
    bool updating_ = false;
    QTabWidget *tabs_ = nullptr;
    QComboBox *catalog_ = nullptr;
    QComboBox *lifecycleView_ = nullptr;
    QComboBox *kind_ = nullptr;
    QComboBox *state_ = nullptr;
    QLineEdit *id_ = nullptr;
    QLineEdit *title_ = nullptr;
    QLineEdit *parent_ = nullptr;
    QLineEdit *order_ = nullptr;
    QPlainTextEdit *description_ = nullptr;
    PlanScopeEditor *scopeEditor_ = nullptr;
    QTreeWidget *roadmapTree_ = nullptr;
    QHash<QString, QJsonObject> planningRecords_;
    QHash<QString, QTreeWidgetItem *> treeNodes_;
    QPlainTextEdit *history_ = nullptr;
    QLabel *status_ = nullptr;
    QPushButton *open_ = nullptr;
    QPushButton *add_ = nullptr;
    QPushButton *reload_ = nullptr;
    QPushButton *save_ = nullptr, *edit_ = nullptr, *review_ = nullptr, *approve_ = nullptr;
    QLabel *syncState_ = nullptr;
    QListWidget *pending_ = nullptr;
    QLabel *syncEmpty_ = nullptr;
    QPlainTextEdit *syncDetails_ = nullptr;
    QPushButton *syncRefresh_ = nullptr;
    QPushButton *syncCommit_ = nullptr;
    QPushButton *syncPush_ = nullptr;
    QPushButton *syncApply_ = nullptr;
    QJsonObject syncPreview_;
    bool syncCanCommit_ = false;
    bool syncCanPush_ = false;
};

class VerificationPage final : public VerificationWorkspace {
public:
    VerificationPage(DashboardConnection source, Copy copy, bool benchmark, QSettings &preferences, QWidget *parent)
        : VerificationWorkspace(parent), source_(std::move(source)), copy_(copy), benchmark_(benchmark), preferences_(preferences)
    {
        copy_.translations = &translations_;
        setObjectName(benchmark ? "benchmarkWorkspace" : "testingWorkspace");
        auto *root = new QVBoxLayout(this);
        auto *configurationPanel = new QFrame;
        configurationPanel->setObjectName("panel");
        auto *configuration = new QVBoxLayout(configurationPanel);
        configuration->addWidget(caption(benchmark ? copy_("Measurement setup", "Thiết lập đo")
                                                  : copy_("Checks for this repository", "Phép kiểm cho kho mã này"), "panelTitle"));
        context_ = caption({});
        context_->setObjectName("verificationContext");
        configuration->addWidget(context_);
        auto *configure = new QToolButton;
        configure->setObjectName("verificationConfiguration");
        configure->setCheckable(true);
        configure->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        configure->setText(copy_("Configuration details", "Chi tiết cấu hình"));
        setDashboardDisclosureIcon(configure, false);
        configuration->addWidget(configure, 0, Qt::AlignLeft);
        auto *detailsPanel = new QWidget;
        auto *form = new QFormLayout(detailsPanel);
        form->setContentsMargins(0, 0, 0, 0);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        configuration->addWidget(detailsPanel);
        detailsPanel->hide();
        connect(configure, &QToolButton::toggled, this, [configure, detailsPanel](bool expanded) {
            detailsPanel->setVisible(expanded);
            setDashboardDisclosureIcon(configure, expanded);
        });
        repository_ = new QLineEdit(source_.repository);
        repository_->setObjectName("verificationRepository");
        revision_ = new QLineEdit(source_.revision);
        revision_->setObjectName("verificationRevision");
        const auto savedCompiler = preferences_.value("verificationRustc").toString();
        const bool hasRegistryBinding = !preferences_.value("workspace/tools/rustc").toString().isEmpty();
        engine_ = new QLineEdit(hasRegistryBinding || savedCompiler.isEmpty()
            ? dashboardRegistryExecutable(preferences_, "rustc") : savedCompiler);
        engine_->setObjectName("verificationEngine");
        engine_->setPlaceholderText(copy_("Absolute path to rustc", "Đường dẫn tuyệt đối đến rustc"));
        addPicker(form, copy_("Checkout", "Kho mã"), repository_, "verificationBrowseRepository", true);
        form->addRow(copy_("Exact commit", "Commit đã ghim"), revision_);
        addPicker(form, copy_("Reviewed Rust compiler", "Trình biên dịch Rust đã đối chiếu"), engine_, "verificationBrowseEngine", false);
        auto *registry = new QPushButton(copy_("Use compiler from Tool Registry", "Dùng trình biên dịch từ danh mục công cụ"));
        registry->setObjectName("verificationUseRegistry");
        form->addRow(registry);
        connect(registry, &QPushButton::clicked, this, [this] {
            const auto tool = dashboardRegistryExecutable(preferences_, "rustc");
            if (!tool.isEmpty()) engine_->setText(tool);
            else {
                status_->setText(copy_("Tool Registry has no valid Rust compiler binding.",
                                       "Danh mục công cụ chưa có liên kết trình biên dịch Rust hợp lệ."));
                showRecovery("Registry");
            }
        });
        productProfile_ = new QLineEdit(preferences_.value("verificationProductProfile").toString());
        productProfile_->setObjectName("verificationProductProfile");
        productProfile_->setPlaceholderText(copy_("Optional reviewed product JSON", "Hồ sơ JSON sản phẩm đã duyệt, tùy chọn"));
        addPicker(form, copy_("Product profile", "Hồ sơ sản phẩm"), productProfile_, "verificationBrowseProfile", false);
        capabilities_ = new QComboBox;
        capabilities_->setObjectName("verificationCapability");
        capabilities_->setPlaceholderText(copy_("Discover available commands first", "Dò các lệnh khả dụng trước"));
        auto *workload = new QFormLayout;
        workload->setRowWrapPolicy(QFormLayout::WrapLongRows);
        workload->addRow(benchmark ? copy_("Workload", "Tác vụ đo") : copy_("Check", "Phép kiểm"), capabilities_);
        configuration->addLayout(workload);

        auto *commands = new QHBoxLayout;
        discover_ = button(commands, benchmark ? copy_("Find benchmarks", "Tìm benchmark")
                                              : copy_("Find checks", "Tìm phép kiểm"), "verificationDiscover");
        preview_ = button(commands, copy_("Preview", "Xem trước"), "verificationPreview");
        run_ = button(commands, copy_("Run approved command", "Chạy lệnh đã duyệt"), "verificationRun", true);
        cancel_ = button(commands, copy_("Cancel run", "Hủy lượt chạy"), "verificationCancel");
        commands->addStretch();
        configuration->addLayout(commands);
        status_ = caption({});
        status_->setObjectName("verificationStatus");
        configuration->addWidget(status_);
        recovery_ = new QPushButton;
        recovery_->setObjectName("verificationRecovery");
        recovery_->hide();
        configuration->addWidget(recovery_, 0, Qt::AlignLeft);
        connect(recovery_, &QPushButton::clicked, this, [this] {
            if (recoveryRequested) recoveryRequested(recoveryRoute_);
        });
        summary_ = caption({});
        summary_->setObjectName("verificationSummary");
        summary_->hide();
        configuration->addWidget(summary_);

        auto *tabs = new QTabWidget;
        tabs_ = tabs;
        auto *results = new QWidget;
        auto *resultsLayout = new QVBoxLayout(results);
        samples_ = new QVBoxLayout;
        resultsLayout->addLayout(samples_);
        output_ = textArea(true, "verificationOutput");
        output_->setPlaceholderText(copy_("Discover capabilities, then select a command to preview its exact inputs.",
                                         "Dò khả năng thực thi, rồi chọn lệnh để xem trước đầu vào."));
        resultsLayout->addWidget(output_, 1);
        tabs->addTab(results, benchmark ? copy_("Measurements", "Kết quả đo")
                                       : copy_("Execution and diagnostics", "Thực thi và chẩn đoán"));
        auto *history = new QWidget;
        auto *historyLayout = new QVBoxLayout(history);
        historySearch_ = new QLineEdit;
        historySearch_->setObjectName("verificationHistorySearch");
        historySearch_->setAccessibleName(copy_("Filter recent run history", "Lọc lịch sử lượt chạy gần đây"));
        historySearch_->setPlaceholderText(copy_("Filter by workload, status, revision or run ID",
                                                 "Lọc theo tác vụ, trạng thái, commit hoặc mã lượt chạy"));
        historySearch_->setClearButtonEnabled(true);
        historyLayout->addWidget(historySearch_);
        auto *historyActions = new QHBoxLayout;
        historyRun_ = new QComboBox;
        historyRun_->setObjectName("verificationHistoryRun");
        historyRun_->setAccessibleName(copy_("Selected run", "Lượt chạy đã chọn"));
        historyRun_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        historyRun_->setMinimumContentsLength(10);
        historyActions->addWidget(historyRun_, 1);
        historyLoad_ = button(historyActions, copy_("Refresh history", "Làm mới lịch sử"), "verificationHistory");
        historyOpen_ = button(historyActions, copy_("Inspect", "Xem kết quả"), "verificationInspect");
        historyWrite_ = button(historyActions, copy_("Export JSON", "Xuất JSON"), "verificationExport");
        historyLayout->addLayout(historyActions);
        historyStatus_ = caption({});
        historyStatus_->setObjectName("verificationHistoryStatus");
        historyStatus_->hide();
        historyLayout->addWidget(historyStatus_);
        if (benchmark_) {
            auto *comparison = new QHBoxLayout;
            compareBase_ = new QComboBox;
            compareBase_->setObjectName("verificationComparisonBaseline");
            compareBase_->setAccessibleName(copy_("Baseline run", "Lượt chạy cơ sở"));
            compareBase_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            compareBase_->setMinimumContentsLength(10);
            comparison->addWidget(caption(copy_("Baseline run", "Lượt chạy cơ sở")));
            comparison->addWidget(compareBase_, 1);
            compare_ = button(comparison, copy_("Compare", "So sánh"), "verificationCompare");
            trend_ = button(comparison, copy_("History trend", "Xu hướng lịch sử"), "verificationBenchmarkTrend");
            connect(trend_, &QPushButton::clicked, this, [this] { showHistoryTrend(); });
            historyLayout->addLayout(comparison);
            connect(compare_, &QPushButton::clicked, this, [this] {
                historyAction("Compare", {{"baselineRunId", compareBase_->currentData().toString()}});
            });
            connect(compareBase_, &QComboBox::currentIndexChanged, this, [this] { controls(); });
        }
        historySamples_ = new QVBoxLayout;
        historyLayout->addLayout(historySamples_);
        historyOutput_ = textArea(true, "verificationHistoryOutput");
        historyLayout->addWidget(historyOutput_, 1);
        tabs->addTab(history, benchmark ? copy_("Compare saved runs", "So sánh các lượt đo")
                                       : copy_("Test reports", "Báo cáo kiểm thử"));
        if (benchmark_) {
            benchmarkSplit_ = new QSplitter(Qt::Horizontal);
            benchmarkSplit_->setObjectName("benchmarkWorkspaceSplit");
            benchmarkSplit_->setChildrenCollapsible(false);
            benchmarkSplit_->addWidget(configurationPanel);
            benchmarkSplit_->addWidget(tabs);
            benchmarkSplit_->setSizes({400, 700});
            benchmarkSplit_->setStretchFactor(1, 1);
            root->addWidget(benchmarkSplit_, 1);
        } else {
            root->addWidget(configurationPanel);
            root->addWidget(tabs, 1);
        }
        connect(discover_, &QPushButton::clicked, this, [this] { discover(); });
        connect(preview_, &QPushButton::clicked, this, [this] { preview(); });
        connect(run_, &QPushButton::clicked, this, [this] { run(); });
        connect(cancel_, &QPushButton::clicked, this, [this] { cancel(); });
        connect(historyLoad_, &QPushButton::clicked, this, [this] { historyAction("History"); });
        connect(historyOpen_, &QPushButton::clicked, this, [this] { historyAction("Status"); });
        connect(historyWrite_, &QPushButton::clicked, this, [this] { historyAction("Export"); });
        connect(historySearch_, &QLineEdit::textChanged, this, [this] { updateHistoryRuns(); });
        connect(historyRun_, &QComboBox::currentIndexChanged, this, [this] {
            selectedHistoryRun_ = historyRun_->currentData().toString();
            resetHistoryDetails();
            controls();
        });
        connect(capabilities_, &QComboBox::currentIndexChanged, this, [this] { invalidate(); });
        for (auto *field : {repository_, revision_, engine_, productProfile_})
            connect(field, &QLineEdit::textChanged, this, [this] {
                const QSignalBlocker block(capabilities_);
                capabilities_->clear();
                ++discoveryGeneration_;
                invalidate();
            });
        monitor_.setInterval(1400);
        connect(&monitor_, &QTimer::timeout, this, [this] { observe(); });
        connect(repository_, &QLineEdit::textChanged, this, [this] {
            ++historyGeneration_;
            replaceHistory({});
        });
        invalidate();
    }

    bool isRunning() const override { return running_; }

    void retranslate(bool vietnamese) override {
        if (copy_.vietnamese == vietnamese) return;
        copy_.vietnamese = vietnamese;
        translateControls(this, translations_, vietnamese);
    }

    QString discoveryKey() const override {
        const auto repo = target();
        if (repo.repository.isEmpty() || repo.revision.isEmpty()) return {};
        return QStringList{QDir::fromNativeSeparators(repo.repository), repo.revision,
            engine_->text().trimmed(), productProfile_->text().trimmed()}.join(QChar(0));
    }

    bool preloadCapabilities(WorkspaceReply reply) override {
        if (busy_ || running_ || backgroundDiscovering_ || discoveryKey().isEmpty()) return false;
        backgroundDiscovering_ = true;
        const auto generation = discoveryGeneration_;
        submit("Discover", {}, [this, generation, reply = std::move(reply)](const auto &response, const auto &error) {
            backgroundDiscovering_ = false;
            if (generation != discoveryGeneration_) reply({}, {});
            else reply(response, error);
        });
        return true;
    }

    void applyCachedCapabilities(const QString &key, const QJsonObject &response, const QString &error) override {
        if (busy_ || running_ || !fingerprint_.isEmpty() || key != discoveryKey()) return;
        if (capabilities_->count() && (!error.isEmpty() || response.value("status") != "PASS")) return;
        const bool showDetails = output_->document()->isEmpty() || output_->toPlainText() == lastCapabilityOutput_;
        showCapabilities(response, error, showDetails);
    }

    unsigned historyGeneration() const override { return historyGeneration_; }

    void applyCachedHistory(const QString &repository, unsigned generation, const QJsonArray &runs) override {
        if (historyBusy_ || historyGeneration_ != generation
            || QDir::cleanPath(QDir::fromNativeSeparators(target().repository)) != repository) return;
        replaceHistory(runs);
    }

    void selectRepository(const QString &path, const QString &revision, const QString &profile) override {
        if (path.isEmpty()) return;
        if (target().repository == path && target().revision == revision && productProfile_->text() == profile) {
            deferredRepository_ = {};
            return;
        }
        if (busy_ || historyBusy_ || running_) {
            deferredRepository_ = {path, revision, profile};
            return;
        }
        deferredRepository_ = {};
        repository_->setText(path);
        revision_->setText(revision);
        productProfile_->setText(profile);
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        VerificationWorkspace::resizeEvent(event);
        if (benchmarkSplit_) {
            const auto orientation = width() >= 880 ? Qt::Horizontal : Qt::Vertical;
            if (benchmarkSplit_->orientation() != orientation) benchmarkSplit_->setOrientation(orientation);
        }
    }

private:
    void showRecovery(const QString &route)
    {
        recoveryRoute_ = route;
        recovery_->setVisible(!route.isEmpty());
        if (route == "Repositories") recovery_->setText(copy_("Review repository and revision", "Xem lại kho mã và revision"));
        else if (route == "Registry") recovery_->setText(copy_("Open Tool Registry", "Mở danh mục công cụ"));
        else recovery_->setText(copy_("Review workload profile", "Xem lại hồ sơ tác vụ"));
    }

    QString recoveryRoute() const
    {
        if (target().repository.isEmpty() || !QRegularExpression("\\A[a-f0-9]{40}\\z").match(target().revision).hasMatch())
            return "Repositories";
        return productProfile_->text().trimmed().isEmpty() && !QFileInfo(engine_->text().trimmed()).isExecutable()
            ? "Registry" : "Profile";
    }

    void addPicker(QFormLayout *form, const QString &title, QLineEdit *field, const char *name, bool folder) {
        auto *row = new QHBoxLayout;
        row->addWidget(field, 1);
        auto *pick = button(row, copy_("Browse…", "Duyệt…"), name);
        connect(pick, &QPushButton::clicked, this, [this, field, folder, title] {
            const auto path = folder ? QFileDialog::getExistingDirectory(this, title, field->text())
                                     : QFileDialog::getOpenFileName(this, title, QFileInfo(field->text()).absolutePath());
            if (!path.isEmpty())
                field->setText(QDir::toNativeSeparators(path));
        });
        form->addRow(title, row);
    }

    DashboardConnection target() const {
        auto value = source_;
        value.repository = repository_->text().trimmed();
        value.revision = revision_->text().trimmed();
        return value;
    }

    void submit(const QString &action, const QJsonObject &request, Reply reply) {
        // The selected tool target is data, never the origin of the verification script.
        invoke(this, source_, copy_, Workflow::verification, action, request, engine_->text().trimmed(),
               std::move(reply), target(), productProfile_->text().trimmed());
    }

    void controls() {
        if (!busy_ && !historyBusy_ && !running_ && !deferredRepository_.path.isEmpty()) {
            const auto next = std::exchange(deferredRepository_, WorkspaceRepository{});
            selectRepository(next.path, next.revision, next.profile);
        }
        const bool idle = !busy_ && !running_;
        const bool editable = idle && !historyBusy_;
        for (auto *field : {repository_, revision_, engine_, productProfile_})
            field->setEnabled(editable);
        for (const auto &name : {"verificationBrowseRepository", "verificationBrowseEngine", "verificationBrowseProfile", "verificationUseRegistry"})
            findChild<QPushButton *>(name)->setEnabled(editable);
        discover_->setEnabled(idle);
        capabilities_->setEnabled(idle && capabilities_->count() > 0);
        preview_->setEnabled(idle && !capabilities_->currentData().toString().isEmpty());
        run_->setEnabled(idle && !fingerprint_.isEmpty());
        cancel_->setEnabled(running_ && cancellable_ && !cancelPending_);
        historyLoad_->setEnabled(!historyBusy_);
        historySearch_->setEnabled(!historyBusy_);
        historyRun_->setEnabled(!historyBusy_ && historyRun_->count() > 0);
        historyOpen_->setEnabled(historyRun_->isEnabled());
        historyWrite_->setEnabled(historyRun_->isEnabled());
        if (compare_) {
            compareBase_->setEnabled(!historyBusy_ && compareBase_->count() > 0);
            compare_->setEnabled(historyRun_->isEnabled() && compareBase_->isEnabled()
                                 && compareBase_->currentData() != historyRun_->currentData());
            trend_->setEnabled(historyRun_->isEnabled() && compatibleHistory().size() > 1);
        }
    }

    QList<QJsonObject> compatibleHistory() const {
        const auto selected = historyRun_->currentData().toString();
        const auto chosen = std::find_if(history_.cbegin(), history_.cend(), [&selected](const auto &run) {
            return run.value("runId") == selected;
        });
        if (chosen == history_.cend() || chosen->value("status") != "PASS") return {};
        const auto reference = chosen->value("benchmark").toObject();
        const auto key = reference.value("compatibilityKey").toString();
        if (key.isEmpty() || reference.value("measurementStatus") != "MEASURED") return {};
        QList<QJsonObject> series;
        for (const auto &run : history_) {
            const auto metric = run.value("benchmark").toObject();
            if (run.value("status") == "PASS" && metric.value("compatibilityKey") == key
                && metric.value("measurementStatus") == "MEASURED" && metric.value("medianMs").toDouble() > 0)
                series.append(run);
        }
        std::sort(series.begin(), series.end(), [](const auto &left, const auto &right) {
            const auto l = left.value("completedAt").toString();
            const auto r = right.value("completedAt").toString();
            return l == r ? left.value("runId").toString() < right.value("runId").toString() : l < r;
        });
        return series;
    }

    void showHistoryTrend() {
        const auto history = compatibleHistory();
        if (history.size() < 2) return;
        auto *dialog = new QDialog(this);
        dialog->setWindowTitle(copy_("Compatible benchmark history", "Lịch sử benchmark tương thích"));
        dialog->setObjectName("benchmarkHistoryTrend");
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowModality(Qt::WindowModal);
        auto *layout = new QVBoxLayout(dialog);
        auto *legend = caption(copy_("p50 (solid) and p95 (dashed) · oldest to newest · ms",
                                    "p50 (nét liền) và p95 (nét đứt) · cũ đến mới · ms"));
        layout->addWidget(legend);
        class Trend final : public QWidget {
        public:
            Trend(const QList<QJsonObject> &runs, QWidget *parent) : QWidget(parent), runs_(runs) {
                setMinimumHeight(150);
            }
        protected:
            void paintEvent(QPaintEvent *) override {
                QPainter painter(this);
                painter.setRenderHint(QPainter::Antialiasing);
                const QRectF plot = QRectF(rect()).adjusted(14, 10, -14, -14);
                double ceiling = 0;
                for (const auto &run : runs_) {
                    const auto metric = run.value("benchmark").toObject();
                    ceiling = qMax(ceiling, qMax(metric.value("medianMs").toDouble(), metric.value("p95Ms").toDouble()));
                }
                painter.setPen(palette().color(QPalette::Mid));
                painter.drawLine(plot.bottomLeft(), plot.bottomRight());
                for (const auto *key : {"medianMs", "p95Ms"}) {
                    QPen pen(palette().color(QPalette::Highlight), 2);
                    if (qstrcmp(key, "p95Ms") == 0) pen.setStyle(Qt::DashLine);
                    painter.setPen(pen);
                    QPointF previous;
                    bool connected = false;
                    for (qsizetype index = 0; index < runs_.size(); ++index) {
                        const auto value = runs_.at(index).value("benchmark").toObject().value(key);
                        if (!value.isDouble() || value.toDouble() < 0) { connected = false; continue; }
                        const QPointF point(plot.left() + index * plot.width() / (runs_.size() - 1),
                                            plot.bottom() - value.toDouble() * plot.height() / ceiling);
                        if (connected) painter.drawLine(previous, point);
                        painter.drawEllipse(point, 3, 3);
                        previous = point;
                        connected = true;
                    }
                }
            }
        private:
            QList<QJsonObject> runs_;
        };
        auto *trend = new Trend(history, dialog);
        trend->setAccessibleName(legend->text());
        layout->addWidget(trend);
        auto *table = new QTableWidget(history.size(), 4, dialog);
        table->setHorizontalHeaderLabels({copy_("Finished (UTC)", "Kết thúc (UTC)"), copy_("Run", "Lượt chạy"), "p50 (ms)", "p95 (ms)"});
        new DashboardColumns(table, preferences_, "workspace/columns/benchmarkHistory", {170, 120, 95, 95});
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->verticalHeader()->hide();
        for (int row = 0; row < history.size(); ++row) {
            const auto run = history.at(row);
            const auto id = run.value("runId").toString();
            const auto metric = run.value("benchmark").toObject();
            auto *runItem = new QTableWidgetItem(id.left(12));
            runItem->setToolTip(id + "\n" + run.value("revision").toString());
            table->setItem(row, 0, new QTableWidgetItem(run.value("completedAt").toString()));
            table->setItem(row, 1, runItem);
            table->setItem(row, 2, new QTableWidgetItem(QString::number(metric.value("medianMs").toDouble(), 'g', 8)));
            const auto p95 = metric.value("p95Ms");
            table->setItem(row, 3, new QTableWidgetItem(p95.isDouble() ? QString::number(p95.toDouble(), 'g', 8) : "—"));
        }
        layout->addWidget(table, 1);
        auto *actions = new QHBoxLayout;
        actions->addStretch();
        auto *close = button(actions, copy_("Close", "Đóng"), "benchmarkTrendClose");
        connect(close, &QPushButton::clicked, dialog, &QDialog::accept);
        layout->addLayout(actions);
        dialog->resize(640, 450);
        dialog->show();
    }

    void showResult(QVBoxLayout *layout, const QJsonObject &result) {
        showMeasurement(layout, result.value("benchmark").toObject());
        if (benchmark_ || result.isEmpty()) return;
        auto *details = new QTreeWidget;
        details->setObjectName("verificationResultTree");
        details->setHeaderLabels({copy_("Observation", "Quan sát"), copy_("Details", "Chi tiết")});
        details->setWordWrap(true);
        details->setMaximumHeight(154);
        details->setEditTriggers(QAbstractItemView::NoEditTriggers);
        details->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        details->header()->setStretchLastSection(true);
        const auto add = [details](const QString &title, const QString &value) {
            if (value.isEmpty()) return;
            auto *item = new QTreeWidgetItem(details, QStringList{title, value.left(220)});
            item->setToolTip(1, value);
        };
        for (const auto &failure : result.value("failures").toArray())
            add(copy_("Failed case", "Ca kiểm thử lỗi"), failure.isString() ? failure.toString() : pretty(failure.toObject()));
        for (const auto &diagnostic : result.value("diagnostics").toArray()) {
            const auto data = diagnostic.toObject();
            add(copy_("Diagnostic", "Chẩn đoán"), data.value("message").toString(pretty(data)));
        }
        for (const auto &step : result.value("steps").toArray()) {
            const auto data = step.toObject();
            const auto id = data.value("id").toString();
            if (id.isEmpty()) continue;
            auto *item = new QTreeWidgetItem(details, QStringList{id, data.value("state").toString()});
            for (const auto *stream : {"stdout", "stderr"}) {
                const auto log = data.value(stream).toObject();
                const auto path = log.value("path").toString();
                const auto excerpt = log.value("excerpt").toString();
                if (path.isEmpty() && excerpt.isEmpty()) continue;
                auto *entry = new QTreeWidgetItem(item, QStringList{stream, excerpt.isEmpty() ? path : excerpt.left(220)});
                entry->setToolTip(1, path + "\n" + log.value("sha256").toString() + "\n" + excerpt);
            }
        }
        add(copy_("Evidence report", "Báo cáo bằng chứng"), result.value("reportPath").toString());
        if (details->topLevelItemCount() > 0) layout->addWidget(details);
        else delete details;
    }

    void inspectSamples(QWidget *owner, const QJsonArray &samples) {
        auto *dialog = new QDialog(owner);
        dialog->setObjectName("benchmarkSampleInspector");
        dialog->setWindowTitle(copy_("Benchmark sample distribution", "Phân bố mẫu benchmark"));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowModality(Qt::WindowModal);
        auto *layout = new QVBoxLayout(dialog);
        const auto span = std::minmax_element(samples.begin(), samples.end(), [](const auto &left, const auto &right) {
            return left.toDouble() < right.toDouble();
        });
        const auto minimum = (*span.first).toDouble();
        const auto maximum = (*span.second).toDouble();
        const auto width = (maximum - minimum) / 8;
        std::array<int, 8> bins{};
        for (const auto &value : samples) {
            const int bin = width > 0 ? qBound(0, int((value.toDouble() - minimum) / width), 7) : 0;
            ++bins[bin];
        }
        const auto peak = *std::max_element(bins.cbegin(), bins.cend());
        auto *distribution = new QGridLayout;
        for (int bin = 0; bin < (width > 0 ? int(bins.size()) : 1); ++bin) {
            const auto upper = bin == 7 ? maximum : minimum + (bin + 1) * width;
            const auto lower = minimum + bin * width;
            const auto interval = lower == upper ? QString::number(lower, 'g', 8)
                : QString("[%1, %2%3").arg(lower, 0, 'g', 8).arg(upper, 0, 'g', 8)
                    .arg(bin == 7 ? "]" : ")");
            distribution->addWidget(caption(interval + " ms"), bin, 0);
            auto *bar = new QProgressBar;
            bar->setRange(0, peak);
            bar->setValue(bins[bin]);
            bar->setTextVisible(false);
            bar->setAccessibleName(interval + " ms");
            distribution->addWidget(bar, bin, 1);
            distribution->addWidget(caption(QString::number(bins[bin])), bin, 2);
        }
        layout->addLayout(distribution);
        auto *table = new QTableWidget(0, 2, dialog);
        table->setObjectName("benchmarkSamples");
        table->setHorizontalHeaderLabels({copy_("Sample", "Mẫu"), copy_("Duration (ms)", "Thời gian (ms)")});
        new DashboardColumns(table, preferences_, "workspace/columns/benchmarkSamples", {95, 145});
        table->verticalHeader()->hide();
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        layout->addWidget(table, 1);
        auto *navigation = new QHBoxLayout;
        auto *page = new QSpinBox(dialog);
        page->setObjectName("benchmarkSamplePage");
        auto *pageLabel = caption(copy_("Page", "Trang"));
        pageLabel->setBuddy(page);
        constexpr int pageSize = 50;
        page->setRange(1, int((samples.size() + pageSize - 1) / pageSize));
        page->setSuffix(QString(" / %1").arg(page->maximum()));
        navigation->addWidget(pageLabel);
        navigation->addWidget(page);
        navigation->addStretch();
        auto *close = button(navigation, copy_("Close", "Đóng"), "benchmarkSamplesClose");
        connect(close, &QPushButton::clicked, dialog, &QDialog::accept);
        layout->addLayout(navigation);
        const auto showPage = [samples, table](int selected) {
            const qsizetype first = (selected - 1) * pageSize;
            const int size = int(qMin<qsizetype>(pageSize, samples.size() - first));
            table->clearContents();
            table->setRowCount(size);
            for (int row = 0; row < size; ++row) {
                table->setItem(row, 0, new QTableWidgetItem(QString::number(first + row + 1)));
                table->setItem(row, 1, new QTableWidgetItem(QString::number(samples.at(first + row).toDouble(), 'g', 12)));
            }
        };
        connect(page, &QSpinBox::valueChanged, dialog, showPage);
        showPage(1);
        dialog->resize(540, 600);
        dialog->show();
    }

    void showMeasurement(QVBoxLayout *layout, const QJsonObject &measurement) {
        while (auto *item = layout->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        if (measurement.isEmpty()) return;

        const Fields statistics{{"minMs", copy_("Minimum", "Nhỏ nhất")},
                                {"meanMs", copy_("Mean", "Trung bình")},
                                {"medianMs", "p50"},
                                {"p95Ms", "p95"},
                                {"maxMs", copy_("Maximum", "Lớn nhất")}};
        QStringList values;
        for (const auto &[key, title] : statistics) {
            const auto value = measurement.value(key);
            if (value.isDouble()) values << title + " " + QString::number(value.toDouble(), 'g', 8) + " ms";
        }
        const auto throughput = measurement.value("throughput").toDouble(-1);
        const auto throughputUnit = measurement.value("throughputUnit").toString();
        if (throughput >= 0 && !throughputUnit.isEmpty())
            values << copy_("Throughput %1 %2", "Thông lượng %1 %2").arg(throughput).arg(throughputUnit);
        if (!values.isEmpty()) layout->addWidget(caption(values.join("  ·  ")));
        QStringList settings;
        const auto addCount = [&](const char *key, const QString &title) {
            const auto value = measurement.value(key);
            if (value.isDouble()) settings << title.arg(value.toInt());
        };
        addCount("warmupCount", copy_("%1 warm-up runs", "%1 lượt khởi động"));
        addCount("sampleCount", copy_("%1 measured samples", "%1 mẫu đã đo"));
        if (!settings.isEmpty()) layout->addWidget(caption(settings.join("  ·  ")));

        const auto samples = measurement.value("samplesMs").toArray();
        const bool validSamples = !samples.isEmpty() && std::all_of(samples.begin(), samples.end(), [](const auto &value) {
            return value.isDouble() && std::isfinite(value.toDouble()) && value.toDouble() >= 0;
        });
        if (validSamples) {
            auto *details = new QPushButton(copy_("Inspect %1 recorded samples", "Xem %1 mẫu đã ghi").arg(samples.size()));
            details->setObjectName("benchmarkInspectSamples");
            connect(details, &QPushButton::clicked, this, [this, details, samples] { inspectSamples(details, samples); });
            layout->addWidget(details, 0, Qt::AlignLeft);
        } else if (!values.isEmpty()) {
            layout->addWidget(caption(copy_("Individual sample values are unavailable in this report.",
                                           "Báo cáo không có giá trị của từng mẫu.")));
        }
    }

    void invalidate() {
        const auto repo = QFileInfo(repository_->text()).fileName();
        const auto profile = QFileInfo(productProfile_->text()).fileName();
        const auto revision = revision_->text().trimmed();
        QStringList context{repo.isEmpty() ? copy_("Select a repository", "Chọn kho mã") : repo};
        if (!revision.isEmpty()) context << revision.left(12);
        if (!profile.isEmpty()) context << profile;
        else if (!engine_->text().isEmpty()) context << copy_("Rust compiler available", "Có trình biên dịch Rust");
        else context << copy_("Compiler or reviewed profile required", "Cần trình biên dịch hoặc hồ sơ đã rà soát");
        context_->setText(context.join("  ·  "));
        context_->setToolTip(QStringList{repository_->text(), revision, engine_->text(), productProfile_->text()}.join(QChar(10)));
        showRecovery({});
        showMeasurement(samples_, {});
        fingerprint_.clear();
        summary_->hide();
        status_->setText(copy_("Discover or preview the selected software operation.",
                               "Dò công cụ hoặc xem trước thao tác phần mềm đã chọn."));
        controls();
    }

    void discover() {
        ++discoveryGeneration_;
        busy_ = true;
        fingerprint_.clear();
        controls();
        status_->setText(copy_("Discovering capabilities…", "Đang dò khả năng kiểm tra…"));
        submit("Discover", {}, [this](const auto &response, const auto &error) {
            busy_ = false;
            showCapabilities(response, error, true);
        });
    }

    void showCapabilities(const QJsonObject &response, const QString &error, bool showDetails) {
        const QSignalBlocker block(capabilities_);
        const auto previouslySelected = capabilities_->currentData();
        capabilities_->clear();
        const auto result = response.value("result").toObject();
        QStringList choices;
        QString firstBlocker;
        for (const auto &item : result.value("capabilities").toArray()) {
            const auto capability = item.toObject();
            const auto id = capability.value("id").toString();
            const auto title = capability.value("label").toString(id);
            const auto kind = capability.value("kind").toString();
            const bool supportedKind = benchmark_ ? kind == "software-benchmark" : kind == "test" || kind == "analysis";
            if (supportedKind && capability.value("availability") == "AVAILABLE" && capability.value("integration") != "fixture")
                capabilities_->addItem(title, id);
            if (!supportedKind) continue;
            choices.append(title + "  ·  " + capability.value("availability").toVariant().toString());
            const auto reason = capability.value("reason").toString();
            if (!reason.isEmpty()) {
                choices.append(reason);
                if (firstBlocker.isEmpty() && capability.value("availability") == "BLOCKED")
                    firstBlocker = reason;
            }
        }
        if (capabilities_->count()) capabilities_->setCurrentIndex(qMax(0, capabilities_->findData(previouslySelected)));
        if (showDetails) {
            status_->setText(error.isEmpty() && response.value("status") == "PASS"
                ? copy_("%1 runnable workloads found", "Tìm thấy %1 tác vụ có thể chạy").arg(capabilities_->count())
                : responseMessage(response, error));
            if (!capabilities_->count() && !firstBlocker.isEmpty()) status_->setText(firstBlocker);
            lastCapabilityOutput_ = choices.join('\n');
            if (output_->toPlainText() != lastCapabilityOutput_) output_->setPlainText(lastCapabilityOutput_);
            showRecovery(capabilities_->count() ? QString{} : recoveryRoute());
        }
        controls();
    }

    void preview() {
        busy_ = true;
        fingerprint_.clear();
        controls();
        status_->setText(copy_("Preparing command preview…", "Đang chuẩn bị bản xem trước lệnh…"));
        submit("Preview", {{"checkId", capabilities_->currentData().toString()}}, [this](const auto &response, const auto &error) {
            busy_ = false;
            const auto result = response.value("result").toObject();
            const bool ready = error.isEmpty() && response.value("status") == "PASS";
            showRecovery(ready ? QString{} : recoveryRoute());
            if (ready)
                fingerprint_ = result.value("fingerprint").toString();
            status_->setText(!fingerprint_.isEmpty() ? copy_("Command preview ready", "Đã có bản xem trước lệnh")
                                                     : responseMessage(response, error));
            output_->setPlainText(result.isEmpty() ? status_->text() : pretty(result));
            controls();
        });
    }

    void run() {
        if (fingerprint_.isEmpty() || QMessageBox::question(this, copy_("Authorize this run?", "Cho phép lượt chạy này?"),
                copy_("Run the exact previewed commands in a contained local process?",
                      "Chạy đúng các lệnh đã xem trước trong tiến trình cục bộ được giám sát?"),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) {
            return;
        }
        preferences_.setValue("verificationRustc", engine_->text().trimmed());
        preferences_.setValue("verificationProductProfile", productProfile_->text().trimmed());
        preferences_.sync();
        runId_ = QUuid::createUuid().toString(QUuid::Id128);
        running_ = true;
        cancellable_ = false;
        controls();
        status_->setText(copy_("Running…", "Đang chạy…"));
        tabs_->setCurrentIndex(0);
        showMeasurement(samples_, {});
        elapsed_.start();
        monitor_.start();
        submit("Run", {{"checkId", capabilities_->currentData().toString()}, {"fingerprint", fingerprint_},
                       {"authorized", true}, {"runId", runId_}},
               [this](const auto &response, const auto &error) {
            monitor_.stop();
            running_ = false;
            cancelPending_ = false;
            fingerprint_.clear();
            status_->setText(responseMessage(response, error));
            showRecovery(response.value("status") == "BLOCKED" ? recoveryRoute() : QString{});
            const auto result = response.value("result").toObject();
            const auto benchmark = result.value("benchmark").toObject();
            showResult(samples_, result);
            const auto counts = result.value("counts").toObject();
            QStringList measures;
            if (counts.value("total").isDouble()) {
                measures << copy_("%1 passed · %2 failed · %3 total", "%1 đạt · %2 lỗi · %3 tổng cộng")
                    .arg(counts.value("passed").toInt()).arg(counts.value("failed").toInt()).arg(counts.value("total").toInt());
            }
            if (benchmark.value("medianMs").isDouble()) {
                measures << copy_("Median %1 ms · %2 measured samples", "Trung vị %1 ms · %2 mẫu đã đo")
                    .arg(benchmark.value("medianMs").toDouble(), 0, 'f', 3).arg(benchmark.value("sampleCount").toInt());
            }
            const auto report = result.value("reportPath").toString();
            if (!report.isEmpty())
                measures << copy_("Saved report", "Báo cáo đã lưu") + "  ·  " + report;
            summary_->setText(measures.join(QChar(10)));
            summary_->setVisible(!measures.isEmpty());
            output_->setPlainText(result.isEmpty() ? status_->text() : pretty(result));
            if (runFinished) runFinished(response.value("status").toString("FAIL"), capabilities_->currentText(), runId_);
            controls();
        });
    }

    void observe() {
        if (!running_ || statusPending_ || cancelPending_)
            return;
        statusPending_ = true;
        const auto id = runId_;
        submit("Status", {{"runId", id}}, [this, id](const auto &response, const auto &) {
            statusPending_ = false;
            if (!running_ || cancelPending_ || runId_ != id)
                return;
            const auto result = response.value("result").toObject();
            const auto state = result.value("state").toString();
            if (!state.isEmpty()) {
                cancellable_ = state.compare("running", Qt::CaseInsensitive) == 0;
                status_->setText(copy_("Run %1 · %2 · %3 s", "Lượt chạy %1 · %2 · %3 giây")
                    .arg(id.left(8), state).arg(elapsed_.elapsed() / 1000));
                controls();
            }
        });
    }

    void cancel() {
        cancelPending_ = true;
        controls();
        status_->setText(copy_("Requesting cancellation…", "Đang yêu cầu hủy…"));
        submit("Cancel", {{"runId", runId_}}, [this](const auto &response, const auto &error) {
            if (!running_)
                return;
            const auto state = response.value("result").toObject().value("state").toString();
            if (state.compare("Cancelling", Qt::CaseInsensitive) != 0) {
                cancelPending_ = false;
                status_->setText(responseMessage(response, error));
                controls();
            } else {
                status_->setText(copy_("Cancellation requested. Waiting for process cleanup.",
                                       "Đã yêu cầu hủy. Đang chờ dọn tiến trình."));
            }
        });
    }

    void resetHistoryDetails() {
        showMeasurement(historySamples_, {});
        if (historyRun_->count())
            historyOutput_->setPlainText(copy_("Select a run to inspect.", "Chọn một lượt chạy để xem kết quả."));
        else
            historyOutput_->setPlainText(history_.isEmpty()
                ? copy_("No saved runs for this operation.", "Chưa có lượt chạy nào được lưu cho thao tác này.")
                : copy_("No recent runs match the filter.", "Không có lượt chạy gần đây khớp với bộ lọc."));
    }

    void addHistoryRun(QComboBox *list, const QJsonObject &run) {
        const auto id = run.value("runId").toString();
        const auto title = QString("%1  ·  %2  ·  %3").arg(
            run.value("status").toString(), run.value("checkId").toString(), id.left(8));
        list->addItem(title, id);
        list->setItemData(list->count() - 1, id + '\n' + run.value("revision").toString(), Qt::ToolTipRole);
    }

    void updateHistoryRuns() {
        const QSignalBlocker block(historyRun_);
        const auto previous = historyRun_->currentData().toString();
        const auto filter = historySearch_->text().trimmed();
        historyRun_->clear();
        for (const auto &run : history_) {
            const auto searchable = QStringList{run.value("status").toString(), run.value("checkId").toString(),
                run.value("revision").toString(), run.value("runId").toString()}.join(' ');
            if (searchable.contains(filter, Qt::CaseInsensitive))
                addHistoryRun(historyRun_, run);
        }
        const auto index = historyRun_->findData(selectedHistoryRun_);
        historyRun_->setCurrentIndex(index >= 0 ? index : 0);
        if (historyRun_->currentData().toString() != previous || previous.isEmpty())
            resetHistoryDetails();
        controls();
    }

    void replaceHistory(const QJsonArray &entries) {
        if (historyPayload_ == entries) return;
        historyPayload_ = entries;
        history_.clear();
        for (const auto &item : entries) {
            const auto run = item.toObject();
            const bool measurement = run.value("kind") == "software-benchmark" || run.value("checkId") == "rust-benchmark"
                || !run.value("benchmark").toObject().isEmpty();
            if (!run.value("runId").toString().isEmpty() && measurement == benchmark_)
                history_.append(run);
        }
        if (compareBase_) {
            const QSignalBlocker block(compareBase_);
            const auto baseline = compareBase_->currentData();
            compareBase_->clear();
            for (const auto &run : history_)
                addHistoryRun(compareBase_, run);
            const auto index = compareBase_->findData(baseline);
            compareBase_->setCurrentIndex(index >= 0 ? index : 0);
        }
        updateHistoryRuns();
    }

    void historyAction(const QString &action, QJsonObject request = {}) {
        if (action == "History") ++historyGeneration_;
        historyBusy_ = true;
        historyStatus_->show();
        historyStatus_->setText(copy_("Reading run history…", "Đang đọc lịch sử lượt chạy…"));
        controls();
        if (action != "History")
            request.insert("runId", historyRun_->currentData().toString());
        submit(action, request, [this, action](const auto &response, const auto &error) {
            const auto result = response.value("result").toObject();
            historyStatus_->setText(responseMessage(response, error));
            if (action == "History" && response.value("status") == "PASS") {
                replaceHistory(result.value("runs").toArray());
            } else if (action == "Export" && response.value("status") == "PASS") {
                const auto report = result.value("report").toObject();
                const auto id = historyRun_->currentData().toString();
                const auto source = std::find_if(history_.cbegin(), history_.cend(), [&id](const auto &run) {
                    return run.value("runId") == id;
                });
                if (id.isEmpty() || report.value("runId") != id) {
                    historyStatus_->setText(copy_("The selected report could not be read.", "Không thể đọc báo cáo đã chọn."));
                    historyBusy_ = false;
                    controls();
                    return;
                }
                const auto path = chooseReportExportPath(this, copy_("Export report", "Xuất báo cáo"),
                    copy_("JSON reports (*.json)", "Báo cáo JSON (*.json)"), "json");
                if (path.isEmpty()) {
                    historyStatus_->setText(copy_("Export cancelled.", "Đã hủy xuất báo cáo."));
                } else if (QFileInfo(path).suffix().compare("json", Qt::CaseInsensitive) != 0 ||
                           (source != history_.cend() && reportExportOverwritesSource(path, source->value("reportPath").toString()))) {
                    historyStatus_->setText(copy_("Choose a different JSON file from the source report.",
                                           "Hãy chọn tệp JSON khác với báo cáo gốc."));
                } else {
                    QSaveFile file(path);
                    const auto contents = QJsonDocument(report).toJson();
                    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit())
                        historyStatus_->setText(copy_("The report could not be exported.", "Không thể xuất báo cáo."));
                    else
                        historyStatus_->setText(copy_("Report exported.", "Đã xuất báo cáo."));
                }
            } else {
                showResult(historySamples_, result);
                historyOutput_->setPlainText(result.isEmpty() ? historyStatus_->text() : pretty(result));
            }
            historyBusy_ = false;
            controls();
        });
    }

    DashboardConnection source_;
    Copy copy_;
    QHash<QString, QString> translations_;
    bool benchmark_;
    QSettings &preferences_;
    QTimer monitor_;
    QElapsedTimer elapsed_;
    QString fingerprint_;
    QString runId_;
    QString selectedHistoryRun_;
    QList<QJsonObject> history_;
    QJsonArray historyPayload_;
    QString lastCapabilityOutput_;
    WorkspaceRepository deferredRepository_;
    bool backgroundDiscovering_ = false;
    unsigned discoveryGeneration_ = 0;
    unsigned historyGeneration_ = 0;
    bool busy_ = false;
    bool historyBusy_ = false;
    bool running_ = false;
    bool cancelPending_ = false;
    bool cancellable_ = false;
    bool statusPending_ = false;
    QLineEdit *repository_ = nullptr;
    QLineEdit *revision_ = nullptr;
    QLineEdit *engine_ = nullptr;
    QLineEdit *productProfile_ = nullptr;
    QLineEdit *historySearch_ = nullptr;
    QComboBox *capabilities_ = nullptr;
    QComboBox *historyRun_ = nullptr;
    QComboBox *compareBase_ = nullptr;
    QLabel *status_ = nullptr;
    QPlainTextEdit *output_ = nullptr;
    QPlainTextEdit *historyOutput_ = nullptr;
    QLabel *historyStatus_ = nullptr;
    QLabel *context_ = nullptr;
    QSplitter *benchmarkSplit_ = nullptr;
    QPushButton *recovery_ = nullptr;
    QString recoveryRoute_;
    QTabWidget *tabs_ = nullptr;
    QLabel *summary_ = nullptr;
    QVBoxLayout *samples_ = nullptr;
    QVBoxLayout *historySamples_ = nullptr;
    QPushButton *discover_ = nullptr;
    QPushButton *preview_ = nullptr;
    QPushButton *run_ = nullptr;
    QPushButton *cancel_ = nullptr;
    QPushButton *historyLoad_ = nullptr;
    QPushButton *historyOpen_ = nullptr;
    QPushButton *historyWrite_ = nullptr;
    QPushButton *compare_ = nullptr;
    QPushButton *trend_ = nullptr;
};

} // namespace

QString chooseReportExportPath(QWidget *owner, const QString &title, const QString &filter, const QString &suffix)
{
    QFileDialog dialog(owner, title, {}, filter);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(suffix);
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty()) return {};
    return dialog.selectedFiles().first();
}

bool reportExportOverwritesSource(const QString &destination, const QString &reportPath)
{
    if (reportPath.isEmpty()) return false;
    const auto resolved = QFileInfo(destination).canonicalFilePath();
    return !resolved.isEmpty() && resolved.compare(QFileInfo(reportPath).canonicalFilePath(), Qt::CaseInsensitive) == 0;
}

void requestVerification(QWidget *owner, const DashboardConnection &source, const DashboardConnection &target,
                         bool vietnamese, const QString &action, const QJsonObject &request, WorkspaceReply reply)
{
    invoke(owner, source, Copy{vietnamese}, Workflow::verification, action, request, {}, std::move(reply), target);
}

QWidget *makePlanningWorkspace(const DashboardConnection &connection, bool vietnamese, QSettings &preferences, QWidget *parent)
{
    return new PlanningWorkspace(connection, Copy{vietnamese}, preferences, parent);
}

void focusPlanningRecord(QWidget *workspace, const QString &id)
{
    if (auto *planning = dynamic_cast<PlanningWorkspace *>(workspace))
        planning->focusRecord(id);
}

void retranslatePlanningWorkspace(QWidget *workspace, bool vietnamese)
{
    for (auto *child : workspace->findChildren<QWidget *>(QString{}, Qt::FindDirectChildrenOnly))
        if (auto *planning = dynamic_cast<PlanningWorkspace *>(child)) planning->retranslate(vietnamese);
    if (auto *archive = workspace->findChild<QPushButton *>("legacyTaskRecords"))
        archive->setText(Copy{vietnamese}("Browse historical task records", "Xem hồ sơ nhiệm vụ lịch sử"));
}

class ProgressView final : public QWidget {
public:
    using QWidget::QWidget;
    std::function<void(bool)> retranslate;
    std::function<void()> refresh;
};

void retranslateProgressView(QWidget *view, bool vietnamese)
{
    if (auto *progress = dynamic_cast<ProgressView *>(view))
        progress->retranslate(vietnamese);
}

void refreshProgressView(QWidget *view)
{
    if (auto *progress = dynamic_cast<ProgressView *>(view)) progress->refresh();
}

QWidget *makeProgressView(const DashboardConnection &connection, bool vietnamese, QWidget *parent)
{
    const auto copy = std::make_shared<Copy>(Copy{vietnamese});
    auto *view = new ProgressView(parent);
    view->setObjectName("progressView");
    auto *root = new QVBoxLayout(view);
    auto *body = new QVBoxLayout(card(root));
    auto *toolbar = new QHBoxLayout;
    auto *search = new QLineEdit;
    search->setObjectName("progressSearch");
    search->setPlaceholderText((*copy)("Search development updates", "Tìm cập nhật phát triển"));
    search->setAccessibleName(search->placeholderText());
    toolbar->addWidget(search, 1);
    auto *refresh = button(toolbar, (*copy)("Refresh progress", "Làm mới tiến độ"), "progressRefresh");
    body->addLayout(toolbar);

    auto *filters = new QGridLayout;
    int fieldIndex = 0;
    const auto filter = [filters, &fieldIndex](const QString &label, const char *name) {
        auto *field = new QComboBox;
        field->setObjectName(name);
        field->setAccessibleName(label);
        field->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        field->setMinimumContentsLength(10);
        const int column = (fieldIndex % 2) * 2;
        const int row = fieldIndex++ / 2;
        auto *labelWidget = caption(label, "meta");
        labelWidget->setBuddy(field);
        filters->addWidget(labelWidget, row, column);
        filters->addWidget(field, row, column + 1);
        filters->setColumnStretch(column + 1, 1);
        return field;
    };
    auto *repository = filter((*copy)("Repository", "Kho mã"), "progressRepository");
    auto *plan = filter((*copy)("Plan", "Kế hoạch"), "progressPlan");
    auto *period = filter((*copy)("Date", "Ngày"), "progressPeriod");
    period->addItem((*copy)("Any date", "Mọi ngày"));
    period->addItem((*copy)("Last 7 days", "7 ngày qua"), 7);
    period->addItem((*copy)("Last 30 days", "30 ngày qua"), 30);
    auto *verdict = filter((*copy)("Status", "Trạng thái"), "progressStatusFilter");
    verdict->addItem((*copy)("All statuses", "Mọi trạng thái"));
    const Fields states{{"in-progress", (*copy)("In progress", "Đang thực hiện")},
        {"blocked", (*copy)("Blocked", "Bị chặn")}, {"implemented", (*copy)("Implemented", "Đã triển khai")},
        {"verified", (*copy)("Verified", "Đã kiểm chứng")}};
    for (const auto &[value, label] : states)
        verdict->addItem(label, value);
    body->addLayout(filters);

    auto *status = caption({});
    status->setObjectName("progressStatus");
    body->addWidget(status);
    auto *updates = new QListWidget;
    updates->setObjectName("progressUpdates");
    updates->setAccessibleName((*copy)("Dated development updates", "Cập nhật phát triển theo ngày"));
    updates->setMinimumHeight(130);
    updates->setMaximumHeight(200);
    body->addWidget(updates);
    updates->hide();
    auto *detailFrame = card(body);
    auto *detail = new QVBoxLayout(detailFrame);
    root->addStretch();

    const auto identity = [](const QJsonObject &row) {
        return row.value("planId").toString() + '/' + row.value("entry").toObject().value("id").toString();
    };
    const auto showDetails = [copy, updates, detailFrame, detail] {
        while (auto *item = detail->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        const auto *selected = updates->currentItem();
        detailFrame->setVisible(selected);
        if (!selected)
            return;
        const auto row = selected->data(Qt::UserRole).toJsonObject();
        const auto entry = row.value("entry").toObject();
        detail->addWidget(caption(entry.value("summary").toString(), "panelTitle"));
        const auto addValue = [detail](const QString &label, const QString &value) {
            if (!value.isEmpty())
                detail->addWidget(caption(label + "  ·  " + value));
        };
        addValue((*copy)("Plan revision", "Phiên bản kế hoạch"), QString::number(row.value("revisionNumber").toInt()));
        addValue((*copy)("Reported commit", "Commit đã ghi nhận"), entry.value("repositoryRevision").toString());
        addValue((*copy)("Checkpoint", "Checkpoint"), entry.value("checkpointKey").toString());
        for (const auto &[key, label] : Fields{{"changes", (*copy)("Changes", "Thay đổi")},
               {"decisions", (*copy)("Decisions", "Quyết định")}, {"blockers", (*copy)("Blockers", "Vướng mắc")}}) {
            QStringList lines;
            for (const auto &line : entry.value(key).toArray())
                lines << line.toString();
            addValue(label, lines.join("\n"));
        }
        for (const auto &observation : row.value("evidence").toArray()) {
            const auto evidence = observation.toObject();
            const auto applicability = evidence.value("applicable").toBool()
                ? (*copy)("matches current criterion basis", "khớp cơ sở của tiêu chí hiện tại")
                : (*copy)("historical observation", "quan sát lịch sử");
            detail->addWidget(caption(evidence.value("criterionId").toString() + "  ·  "
                + evidence.value("result").toString() + "  ·  " + applicability + "  ·  "
                + (*copy)("reported by contributor", "do người thực hiện ghi nhận")));
            detail->addWidget(caption(evidence.value("observation").toString()));
            addValue((*copy)("Declared artifact", "Tệp bằng chứng đã khai báo"), evidence.value("artifact").toString());
            addValue("SHA-256", evidence.value("sha256").toString());
        }
    };
    QObject::connect(updates, &QListWidget::currentItemChanged, view, showDetails);
    showDetails();

    struct Observation {
        QList<QJsonObject> rows;
        QString notice;
        bool loaded = false;
    };
    const auto observation = std::make_shared<Observation>();
    const auto render = [copy, observation, search, repository, plan, period, verdict, status, updates, identity, showDetails] {
        const auto *last = updates->currentItem();
        const auto previous = last ? identity(last->data(Qt::UserRole).toJsonObject()) : QString{};
        const auto query = search->text().trimmed();
        const auto repositoryFilter = repository->currentData();
        const auto planFilter = plan->currentData();
        const auto statusFilter = verdict->currentData();
        const int days = period->currentData().toInt();
        const auto earliest = QDateTime::currentDateTimeUtc().addDays(1 - days).date().toString(Qt::ISODate);
        const QSignalBlocker block(updates);
        updates->clear();
        int restore = -1;
        for (const auto &row : observation->rows) {
            const auto entry = row.value("entry").toObject();
            const auto planId = row.value("planId").toString();
            const auto repositoryName = row.value("repository").toString();
            const auto recordedAt = row.value("recordedAt").toString();
            const auto state = entry.value("status").toString();
            if ((repositoryFilter.isValid() && repositoryName != repositoryFilter.toString())
                || (planFilter.isValid() && planId != planFilter.toString())
                || (statusFilter.isValid() && state != statusFilter.toString())
                || (days && recordedAt.left(10) < earliest))
                continue;
            QStringList searchable{planId, repositoryName, entry.value("summary").toString()};
            for (const auto *key : {"changes", "decisions", "blockers"})
                for (const auto &line : entry.value(key).toArray())
                    searchable << line.toString();
            for (const auto &value : row.value("evidence").toArray()) {
                const auto evidence = value.toObject();
                searchable << evidence.value("criterionId").toString() << evidence.value("observation").toString()
                           << evidence.value("artifact").toString();
            }
            if (!query.isEmpty() && !searchable.join('\n').contains(query, Qt::CaseInsensitive))
                continue;
            auto *item = new QListWidgetItem(recordedAt.left(10) + "  ·  " + planId + "  ·  "
                + verdict->itemText(verdict->findData(state)) + "  ·  " + entry.value("summary").toString().simplified(), updates);
            item->setData(Qt::UserRole, row);
            if (identity(row) == previous)
                restore = updates->count() - 1;
        }
        updates->setCurrentRow(updates->count() ? qMax(0, restore) : -1);
        updates->setVisible(updates->count() > 0);
        showDetails();
        const auto matches = updates->count()
            ? (*copy)("%1 dated updates", "%1 cập nhật theo ngày").arg(updates->count())
            : (*copy)("No matching development updates.", "Không có cập nhật phát triển phù hợp.");
        status->setText(!observation->loaded ? observation->notice : observation->notice.isEmpty() ? matches
                        : (*copy)("%1  ·  %2", "%1  ·  %2").arg(matches, observation->notice));
    };
    QObject::connect(search, &QLineEdit::textChanged, view, render);
    for (auto *field : {repository, plan, period, verdict})
        QObject::connect(field, &QComboBox::currentIndexChanged, view, render);

    const auto read = [view, connection, copy, observation, repository, plan, refresh, render] {
        refresh->setEnabled(false);
        observation->notice = (*copy)("Reading progress…", "Đang đọc tiến độ…");
        render();
        invoke(view, connection, *copy, Workflow::planning, "List", {}, {},
               [copy, observation, repository, plan, refresh, render](const auto &response, const auto &error) {
            refresh->setEnabled(true);
            if (response.value("status") != "PASS") {
                const auto message = responseMessage(response, error);
                observation->notice = observation->loaded
                    ? (*copy)("Previous observation · %1", "Quan sát trước · %1").arg(message) : message;
                render();
                return;
            }
            observation->loaded = true;
            observation->notice.clear();
            observation->rows.clear();
            QMap<QString, QString> repositories;
            QMap<QString, QString> plans;
            const auto result = response.value("result").toObject();
            for (const auto &value : result.value("progress").toArray()) {
                const auto row = value.toObject();
                const auto name = row.value("repository").toString();
                const auto id = row.value("planId").toString();
                repositories.insert(name, name.isEmpty() ? (*copy)("Organization-wide", "Toàn tổ chức") : name);
                plans.insert(id, id);
                observation->rows.append(row);
            }
            std::stable_sort(observation->rows.begin(), observation->rows.end(), [](const auto &left, const auto &right) {
                return left.value("recordedAt").toString() > right.value("recordedAt").toString();
            });
            const auto loadOptions = [](QComboBox *field, const QString &all, const QMap<QString, QString> &options) {
                const QSignalBlocker block(field);
                const auto selected = field->currentData();
                field->clear();
                field->addItem(all);
                for (auto item = options.cbegin(); item != options.cend(); ++item)
                    field->addItem(item.value(), item.key());
                field->setCurrentIndex(selected.isValid() ? qMax(0, field->findData(selected)) : 0);
            };
            loadOptions(repository, (*copy)("All repositories", "Mọi kho mã"), repositories);
            loadOptions(plan, (*copy)("All plans", "Mọi kế hoạch"), plans);
            render();
        });
    };
    view->retranslate = [copy, search, refresh, repository, plan, period, verdict, updates, render](bool localized) {
        copy->vietnamese = localized;
        search->setPlaceholderText((*copy)("Search development updates", "Tìm cập nhật phát triển"));
        search->setAccessibleName(search->placeholderText());
        refresh->setText((*copy)("Refresh progress", "Làm mới tiến độ"));
        const auto relabel = [view = search->parentWidget()](QComboBox *field, const QString &title, const QString &all) {
            field->setAccessibleName(title);
            if (field->count()) field->setItemText(0, all);
            for (auto *label : view->findChildren<QLabel *>()) {
                if (label->buddy() == field) label->setText(title);
            }
        };
        relabel(repository, (*copy)("Repository", "Kho mã"), (*copy)("All repositories", "Mọi kho mã"));
        relabel(plan, (*copy)("Plan", "Kế hoạch"), (*copy)("All plans", "Mọi kế hoạch"));
        relabel(period, (*copy)("Date", "Ngày"), (*copy)("Any date", "Mọi ngày"));
        relabel(verdict, (*copy)("Status", "Trạng thái"), (*copy)("All statuses", "Mọi trạng thái"));
        period->setItemText(1, (*copy)("Last 7 days", "7 ngày qua"));
        period->setItemText(2, (*copy)("Last 30 days", "30 ngày qua"));
        verdict->setItemText(verdict->findData("in-progress"), (*copy)("In progress", "Đang thực hiện"));
        verdict->setItemText(verdict->findData("blocked"), (*copy)("Blocked", "Bị chặn"));
        verdict->setItemText(verdict->findData("implemented"), (*copy)("Implemented", "Đã triển khai"));
        verdict->setItemText(verdict->findData("verified"), (*copy)("Verified", "Đã kiểm chứng"));
        if (const int index = repository->findData(QString{}); index > 0)
            repository->setItemText(index, (*copy)("Organization-wide", "Toàn tổ chức"));
        updates->setAccessibleName((*copy)("Dated development updates", "Cập nhật phát triển theo ngày"));
        render();
    };
    view->refresh = [refresh, read] { if (refresh->isEnabled()) read(); };
    QObject::connect(refresh, &QPushButton::clicked, view, view->refresh);
    QTimer::singleShot(0, view, read);
    return view;
}

VerificationWorkspace *makeVerificationWorkspace(const DashboardConnection &connection, bool vietnamese, bool benchmark,
                                                  QSettings &preferences, QWidget *parent)
{
    return new VerificationPage(connection, Copy{vietnamese}, benchmark, preferences, parent);
}
