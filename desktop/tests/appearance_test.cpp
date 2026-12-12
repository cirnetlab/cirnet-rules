#include "dashboard_settings.h"

#include <QCheckBox>
#include <QDialog>
#include <QLineEdit>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>

class AppearanceTest final : public QObject {
    Q_OBJECT

private slots:
    void legacyAndContrast();
    void previewApplyAndReset();
};

void AppearanceTest::legacyAndContrast()
{
    using Mode = DashboardAppearance::Mode;
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings preferences(directory.filePath("appearance.ini"), QSettings::IniFormat);
    preferences.setValue("light", false);
    preferences.setValue("fontSize", 12);
    auto appearance = DashboardAppearance::load(preferences);
    QCOMPARE(appearance.mode, Mode::Dark);
    QCOMPARE(appearance.interfaceSize, 12);
    QVERIFY(!appearance.isLight());

    preferences.setValue("appearance/background", "#191919");
    preferences.setValue("appearance/foreground", "#191919");
    preferences.setValue("appearance/accent", "#191919");
    appearance = DashboardAppearance::load(preferences);
    QCOMPARE(appearance.effectiveBackground(), QColor("#191919"));
    QVERIFY(appearance.effectiveForeground() != appearance.foreground);
    QVERIFY(appearance.effectiveAccent() != appearance.accent);
    preferences.setValue("appearance/mode", "system");
    preferences.setValue("appearance/background", "invalid");
    appearance = DashboardAppearance::load(preferences);
    QCOMPARE(appearance.mode, Mode::System);
    QVERIFY(!appearance.background.isValid());
    QVERIFY(appearance.effectiveBackground().isValid());
}

