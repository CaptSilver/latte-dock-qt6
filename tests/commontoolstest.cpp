/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/tools/commontools.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRect>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QString>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

class CommonToolsTest : public QObject
{
    Q_OBJECT

private:
    //! Puts an environment variable back the way it was, including back to unset: an
    //! empty value and an absent one are different things to Qt's cache-path choice.
    class EnvGuard
    {
    public:
        explicit EnvGuard(const char *name)
            : m_name(name)
            , m_wasSet(qEnvironmentVariableIsSet(name))
            , m_value(qgetenv(name))
        {
        }

        ~EnvGuard()
        {
            if (m_wasSet) {
                qputenv(m_name, m_value);
            } else {
                qunsetenv(m_name);
            }
        }

    private:
        const char *m_name;
        bool m_wasSet;
        QByteArray m_value;
    };

    QTemporaryDir m_dataHome;
    QTemporaryDir m_dataDirs;

    static bool writeMarker(const QString &path)
    {
        if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
            return false;
        }
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) {
            return false;
        }
        f.write("marker");
        return true;
    }

private Q_SLOTS:
    void initTestCase();

    void brightnessBlackIsZero();
    void brightnessWhiteIsFull();
    void brightnessWeightedChannels();
    void brightnessOverloadsAgree();

    void luminaBlackIsZero();
    void luminaWhiteIsOne();
    void luminaOverloadsAgree();

    void sortKeyPrefixPadsToSixDigits();
    void sortKeyPrefixOrdersLexicographicallyByNumber();
    void luminaMonotonic();

    void rectToStringKnownValue();
    void rectRoundTrip_data();
    void rectRoundTrip();

    void configPathNonEmpty();

    void standardPathPrefersLocalWhenPresentInBoth();
    void standardPathFallsThroughToLowerPriorityDir();
    void standardPathHandlesSlashPrefixedSubPath();
    void standardPathReturnsEmptyWhenAbsent();
    void standardPathInSearchesTheGivenDirsInOrder();
    void standardPathInHandlesSlashPrefixedSubPath();
    void standardPathInReturnsEmptyWhenAbsent();

    void qmlDiskCachePathFollowsXdgCacheHome();
    void qmlDiskCachePathIsTheOverrideDirectoryItself();
    void qmlDiskCachePathIgnoresAnEmptyOverride();
    void clearQmlDiskCacheRemovesOnlyQtCacheFiles();
    void clearQmlDiskCacheReportsNothingToClear();
};

void CommonToolsTest::initTestCase()
{
    QVERIFY(m_dataHome.isValid());
    QVERIFY(m_dataDirs.isValid());

    //! standardPath() walks GenericDataLocation, so two distinct temp dirs give the search
    //! a known priority order and keep the host's real data dirs out of the answers.
    qputenv("XDG_DATA_HOME", m_dataHome.path().toLocal8Bit());
    qputenv("XDG_DATA_DIRS", m_dataDirs.path().toLocal8Bit());

    const QStringList locations = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    QCOMPARE(locations.value(0), m_dataHome.path());
    QVERIFY(locations.contains(m_dataDirs.path()));
}

//! The models concatenate variable-width text after this prefix, so a lexicographic
//! compare only matches numeric order while the width is fixed.
void CommonToolsTest::sortKeyPrefixPadsToSixDigits()
{
    QCOMPARE(Latte::sortKeyPrefix(0), QStringLiteral("000000"));
    QCOMPARE(Latte::sortKeyPrefix(7), QStringLiteral("000007"));
    QCOMPARE(Latte::sortKeyPrefix(42), QStringLiteral("000042"));
    QCOMPARE(Latte::sortKeyPrefix(999), QStringLiteral("000999"));
    QCOMPARE(Latte::sortKeyPrefix(1000), QStringLiteral("001000"));
    QCOMPARE(Latte::sortKeyPrefix(99999), QStringLiteral("099999"));

    // The ladder this replaces produced an empty prefix from here up, which would
    // have dropped the number out of the key entirely.
    QCOMPARE(Latte::sortKeyPrefix(100000), QStringLiteral("100000"));
    QCOMPARE(Latte::sortKeyPrefix(1234567), QStringLiteral("1234567"));
}

