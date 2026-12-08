#include "dashboard.h"

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QtTest>

class DashboardTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void backendFailures_data();
    void backendFailures();
    void supersededRequest();
    void navigationAndFiltering();
    void failedSectionClearsCounts();
    void nativeSession();
    void taskOperationPreviews();

private:
    QTemporaryDir root_;
    DashboardConnection connection_;
};

void DashboardTest::initTestCase()
{
    QVERIFY(root_.isValid());
    const auto root = root_.filePath("Rules with spaces");
    QVERIFY(QDir().mkpath(QDir(root).filePath("desktop")));
    QFile script(QDir(root).filePath("desktop/read-core.ps1"));
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.close();
    auto fixture = QCoreApplication::applicationDirPath() + "/dashboard_ipc_fixture";
#ifdef Q_OS_WIN
    fixture += ".exe";
#endif
    connection_ = {root, QString(40, 'a'), fixture, fixture, {}, false};
}

void DashboardTest::backendFailures_data()
{
    QTest::addColumn<QString>("query");
    QTest::newRow("unsupported") << "Unsupported";
    QTest::newRow("mismatch") << "Mismatch";
    QTest::newRow("malformed") << "Malformed";
    QTest::newRow("oversized") << "Large";
    QTest::newRow("exit") << "Crash";
    QTest::newRow("timeout") << "Slow";
    QTest::newRow("missing shell") << "Missing";
    QTest::newRow("missing installed manifest") << "MissingManifest";
}

void DashboardTest::backendFailures()
{
    QFETCH(QString, query);
    CoreClient client(nullptr, 1200);
    QSignalSpy results(&client, &CoreClient::completed);
    auto settings = connection_;
    if (query == "Missing")
        settings.shell += "-missing";
    if (query == "MissingManifest")
        settings.installed = true;
    client.request(settings, query);
    QTRY_COMPARE(results.size(), 1);
    QVERIFY(results.at(0).at(0).toJsonObject().isEmpty());
    QVERIFY(!results.at(0).at(1).toString().isEmpty());
    if (query == "MissingManifest")
        QVERIFY(results.at(0).at(1).toString().contains("installed Dashboard manifest"));
}

void DashboardTest::supersededRequest()
{
    CoreClient client(nullptr, 1500);
    QSignalSpy results(&client, &CoreClient::completed);
    client.request(connection_, "Slow");
    auto settings = connection_;
    settings.fixture = true;
    client.request(settings, "Overview");
    QTRY_COMPARE(results.size(), 1);
    const auto reply = results.at(0).at(0).toJsonObject();
    QCOMPARE(reply.value("mode").toString(), "fixture");
    QCOMPARE(reply.value("query").toString(), "Overview");
    QVERIFY(results.at(0).at(1).toString().isEmpty());
    QTest::qWait(75);
    QCOMPARE(results.size(), 1);
    client.request(connection_, "Slow");
}

void DashboardTest::navigationAndFiltering()
{
    QSettings preferences(root_.filePath("preferences.ini"), QSettings::IniFormat);
    Dashboard window(connection_, preferences);
    window.show();
    auto *navigation = window.findChild<QListWidget *>("navigation");
    QVERIFY(navigation);
    QCOMPARE(navigation->count(), 12);
    auto *status = window.findChild<QLabel *>("availability");
    QTRY_VERIFY(status->text().contains("No records available"));

    navigation->setCurrentRow(3);
    QVERIFY(status->text().contains("Loading"));
    auto *table = window.findChild<QTableWidget *>("records");
    QTRY_COMPARE(table->rowCount(), 2);
    auto *filter = window.findChild<QLineEdit *>("filter");
    filter->setText("in-review");
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, 0)->text(), "Integration");
    auto *detail = window.findChild<QPlainTextEdit *>("detail");
    QVERIFY(detail->isReadOnly());
    QVERIFY(detail->toPlainText().contains("NV-002"));
    auto *related = window.findChild<QPushButton *>("related");
    QTest::mouseClick(related, Qt::LeftButton);
    QTRY_VERIFY(detail->toPlainText().contains("Requirements from test snapshot"));
    QVERIFY(window.findChild<QPushButton *>("taskOperations")->isVisible());
    window.findChild<QAction *>("previewHandoff")->trigger();
    QTRY_VERIFY(detail->toPlainText().contains("TaskHandoff selected task"));
    window.findChild<QAction *>("previewVerification")->trigger();
    QTRY_VERIFY(detail->toPlainText().contains("TaskVerification selected task"));

    auto *refresh = window.findChild<QPushButton *>("refresh");
    QTest::mouseClick(refresh, Qt::LeftButton);
    QTRY_VERIFY(status->text().startsWith("Observed"));
    QCOMPARE(table->currentRow(), 0);
    QCOMPARE(table->item(0, 0)->text(), "Integration");
    filter->setText("unknown");
    QCOMPARE(table->rowCount(), 0);

    auto *collapse = window.findChild<QPushButton *>("collapse");
    QTest::mouseClick(collapse, Qt::LeftButton);
    QCOMPARE(navigation->item(3)->data(Qt::AccessibleTextRole).toString(), "Tasks");
    navigation->setCurrentRow(11);
    QVERIFY(!refresh->isVisible());
}