void AppearanceTest::previewApplyAndReset()
{
    using Mode = DashboardAppearance::Mode;
    using Density = DashboardAppearance::Density;
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings preferences(directory.filePath("appearance.ini"), QSettings::IniFormat);
    preferences.setValue("light", false);
    preferences.setValue("repository", "retained binding");
    preferences.setValue("verificationProductProfile", "retained profile");
    preferences.setValue("autoRefresh", false);
    preferences.setValue("vietnamese", true);
    DashboardSettings settings({}, false, true, 10, false);
    settings.setAppearance(DashboardAppearance::load(preferences));
    settings.resize(770, 550);
    settings.show();

    DashboardAppearance preview;
    connect(&settings, &DashboardSettings::appearancePreviewRequested, &settings,
        [&preview](const DashboardAppearance &appearance) { preview = appearance; });
    connect(&settings, &DashboardSettings::appearanceApplied, &settings,
        [&preferences](const DashboardAppearance &appearance) {
            appearance.save(preferences);
            preferences.sync();
        });

    const auto button = [&settings](const char *name) { return settings.findChild<QPushButton *>(name); };
    QVERIFY(button("settingsDark"));
    QVERIFY(button("settingsLight"));
    QVERIFY(button("settingsSystem"));
    QVERIFY(button("settingsApply"));
    QVERIFY(button("settingsCancelAppearance"));
    QVERIFY(button("settingsResetAppearance"));
    QVERIFY(button("settingsDark")->isChecked());
    button("settingsLight")->click();
    QCOMPARE(preview.mode, Mode::Light);
    QVERIFY(preview.isLight());
    button("settingsSystem")->click();
    QCOMPARE(preview.mode, Mode::System);
    QCOMPARE(DashboardAppearance::load(preferences).mode, Mode::Dark);
    button("settingsCancelAppearance")->click();
    QCOMPARE(preview.mode, Mode::Dark);
    QVERIFY(button("settingsDark")->isChecked());

    auto *advanced = settings.findChild<QToolButton *>("settingsAdvanced");
    auto *options = settings.findChild<QWidget *>("settingsAdvancedOptions");
    QVERIFY(advanced && options);
    QVERIFY(!options->isVisible());
    advanced->click();
    QVERIFY(options->isVisible());
    auto *textSize = settings.findChild<QComboBox *>("settingsTextSize");
    auto *detailSize = settings.findChild<QComboBox *>("settingsDetailSize");
    auto *density = settings.findChild<QComboBox *>("settingsDensity");
    auto *font = settings.findChild<QComboBox *>("settingsFont");
    auto *codeSize = settings.findChild<QComboBox *>("settingsCodeSize");
    QVERIFY(textSize && detailSize && codeSize && density && font);
    textSize->setCurrentIndex(textSize->findData(14));
    detailSize->setCurrentIndex(detailSize->findData(18));
    codeSize->setCurrentIndex(codeSize->findData(13));
    density->setCurrentIndex(density->findData(static_cast<int>(Density::Compact)));
    if (font->count() > 1)
        font->setCurrentIndex(1);
    QCOMPARE(preview.interfaceSize, 14);
    QCOMPARE(preview.detailSize, 18);
    QCOMPARE(preview.codeSize, 13);
    QCOMPARE(preview.density, Density::Compact);
    QCOMPARE(preview.fontFamily, font->currentData().toString());

    const auto customColor = [&](const char *field, const QColor &color, bool accept) {
        auto *control = button(field);
        QVERIFY(control);
        control->click();
        QPointer<QDialog> picker = settings.findChild<QDialog *>("settingsColorPicker");
        QVERIFY(picker);
        auto *hex = picker->findChild<QLineEdit *>("settingsColorHex");
        QVERIFY(hex);
        hex->setText(color.name());
        QTRY_COMPARE(control->text(), color.name().toUpper());
        const auto captures = qEnvironmentVariable("CIRNET_DASHBOARD_NATIVE_OUTPUT");
        if (!captures.isEmpty() && accept && qstrcmp(field, "settingsAccentColor") == 0)
            QVERIFY(picker->grab().save(QDir(captures).filePath("settings-color-popover.png")));
        auto *actions = picker->findChild<QDialogButtonBox *>();
        QVERIFY(actions);
        auto *action = actions->button(accept ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel);
        QVERIFY(action);
        action->click();
        QTRY_VERIFY(!picker);
    };
    customColor("settingsAccentColor", QColor("#659ee0"), false);
    QVERIFY(!preview.accent.isValid());
    customColor("settingsAccentColor", QColor("#659ee0"), true);
    customColor("settingsBackground", QColor("#121926"), true);
    customColor("settingsForeground", QColor("#e8f1fb"), true);
    QCOMPARE(preview.accent, QColor("#659ee0"));
    QCOMPARE(preview.background, QColor("#121926"));
    QCOMPARE(preview.foreground, QColor("#e8f1fb"));
    button("settingsApply")->click();
    QSettings reopened(preferences.fileName(), QSettings::IniFormat);
    QVERIFY(DashboardAppearance::load(reopened) == preview);

    button("settingsResetAppearance")->click();
    QVERIFY(preview == DashboardAppearance{});
    QCOMPARE(DashboardAppearance::load(reopened).interfaceSize, 14);
    button("settingsApply")->click();
    reopened.sync();
    QVERIFY(DashboardAppearance::load(reopened) == DashboardAppearance{});
    QCOMPARE(reopened.value("repository").toString(), QString("retained binding"));
    QCOMPARE(reopened.value("verificationProductProfile").toString(), QString("retained profile"));
    QVERIFY(!settings.findChild<QCheckBox *>("settingsAutoRefresh")->isChecked());
    QCOMPARE(settings.findChild<QComboBox *>("settingsLanguage")->currentIndex(), 1);

    const auto *scroll = settings.findChild<QScrollArea *>("settingsScroll");
    QVERIFY(scroll && scroll->widget()->minimumSizeHint().width() <= scroll->viewport()->width());
}

QTEST_MAIN(AppearanceTest)
#include "appearance_test.moc"
