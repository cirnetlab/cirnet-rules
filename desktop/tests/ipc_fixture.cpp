#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>

#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto arguments = app.arguments();
    const auto get = [&](const QString &key) {
        const int index = arguments.indexOf(key);
        return index < 0 ? QString{} : arguments.value(index + 1);
    };

    const auto action = get("-Action");
    if (!action.isEmpty()) {
        QJsonObject result;
        if (action == "List")
            result = {{"basis", QString(64, 'a')}, {"records", QJsonArray{}}};
        if (action == "SyncStatus")
            result = {{"state", "modified"}, {"canCommit", true}, {"canPush", false},
                      {"pendingRecordIds", QJsonArray{"plan-01"}}};
        if (action == "PreviewPublication")
            result = {{"fingerprint", QString(64, 'b')}, {"operation", "commit"}, {"recordIds", QJsonArray{"plan-01"}}};
        if (action == "Discover" && get("-ProductProfile").endsWith("reviewed-product.json"))
            result = {{"capabilities", QJsonArray{QJsonObject{{"id", "product-checked-test"}, {"kind", "test"},
                       {"availability", "AVAILABLE"}, {"label", "Product test"}}}}};
        if (action == "Preview")
            result = {{"fingerprint", QString(64, 'd')}};
        const auto json = QJsonDocument(QJsonObject{{"schemaVersion", 1}, {"status", "PASS"}, {"result", result}})
            .toJson(QJsonDocument::Compact);
        std::fwrite(json.constData(), 1, json.size(), stdout);
        return 0;
    }
    const auto query = get("-Query");
    if (query == "Slow") {
        QThread::msleep(5000);
        return 0;
    }
    if (query == "Crash")
        return 12;
    if (query == "Large") {
        const QByteArray data(3 * 1024 * 1024, 'x');
        std::fwrite(data.constData(), 1, data.size(), stdout);
        return 0;
    }
    if (query == "Malformed") {
        std::fputs("{", stdout);
        return 0;
    }
    QJsonArray entries;
    const auto profile = get("-Profile");
    if (query == "Overview" && !profile.isEmpty()) {
        if (QFileInfo::exists(profile)) {
            entries.append(QJsonObject{{"id", "Validation"}, {"status", "BLOCKED"}, {"reason", "Engine unavailable"}});
        } else {
            entries.append(QJsonObject{{"id", "Validation"}, {"status", "PASS"},
                {"data", QJsonObject{{"recordCount", 5}, {"taskCount", 2}, {"readyCount", 1}}}});
        }
    }
    if (query == "Evidence" && QFileInfo::exists(profile))
        return 12;
    if (query == "Evidence") {
        const QJsonObject agent{{"mode", "Bound test report"}};
        const QJsonObject domains{{"agentBenchmark", agent}};
        entries.append(QJsonObject{{"id", "Evidence report"}, {"status", "PASS"},
                                   {"data", QJsonObject{{"domains", domains}}}});
    }
    if (query == "Tasks") {
        entries.append(QJsonObject{{"id", "Tasks"}, {"status", "PASS"}, {"data", QJsonArray{
            QJsonObject{{"id", "NV-001"}, {"title", "Preparation"}, {"state", "blocked"}},
            QJsonObject{{"id", "NV-002"}, {"title", "Integration"}, {"state", "in-review"},
                        {"executionSha256", QString(64, 'b')}}
        }}});
    }
    if (query == "Task") {
        entries.append(QJsonObject{{"id", "Task source"}, {"status", "PASS"},
                                   {"data", QJsonObject{{"text", "Requirements from test snapshot\n\n![Pinned image](local.png)"},
                                                        {"path", "tasks/nv-002.md"}, {"sha256", QString(64, 'c')}}}});
    }
    if (query == "TaskHandoff" || query == "TaskVerification") {
        const auto expected = QStringLiteral("NV-002@") + QString(64, 'b');
        const auto result = get("-Record") == expected ? query + " selected task" : "Mismatched task digest";
        entries.append(QJsonObject{{"id", query}, {"status", "PASS"},
                                   {"data", QJsonObject{{"text", result}}}});
    }
    const QJsonObject response{
        {"schemaVersion", query == "Unsupported" ? 2 : 1},
        {"repository", get("-Repository")},
        {"revision", query == "Mismatch" ? "old" : get("-Revision")},
        {"query", query},
        {"mode", arguments.contains("-FixtureMode") ? "fixture" : "actual"},
        {"record", get("-Record")},
        {"observedUtc", "2026-12-08T01:02:03.456Z"},
        {"sections", entries},
    };
    const auto json = QJsonDocument(response).toJson(QJsonDocument::Compact);
    std::fwrite(json.constData(), 1, json.size(), stdout);
}
