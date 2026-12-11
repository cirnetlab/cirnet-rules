#include "dashboard_settings.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStyleOptionButton>
#include <QVBoxLayout>

namespace {
#if defined(Q_OS_WIN)
constexpr auto pathCase = Qt::CaseInsensitive;
constexpr auto exeSuffix = ".exe";
#else
constexpr auto pathCase = Qt::CaseSensitive;
constexpr auto exeSuffix = "";
#endif

bool localPath(const QString &path)
{
    const auto normalized = QDir::fromNativeSeparators(path);
    static const QRegularExpression control(QStringLiteral("[\\x00-\\x1f]"));
#if defined(Q_OS_WIN)
    static const QRegularExpression localDrive(QStringLiteral("\\A[A-Za-z]:/"));
    if (!localDrive.match(normalized).hasMatch())
        return false;
#endif
    return QDir::isAbsolutePath(normalized) && !normalized.startsWith("//")
        && !normalized.contains(control);
}

bool validRevision(const QString &revision)
{
    static const QRegularExpression exactCommit(QStringLiteral("\\A[a-f0-9]{40}\\z"));
    return exactCommit.match(revision).hasMatch();
}

QString canonicalDirectory(const QString &path)
{
    if (!localPath(path))
        return {};
    const QFileInfo info(path);
    const auto canonical = info.canonicalFilePath();
    return info.isDir() && localPath(canonical) ? canonical : QString{};
}

bool localFile(const QString &path, bool executable = false)
{
    if (!localPath(path))
        return false;
    const QFileInfo info(path);
    return info.isFile() && localPath(info.canonicalFilePath()) && (!executable || info.isExecutable());
}

bool worktreeRoot(const QString &root)
{
    const QFileInfo marker(QDir(root).filePath(".git"));
    return marker.isDir() || marker.isFile();
}

QString configuredTool(const QString &directory, const QString &name)
{
    return localPath(directory) ? QDir(directory).filePath(name + exeSuffix) : QString{};
}

QString firstExecutable(const QStringList &candidates, const QString &excludedDirectory = {})
{
    for (const auto &path : candidates) {
        if (!localFile(path, true))
            continue;
        const auto canonical = QFileInfo(path).canonicalFilePath();
        if (excludedDirectory.isEmpty() || !canonical.startsWith(excludedDirectory + '/', pathCase))
            return canonical;
    }
    return {};
}

QStringList pathCandidates(const QString &name)
{
    QStringList candidates;
    for (const auto &directory : qEnvironmentVariable("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts))
        candidates << configuredTool(directory, name);
    return candidates;
}

QString findGit(const QString &repository)
{
#if defined(Q_OS_WIN)
    QStringList locations;
    for (const auto *variable : {"ProgramFiles", "ProgramFiles(x86)", "LOCALAPPDATA"}) {
        const auto base = qEnvironmentVariable(variable);
        if (localPath(base))
            locations << configuredTool(QDir(base).filePath(variable == QByteArray("LOCALAPPDATA") ? "Programs/Git/cmd" : "Git/cmd"), "git");
    }
#else
    QStringList locations{"/usr/bin/git", "/usr/local/bin/git"};
#endif
    return firstExecutable(locations + pathCandidates("git"), repository);
}

QString suggestRepository()
{
    for (const auto &start : {QCoreApplication::applicationDirPath(), QDir::currentPath()}) {
        auto parent = QDir(start);
        for (int level = 0; level < 8; ++level) {
            for (const auto &candidate : {parent.absolutePath(), parent.filePath("cirnet-testing"),
                                          parent.filePath("cirnet-rules")}) {
                const auto root = canonicalDirectory(candidate);
                if (!root.isEmpty() && worktreeRoot(root)
                    && QFileInfo(QDir(root).filePath("desktop/read-core.ps1")).isFile()
                    && QFileInfo(QDir(root).filePath("management/context/migration-manifest.json")).isFile()) {
                    return root;
                }
            }
            if (!parent.cdUp())
                break;
        }
    }
    return {};
}

QString suggestEngine(const QString &repository)
{
    const auto application = QCoreApplication::applicationDirPath();
    QStringList candidates{configuredTool(application, "cirnet-task")};
    if (!repository.isEmpty()) {
        const QDir root(repository);
        candidates << configuredTool(root.filePath("target/release"), "cirnet-task")
                   << configuredTool(root.filePath("target/debug"), "cirnet-task");
    }
    return firstExecutable(candidates + pathCandidates("cirnet-task"));
}

QString suggestShell()
{
#if defined(Q_OS_WIN)
    QStringList candidates;
    const auto programFiles = qEnvironmentVariable("ProgramFiles");
    if (localPath(programFiles))
        candidates << configuredTool(QDir(programFiles).filePath("PowerShell/7"), "pwsh");
#else
    QStringList candidates{"/usr/bin/pwsh", "/usr/local/bin/pwsh", "/opt/microsoft/powershell/7/pwsh"};
#endif
    return firstExecutable(candidates + pathCandidates("pwsh"));
}

QLabel *label(const char *name)
{
    auto *widget = new QLabel;
    widget->setObjectName(name);
    widget->setTextFormat(Qt::PlainText);
    widget->setWordWrap(true);
    return widget;
}

QVBoxLayout *panel(QVBoxLayout *page)
{
    auto *frame = new QFrame;
    frame->setObjectName("panel");
    auto *contents = new QVBoxLayout(frame);
    contents->setContentsMargins(20, 17, 20, 18);
    contents->setSpacing(10);
    page->addWidget(frame);
    return contents;
}

QPushButton *button(const char *name, const char *style = "")
{
    auto *widget = new QPushButton;
    widget->setObjectName(name);
    if (*style)
        widget->setProperty(style, true);
    return widget;
}

QString pickerStart(const QString &path, bool folder)
{
    if (!localPath(path))
        return {};
    return folder ? canonicalDirectory(path) : canonicalDirectory(QFileInfo(path).absolutePath());
}

class ThemeCard final : public QPushButton {
public:
    explicit ThemeCard(bool light) : light_(light)
    {
        setCheckable(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    QSize sizeHint() const override { return {150, fontMetrics().height() + 70}; }
    QSize minimumSizeHint() const override { return {112, sizeHint().height()}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStyleOptionButton option;
        initStyleOption(&option);
        option.text.clear();
        QPainter painter(this);
        style()->drawControl(QStyle::CE_PushButton, &option, &painter, this);
        painter.setRenderHint(QPainter::Antialiasing);

        const QRect preview(12, 9, width() - 24, 44);
        const QColor backdrop(light_ ? "#F4F6FA" : "#141B26");
        const QColor surface(light_ ? "#FFFFFF" : "#212A39");
        const QColor border(light_ ? "#D4DCE7" : "#39465A");
        const QColor accent(light_ ? "#385DD7" : "#8AA5FD");
        painter.setPen(border);
        painter.setBrush(backdrop);
        painter.drawRoundedRect(preview, 5, 5);
        painter.setBrush(surface);
        const QRect previewPanel = preview.adjusted(preview.width() / 4 + 6, 7, -8, -7);
        painter.drawRoundedRect(previewPanel, 3, 3);
        painter.setPen(Qt::NoPen);
        painter.setBrush(accent);
        painter.drawRoundedRect(QRect(preview.left() + 7, preview.top() + 10, preview.width() / 4 - 8, 4), 2, 2);
        painter.setBrush(border);
        painter.drawRoundedRect(QRect(previewPanel.left() + 7, previewPanel.top() + 9, previewPanel.width() - 14, 4), 2, 2);
        painter.drawRoundedRect(QRect(previewPanel.left() + 7, previewPanel.top() + 18, previewPanel.width() / 2, 4), 2, 2);

        const auto caption = rect().adjusted(14, 58, -32, -7);
        painter.setPen(palette().color(QPalette::ButtonText));
        painter.drawText(caption, Qt::AlignVCenter | Qt::AlignLeft, text());
        painter.setPen(QPen(isChecked() ? palette().color(QPalette::Highlight) : palette().color(QPalette::Mid), 1.5));
        painter.setBrush(Qt::NoBrush);
        const QPoint indicator(width() - 21, caption.center().y());
        painter.drawEllipse(indicator, 6, 6);
        if (isChecked()) {
            painter.setBrush(palette().color(QPalette::Highlight));
            painter.drawEllipse(indicator, 3, 3);
        }
    }

private:
    bool light_;
};
}

template<class T>
void DashboardSettings::caption(T *widget, const char *english, const char *vietnamese)
{
    captions_.append([widget, english, vietnamese](bool localized) {
        widget->setText(QString::fromUtf8(localized ? vietnamese : english));
    });
}

DashboardSettings::DashboardSettings(const DashboardConnection &connection, bool light, bool vietnamese,
                                     int fontSize, bool autoRefresh, QWidget *parent)
    : QWidget(parent), appliedConnection_(connection)
{
    setObjectName("dashboardSettings");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    auto *scroll = new QScrollArea;
    scroll->setObjectName("settingsScroll");
    scroll->viewport()->setObjectName("dashboardViewport");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setSizeAdjustPolicy(QAbstractScrollArea::AdjustIgnored);
    auto *body = new QWidget;
    body->setObjectName("dashboardContent");
    auto *page = new QVBoxLayout(body);
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(14);
    scroll->setWidget(body);
    layout->addWidget(scroll, 1);

    auto *appearance = panel(page);
    auto *appearanceTitle = label("panelTitle");
    caption(appearanceTitle, "Appearance", "Giao diện");
    appearance->addWidget(appearanceTitle);
    auto *themes = new QHBoxLayout;
    themes->setSpacing(10);
    auto *dark = new ThemeCard(false);
    dark->setObjectName("settingsDark");
    light_ = new ThemeCard(true);
    light_->setObjectName("settingsLight");
    auto *themeGroup = new QButtonGroup(this);
    themeGroup->addButton(dark);
    themeGroup->addButton(light_);
    (light ? light_ : dark)->setChecked(true);
    caption(dark, "Dark", "Tối");
    caption(light_, "Light", "Sáng");
    themes->addWidget(dark, 1);
    themes->addWidget(light_, 1);
    appearance->addLayout(themes);

    auto *preferences = new QGridLayout;
    preferences->setHorizontalSpacing(14);
    preferences->setVerticalSpacing(4);
    preferences->setColumnStretch(0, 1);
    preferences->setColumnStretch(1, 1);
    language_ = new QComboBox;
    language_->setObjectName("settingsLanguage");
    language_->addItems({QStringLiteral("English"), QStringLiteral("Tiếng Việt")});
    language_->setCurrentIndex(vietnamese ? 1 : 0);
    textSize_ = new QComboBox;
    textSize_->setObjectName("settingsTextSize");
    for (int size = 9; size <= 12; ++size)
        textSize_->addItem(QStringLiteral("%1 pt").arg(size), size);
    textSize_->setCurrentIndex(qBound(9, fontSize, 12) - 9);
    auto *languageTitle = label("");
    caption(languageTitle, "&Language", "&Ngôn ngữ");
    languageTitle->setBuddy(language_);
    auto *textSizeTitle = label("");
    caption(textSizeTitle, "Text si&ze", "Cỡ &chữ");
    textSizeTitle->setBuddy(textSize_);
    preferences->addWidget(languageTitle, 0, 0);
    preferences->addWidget(textSizeTitle, 0, 1);
    preferences->addWidget(language_, 1, 0);
    preferences->addWidget(textSize_, 1, 1);
    appearance->addLayout(preferences);

    autoRefresh_ = new QCheckBox;
    autoRefresh_->setObjectName("settingsAutoRefresh");
    autoRefresh_->setChecked(autoRefresh);
    caption(autoRefresh_, "Auto-refresh the active view", "Tự làm mới màn hình đang mở");
    appearance->addWidget(autoRefresh_);

    auto *workspace = panel(page);
    auto *workspaceTitle = label("panelTitle");
    caption(workspaceTitle, "Workspace", "Không gian làm việc");
    workspace->addWidget(workspaceTitle);
    auto *workspaceIntro = label("meta");
    caption(workspaceIntro, "Choose trusted local paths and pin the CIRNET Testing commit used for historical records.",
            "Chọn các đường dẫn cục bộ tin cậy và cố định commit CIRNET Testing dùng cho hồ sơ lịch sử.");
    workspace->addWidget(workspaceIntro);
    useSuggestions_ = button("workspaceUseSuggestions", "textAction");
    caption(useSuggestions_, "Use suggested paths", "Dùng đường dẫn đề xuất");
    workspace->addWidget(useSuggestions_, 0, Qt::AlignLeft);

    const auto field = [this, workspace](const char *name, const QString &value,
                                        const char *english, const char *vietnamese, QPushButton *action) {
        auto *entry = new QLineEdit(value);
        entry->setObjectName(name);
        entry->setMinimumWidth(75);
        entry->setClearButtonEnabled(true);
        auto *title = label("");
        caption(title, english, vietnamese);
        title->setBuddy(entry);
        auto *row = new QVBoxLayout;
        row->setSpacing(4);
        row->addWidget(title);
        auto *controls = new QHBoxLayout;
        controls->setSpacing(8);
        controls->addWidget(entry, 1);
        controls->addWidget(action);
        row->addLayout(controls);
        workspace->addLayout(row);
        return entry;
    };
    const auto browseAction = [this](const char *name) {
        auto *action = button(name);
        caption(action, "Browse…", "Duyệt…");
        return action;
    };

    auto *browseRepository = browseAction("workspaceBrowseRepository");
    repository_ = field("workspaceRepository", connection.repository, "&CIRNET Testing checkout", "Kho &CIRNET Testing", browseRepository);
    connect(browseRepository, &QPushButton::clicked, this, [this] {
        const auto selected = QFileDialog::getExistingDirectory(this, text("Select the CIRNET Testing checkout", "Chọn kho CIRNET Testing"),
                                                                 pickerStart(repository_->text(), true));
        if (!selected.isEmpty())
            repository_->setText(QDir::toNativeSeparators(selected));
    });

    resolveHead_ = button("workspaceResolveHead");
    caption(resolveHead_, "Use current HEAD", "Dùng HEAD hiện tại");
    revision_ = field("workspaceRevision", connection.revision, "Pinned source &commit", "&Commit nguồn đã cố định", resolveHead_);
    auto *browseEngine = browseAction("workspaceBrowseEngine");
    engine_ = field("workspaceEngine", connection.engine, "Task &Engine", "Task &Engine", browseEngine);
    auto *browseShell = browseAction("workspaceBrowsePowerShell");
    shell_ = field("workspacePowerShell", connection.shell, "&PowerShell", "&PowerShell", browseShell);
    auto *browseProfile = browseAction("workspaceBrowseProfile");
    profile_ = field("workspaceProfile", connection.profile, "&Evidence profile (optional)",
                     "Hồ sơ &bằng chứng (tùy chọn)", browseProfile);

    const auto pickFile = [this](QPushButton *action, QLineEdit *entry,
                                 const char *english, const char *vietnamese, bool profile) {
        connect(action, &QPushButton::clicked, this, [this, entry, english, vietnamese, profile] {
            const auto filter = profile ? text("JSON profiles (*.json);;All files (*)", "Hồ sơ JSON (*.json);;Tất cả tệp (*)")
                                       : text("All files (*)", "Tất cả tệp (*)");
            const auto selected = QFileDialog::getOpenFileName(this, text(english, vietnamese),
                                                               pickerStart(entry->text(), false), filter);
            if (!selected.isEmpty())
                entry->setText(QDir::toNativeSeparators(selected));
        });
    };
    pickFile(browseEngine, engine_, "Select the Task Engine", "Chọn Task Engine", false);
    pickFile(browseShell, shell_, "Select PowerShell", "Chọn PowerShell", false);
    pickFile(browseProfile, profile_, "Select the evidence profile", "Chọn hồ sơ bằng chứng", true);

    fixture_ = new QCheckBox;
    fixture_->setObjectName("workspaceFixture");
    fixture_->setChecked(connection.fixture);
    caption(fixture_, "Isolated fixtures (this session)",
            "Dữ liệu thử nghiệm cô lập (phiên này)");
    workspace->addWidget(fixture_);
    page->addStretch(1);

    auto *footer = new QFrame;
    footer->setObjectName("panel");
    auto *actions = new QHBoxLayout(footer);
    actions->setContentsMargins(12, 6, 12, 6);
    actions->setSpacing(10);
    status_ = label("workspaceStatus");
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    actions->addWidget(status_, 1);
    apply_ = button("settingsApply", "primary");
    caption(apply_, "Apply settings", "Áp dụng cài đặt");
    actions->addWidget(apply_, 0, Qt::AlignRight | Qt::AlignVCenter);
    layout->addWidget(footer);

    lookupTimer_.setSingleShot(true);
    connect(&lookupTimer_, &QTimer::timeout, this, [this] {
        stopGit();
        showMessage(Message::HeadTimedOut);
    });
    connect(useSuggestions_, &QPushButton::clicked, this, &DashboardSettings::useSuggestions);
    connect(resolveHead_, &QPushButton::clicked, this, &DashboardSettings::resolveHead);
    connect(apply_, &QPushButton::clicked, this, &DashboardSettings::apply);
    connect(repository_, &QLineEdit::textChanged, this, [this] {
        stopGit();
        if (!inferredRevision_.isEmpty() && revision_->text() == inferredRevision_)
            revision_->clear();
        inferredRevision_.clear();
        showMessage(Message::None);
    });
    connect(revision_, &QLineEdit::textChanged, this, [this] {
        stopGit();
        inferredRevision_.clear();
        showMessage(Message::None);
    });
    for (auto *entry : {engine_, shell_, profile_}) {
        connect(entry, &QLineEdit::textChanged, this, [this] {
            if (!git_)
                showMessage(Message::None);
        });
    }
    connect(fixture_, &QCheckBox::toggled, this, [this] {
        if (!git_)
            showMessage(Message::None);
    });
    setTabOrder(dark, light_);
    setTabOrder(light_, language_);
    setTabOrder(language_, textSize_);
    setTabOrder(textSize_, autoRefresh_);
    setTabOrder(autoRefresh_, useSuggestions_);
    setTabOrder(useSuggestions_, repository_);
    setTabOrder(repository_, browseRepository);
    setTabOrder(browseRepository, revision_);
    setTabOrder(revision_, resolveHead_);
    setTabOrder(resolveHead_, engine_);
    setTabOrder(engine_, browseEngine);
    setTabOrder(browseEngine, shell_);
    setTabOrder(shell_, browseShell);
    setTabOrder(browseShell, profile_);
    setTabOrder(profile_, browseProfile);
    setTabOrder(browseProfile, fixture_);
    setTabOrder(fixture_, apply_);

    retranslate(vietnamese);
}

DashboardSettings::~DashboardSettings()
{
    stopGit();
}

QString DashboardSettings::text(const char *english, const char *vietnamese) const
{
    return QString::fromUtf8(vietnamese_ ? vietnamese : english);
}

void DashboardSettings::retranslate(bool vietnamese)
{
    vietnamese_ = vietnamese;
    for (const auto &setCaption : captions_)
        setCaption(vietnamese_);

    revision_->setPlaceholderText(text("40-character commit SHA", "Mã SHA của commit gồm 40 ký tự"));
    showMessage(message_);
}

void DashboardSettings::showMessage(Message message)
{
    message_ = message;
    QString description;
    switch (message) {
    case Message::None:
        break;
    case Message::NoSuggestions:
        description = text("No local suggestions for the empty fields. Browse to choose the paths.",
                           "Không tìm thấy đường dẫn cục bộ cho các mục trống. Chọn đường dẫn bằng nút Duyệt.");
        break;
    case Message::SuggestionsUsed:
        description = text("Review the suggested paths and verify the pinned commit before applying.",
                           "Xem lại các đường dẫn đề xuất và xác minh commit đã cố định trước khi áp dụng.");
        break;
    case Message::InvalidRepository:
        description = text("Choose the root of an existing local CIRNET Testing worktree.",
                           "Chọn thư mục gốc của một cây làm việc CIRNET Testing cục bộ hiện có.");
        break;
    case Message::InvalidRevision:
        description = text("Enter a lowercase, 40-character commit SHA or choose Use current HEAD.",
                           "Nhập mã SHA của commit gồm 40 ký tự viết thường hoặc chọn Dùng HEAD hiện tại.");
        break;
    case Message::InvalidEngine:
        description = text("Choose the local cirnet-task executable.", "Chọn tệp thực thi cirnet-task cục bộ.");
        break;
    case Message::InvalidShell:
        description = text("Choose a local PowerShell 7.2 or newer executable.",
                           "Chọn tệp thực thi PowerShell 7.2 trở lên trên máy này.");
        break;
    case Message::InvalidProfile:
        description = text("Choose an existing local evidence profile. Developer fixtures require a profile.",
                           "Chọn hồ sơ bằng chứng cục bộ hiện có. Chế độ thử nghiệm yêu cầu hồ sơ.");
        break;
    case Message::GitMissing:
        description = text("Local Git was unavailable. Enter the exact commit SHA.",
                           "Không tìm thấy Git cục bộ. Nhập mã SHA của commit chính xác.");
        break;
    case Message::ResolvingHead:
        description = text("Reading local HEAD…", "Đang đọc HEAD cục bộ…");
        break;
    case Message::HeadUnavailable:
        description = text("Git could not verify a 40-character HEAD commit in this worktree.",
                           "Git không thể xác minh commit HEAD có mã SHA 40 ký tự trong cây làm việc này.");
        break;
    case Message::HeadTimedOut:
        description = text("Reading local HEAD timed out. Try again or enter the exact commit SHA.",
                           "Đã hết thời gian đọc HEAD cục bộ. Hãy thử lại hoặc nhập mã SHA của commit chính xác.");
        break;
    case Message::HeadResolved:
        description = text("Local HEAD resolved. Apply settings to use the displayed commit.",
                           "Đã tìm thấy HEAD cục bộ. Áp dụng cài đặt để dùng commit đang hiển thị.");
        break;
    }
    status_->setText(description);
    status_->setVisible(!description.isEmpty());
    const bool missingPath = repository_->text().trimmed().isEmpty() || engine_->text().trimmed().isEmpty()
                          || shell_->text().trimmed().isEmpty();
    useSuggestions_->setEnabled(missingPath && !git_);
}

void DashboardSettings::useSuggestions()
{
    bool filled = false;
    const auto fillBlank = [&filled](QLineEdit *field, const QString &path) {
        if (field->text().trimmed().isEmpty() && !path.isEmpty()) {
            field->setText(QDir::toNativeSeparators(path));
            filled = true;
        }
    };

    if (repository_->text().trimmed().isEmpty())
        fillBlank(repository_, suggestRepository());
    if (engine_->text().trimmed().isEmpty())
        fillBlank(engine_, suggestEngine(canonicalDirectory(repository_->text().trimmed())));
    if (shell_->text().trimmed().isEmpty())
        fillBlank(shell_, suggestShell());
    showMessage(filled ? Message::SuggestionsUsed : Message::NoSuggestions);
}

void DashboardSettings::resolveHead()
{
    lookupRepository_ = canonicalDirectory(repository_->text().trimmed());
    if (lookupRepository_.isEmpty() || !worktreeRoot(lookupRepository_)) {
        showMessage(Message::InvalidRepository);
        return;
    }
    gitProgram_ = findGit(lookupRepository_);
    if (gitProgram_.isEmpty()) {
        showMessage(Message::GitMissing);
        return;
    }
    lookupTimer_.start(4000);
    runGit(true);
}

void DashboardSettings::runGit(bool verifyRoot)
{
    auto environment = QProcessEnvironment::systemEnvironment();
    for (const auto &name : environment.keys()) {
        if (name.startsWith("GIT_", Qt::CaseInsensitive))
            environment.remove(name);
    }
    // Ignore ambient Git overrides and disable transports, including partial clone fetch.
    environment.insert("GIT_CONFIG_NOSYSTEM", "1");
#if defined(Q_OS_WIN)
    // Git for Windows expects NUL for its config path.
    environment.insert("GIT_CONFIG_GLOBAL", "NUL");
#else
    environment.insert("GIT_CONFIG_GLOBAL", QProcess::nullDevice());
#endif
    environment.insert("GIT_NO_LAZY_FETCH", "1");
    environment.insert("GIT_ALLOW_PROTOCOL", "");
    environment.insert("GIT_TERMINAL_PROMPT", "0");

    auto *process = new QProcess(this);
    git_ = process;
    gitOutput_.clear();
    gitErrorBytes_ = 0;
    process->setProgram(gitProgram_);
    process->setWorkingDirectory(lookupRepository_);
    process->setProcessEnvironment(environment);
    process->setStandardInputFile(QProcess::nullDevice());
    QStringList arguments{"--no-optional-locks", "--no-replace-objects", "--no-pager", "-c", "core.fsmonitor=false", "rev-parse"};
    if (verifyRoot)
        arguments << "--show-toplevel";
    else
        arguments << "--verify" << "HEAD^{commit}";
    process->setArguments(arguments);
#if defined(Q_OS_WIN)
    process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= 0x08000000; // CREATE_NO_WINDOW
    });
#endif
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] { collectGitOutput(process); });
    connect(process, &QProcess::readyReadStandardError, this, [this, process] { collectGitOutput(process); });
    connect(process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            stopGit();
            showMessage(Message::GitMissing);
        }
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, process, verifyRoot](int exit, QProcess::ExitStatus status) {
        collectGitOutput(process);
        if (process != git_)
            return;
        const auto result = QString::fromUtf8(gitOutput_.trimmed());
        if (exit != 0 || status != QProcess::NormalExit
            || (verifyRoot ? canonicalDirectory(result).compare(lookupRepository_, pathCase) != 0
                           : !validRevision(result))) {
            stopGit();
            showMessage(Message::HeadUnavailable);
            return;
        }
        if (verifyRoot) {
            git_ = nullptr;
            process->deleteLater();
            runGit(false);
            return;
        }
        stopGit();
        inferredRevision_ = result;
        const QSignalBlocker repositorySignals(repository_);
        const QSignalBlocker revisionSignals(revision_);
        repository_->setText(QDir::toNativeSeparators(lookupRepository_));
        revision_->setText(result);
        showMessage(Message::HeadResolved);
    });

    apply_->setEnabled(false);
    resolveHead_->setEnabled(false);
    showMessage(Message::ResolvingHead);
    process->start();
}