void CommonToolsTest::sortKeyPrefixOrdersLexicographicallyByNumber()
{
    const QList<int> ascending{0, 1, 9, 10, 99, 100, 1000, 99999};

    for (int i = 1; i < ascending.count(); ++i) {
        const QString lower = Latte::sortKeyPrefix(ascending.at(i - 1));
        const QString higher = Latte::sortKeyPrefix(ascending.at(i));
        QVERIFY2(lower < higher, qPrintable(lower + QStringLiteral(" !< ") + higher));
    }

    // Every caller passes a positive priority -- the lowest reachable value is the
    // layouts model's 2000 less its 1000 active adjustment -- so no assertion here
    // pins negative input, which neither this nor the ladder it replaces orders
    // numerically.
}

void CommonToolsTest::brightnessBlackIsZero()
{
    QCOMPARE(Latte::colorBrightness(QColor(Qt::black)), 0.0f);
}

void CommonToolsTest::brightnessWhiteIsFull()
{
    // (255*299 + 255*587 + 255*114) / 1000 == 255
    QCOMPARE(Latte::colorBrightness(QColor(Qt::white)), 255.0f);
}

void CommonToolsTest::brightnessWeightedChannels()
{
    // Per-channel weights: green dominates, blue is lightest. Hand-computed:
    // red   255 -> 255*299/1000 = 76.245
    // green 255 -> 255*587/1000 = 149.685
    // blue  255 -> 255*114/1000 = 29.07
    QCOMPARE(Latte::colorBrightness(QColor(255, 0, 0)), 76.245f);
    QCOMPARE(Latte::colorBrightness(QColor(0, 255, 0)), 149.685f);
    QCOMPARE(Latte::colorBrightness(QColor(0, 0, 255)), 29.07f);
}

void CommonToolsTest::brightnessOverloadsAgree()
{
    QColor c(123, 45, 200);
    float fromColor = Latte::colorBrightness(c);
    float fromRgb = Latte::colorBrightness(c.rgb());
    float fromFloats = Latte::colorBrightness(123.0f, 45.0f, 200.0f);
    QCOMPARE(fromColor, fromFloats);
    QCOMPARE(fromRgb, fromFloats);
}

void CommonToolsTest::luminaBlackIsZero()
{
    QCOMPARE(Latte::colorLumina(QColor(Qt::black)), 0.0f);
}

void CommonToolsTest::luminaWhiteIsOne()
{
    // WCAG relative luminance of pure white is 1.0 (weights sum to 1).
    QCOMPARE(Latte::colorLumina(QColor(Qt::white)), 1.0f);
}

void CommonToolsTest::luminaOverloadsAgree()
{
    QColor c(64, 128, 192);
    float fromColor = Latte::colorLumina(c);
    float fromRgb = Latte::colorLumina(c.rgb());
    // QColor::redF() path and the QRgb->/255 path should land on the same value.
    QVERIFY(qAbs(fromColor - fromRgb) < 1e-5f);
}

void CommonToolsTest::luminaMonotonic()
{
    // Brighter grey must have higher luminance, and the result stays in [0,1].
    float dark = Latte::colorLumina(QColor(32, 32, 32));
    float mid = Latte::colorLumina(QColor(128, 128, 128));
    float light = Latte::colorLumina(QColor(220, 220, 220));
    QVERIFY(dark >= 0.0f);
    QVERIFY(dark < mid);
    QVERIFY(mid < light);
    QVERIFY(light <= 1.0f);
}

void CommonToolsTest::rectToStringKnownValue()
{
    QCOMPARE(Latte::rectToString(QRect(10, 20, 30, 40)), QStringLiteral("10,20 30x40"));
    QCOMPARE(Latte::rectToString(QRect(-5, -7, 100, 200)), QStringLiteral("-5,-7 100x200"));
}

void CommonToolsTest::rectRoundTrip_data()
{
    QTest::addColumn<QRect>("rect");
    QTest::newRow("origin") << QRect(0, 0, 0, 0);
    QTest::newRow("typical") << QRect(10, 20, 30, 40);
    QTest::newRow("negative-pos") << QRect(-100, -200, 1920, 1080);
    QTest::newRow("large") << QRect(3840, 2160, 7680, 4320);
}

void CommonToolsTest::rectRoundTrip()
{
    QFETCH(QRect, rect);
    QRect back = Latte::stringToRect(Latte::rectToString(rect));
    QCOMPARE(back, rect);
}

