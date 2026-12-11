#include "dashboard.h"
#include "dashboard_pages.h"
#include "dashboard_settings.h"
#include "dashboard_workflow.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFrame>
#include <QHeaderView>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextFragment>
#include <QVBoxLayout>

#include <array>
#include <utility>

namespace {
struct Page {
    const char *query;
    const char *english;
    const char *vietnamese;
};

constexpr std::array pages{
    Page{"Overview","Dashboard","Tổng quan"},
    Page{"Repositories","Repositories","Kho mã"},
    Page{"Roadmap","Roadmap & Plans","Lộ trình và kế hoạch"},
    Page{"Tasks","Tasks","Nhiệm vụ"},
    Page{"Progress","Progress & Changelog","Tiến độ và nhật ký"},
    Page{"Continuity","Task Continuity","Tiếp nối nhiệm vụ"},
    Page{"Quality","Testing","Kiểm thử"},
    Page{"Benchmark","Benchmark","Đo kiểm"},
    Page{"Evidence","Reports & Evidence","Báo cáo và bằng chứng"},
    Page{"Rules","Rules & Skills","Quy tắc và kỹ năng"},
    Page{"Archive","Archive","Lưu trữ"},
    Page{"Settings","Settings","Cài đặt"},
};

QLabel *plainLabel(const char *name = "")
{
    auto *label = new QLabel;
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QScrollArea *scrollingPage()
{
    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->viewport()->setObjectName("dashboardViewport");
    area->viewport()->setAttribute(Qt::WA_StyledBackground);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setSizeAdjustPolicy(QAbstractScrollArea::AdjustIgnored);
    return area;
}

QString textValue(const QJsonValue &value)
{
    if (value.isObject())
        return QString::fromUtf8(QJsonDocument(value.toObject()).toJson());
    if (value.isArray())
        return QString::fromUtf8(QJsonDocument(value.toArray()).toJson());
    return value.toVariant().toString();
}

QJsonValue payload(const QJsonObject &section)
{
    const auto data = section.value("data");
    const auto object = data.toObject();
    return object.contains("schemaVersion") && object.contains("result") ? object.value("result") : data;
}

QString shortened(const QString &revision)
{
    return revision.isEmpty() ? QStringLiteral("—") : revision.left(12);
}

class LocalTextDocument final : public QTextDocument {
public:
    using QTextDocument::QTextDocument;

protected:
    QVariant loadResource(int type, const QUrl &) override
    {
        // Pinned Markdown may contain image syntax. Never resolve its resource URLs.
        if (type == QTextDocument::ImageResource) {
            QImage placeholder(1, 1, QImage::Format_ARGB32_Premultiplied);
            placeholder.fill(Qt::transparent);
            return placeholder;
        }
        return {};
    }
};

class DocumentBrowser final : public QTextBrowser {
public:
    DocumentBrowser()
    {
        setOpenLinks(false);
        setOpenExternalLinks(false);
        setDocument(new LocalTextDocument(this));
        setUndoRedoEnabled(false);
        document()->setDocumentMargin(12);
    }

    void markdown(const QString &source)
    {
        document()->setMarkdown(source, QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) | QTextDocument::MarkdownNoHTML);
        // Local documents are shown as content. Links have no implicit navigation authority.
        QList<QPair<int,int>> links;
        for (auto block = document()->begin(); block.isValid(); block = block.next()) {
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const auto fragment = it.fragment();
                if (fragment.isValid() && fragment.charFormat().isAnchor())
                    links.append({fragment.position(), fragment.length()});
            }
        }
        for (const auto &link : links) {
            QTextCursor cursor(document());
            cursor.setPosition(link.first);
            cursor.setPosition(link.first + link.second, QTextCursor::KeepAnchor);
            QTextCharFormat style;
            style.setAnchor(false);
            style.setAnchorHref({});
            style.setFontUnderline(false);
            style.setForeground(palette().brush(QPalette::Text));
            cursor.mergeCharFormat(style);
        }
        moveCursor(QTextCursor::Start);
    }

};

QIcon navigationIcon(int index, const QColor &ink)
{
    QPixmap image(40, 40);
    image.setDevicePixelRatio(2);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(ink, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const auto line = [&](qreal x, qreal y, qreal endX, qreal endY) {
        painter.drawLine(QPointF(x, y), QPointF(endX, endY));
    };
    switch (index) {
    case 0:
        for (int y : {3, 11})
            for (int x : {3, 11})
                painter.drawRoundedRect(QRectF(x, y, 6, 6), 1, 1);
        break;
    case 1:
        painter.drawRoundedRect(QRectF(2.5, 5, 15, 11), 2, 2);
        line(3, 8.5, 17, 8.5); line(4, 5, 7, 3);
        break;
    case 2:
        line(5, 2.5, 5, 17.5); line(9, 5, 17, 5); line(9, 10, 14, 10); line(9, 15, 17, 15);
        for (int y : {5, 10, 15}) {
            painter.setBrush(ink);
            painter.drawEllipse(QPointF(5, y), 1.2, 1.2);
        }
        break;
    case 3:
        painter.drawRoundedRect(QRectF(4, 3, 13, 14), 2, 2);
        line(7, 7, 9, 9); line(9, 9, 13, 6); line(7, 12.5, 13.5, 12.5);
        break;
    case 4:
        painter.drawRoundedRect(QRectF(3, 6, 14, 10), 3, 3);
        line(10, 3, 10, 6); line(7, 10, 7, 11); line(13, 10, 13, 11);
        break;
    case 5:
        painter.drawArc(QRectF(3.3, 3.3, 13, 13), 30 * 16, 295 * 16);
        line(16.5, 4, 16.5, 8); line(16.5, 8, 12.5, 8);
        break;
    case 6:
        painter.drawEllipse(QRectF(3, 3, 14, 14));
        line(6.5, 10, 9, 12.5); line(9, 12.5, 13.5, 7.5);
        break;
    case 7:
        line(3, 16.5, 17, 16.5); line(5, 13, 5, 9); line(10, 13, 10, 5); line(15, 13, 15, 7);
        break;
    case 8:
        painter.drawRoundedRect(QRectF(4, 2.5, 12, 15), 1.7, 1.7);
        for (int y : {7, 10, 13}) line(7, y, 13, y);
        break;
    case 9:
        painter.drawRoundedRect(QRectF(2.5, 4, 7.5, 12), 1, 1);
        painter.drawRoundedRect(QRectF(10, 4, 7.5, 12), 1, 1);
        break;
    case 10:
        painter.drawRoundedRect(QRectF(3.5, 7, 13, 10), 1.3, 1.3);
        painter.drawRoundedRect(QRectF(2.5, 3.5, 15, 4), 1, 1);
        line(8, 11, 12, 11);
        break;
    default:
        painter.drawEllipse(QRectF(3.5, 3.5, 13, 13));
        painter.drawEllipse(QRectF(7.5, 7.5, 5, 5));
        line(10, 1.5, 10, 3.5); line(10, 16.5, 10, 18.5);
        line(1.5, 10, 3.5, 10); line(16.5, 10, 18.5, 10);
    }
    return QIcon(image);
}
}

