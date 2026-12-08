#include <QtTest>
#include "SystemTheme.h"
using namespace sony::devicecenter;

namespace {
void writeScheme(const QString &path, const QString &body) {
    // KDE replaces kdeglobals rather than rewriting it in place; do the same so
    // the test covers the case a plain file watch would miss.
    const QString tmp = path + ".tmp";
    QFile f(tmp);
    QVERIFY2(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "cannot write scheme");
    f.write(body.toUtf8());
    f.close();
    QFile::remove(path);
    QVERIFY(QFile::rename(tmp, path));
}
const QString kScheme =
    "[General]\nColorScheme=BreezeDark\n\n"
    "[Colors:View]\nBackgroundNormal=20,22,24\n"
    "ForegroundPositive=46,204,113\nForegroundNegative=255,60,70\n"
    "ForegroundNeutral=240,180,0\nForegroundLink=10,20,30\n";
} // namespace

class SystemThemeTests : public QObject {
    Q_OBJECT
private slots:
    void parsesKdeColorStrings() {
        QCOMPARE(SystemTheme::parseKdeColor("46,204,113"), QColor(46, 204, 113));
        QCOMPARE(SystemTheme::parseKdeColor(" 1, 2 ,3 "), QColor(1, 2, 3));
        QCOMPARE(SystemTheme::parseKdeColor("1,2,3,4"), QColor(1, 2, 3)); // alpha form is tolerated
        QVERIFY(!SystemTheme::parseKdeColor("").isValid());
        QVERIFY(!SystemTheme::parseKdeColor("1,2").isValid());
        QVERIFY(!SystemTheme::parseKdeColor("a,b,c").isValid());
        QVERIFY(!SystemTheme::parseKdeColor("256,0,0").isValid());
        QVERIFY(!SystemTheme::parseKdeColor("-1,0,0").isValid());
    }
    void missingFileGivesBreezeDefaults() {
        QTemporaryDir dir;
        SystemTheme theme(dir.filePath("kdeglobals"));
        QCOMPARE(theme.positive(), QColor(39, 174, 96));
        QCOMPARE(theme.negative(), QColor(218, 68, 83));
        QCOMPARE(theme.neutral(), QColor(246, 116, 0));
        QCOMPARE(theme.link(), QColor(41, 128, 185));
    }
    void readsSchemeRoles() {
        QTemporaryDir dir;
        const QString path = dir.filePath("kdeglobals");
        writeScheme(path, kScheme);
        SystemTheme theme(path);
        QCOMPARE(theme.positive(), QColor(46, 204, 113));
        QCOMPARE(theme.negative(), QColor(255, 60, 70));
        QCOMPARE(theme.neutral(), QColor(240, 180, 0));
        QCOMPARE(theme.link(), QColor(10, 20, 30));
    }
    void partialSchemeKeepsDefaultsForMissingKeys() {
        QTemporaryDir dir;
        const QString path = dir.filePath("kdeglobals");
        writeScheme(path, "[Colors:View]\nForegroundPositive=1,2,3\nForegroundNegative=oops\n");
        SystemTheme theme(path);
        QCOMPARE(theme.positive(), QColor(1, 2, 3));
        QCOMPARE(theme.negative(), QColor(218, 68, 83)); // unparsable -> default
        QCOMPARE(theme.neutral(), QColor(246, 116, 0));
    }
    void followsSchemeChangesAcrossAtomicReplace() {
        QTemporaryDir dir;
        const QString path = dir.filePath("kdeglobals");
        writeScheme(path, kScheme);
        SystemTheme theme(path);
        QSignalSpy spy(&theme, &SystemTheme::changed);

        // Two consecutive replacements: the file watch is dropped by the first,
        // so a second change only arrives if the watch was re-armed.
        writeScheme(path, "[Colors:View]\nForegroundPositive=9,9,9\n");
        QTRY_COMPARE_WITH_TIMEOUT(theme.positive(), QColor(9, 9, 9), 3000);
        QVERIFY(spy.count() >= 1);

        writeScheme(path, "[Colors:View]\nForegroundPositive=7,8,9\n");
        QTRY_COMPARE_WITH_TIMEOUT(theme.positive(), QColor(7, 8, 9), 3000);
    }
    void picksUpAFileThatAppearsLater() {
        QTemporaryDir dir;
        const QString path = dir.filePath("kdeglobals");
        SystemTheme theme(path);
        QCOMPARE(theme.positive(), QColor(39, 174, 96));
        writeScheme(path, kScheme);
        QTRY_COMPARE_WITH_TIMEOUT(theme.positive(), QColor(46, 204, 113), 3000);
    }
};
QTEST_GUILESS_MAIN(SystemThemeTests)
#include "SystemThemeTests.moc"