void CommonToolsTest::configPathNonEmpty()
{
    // With a temp HOME and no XDG_CONFIG_HOME, QStandardPaths still yields a
    // config location, so configPath() returns it (never the homePath fallback
    // unless the location list is empty).
    QString path = Latte::configPath();
    QVERIFY(!path.isEmpty());
}

void CommonToolsTest::standardPathPrefersLocalWhenPresentInBoth()
{
    const QString sub = QStringLiteral("latte/shared/marker.txt");
    QVERIFY(writeMarker(m_dataHome.path() + QLatin1Char('/') + sub));
    QVERIFY(writeMarker(m_dataDirs.path() + QLatin1Char('/') + sub));

    // A user's own copy wins over the system one, so the search has to run in the
    // order GenericDataLocation hands back, XDG_DATA_HOME first.
    QCOMPARE(Latte::standardPath(sub), m_dataHome.path() + QLatin1Char('/') + sub);
}

void CommonToolsTest::standardPathFallsThroughToLowerPriorityDir()
{
    const QString sub = QStringLiteral("latte/systemonly/marker.txt");
    QVERIFY(writeMarker(m_dataDirs.path() + QLatin1Char('/') + sub));

    QCOMPARE(Latte::standardPath(sub), m_dataDirs.path() + QLatin1Char('/') + sub);
}

void CommonToolsTest::standardPathHandlesSlashPrefixedSubPath()
{
    const QString sub = QStringLiteral("/latte/slashed/marker.txt");
    QVERIFY(writeMarker(m_dataHome.path() + sub));

    // A subPath that already carries its leading slash must not get a second one.
    QCOMPARE(Latte::standardPath(sub), m_dataHome.path() + sub);
}

void CommonToolsTest::standardPathReturnsEmptyWhenAbsent()
{
    // The /usr/share fallback ignores XDG entirely, so a miss can only be pinned with
    // a subPath no host could be carrying.
    const QString sub = QStringLiteral("latte-absent-") + QUuid::createUuid().toString(QUuid::WithoutBraces);

    QVERIFY(Latte::standardPath(sub).isEmpty());
}

void CommonToolsTest::standardPathInSearchesTheGivenDirsInOrder()
{
    const QString sub = QStringLiteral("latte/explicit/marker.txt");
    QVERIFY(writeMarker(m_dataHome.path() + QLatin1Char('/') + sub));
    QVERIFY(writeMarker(m_dataDirs.path() + QLatin1Char('/') + sub));

    // The order is the caller's list, whatever QStandardPaths would have said.
    QCOMPARE(Latte::standardPathIn({m_dataDirs.path(), m_dataHome.path()}, sub), m_dataDirs.path() + QLatin1Char('/') + sub);
    QCOMPARE(Latte::standardPathIn({m_dataHome.path(), m_dataDirs.path()}, sub), m_dataHome.path() + QLatin1Char('/') + sub);
}

void CommonToolsTest::standardPathInHandlesSlashPrefixedSubPath()
{
    const QString sub = QStringLiteral("/latte/explicitslashed/marker.txt");
    QVERIFY(writeMarker(m_dataDirs.path() + sub));

    const QString result = Latte::standardPathIn({m_dataDirs.path()}, sub);
    QCOMPARE(result, m_dataDirs.path() + sub);
    QVERIFY(!result.contains(QStringLiteral("//")));
}

void CommonToolsTest::standardPathInReturnsEmptyWhenAbsent()
{
    // The /usr/share fallback ignores the list, so an empty list can only be pinned
    // with a subPath no host could be carrying.
    const QString sub = QStringLiteral("latte-absent-") + QUuid::createUuid().toString(QUuid::WithoutBraces);

    QVERIFY(Latte::standardPathIn({m_dataDirs.path(), m_dataHome.path()}, sub).isEmpty());
    QVERIFY(Latte::standardPathIn({}, sub).isEmpty());
}

void CommonToolsTest::qmlDiskCachePathFollowsXdgCacheHome()
{
    EnvGuard cacheHome("XDG_CACHE_HOME");
    EnvGuard override("QML_DISK_CACHE_PATH");

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    qputenv("XDG_CACHE_HOME", tmp.path().toLocal8Bit());
    qunsetenv("QML_DISK_CACHE_PATH");

    // The app name is what puts "lattedock" in the path; the test binary is named otherwise.
    const QString oldName = QCoreApplication::applicationName();
    const auto restore = qScopeGuard([&oldName] { QCoreApplication::setApplicationName(oldName); });
    QCoreApplication::setApplicationName(QStringLiteral("lattedock"));
    QVERIFY(QCoreApplication::organizationName().isEmpty());

    QCOMPARE(Latte::qmlDiskCachePath(), tmp.path() + QStringLiteral("/lattedock/qmlcache"));
}