Dashboard::Dashboard(DashboardConnection connection, QSettings &preferences, QWidget *parent)
    : QMainWindow(parent), connection_(std::move(connection)), preferences_(preferences)
{
    vietnamese_ = preferences_.value("vietnamese", false).toBool();
    light_ = preferences_.value("light", true).toBool();
    compact_ = preferences_.value("compact", false).toBool();
    fontSize_ = qBound(9, preferences_.value("fontSize", 10).toInt(), 12);
    const auto automatic = preferences_.value("autoRefresh", true).toBool();
    setWindowTitle("CIRNET Dashboard");
    resize(1360, 840);
    setMinimumSize(760, 520);

    auto *root = new QWidget;
    root->setObjectName("canvas");
    auto *layout = new QHBoxLayout(root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    setCentralWidget(root);

    rail_ = new QFrame;
    rail_->setObjectName("rail");
    auto *railLayout = new QVBoxLayout(rail_);
    railLayout->setContentsMargins(12, 15, 12, 13);
    railLayout->setSpacing(16);
    auto *identity = new QHBoxLayout;
    brand_ = plainLabel("brand");
    brand_->setText("CIRNET");
    collapse_ = new QPushButton;
    collapse_->setObjectName("collapse");
    collapse_->setFixedWidth(34);
    identity->addWidget(brand_, 1);
    identity->addWidget(collapse_);
    railLayout->addLayout(identity);
    navigation_ = new QListWidget;
    navigation_->setObjectName("navigation");
    navigation_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation_->setIconSize({18, 18});
    for (size_t index = 0; index < pages.size(); ++index)
        navigation_->addItem(new QListWidgetItem);
    railLayout->addWidget(navigation_, 1);
    layout->addWidget(rail_);

    auto *workspace = new QWidget;
    auto *main = new QVBoxLayout(workspace);
    main->setContentsMargins(22, 17, 22, 13);
    main->setSpacing(11);
    layout->addWidget(workspace, 1);
    auto *bar = new QHBoxLayout;
    heading_ = plainLabel("heading");
    heading_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    refresh_ = new QPushButton;
    refresh_->setObjectName("refresh");
    bar->addWidget(heading_, 1);
    bar->addWidget(refresh_);
    main->addLayout(bar);
    source_ = plainLabel("source");
    source_->setWordWrap(true);
    source_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    main->addWidget(source_);
    status_ = plainLabel("availability");
    status_->setWordWrap(true);
    main->addWidget(status_);
    notice_ = plainLabel("notice");
    notice_->setWordWrap(true);
    notice_->hide();
    main->addWidget(notice_);

    surface_ = new QStackedWidget;
    surface_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    dataPage_ = scrollingPage();
    settings_ = new DashboardSettings(connection_, light_, vietnamese_, fontSize_, automatic);
    recordsPage_ = makeRecordWorkspace();
    surface_->addWidget(dataPage_);
    surface_->addWidget(recordsPage_);
    surface_->addWidget(settings_);
    main->addWidget(surface_, 1);

    connect(navigation_, &QListWidget::currentRowChanged, this, &Dashboard::showPage);
    connect(collapse_, &QPushButton::clicked, this, [this] {
        compact_ = rail_->width() > 70;
        preferences_.setValue("compact", compact_);
        adaptLayout();
    });
    connect(refresh_, &QPushButton::clicked, this, [this] {
        if (requestState_ == RequestState::loading)
            stopRefresh();
        else
            refresh();
    });
    connect(new QShortcut(QKeySequence("Ctrl+B"), this), &QShortcut::activated, collapse_, &QPushButton::click);
    connect(new QShortcut(QKeySequence::Refresh, this), &QShortcut::activated, this, [this] {
        if (refresh_->isVisible())
            refresh_->click();
    });
    connect(new QShortcut(QKeySequence::Find, this), &QShortcut::activated, this, [this] {
        if (filter_->isVisible()) {
            filter_->setFocus();
            filter_->selectAll();
        }
    });
    connect(settings_, &DashboardSettings::applyRequested, this, &Dashboard::applySettings);
    connect(&client_, &CoreClient::completed, this, &Dashboard::receivePage);
    connect(&detailClient_, &CoreClient::completed, this, &Dashboard::receiveDetail);
    refreshTimer_.setInterval(60000);
    connect(&refreshTimer_, &QTimer::timeout, this, [this] {
        if (isVisible() && isActiveWindow() && !isMinimized())
            refresh();
    });
    if (automatic)
        refreshTimer_.start();
    noticeTimer_.setSingleShot(true);
    connect(&noticeTimer_, &QTimer::timeout, notice_, &QWidget::hide);
    applyAppearance();
    navigation_->setCurrentRow(0);
    adaptLayout();
}

QWidget *Dashboard::makeRecordWorkspace()
{
    auto *body = new QWidget;
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(11);
    auto *toolbar = new QHBoxLayout;
    filter_ = new QLineEdit;
    filter_->setObjectName("filter");
    filter_->setClearButtonEnabled(true);
    stateFilter_ = new QComboBox;
    stateFilter_->setObjectName("taskStateFilter");
    stateFilter_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    stateFilter_->setMinimumContentsLength(13);
    recordCount_ = plainLabel("meta");
    inspectorToggle_ = new QPushButton;
    inspectorToggle_->setObjectName("toggleInspector");
    toolbar->addWidget(filter_, 1);
    toolbar->addWidget(stateFilter_);
    toolbar->addWidget(recordCount_);
    toolbar->addWidget(inspectorToggle_);
    layout->addLayout(toolbar);

    recordsSplit_ = new QSplitter(Qt::Horizontal);
    recordsSplit_->setChildrenCollapsible(false);
    recordsSplit_->setHandleWidth(9);
    layout->addWidget(recordsSplit_, 1);
    recordLists_ = new QStackedWidget;
    recordLists_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    table_ = new QTableWidget(0, 2);
    table_->setObjectName("records");
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setShowGrid(false);
    table_->setWordWrap(false);
    table_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    table_->verticalHeader()->hide();
    table_->verticalHeader()->setDefaultSectionSize(40);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    documents_ = new QListWidget;
    documents_->setObjectName("documents");
    documents_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    documents_->setUniformItemSizes(true);
    recordLists_->addWidget(table_);
    recordLists_->addWidget(documents_);
    recordsSplit_->addWidget(recordLists_);

    inspector_ = new QFrame;
    inspector_->setObjectName("panel");
    inspector_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    auto *panel = new QVBoxLayout(inspector_);
    panel->setContentsMargins(13, 13, 13, 12);
    panel->setSpacing(6);
    recordHeading_ = plainLabel("panelTitle");
    recordHeading_->setWordWrap(true);
    recordMeta_ = plainLabel("meta");
    recordMeta_->setWordWrap(true);
    recordMeta_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    panel->addWidget(recordHeading_);
    panel->addWidget(recordMeta_);
    detail_ = new DocumentBrowser;
    detail_->setObjectName("detail");
    panel->addWidget(detail_, 1);

    auto *actions = new QHBoxLayout;
    actions->addStretch(1);
    related_ = new QPushButton;
    related_->setObjectName("related");
    taskOperations_ = new QPushButton;
    taskOperations_->setObjectName("taskOperations");

    actions->addWidget(related_);
    actions->addWidget(taskOperations_);
    panel->addLayout(actions);
    recordsSplit_->addWidget(inspector_);
    recordsSplit_->setStretchFactor(0, 6);
    recordsSplit_->setStretchFactor(1, 5);
    recordsSplit_->setSizes({610, 500});

    connect(filter_, &QLineEdit::textChanged, this, &Dashboard::fillRecords);
    connect(stateFilter_, &QComboBox::currentIndexChanged, this, &Dashboard::fillRecords);
    connect(table_, &QTableWidget::currentCellChanged, this, [this](int row) { selectRecord(row); });
    connect(table_, &QTableWidget::cellDoubleClicked, this, [this] { openRecord(); });
    connect(documents_, &QListWidget::currentRowChanged, this, &Dashboard::selectRecord);
    connect(documents_, &QListWidget::itemActivated, this, [this] { openRecord(); });
    connect(related_, &QPushButton::clicked, this, &Dashboard::openRecord);
    connect(taskOperations_, &QPushButton::clicked, this, [this] { previewTaskOperation("TaskVerification"); });
    connect(inspectorToggle_, &QPushButton::clicked, this, [this] {
        inspectorHidden_ = !inspectorHidden_;
        inspector_->setVisible(!inspectorHidden_);
        updateChrome();
    });
    return body;
}

QString Dashboard::label(const char *english, const char *vietnamese) const
{
    return QString::fromUtf8(vietnamese_ ? vietnamese : english);
}

QString Dashboard::pageKey() const
{
    const auto index = navigation_->currentRow();
    return index < 0 ? QStringLiteral("Overview") : QString::fromLatin1(pages.at(index).query);
}

bool Dashboard::usesRecords() const
{
    const auto key = pageKey();
    return key == "Tasks" || key == "Rules" || key == "Archive";
}

bool Dashboard::hasConnection() const
{
    return !connection_.repository.isEmpty() && !connection_.revision.isEmpty()
        && !connection_.engine.isEmpty() && !connection_.shell.isEmpty();
}

void Dashboard::showPage(int index)
{
    if (index < 0)
        return;
    client_.cancel();
    detailClient_.cancel();
    requests_.clear();
    activeQuery_.clear();
    failure_.clear();
    homeObservations_.clear();
    homeSupportingUnavailable_ = false;
    requestState_ = RequestState::idle;
    inspectorHidden_ = false;
    inspector_->show();
    selectedId_.clear();
    inspectedId_.clear();
    {
        const QSignalBlocker filterSignals(filter_);
        const QSignalBlocker stateSignals(stateFilter_);
        filter_->clear();
        stateFilter_->clear();
    }
    notice_->hide();
    renderPage();
    refresh();
}

void Dashboard::navigate(const QString &query)
{
    for (int index = 0; index < static_cast<int>(pages.size()); ++index) {
        if (query == QLatin1String(pages.at(index).query)) {
            navigation_->setCurrentRow(index);
            return;
        }
    }
}

void Dashboard::applySettings(const DashboardConnection &connection, bool light, bool vietnamese,
                              int fontSize, bool automatic)
{
    const bool sourceChanged = connection.repository != connection_.repository
        || connection.revision != connection_.revision || connection.engine != connection_.engine
        || connection.shell != connection_.shell || connection.fixture != connection_.fixture
        || connection.profile != connection_.profile;
    connection_ = connection;
    if (sourceChanged)
        responses_.clear();
    light_ = light;
    vietnamese_ = vietnamese;
    fontSize_ = qBound(9, fontSize, 12);
    if (!connection_.fixture) {
        preferences_.setValue("repository", connection_.repository);
        preferences_.setValue("revision", connection_.revision);
        preferences_.setValue("engine", connection_.engine);
        preferences_.setValue("pwsh", connection_.shell);
        preferences_.setValue("profile", connection_.profile);
    }
    preferences_.setValue("light", light_);
    preferences_.setValue("vietnamese", vietnamese_);
    preferences_.setValue("fontSize", fontSize_);
    preferences_.setValue("autoRefresh", automatic);
    preferences_.sync();
    if (automatic)
        refreshTimer_.start();
    else
        refreshTimer_.stop();
    settings_->retranslate(vietnamese_);
    applyAppearance();
    adaptLayout();
    if (sourceChanged && hasConnection())
        navigate("Overview");
    else
        showNotice(label("Preferences saved", "Đã lưu tùy chọn"));
}

void Dashboard::refresh()
{
    if (requestState_ == RequestState::loading || pageKey() == "Settings" || pageKey() == "Progress" || !hasConnection())
        return;

    failure_.clear();
    requests_ = {pageKey()};
    if (pageKey() == "Overview" && !connection_.fixture) {
        homeObservations_.clear();
        homeSupportingUnavailable_ = false;
        requests_ << "Roadmap" << "Evidence" << "Continuity";
    }
    requestState_ = RequestState::loading;
    if (pageKey() == "Overview")
        renderPage();
    else
        updateChrome();
    requestNext();
}

void Dashboard::stopRefresh()
{
    client_.cancel();
    requests_.clear();
    activeQuery_.clear();
    failure_ = label("Refresh cancelled", "Đã hủy làm mới");
    requestState_ = responses_.contains(pageKey()) ? RequestState::stale : RequestState::unavailable;
    updateChrome();
}

void Dashboard::requestNext()
{
    if (requests_.isEmpty()) {
        activeQuery_.clear();
        if (requestState_ == RequestState::loading)
            requestState_ = RequestState::idle;
        updateChrome();
        return;
    }
    activeQuery_ = requests_.takeFirst();
    client_.request(connection_, activeQuery_);
}

void Dashboard::receivePage(const QJsonObject &response, const QString &error)
{
    const auto query = std::exchange(activeQuery_, QString{});
    if (query.isEmpty())
        return;
    if (error.isEmpty()) {
        responses_.insert(query, response);
        if (pageKey() == "Overview" && query != pageKey())
            homeObservations_.insert(query);
        if (query == "Tasks" && taskPreview_) {
            inspectedId_.clear();
            taskPreview_ = false;
        }
    } else if (query == pageKey()) {
        requests_.clear();
        failure_ = error;
        requestState_ = responses_.contains(query) ? RequestState::stale : RequestState::unavailable;
    } else {
        homeSupportingUnavailable_ = true;
    }
    renderPage();
    requestNext();
}

void Dashboard::renderPage()
{
    updateChrome();
    const auto key = pageKey();
    if (key == "Settings") {
        surface_->setCurrentWidget(settings_);
        return;
    }
    if (usesRecords() && hasConnection()) {
        surface_->setCurrentWidget(recordsPage_);
        readRecords();
        return;
    }

    const int previousScroll = dataPage_->verticalScrollBar()->value();
    QWidget *content = nullptr;
    if (hasConnection()) {
        QHash<QString,QJsonObject> current{{key, responses_.value(key)}};
        if (key == "Overview") {
            for (const auto &query : std::as_const(homeObservations_))
                current.insert(query, responses_.value(query));
        }
        if (key == "Progress") {
            content = makeProgressView(connection_, vietnamese_);
        } else {
            auto *observations = makeDashboardPage(key, current, vietnamese_,
            [this](const QString &target) { navigate(target); },
                [this](const QString &query, const QString &record) { requestDetail(query, record, true); });
            if (!connection_.fixture && (key == "Roadmap" || key == "Quality" || key == "Benchmark")) {
                content = new QWidget;
                auto *stack = new QVBoxLayout(content);
                stack->setContentsMargins(0, 0, 0, 0);
                stack->setSpacing(12);
                auto *open = new QPushButton(key == "Roadmap" ? label("Open planning workspace", "Mở không gian kế hoạch")
                    : key == "Quality" ? label("Configure and run tests", "Cấu hình và chạy kiểm thử")
                                       : label("Configure software benchmark", "Cấu hình đo kiểm phần mềm"));
                open->setObjectName("openWorkflow");
                open->setProperty("primary", true);
                stack->addWidget(open, 0, Qt::AlignLeft);
                stack->addWidget(observations);
                connect(open, &QPushButton::clicked, this, [this, key] {
                    auto *dialog = key == "Roadmap" ? makePlanningDialog(connection_, vietnamese_, this)
                        : makeVerificationDialog(connection_, vietnamese_, key == "Benchmark", preferences_, this);
                    dialog->setAttribute(Qt::WA_DeleteOnClose);
                    dialog->open();
                });
            } else if (!connection_.fixture && key == "Evidence") {
                content = new QWidget;
                auto *stack = new QVBoxLayout(content);
                stack->setContentsMargins(0, 0, 0, 0);
                stack->setSpacing(12);
                auto *actions = new QHBoxLayout;
                for (const bool benchmark : {false, true}) {
                    auto *open = new QPushButton(benchmark ? label("Benchmark run reports", "Báo cáo lượt đo kiểm")
                                                          : label("Test run reports", "Báo cáo lượt kiểm thử"));
                    actions->addWidget(open);
                    connect(open, &QPushButton::clicked, this, [this, benchmark] {
                        auto *dialog = makeVerificationDialog(connection_, vietnamese_, benchmark, preferences_, this, true);
                        dialog->setAttribute(Qt::WA_DeleteOnClose);
                        dialog->open();
                    });
                }
                actions->addStretch();
                stack->addLayout(actions);
                stack->addWidget(observations);
            } else {
                content = observations;
            }
        }
    } else {
        content = new QWidget;
        auto *rail = new QVBoxLayout(content);
        rail->setContentsMargins(0, 0, 0, 0);
        auto *setup = new QFrame;
        setup->setObjectName("panel");
        auto *body = new QVBoxLayout(setup);
        body->setContentsMargins(22, 20, 22, 20);
        auto *title = plainLabel("panelTitle");
        title->setText(label("Connect a workspace", "Kết nối không gian làm việc"));
        auto *description = plainLabel("meta");
        description->setText(label("Choose a Rules checkout and trusted local tools to load project data.",
                                   "Chọn checkout Rules và công cụ cục bộ đáng tin cậy để tải dữ liệu dự án."));
        description->setWordWrap(true);
        auto *configure = new QPushButton(label("Open workspace settings", "Mở cài đặt workspace"));
        configure->setObjectName("configureWorkspace");
        configure->setProperty("primary", true);
        body->addWidget(title);
        body->addWidget(description);
        body->addWidget(configure, 0, Qt::AlignLeft);
        connect(configure, &QPushButton::clicked, this, [this] { navigate("Settings"); });
        rail->addWidget(setup);
        rail->addStretch(1);
    }
    if (auto *previous = dataPage_->takeWidget())
        previous->deleteLater();
    content->setObjectName("dashboardContent");
    content->setAttribute(Qt::WA_StyledBackground);
    dataPage_->setWidget(content);
    surface_->setCurrentWidget(dataPage_);
    dataPage_->verticalScrollBar()->setValue(previousScroll);
}

void Dashboard::readRecords()
{
    const auto key = pageKey();
    const bool tasks = key == "Tasks";
    recordLists_->setCurrentWidget(tasks ? static_cast<QWidget *>(table_) : documents_);
    stateFilter_->setVisible(tasks);
    filter_->setPlaceholderText(tasks ? label("Search tasks", "Tìm nhiệm vụ")
                                      : label("Search documents", "Tìm tài liệu"));
    filter_->setAccessibleName(filter_->placeholderText());

    records_.clear();
    recordsUnavailable_.clear();
    const auto sections = responses_.value(key).value("sections").toArray();
    const QString sectionId = tasks ? "Tasks" : key == "Rules" ? "Technical references" : "Imported records";
    QStringList statuses;
    for (const auto &entry : sections) {
        const auto section = entry.toObject();
        const auto id = section.value("id").toString();
        if (id != sectionId && id != key)
            continue;
        if (section.value("status") != "PASS") {
            recordsUnavailable_ = section.value("reason").toString(section.value("status").toString());
            continue;
        }
        const auto value = payload(section);
        const auto items = value.isArray() ? value.toArray() : QJsonArray{value};
        const auto revision = section.value("data").toObject().value("revision").toString();
        for (const auto &item : items) {
            const auto data = item.toObject();
            const auto path = data.value("path").toString();
            auto id = data.value("id").toString();
            if (id.isEmpty())
                id = path;
            if (id.isEmpty())
                continue;
            const auto state = data.value("state").toString();
            if (!state.isEmpty() && !statuses.contains(state))
                statuses.append(state);
            auto title = data.value("title").toString();
            if (title.isEmpty())
                title = path.isEmpty() ? id : path;
            records_.append({id, title, state, revision.isEmpty() ? connection_.revision : revision, data});
        }
    }
    {
        const QSignalBlocker blocker(stateFilter_);
        const auto state = stateFilter_->currentData().toString();
        stateFilter_->clear();
        stateFilter_->addItem(label("All task states", "Mọi trạng thái"), QString{});
        statuses.sort();
        for (const auto &status : statuses)
            stateFilter_->addItem(status, status);
        stateFilter_->setCurrentIndex(qMax(0, stateFilter_->findData(state)));
    }
    table_->setHorizontalHeaderLabels({label("Task", "Nhiệm vụ"), label("Readiness", "Mức sẵn sàng")});
    fillRecords();
}

void Dashboard::fillRecords()
{
    const bool tasks = pageKey() == "Tasks";
    const auto text = filter_->text().trimmed();
    const auto state = tasks ? stateFilter_->currentData().toString() : QString{};
    const QSignalBlocker blockedTable(table_);
    const QSignalBlocker blockedDocuments(documents_);
    table_->setRowCount(0);
    documents_->clear();
    visibleRecords_.clear();
    int active = -1;
    for (int index = 0; index < records_.size(); ++index) {
        const auto &record = records_.at(index);
        if ((!state.isEmpty() && record.state != state)
            || (!text.isEmpty() && !(record.id + " " + record.title + " " + record.state).contains(text, Qt::CaseInsensitive)))
            continue;
        const int row = visibleRecords_.size();
        visibleRecords_.append(index);
        if (tasks) {
            table_->insertRow(row);
            auto *name = new QTableWidgetItem(record.title);
            name->setToolTip(record.title);
            table_->setItem(row, 0, name);
            auto *readiness = new QTableWidgetItem(record.state.isEmpty() ? QStringLiteral("—") : record.state);
            readiness->setToolTip(readiness->text());
            table_->setItem(row, 1, readiness);
        } else {
            auto *entry = new QListWidgetItem(navigationIcon(8, light_ ? QColor("#2867b8") : QColor("#88c6ff")),
                                               record.title, documents_);
            entry->setToolTip(record.title);
        }
        if (record.id == selectedId_)
            active = row;
    }
    if (active < 0 && !visibleRecords_.isEmpty())
        active = 0;
    if (tasks)
        table_->setCurrentCell(active, 0);
    else
        documents_->setCurrentRow(active);
    recordCount_->setText(QStringLiteral("%1 / %2").arg(visibleRecords_.size()).arg(records_.size()));
    recordCount_->setToolTip(label("Visible records / total records", "Hồ sơ đang hiển thị / tổng hồ sơ"));
    selectRecord(active);
}

const Dashboard::Record *Dashboard::selectedRecord() const
{
    const int row = pageKey() == "Tasks" ? table_->currentRow() : documents_->currentRow();
    return row < 0 || row >= visibleRecords_.size() ? nullptr : &records_.at(visibleRecords_.at(row));
}

void Dashboard::selectRecord(int row)
{
    if (row >= 0 && row < visibleRecords_.size()) {
        const auto &record = records_.at(visibleRecords_.at(row));
        if (record.id == inspectedId_ && record.revision == inspectedRevision_ && record.data == inspectedData_)
            return;
    }
    detailClient_.cancel();
    taskPreview_ = false;
    related_->hide();
    taskOperations_->hide();
    recordMeta_->clear();
    recordHeading_->show();
    inspectedId_.clear();
    if (row < 0 || row >= visibleRecords_.size()) {
        recordHeading_->setText(label("No selection", "Chưa chọn hồ sơ"));
        if (!records_.isEmpty())
            detail_->setPlainText(label("No records match the current filters.", "Không có hồ sơ khớp bộ lọc."));
        else if (!recordsUnavailable_.isEmpty())
            detail_->setPlainText(recordsUnavailable_);
        else if (requestState_ == RequestState::unavailable)
            detail_->setPlainText(failure_);
        else if (responses_.contains(pageKey()))
            detail_->setPlainText(label("No records are available for this source.", "Nguồn này chưa có hồ sơ khả dụng."));
        else
            detail_->clear();
        return;
    }
    const auto &record = records_.at(visibleRecords_.at(row));
    selectedId_ = record.id;
    inspectedId_ = record.id;
    inspectedRevision_ = record.revision;
    inspectedData_ = record.data;
    recordHeading_->setText(record.title);
    recordMeta_->setText(record.id + "  ·  " + shortened(record.revision));
    recordMeta_->setToolTip(record.revision);
    related_->setVisible(true);
    const bool tasks = pageKey() == "Tasks";
    related_->setText(tasks ? label("Open task source", "Mở hồ sơ nguồn")
                            : label("Read document", "Đọc tài liệu"));
    if (!tasks) {
        detail_->setPlainText(label("Read the selected document from the pinned source.",
                                   "Đọc tài liệu đã chọn từ nguồn được ghim."));
        return;
    }

    const auto data = record.data;
    QStringList content;
    const auto line = [&](const QString &name, const QJsonValue &value) {
        const auto text = textValue(value);
        if (!text.isEmpty())
            content << name + "  ·  " + text;
    };
    line(label("Recorded status", "Trạng thái hồ sơ"), data.value("status"));
    line(label("Readiness", "Mức sẵn sàng"), record.state);
    if (data.value("accepted").isBool())
        content << (data.value("accepted").toBool() ? label("Owner acceptance recorded", "Đã ghi nghiệm thu")
                                                   : label("Owner acceptance unavailable in this snapshot", "Snapshot chưa có bằng chứng nghiệm thu"));
    const auto dependency = data.value("dependencies").toArray();
    if (!dependency.isEmpty()) {
        QStringList values;
        for (const auto &item : dependency) values << textValue(item);
        content << QString{} << label("Dependencies", "Phụ thuộc") << values;
    }
    const auto blockers = data.value("blockers").toArray();
    if (!blockers.isEmpty()) {
        content << QString{} << label("Outstanding blockers", "Vướng mắc");
        for (const auto &item : blockers) content << "• " + textValue(item);
    }
    const auto source = data.value("source").toObject();
    if (source.contains("path")) {
        content << QString{} << label("Source record", "Hồ sơ nguồn") << source.value("path").toString();
        line("SHA-256", source.value("sha256"));
    }
    detail_->setPlainText(content.join('\n'));
    taskOperations_->setVisible(!connection_.fixture && data.value("executionSha256").isString());
}

void Dashboard::openRecord()
{
    const auto *record = selectedRecord();
    if (!record)
        return;
    if (inspectorHidden_) {
        inspectorHidden_ = false;
        inspector_->show();
        updateChrome();
    }
    const auto key = pageKey();
    const auto identity = key == "Tasks" && connection_.fixture
        ? record->id + "@" + record->revision : record->id;
    requestDetail(key == "Tasks" ? QStringLiteral("Task") : QStringLiteral("Document"), identity);
}

void Dashboard::previewTaskOperation(const QString &query)
{
    const auto *record = selectedRecord();
    if (!record || connection_.fixture || pageKey() != "Tasks")
        return;
    const auto digest = record->data.value("executionSha256").toString();
    if (!digest.isEmpty())
        requestDetail(query, record->id + "@" + digest);
}

void Dashboard::requestDetail(const QString &query, const QString &record, bool modal)
{
    detailModal_ = modal;
    taskPreview_ = query == "TaskVerification";
    if (taskPreview_) {
        recordHeading_->show();
        recordMeta_->setText(inspectedId_ + "  ·  " + shortened(inspectedRevision_));
        recordMeta_->setToolTip(inspectedRevision_);
    }
    const auto message = label("Loading source details…", "Đang tải chi tiết nguồn…");
    if (modal)
        showNotice(message);
    else
        detail_->setPlainText(message);
    detailClient_.request(connection_, query, record);
}

void Dashboard::receiveDetail(const QJsonObject &response, const QString &error)
{
    if (!error.isEmpty()) {
        if (!detailModal_)
            detail_->setPlainText(error);
        showNotice(error);
        return;
    }
    notice_->hide();
    auto *browser = static_cast<DocumentBrowser *>(detail_);
    QDialog *dialog = nullptr;
    if (detailModal_) {
        dialog = new QDialog(this);
        dialog->setObjectName("sourceDetailsDialog");
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(label("Source details", "Chi tiết nguồn"));
        dialog->resize(qMin(760, width() - 70), qMin(630, height() - 70));
        auto *stack = new QVBoxLayout(dialog);
        browser = new DocumentBrowser;
        browser->setObjectName("detail");
        stack->addWidget(browser, 1);
        auto *dialogButtons = new QDialogButtonBox(QDialogButtonBox::Close);
        dialogButtons->button(QDialogButtonBox::Close)->setText(label("Close", "Đóng"));
        connect(dialogButtons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
        stack->addWidget(dialogButtons);
    }

    QStringList lines;
    QString document;
    QStringList documentMeta;
    const auto field = [&lines](const QString &name, const QJsonValue &value) {
        const auto text = value.toString();
        if (!text.isEmpty())
            lines << name + "  ·  " + text;
    };
    const auto query = response.value("query").toString();
    for (const auto &entry : response.value("sections").toArray()) {
        const auto section = entry.toObject();
        const auto value = payload(section);
        const auto body = value.toObject();
        if (body.value("text").isString() && body.value("sha256").isString()) {
            document = body.value("text").toString();
            documentMeta << body.value("path").toString() << "SHA-256 " + body.value("sha256").toString();
        } else if (body.value("text").isString()) {
            lines << body.value("text").toString();
        } else if (section.value("status") != "PASS") {
            lines << section.value("status").toString() << section.value("reason").toString();
        } else if (query == "Task" && section.value("id") == "Task context") {
            const auto task = body.value("task").toObject();
            field(label("Task", "Nhiệm vụ"), task.value("id"));
            field(label("Readiness", "Mức sẵn sàng"), task.value("state"));
            field(label("Objective", "Mục tiêu"), body.value("objective"));
            field(label("Stop condition", "Điều kiện dừng"), body.value("stopCondition"));
        } else if (query == "TaskVerification") {
            const auto taskEnvelope = body.value("task").toObject();
            const auto task = taskEnvelope.value("result").toObject().value("task").toObject();
            const auto acceptance = body.value("acceptance").toObject();
            const auto technical = body.value("technical").toObject();
            lines << label("Selected task verification", "Kiểm chứng nhiệm vụ đang chọn");
            field(label("Task", "Nhiệm vụ"), task.value("id"));
            field(label("Execution requirements SHA-256", "SHA-256 yêu cầu thực thi"), task.value("executionSha256"));
            field(label("Management revision", "Revision quản lý"), taskEnvelope.value("revision"));
            field(label("Technical verdict", "Kết luận kỹ thuật"), technical.value("technicalVerdict"));
            field(label("Owner acceptance", "Nghiệm thu của chủ dự án"), acceptance.value("state"));
            field(label("Comparison baseline", "Baseline đối chiếu"), body.value("baseline"));
            field(label("Comparison candidate", "Candidate đối chiếu"), body.value("candidate"));
            for (const auto &check : body.value("checks").toArray()) {
                const auto row = check.toObject();
                lines << QString{} << row.value("id").toString() + "  ·  " + row.value("originalVerdict").toString();
                field(label("Applicability", "Mức áp dụng"), row.value("applicability"));
                field(label("Review status", "Trạng thái review"), row.value("reviewStatus"));
                field(label("Reason", "Lý do"), row.value("reason"));
            }
        } else {
            lines << section.value("id").toString() << textValue(value);
        }
    }
    if (query == "TaskVerification") {
        lines << QString{};
        field(label("Preview observed at (UTC)", "Thời điểm đọc bản xem trước (UTC)"), response.value("observedUtc"));
    }
    if (!document.isEmpty()) {
        browser->markdown(document);
        if (!detailModal_) {
            recordHeading_->setVisible(!document.startsWith("# "));
            recordMeta_->setText(documentMeta.join(QChar(10)));
            recordMeta_->setToolTip(documentMeta.join(QChar(10)));
        } else if (dialog && !documentMeta.isEmpty()) {
            auto *metadata = plainLabel("meta");
            metadata->setText(documentMeta.join('\n'));
            metadata->setWordWrap(true);
            metadata->setTextInteractionFlags(Qt::TextSelectableByMouse);
            static_cast<QVBoxLayout *>(dialog->layout())->insertWidget(0, metadata);
        }
    } else {
        browser->setPlainText(lines.join('\n'));
    }
    if (dialog)
        dialog->open();
}

void Dashboard::updateChrome()
{
    const bool collapsed = rail_->width() < 70;
    brand_->setVisible(!collapsed);
    collapse_->setText(collapsed ? "»" : "«");
    collapse_->setToolTip(collapsed ? label("Expand navigation", "Mở rộng điều hướng")
                                     : label("Collapse navigation", "Thu gọn điều hướng"));
    collapse_->setAccessibleName(collapse_->toolTip());
    for (int index = 0; index < navigation_->count(); ++index) {
        const auto &page = pages.at(index);
        auto *item = navigation_->item(index);
        const auto title = label(page.english, page.vietnamese);
        if (item->icon().isNull())
            item->setIcon(navigationIcon(index, QColor("#c5dbfa")));
        item->setText(collapsed ? QString{} : title);
        item->setToolTip(title);
        item->setData(Qt::AccessibleTextRole, title);
    }

    const int index = qMax(0, navigation_->currentRow());
    const auto &page = pages.at(index);
    heading_->setText(label(page.english, page.vietnamese));
    const auto key = pageKey();
    const bool showCore = key != "Settings" && hasConnection();
    refresh_->setVisible(showCore && key != "Progress");
    source_->setVisible(showCore);
    status_->setVisible(showCore && key != "Progress");
    inspectorToggle_->setText(inspectorHidden_ ? label("Show details", "Hiện chi tiết") : label("Hide details", "Ẩn chi tiết"));
    taskOperations_->setText(label("Verification and evidence", "Kiểm chứng và bằng chứng"));
    refresh_->setText(requestState_ == RequestState::loading ? label("Cancel refresh", "Hủy làm mới") : label("Refresh", "Làm mới"));
    refresh_->setToolTip(label("Refresh the current view (F5)", "Làm mới màn hình hiện tại (F5)"));

    const auto reply = responses_.value(key);
    const auto sections = reply.value("sections").toArray();
    QString revision = connection_.revision;
    if (connection_.fixture) {
        revision.clear();
        for (const auto &entry : sections) {
            const auto data = entry.toObject().value("data").toObject();
            revision = data.value("revision").toString(data.value("managementRevision").toString());
            if (!revision.isEmpty())
                break;
        }
    }
    const auto source = connection_.fixture ? label("ISOLATED FIXTURE", "FIXTURE CÔ LẬP")
                                            : label("Committed Context · staged read-only", "Context đã commit · chỉ đọc");
    if (key == "Progress")
        source_->setText(label("Working planning records", "Hồ sơ kế hoạch đang làm việc") + "   /   " + connection_.repository);
    else
        source_->setText(source + "   /   " + (revision.isEmpty() ? QStringLiteral("—") : revision));
    source_->setToolTip(connection_.repository + '\n' + revision);
    const auto date = QDateTime::fromString(reply.value("observedUtc").toString(), Qt::ISODateWithMs).toLocalTime();
    const auto time = date.isValid() ? date.toString("yyyy-MM-dd HH:mm:ss t") : reply.value("observedUtc").toString();
    QString message;
    if (requestState_ == RequestState::stale) {
        message = label("Stale observation", "Quan sát đã cũ") + "  ·  " + time + "  ·  " + failure_;
    } else if (requestState_ == RequestState::unavailable) {
        message = failure_;
    } else if (reply.isEmpty()) {
        message = label("Loading pinned sources…", "Đang tải nguồn đã ghim…");
    } else {
        message = label("Observed ", "Đã quan sát ") + time;
        if (requestState_ == RequestState::loading) {
            message += label("  ·  Refreshing evidence", "  ·  Đang làm mới bằng chứng");
        } else if (sections.isEmpty()) {
            message += label("  ·  No records available", "  ·  Chưa có hồ sơ");
        } else {
            bool available = true;
            for (const auto &entry : sections)
                available &= entry.toObject().value("status") == "PASS";
            if (!available || (key == "Overview" && homeSupportingUnavailable_))
                message += label("  ·  Some data is unavailable", "  ·  Một số dữ liệu chưa khả dụng");
        }
    }
    status_->setText(message);
}

void Dashboard::adaptLayout()
{
    rail_->setFixedWidth(compact_ ? 58 : width() < 960 ? 186 : 218);
    const auto direction = width() - rail_->width() < 816 ? Qt::Vertical : Qt::Horizontal;
    if (recordsSplit_->orientation() != direction) {
        recordsSplit_->setOrientation(direction);
        recordsSplit_->setSizes(direction == Qt::Vertical ? QList<int>{230, 300} : QList<int>{590, 500});
    }
    recordCount_->setVisible(width() - rail_->width() >= 650);
    updateChrome();
}

void Dashboard::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (recordsSplit_)
        adaptLayout();
}

void Dashboard::showNotice(const QString &message)
{
    notice_->setText(message);
    notice_->show();
    noticeTimer_.start(8000);
}

void Dashboard::applyAppearance()
{
    QFont font("Segoe UI");
    font.setPointSize(fontSize_);
    setFont(font);

    const QHash<QString,QString> theme{
        {"canvas", light_ ? "#eef3f9" : "#101925"},
        {"panel", light_ ? "#ffffff" : "#182535"},
        {"soft", light_ ? "#f5f8fc" : "#1e2e41"},
        {"line", light_ ? "#d7e1ed" : "#34485d"},
        {"ink", light_ ? "#17263a" : "#e6eef9"},
        {"muted", light_ ? "#52657d" : "#acbed6"},
        {"accent", light_ ? "#135ec0" : "#76b8ff"},
        {"focus", light_ ? "#165abb" : "#92c9ff"},
        {"selection", light_ ? "#dcecff" : "#274765"},
        {"primary", light_ ? "#155cbc" : "#183f6c"},
        {"good", light_ ? "#166555" : "#80dac2"},
        {"warn", light_ ? "#855100" : "#ffd391"},
        {"bad", light_ ? "#a9313f" : "#ff9da8"},
    };
    QPalette colors = palette();
    colors.setColor(QPalette::Window, QColor(theme.value("canvas")));
    colors.setColor(QPalette::WindowText, QColor(theme.value("ink")));
    colors.setColor(QPalette::Base, QColor(theme.value("panel")));
    colors.setColor(QPalette::AlternateBase, QColor(theme.value("soft")));
    colors.setColor(QPalette::Text, QColor(theme.value("ink")));
    colors.setColor(QPalette::ButtonText, QColor(theme.value("ink")));
    colors.setColor(QPalette::Highlight, QColor(theme.value("accent")));
    colors.setColor(QPalette::HighlightedText, QColor(theme.value("panel")));
    colors.setColor(QPalette::Mid, QColor(theme.value("line")));
    setPalette(colors);

    QString style = QString::fromLatin1(R"(
        QMainWindow, QWidget#canvas, QScrollArea, QWidget#dashboardViewport, QWidget#dashboardContent,
        QWidget#dashboardSettings { background: @canvas@; }
        QWidget { color: @ink@; }
        QFrame#rail { background: #102643; }
        QLabel#brand { color: #8fe6f8; font-size: 22px; font-weight: 800; padding-left: 7px; }
        QListWidget#navigation { background: #102643; border: 0; outline: 0; }
        QListWidget#navigation::item {
            color: #e6f0fc; min-height: 35px; padding: 3px 7px; border: 1px solid transparent; border-radius: 7px;
        }
        QListWidget#navigation::item:hover { background: #1e3b61; }
        QListWidget#navigation::item:selected { background: #18599d; color: #ffffff; }
        QListWidget#navigation::item:focus { border-color: #8fe6f8; }
        QPushButton#collapse { background: #1b3859; color: #e6f0fc; border: 1px solid #355579; }
        QPushButton#collapse:hover { background: #245589; }
        QLabel#heading { font-size: 29px; font-weight: 760; }
        QLabel#source, QLabel#availability, QLabel#meta, QLabel#statLabel { color: @muted@; }
        QLabel#notice { background: @soft@; border: 1px solid @line@; border-radius: 6px; padding: 6px 9px; }
        QLabel#panelTitle { font-size: 17px; font-weight: 710; }
        QLabel#metric { font-size: 29px; font-weight: 760; }
        QFrame#panel { background: @panel@; border: 1px solid @line@; border-radius: 11px; }
        QLabel#badge { color: @muted@; background: @soft@; border-radius: 6px; padding: 3px 7px; }
        QLabel#badge[severity="positive"] { color: @good@; }
        QLabel#badge[severity="warning"] { color: @warn@; }
        QLabel#badge[severity="critical"] { color: @bad@; }
        QSplitter::handle { background: transparent; }
        QSplitter::handle:hover { background: @line@; border-radius: 4px; }
        QLineEdit, QComboBox, QPushButton, QMenu {
            background: @panel@; border: 1px solid @line@; border-radius: 7px; padding: 6px 9px;
        }
        QComboBox QAbstractItemView { background: @panel@; color: @ink@; selection-background-color: @selection@; }
        QFrame#panelDivider { color: @line@; }
        QLineEdit { min-height: 19px; }
        QPushButton { min-height: 17px; }
        QPushButton:hover, QMenu::item:selected { background: @selection@; }
        QPushButton[primary="true"] { background: @primary@; color: #ffffff; border-color: @primary@; font-weight: 650; }
        QPushButton[primary="true"]:hover { background: #286fc2; }
        QPushButton#textAction, QPushButton[textAction="true"] { color: @accent@; background: transparent; border-color: transparent; padding: 3px 5px; }
        QPushButton#textAction:hover, QPushButton[textAction="true"]:hover { background: @selection@; }
        QPushButton:checked { border-color: @focus@; background: @selection@; }
        QPushButton:disabled, QComboBox:disabled { color: @muted@; background: @soft@; }
        QLineEdit:focus, QComboBox:focus, QPushButton:focus { border: 1px solid @focus@; }
        QTableWidget, QListWidget#documents, QListWidget#planningPendingRecords {
            background: @panel@; border: 1px solid @line@; border-radius: 9px;
            selection-background-color: @selection@; selection-color: @ink@;
        }
        QListWidget#documents::item { min-height: 37px; padding: 2px 9px; }
        QListWidget#planningPendingRecords::item { min-height: 28px; padding: 2px 7px; }
        QTableWidget::item { padding-left: 7px; }
        QTableWidget::item:selected, QListWidget#documents::item:selected {
            background: @selection@; color: @ink@;
        }
        QTableWidget::item:focus, QListWidget#documents::item:focus,
        QListWidget#planningPendingRecords::item:focus { border: 1px solid @focus@; }
        QHeaderView::section { background: @soft@; border: 0; padding: 8px; font-weight: 650; }
        QTextBrowser { background: @panel@; border: 0; selection-background-color: @selection@; selection-color: @ink@; }
        QDialog { background: @panel@; }
        QPlainTextEdit, QTabWidget::pane { background: @panel@; border: 1px solid @line@; border-radius: 7px; }
        QProgressBar { background: @soft@; border: 1px solid @line@; border-radius: 5px;
            text-align: center; min-height: 18px; }
        QProgressBar::chunk { background: @selection@; border-radius: 4px; }
        QPlainTextEdit { padding: 6px; selection-background-color: @selection@; selection-color: @ink@; }
        QTabBar::tab { background: @soft@; border: 1px solid @line@; padding: 6px 12px; }
        QTabBar::tab:selected { background: @selection@; border-color: @focus@; }
        QScrollBar:vertical { width: 11px; background: transparent; margin: 0; }
        QScrollBar::handle:vertical { background: @line@; min-height: 24px; border-radius: 5px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
    )");
    for (auto it = theme.cbegin(); it != theme.cend(); ++it)
        style.replace("@" + it.key() + "@", it.value());
    setStyleSheet(style);
}