void DashboardTest::failedSectionClearsCounts()
{
    QSettings preferences(root_.filePath("refresh-preferences.ini"), QSettings::IniFormat);
    auto settings = connection_;
    settings.profile = root_.filePath("missing-engine.json");
    Dashboard window(settings, preferences);
    window.show();
    const auto cards = window.findChildren<QLabel *>("metric");
    QCOMPARE(cards.size(), 3);
    QTRY_COMPARE(cards.first()->text(), "5");

    QFile marker(settings.profile);
    QVERIFY(marker.open(QIODevice::WriteOnly));
    marker.close();
    QTest::mouseClick(window.findChild<QPushButton *>("refresh"), Qt::LeftButton);
    QTRY_COMPARE(cards.first()->text(), QStringLiteral("—"));
    QVERIFY(window.findChild<QLabel *>("availability")->text().contains("unavailable"));
}

void DashboardTest::nativeSession()
{
    const auto evidence = qEnvironmentVariable("CIRNET_DASHBOARD_NATIVE_OUTPUT");
    if (evidence.isEmpty())
        QSKIP("No owner-selected native desktop evidence session.");
    QVERIFY(QGuiApplication::platformName() != "offscreen");
    const DashboardConnection actual{
        qEnvironmentVariable("CIRNET_DASHBOARD_REPOSITORY"),
        qEnvironmentVariable("CIRNET_DASHBOARD_REVISION"),
        qEnvironmentVariable("CIRNET_DASHBOARD_ENGINE"),
        qEnvironmentVariable("CIRNET_DASHBOARD_SHELL"),
        qEnvironmentVariable("CIRNET_DASHBOARD_ACTUAL_PROFILE"), false
    };
    QSettings preferences(QDir(evidence).filePath("native-test-ui.ini"), QSettings::IniFormat);
    preferences.setValue("autoRefresh", false);
    Dashboard window(actual, preferences);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *navigation = window.findChild<QListWidget *>("navigation");
    auto *status = window.findChild<QLabel *>("availability");
    auto *table = window.findChild<QTableWidget *>("records");
    auto *detail = window.findChild<QPlainTextEdit *>("detail");
    const auto capture = [&](QWidget &display, const QString &name) {
        display.raise();
        display.activateWindow();
        QTest::qWait(200);
        const auto raster = display.screen()->grabWindow(display.winId());
        return !raster.isNull() && raster.save(QDir(evidence).filePath(name));
    };
    QTRY_VERIFY_WITH_TIMEOUT(status->text().startsWith("Observed"), 46000);
    QVERIFY(table->rowCount() >= 5);
    QVERIFY(capture(window, "01-overview.png"));

    const auto selectRecord = [](QTableWidget *records, const QString &title) {
        for (int index = 0; index < records->rowCount(); ++index) {
            if (records->item(index, 0)->text().contains(title)) {
                records->setCurrentCell(index, 0);
                return true;
            }
        }
        return false;
    };
    for (int page = 1; page <= 10; ++page) {
        navigation->setCurrentRow(page);
        QTRY_VERIFY_WITH_TIMEOUT(status->text().startsWith("Observed"), 46000);
        QVERIFY(table->rowCount() > 0);
        if (page == 1) {
            QVERIFY(selectRecord(table, "Selected Context worktree"));
            QVERIFY(detail->toPlainText().contains("bbe97ecb7cd8ffd0bc24dd3128b3b34bebb862bf"));
        } else if (page == 3) {
            QVERIFY(selectRecord(table, "NV-010"));
            QTest::mouseClick(window.findChild<QPushButton *>("related"), Qt::LeftButton);
            QTRY_VERIFY_WITH_TIMEOUT(detail->toPlainText().contains("Acceptance criteria"), 46000);
            QVERIFY(capture(window, "02-task-context.png"));
        } else if (page == 4) {
            QVERIFY(selectRecord(table, "Codex"));
            QVERIFY(detail->toPlainText().contains("handoff-only"));
        } else if (page == 5) {
            QVERIFY(selectRecord(table, "Checkpoint verification"));
            QVERIFY(detail->toPlainText().contains("CheckpointId"));
            QVERIFY(capture(window, "03-continuity.png"));
        } else if (page == 7) {
            QVERIFY(selectRecord(table, "Software performance"));
            QVERIFY(detail->toPlainText().contains("sharedComponentModelSha256"));
            QVERIFY(capture(window, "04-software-benchmark.png"));
            QVERIFY(selectRecord(table, "AI Agent evaluation"));
            QVERIFY(detail->toPlainText().contains("observedRoleCalls"));
        } else if (page == 8) {
            QVERIFY(selectRecord(table, "Acceptance readiness"));
            QVERIFY(detail->toPlainText().contains("ownerAccepted"));
            QVERIFY(capture(window, "05-acceptance-readiness.png"));
        } else if (page == 10) {
            QVERIFY(selectRecord(table, "decisions/dec-008.md"));
            QTest::mouseClick(window.findChild<QPushButton *>("related"), Qt::LeftButton);
            QTRY_VERIFY_WITH_TIMEOUT(detail->toPlainText().contains("Explicit Context persistence gate"), 46000);
        }
    }

    navigation->setCurrentRow(11);
    QVERIFY(!window.findChild<QPushButton *>("refresh")->isVisible());
    window.close();
    auto isolated = actual;
    isolated.fixture = true;
    isolated.profile = qEnvironmentVariable("CIRNET_DASHBOARD_FIXTURE_PROFILE");
    Dashboard fixture(isolated, preferences);
    fixture.show();
    QVERIFY(QTest::qWaitForWindowExposed(&fixture));
    fixture.findChild<QListWidget *>("navigation")->setCurrentRow(3);
    status = fixture.findChild<QLabel *>("availability");
    table = fixture.findChild<QTableWidget *>("records");
    QTRY_COMPARE_WITH_TIMEOUT(table->rowCount(), 2, 46000);
    auto *filter = fixture.findChild<QLineEdit *>("filter");
    filter->setText("FIX-PREREQUISITE");
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, 1)->text(), "ready");
    QVERIFY(capture(fixture, "06-fixture-before.png"));
    QProcess update;
    update.start(actual.shell, {"-NoProfile", "-NonInteractive", "-File",
                               qEnvironmentVariable("CIRNET_DASHBOARD_FIXTURE_UPDATE")});
    QTRY_COMPARE_WITH_TIMEOUT(update.state(), QProcess::NotRunning, 28000);
    if (update.exitStatus() != QProcess::NormalExit || update.exitCode() != 0)
        QWARN(update.readAllStandardError().constData());
    QCOMPARE(update.exitCode(), 0);
    QTest::mouseClick(fixture.findChild<QPushButton *>("refresh"), Qt::LeftButton);
    QTRY_VERIFY_WITH_TIMEOUT(status->text().startsWith("Observed"), 46000);
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, 1)->text(), "continuity");
    QVERIFY(fixture.findChild<QLabel *>("source")->text().contains("ISOLATED FIXTURE"));
    QVERIFY(capture(fixture, "07-fixture-after.png"));
}