void DashboardSettings::collectGitOutput(QProcess *process)
{
    if (process != git_)
        return;
    constexpr qsizetype outputLimit = 8192;
    const auto output = process->readAllStandardOutput();
    gitErrorBytes_ += process->readAllStandardError().size();
    if (output.size() > outputLimit - gitOutput_.size() || gitErrorBytes_ > outputLimit) {
        stopGit();
        showMessage(Message::HeadUnavailable);
        return;
    }
    gitOutput_.append(output);
}

void DashboardSettings::stopGit()
{
    lookupTimer_.stop();
    auto *process = git_;
    git_ = nullptr;
    if (process) {
        process->disconnect(this);
        if (process->state() == QProcess::NotRunning) {
            process->deleteLater();
        } else {
            connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                    process, &QObject::deleteLater);
            process->kill();
        }
    }
    apply_->setEnabled(true);
    resolveHead_->setEnabled(true);
}

void DashboardSettings::apply()
{
    DashboardConnection next{repository_->text().trimmed(), revision_->text().trimmed(),
                             engine_->text().trimmed(), shell_->text().trimmed(),
                             profile_->text().trimmed(), fixture_->isChecked(), appliedConnection_.installed, appliedConnection_.isolatedAuthoring, appliedConnection_.verificationStorage};
    const bool changed = next.repository != appliedConnection_.repository || next.revision != appliedConnection_.revision
                      || next.engine != appliedConnection_.engine || next.shell != appliedConnection_.shell
                      || next.profile != appliedConnection_.profile || next.fixture != appliedConnection_.fixture;
    const bool workspaceChosen = !next.repository.isEmpty() || !next.revision.isEmpty() || !next.engine.isEmpty()
                              || !next.shell.isEmpty() || !next.profile.isEmpty() || next.fixture;
    const auto repository = canonicalDirectory(next.repository);
    const bool repositoryAlias = !repository.isEmpty() && QDir::fromNativeSeparators(next.repository) != repository;
    if ((changed || repositoryAlias) && workspaceChosen) {
        const auto bridge = QDir(repository).filePath("desktop/read-core.ps1");
        if (repository.isEmpty() || !worktreeRoot(repository) || (!next.installed && !localFile(bridge))) {
            showMessage(Message::InvalidRepository);
            return;
        }
        if (!validRevision(next.revision)) {
            showMessage(Message::InvalidRevision);
            return;
        }
        const auto executable = QFileInfo(next.engine).fileName();
        if (!localFile(next.engine, true) || (executable != "cirnet-task" && executable != "cirnet-task.exe")) {
            showMessage(Message::InvalidEngine);
            return;
        }
        if (!localFile(next.shell, true)) {
            showMessage(Message::InvalidShell);
            return;
        }
        if ((next.fixture || !next.profile.isEmpty()) && !localFile(next.profile)) {
            showMessage(Message::InvalidProfile);
            return;
        }
        next.repository = QDir::toNativeSeparators(repository);
        const QSignalBlocker repositorySignals(repository_);
        repository_->setText(next.repository);
    }
    appliedConnection_ = next;
    showMessage(Message::None);
    emit applyRequested(next, light_->isChecked(), language_->currentIndex() == 1,
                        textSize_->currentData().toInt(), autoRefresh_->isChecked());
}