void CommonToolsTest::qmlDiskCachePathIsTheOverrideDirectoryItself()
{
    EnvGuard cacheHome("XDG_CACHE_HOME");
    EnvGuard override("QML_DISK_CACHE_PATH");

    QTemporaryDir cache;
    QTemporaryDir tmp;
    QVERIFY(cache.isValid());
    QVERIFY(tmp.isValid());
    qputenv("XDG_CACHE_HOME", cache.path().toLocal8Bit());

    // Qt writes straight into the override, with no qmlcache segment.
    qputenv("QML_DISK_CACHE_PATH", tmp.path().toLocal8Bit());
    QCOMPARE(Latte::qmlDiskCachePath(), tmp.path());

    // A trailing slash must not leak into the answer.
    qputenv("QML_DISK_CACHE_PATH", (tmp.path() + QLatin1Char('/')).toLocal8Bit());
    QCOMPARE(Latte::qmlDiskCachePath(), tmp.path());
}

void CommonToolsTest::qmlDiskCachePathIgnoresAnEmptyOverride()
{
    EnvGuard cacheHome("XDG_CACHE_HOME");
    EnvGuard override("QML_DISK_CACHE_PATH");

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    qputenv("XDG_CACHE_HOME", tmp.path().toLocal8Bit());
    qputenv("QML_DISK_CACHE_PATH", QByteArray(""));
    QVERIFY(qEnvironmentVariableIsSet("QML_DISK_CACHE_PATH"));

    const QString oldName = QCoreApplication::applicationName();
    const auto restore = qScopeGuard([&oldName] { QCoreApplication::setApplicationName(oldName); });
    QCoreApplication::setApplicationName(QStringLiteral("lattedock"));
    QVERIFY(QCoreApplication::organizationName().isEmpty());

    // Qt treats set-but-empty as unset, so the helper has to as well.
    QCOMPARE(Latte::qmlDiskCachePath(), tmp.path() + QStringLiteral("/lattedock/qmlcache"));
}

void CommonToolsTest::clearQmlDiskCacheRemovesOnlyQtCacheFiles()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString stem = QStringLiteral("0123456789abcdef0123456789abcdef01234567");
    const QStringList cacheFiles = {stem + QStringLiteral(".qmlc"),
                                    stem + QStringLiteral(".jsc"),
                                    stem + QStringLiteral(".mjsc"),
                                    stem + QStringLiteral(".ui.qmlc")};
    const QStringList bystanders = {QStringLiteral("notes.txt"),
                                    QStringLiteral("short.qmlc"),
                                    QStringLiteral("keep/") + stem + QStringLiteral(".qmlc")};

    for (const QString &name : cacheFiles + bystanders) {
        QVERIFY(writeMarker(tmp.path() + QLatin1Char('/') + name));
    }

    QCOMPARE(Latte::clearQmlDiskCache(tmp.path()), 4);

    for (const QString &name : cacheFiles) {
        QVERIFY2(!QFileInfo::exists(tmp.path() + QLatin1Char('/') + name), qPrintable(name));
    }
    for (const QString &name : bystanders) {
        QVERIFY2(QFileInfo::exists(tmp.path() + QLatin1Char('/') + name), qPrintable(name));
    }
    QVERIFY(QFileInfo(tmp.path()).isDir());
}

void CommonToolsTest::clearQmlDiskCacheReportsNothingToClear()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    QCOMPARE(Latte::clearQmlDiskCache(tmp.path() + QStringLiteral("/missing")), 0);
    QCOMPARE(Latte::clearQmlDiskCache(tmp.path()), 0);
    QVERIFY(QFileInfo(tmp.path()).isDir());

    // An empty string must not fall through to QDir(QString()), which is the working directory.
    QCOMPARE(Latte::clearQmlDiskCache(QString()), 0);
}

QTEST_GUILESS_MAIN(CommonToolsTest)

#include "commontoolstest.moc"