void DashboardTest::taskOperationPreviews()
{
    const auto output = qEnvironmentVariable("CIRNET_DASHBOARD_NATIVE_OUTPUT");
    if (output.isEmpty())
        QSKIP("No actual desktop evidence session selected.");
    QVERIFY(QGuiApplication::platformName() != "offscreen");
    const DashboardConnection actual{
        qEnvironmentVariable("CIRNET_DASHBOARD_REPOSITORY"),
        qEnvironmentVariable("CIRNET_DASHBOARD_REVISION"),
        qEnvironmentVariable("CIRNET_DASHBOARD_ENGINE"),
        qEnvironmentVariable("CIRNET_DASHBOARD_SHELL"),
        qEnvironmentVariable("CIRNET_DASHBOARD_ACTUAL_PROFILE"), false
    };
    QSettings preferences(QDir(output).filePath("native-preview-ui.ini"), QSettings::IniFormat);
    preferences.setValue("autoRefresh", false);
    Dashboard window(actual, preferences);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.findChild<QListWidget *>("navigation")->setCurrentRow(3);
    auto *filter = window.findChild<QLineEdit *>("filter");
    filter->setText("NV-010");
    auto *table = window.findChild<QTableWidget *>("records");
    QTRY_COMPARE_WITH_TIMEOUT(table->rowCount(), 1, 46000);
    QVERIFY(window.findChild<QPushButton *>("taskOperations")->isVisible());

    auto *details = window.findChild<QPlainTextEdit *>("detail");
    window.findChild<QAction *>("previewHandoff")->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(details->toPlainText().contains("handoff-only")
                             && details->toPlainText().contains("staged-read-only"), 46000);
    auto *verification = window.findChild<QAction *>("previewVerification");
    verification->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(details->toPlainText().contains("Selected task verification")
                             && details->toPlainText().contains("ownerAccepted"), 46000);
    const auto capture = window.screen()->grabWindow(window.winId());
    QVERIFY(!capture.isNull());
    QVERIFY(capture.save(QDir(output).filePath("task-verification-preview.png")));
}

QTEST_MAIN(DashboardTest)
#include "dashboard_test.moc"
