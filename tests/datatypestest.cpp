/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "data/activitydata.h"
#include "data/appletdata.h"
#include "data/contextmenudata.h"
#include "data/errordata.h"
#include "data/errorinformationdata.h"
#include "data/genericbasictable.h"
#include "data/genericdata.h"
#include "data/generictable.h"
#include "data/layoutcolordata.h"
#include "data/layoutdata.h"
#include "data/layouticondata.h"
#include "data/layoutstable.h"
#include "data/preferencesdata.h"
#include "data/screendata.h"
#include "data/uniqueidinfo.h"
#include "data/viewdata.h"
#include "data/viewstable.h"

#include <QDir>
#include <QtTest>

#include <cstring>
#include <type_traits>
#include <utility>
#include <new>

using namespace Latte;

class DataTypesTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void dataTypes_movesAreRealMoves();
    void dataTypes_moveLeavesTheSourceEmpty();
    void screenIdSentinels();
    void generic_equality();
    void activity_isRunning_truthTable();
    void applet_visibleNameAndInstalled();
    void applet_isSelectedDefaultsFalse();
    void table_insertSortLookupRemove();
    void table_insertBasedOnNameAndId_caseInsensitive();
    void table_operatorIndex_byIdAndIndex();
    void table_operatorIndex_missingIdIsSafe();
    void table_operatorQString_join();
    void layoutColor_setDataAndEquality();
    void layoutIcon_isEmptyAndEquality();
    void errorInformation_isValid();
    void error_codeConstantsAndNestedCompare();
    void layout_activityAndTemplateChecks();
    void layout_operatorEqualExclusions();
    void view_stateMachine();
    void view_operatorQStringMarkers();
    void screen_serializeRoundTrip();
    void screen_isScreensGroup();
    void viewsTable_hasContainmentIdRecursion();
    void viewsTable_operatorEqual();
    void viewsTable_subtractedAndOnlyOriginals();
    void viewsTable_appendTemporaryView();
    void layoutsTable_subtractedAndFreeActivities();
    void preferences_defaultsMatchTheConstants();
    void preferences_everyFieldCounts_data();
    void preferences_everyFieldCounts();
    void uniqueIdInfo_everyFieldCounts_data();
    void uniqueIdInfo_everyFieldCounts();
};

namespace {
//! Changes exactly one Preferences member away from its default; the row order of
//! preferences_everyFieldCounts_data() is the order of the cases here.
void changePreferencesField(int field, Latte::Data::Preferences &p)
{
    using Latte::Data::Preferences;

    switch (field) {
    case 0:
        p.badgeStyle3D = !Preferences::BADGE3DSTYLE;
        break;
    case 1:
        p.layoutsInformationWindow = !Preferences::LAYOUTSINFORMATIONWINDOW;
        break;
    case 2:
        p.autostart = !Preferences::AUTOSTART;
        break;
    case 3:
        p.borderlessMaximized = !Preferences::BORDERLESSMAXIMIZED;
        break;
    case 4:
        p.contextMenuAlwaysActions << QStringLiteral("_extra");
        break;
    case 5:
        p.isAvailableGeometryBroadcastedToPlasma = !Preferences::ISAVAILABLEGEOMETRYBROADCASTEDTOPLASMA;
        break;
    case 6:
        p.metaPressForAppLauncher = !Preferences::METAPRESSFORAPPLAUNCHER;
        break;
    case 7:
        p.metaHoldForBadges = !Preferences::METAHOLDFORBADGES;
        break;
    case 8:
        p.parabolicSpread = Preferences::PARABOLICSPREAD + 1;
        break;
    case 9:
        p.thicknessMarginInfluence = Preferences::THICKNESSMARGININFLUENCE + 0.5f;
        break;
    case 10:
        p.screensDelay = Preferences::SCREENSDELAY + 1;
        break;
    default:
        QTest::qFail("unknown field row", __FILE__, __LINE__);
        break;
    }
}
}

//! These types are passed and returned by value all over the settings layer. Their
//! copy and move members were written out by hand, and every hand-written move
//! copied the underlying QList instead of moving it -- so a "move" of a Layout
//! deep-copied its whole views table. Defaulting them restores the real thing;
//! the trait is what says so, rather than the spelling of a declaration.
void DataTypesTest::dataTypes_movesAreRealMoves()
{
    QVERIFY(std::is_nothrow_move_constructible_v<Latte::Data::Generic>);
    QVERIFY(std::is_nothrow_move_constructible_v<Latte::Data::View>);
    QVERIFY(std::is_nothrow_move_constructible_v<Latte::Data::Layout>);
    QVERIFY(std::is_nothrow_move_constructible_v<Latte::Data::GenericTable<Latte::Data::Generic>>);
    QVERIFY(std::is_nothrow_move_constructible_v<Latte::Data::ViewsTable>);
    QVERIFY(std::is_nothrow_move_constructible_v<Latte::Data::LayoutsTable>);
    QVERIFY(std::is_nothrow_move_constructible_v<Latte::Data::Preferences>);
    QVERIFY(std::is_nothrow_move_constructible_v<Latte::Data::UniqueIdInfo>);

    //! GenericBasicTable declared copy and move constructors and no assignment, which
    //! left assignment deleted. Defaulting them would not have fixed that -- a
    //! user-declared move constructor still suppresses it -- so the declarations went.
    QVERIFY(std::is_copy_assignable_v<Latte::Data::GenericBasicTable>);
    QVERIFY(std::is_move_assignable_v<Latte::Data::GenericBasicTable>);
}

//! Asserts moved-from state, which is valid-but-unspecified in general; it holds
//! here because Qt6's QList nulls its d-pointer on move. Today the hand-written
//! move copies, so the source keeps its rows.
void DataTypesTest::dataTypes_moveLeavesTheSourceEmpty()
{
    Latte::Data::View src;
    src.id = QStringLiteral("1");
    src.subcontainments << Latte::Data::Generic(QStringLiteral("2"), QStringLiteral("applet"));
    QCOMPARE(src.subcontainments.rowCount(), 1);

    Latte::Data::View dst(std::move(src));

    QCOMPARE(dst.subcontainments.rowCount(), 1);
    QCOMPARE(src.subcontainments.rowCount(), 0);
}

void DataTypesTest::generic_equality()
{
    Data::Generic a(QStringLiteral("id1"), QStringLiteral("Name One"));
    Data::Generic b = a;                 // copy ctor
    QVERIFY(a == b);
    b.name = QStringLiteral("changed");
    QVERIFY(a != b);

    Data::Generic c;
    c = a;                               // copy assignment
    QVERIFY(c == a);
}

void DataTypesTest::activity_isRunning_truthTable()
{
    Data::Activity act;
    act.id = QStringLiteral("act1");

    // KF6 dropped KActivities::Info::State, so the enum is a local mirror with
    // Running==2, Starting==1 — isRunning() must accept both.
    act.state = Data::Activity::Running;
    QVERIFY(act.isRunning());
    QVERIFY(act.isValid());

    act.state = Data::Activity::Starting;
    QVERIFY(act.isRunning());
    QVERIFY(act.isValid());

    act.state = Data::Activity::Stopping;
    QVERIFY(!act.isRunning());
    QVERIFY(act.isValid());

    act.state = Data::Activity::Stopped;
    QVERIFY(!act.isRunning());
    QVERIFY(act.isValid());

    // isValid() keys off state, not id: Invalid is the one non-valid state.
    act.state = Data::Activity::Invalid;
    QVERIFY(!act.isRunning());
    QVERIFY(!act.isValid());
}

void DataTypesTest::applet_visibleNameAndInstalled()
{
    Data::Applet ap;
    ap.id = QStringLiteral("org.kde.foo");
    ap.name = QString();
    QCOMPARE(ap.visibleName(), QStringLiteral("org.kde.foo")); // empty name falls back to id
    QVERIFY(ap.isValid());                                     // id non-empty
    QVERIFY(ap.isInstalled());                                 // valid && id != name

    ap.name = QStringLiteral("Foo");
    QCOMPARE(ap.visibleName(), QStringLiteral("Foo"));
    QVERIFY(ap.isInstalled());

    // id == name means "not installed" (placeholder row)
    ap.name = ap.id;
    QVERIFY(!ap.isInstalled());

    Data::Applet empty;
    QVERIFY(!empty.isValid());
}

void DataTypesTest::applet_isSelectedDefaultsFalse()
{
    // isSelected is read by the copy/move ctors and operator==, so a default
    // Applet that never initialises it is read-of-uninitialised UB. Poison the
    // storage first: a correct default ctor must produce isSelected==false
    // regardless of what was in memory.
    alignas(Data::Applet) unsigned char buf[sizeof(Data::Applet)];
    std::memset(buf, 0xFF, sizeof(buf));

    Data::Applet *applet = new (buf) Data::Applet();
    QCOMPARE(applet->isSelected, false);
    applet->~Applet();
}

void DataTypesTest::table_insertSortLookupRemove()
{
    Data::GenericTable<Data::Generic> t;
    Data::Generic row(QStringLiteral("b"), QStringLiteral("Beta"));
    t << Data::Generic(QStringLiteral("a"), QStringLiteral("Alpha"))
      << row
      << Data::Generic(QStringLiteral("c"), QStringLiteral("Gamma"));
    QCOMPARE(t.rowCount(), 3);
    QVERIFY(t.containsId(QStringLiteral("b")));
    QVERIFY(t.containsName(QStringLiteral("Beta")));
    QCOMPARE(t.indexOf(QStringLiteral("b")), 1);
    QCOMPARE(t.idForName(QStringLiteral("Gamma")), QStringLiteral("c"));

    t.remove(QStringLiteral("b"));
    QVERIFY(!t.containsId(QStringLiteral("b")));
    QCOMPARE(t.rowCount(), 2);

    // operator<< rejects empty-id rows
    Data::Generic empty;
    t << empty;
    QCOMPARE(t.rowCount(), 2);

    // remove(int) is guarded against out-of-range
    t.remove(99);
    QCOMPARE(t.rowCount(), 2);
    t.remove(0);
    QCOMPARE(t.rowCount(), 1);

    t.clear();
    QVERIFY(t.isEmpty());
    QCOMPARE(t.indexOf(QStringLiteral("nope")), -1);
}

void DataTypesTest::table_insertBasedOnNameAndId_caseInsensitive()
{
    Data::GenericTable<Data::Generic> byName;
    byName.insertBasedOnName(Data::Generic(QStringLiteral("1"), QStringLiteral("banana")));
    byName.insertBasedOnName(Data::Generic(QStringLiteral("2"), QStringLiteral("Apple")));
    byName.insertBasedOnName(Data::Generic(QStringLiteral("3"), QStringLiteral("cherry")));
    // Case-insensitive sort: Apple, banana, cherry
    QCOMPARE(byName.names(), (QStringList{QStringLiteral("Apple"), QStringLiteral("banana"), QStringLiteral("cherry")}));

    Data::GenericTable<Data::Generic> byId;
    byId.insertBasedOnId(Data::Generic(QStringLiteral("Bravo"), QStringLiteral("b")));
    byId.insertBasedOnId(Data::Generic(QStringLiteral("alpha"), QStringLiteral("a")));
    byId.insertBasedOnId(Data::Generic(QStringLiteral("Charlie"), QStringLiteral("c")));
    QCOMPARE(byId.ids(), (QStringList{QStringLiteral("alpha"), QStringLiteral("Bravo"), QStringLiteral("Charlie")}));
}

void DataTypesTest::table_operatorIndex_byIdAndIndex()
{
    Data::GenericTable<Data::Generic> t;
    t << Data::Generic(QStringLiteral("a"), QStringLiteral("Alpha"))
      << Data::Generic(QStringLiteral("b"), QStringLiteral("Beta"));

    // by-id lookup (non-const)
    QCOMPARE(t[QStringLiteral("b")].name, QStringLiteral("Beta"));
    // by-id mutation writes back
    t[QStringLiteral("b")].name = QStringLiteral("Beta2");
    QCOMPARE(t[QStringLiteral("b")].name, QStringLiteral("Beta2"));

    // by-index lookup needs a uint to pick the index overload
    QCOMPARE(t[uint(0)].id, QStringLiteral("a"));

    const Data::GenericTable<Data::Generic> ct = t;
    QCOMPARE(ct[QStringLiteral("a")].name, QStringLiteral("Alpha"));
    QCOMPARE(ct[uint(1)].id, QStringLiteral("b"));
}

void DataTypesTest::table_operatorIndex_missingIdIsSafe()
{
    Data::GenericTable<Data::Generic> t;
    t << Data::Generic(QStringLiteral("a"), QStringLiteral("Alpha"));

    // A missing-id lookup must return a default T, never index m_list[-1].
    const Data::GenericTable<Data::Generic> &ct = t;
    const Data::Generic constMiss = ct[QStringLiteral("nope")];     // const id overload
    QVERIFY(constMiss.id.isEmpty());

    Data::Generic &ncMiss = t[QStringLiteral("nope")];              // non-const id overload
    QVERIFY(ncMiss.id.isEmpty());

    // An out-of-range index is likewise guarded, not read past the end.
    const Data::Generic idxMiss = ct[uint(99)];
    QVERIFY(idxMiss.id.isEmpty());
    QVERIFY(t[uint(99)].id.isEmpty());
}

void DataTypesTest::table_operatorQString_join()
{
    Data::GenericTable<Data::Generic> t;
    QCOMPARE(static_cast<QString>(t), QString());

    t << Data::Generic(QStringLiteral("a"), QStringLiteral("Alpha"))
      << Data::Generic(QStringLiteral("b"), QStringLiteral("Beta"))
      << Data::Generic(QStringLiteral("c"), QStringLiteral("Gamma"));
    QCOMPARE(static_cast<QString>(t), QStringLiteral("a, b, c"));
}

void DataTypesTest::layoutColor_setDataAndEquality()
{
    Data::LayoutColor c;
    c.setData(QStringLiteral("blue"), QStringLiteral("Blue"), QStringLiteral("/path/blue.svg"), QStringLiteral("#ffffff"));
    QCOMPARE(c.id, QStringLiteral("blue"));
    QCOMPARE(c.name, QStringLiteral("Blue"));
    QCOMPARE(c.path, QStringLiteral("/path/blue.svg"));
    QCOMPARE(c.textColor, QStringLiteral("#ffffff"));

    Data::LayoutColor d = c;
    QVERIFY(c == d);
    d.textColor = QStringLiteral("#000000");
    QVERIFY(c != d);
}

void DataTypesTest::layoutIcon_isEmptyAndEquality()
{
    Data::LayoutIcon icon;
    QVERIFY(icon.isEmpty());             // empty id+name
    QVERIFY(icon.isBackgroundFile);      // default true

    icon.id = QStringLiteral("configure");
    QVERIFY(!icon.isEmpty());

    Data::LayoutIcon other = icon;
    QVERIFY(other == icon);
    other.isBackgroundFile = false;
    QVERIFY(other != icon);
}

void DataTypesTest::errorInformation_isValid()
{
    Data::ErrorInformation info;
    QVERIFY(!info.isValid());            // neither containment nor applet valid

    info.applet.id = QStringLiteral("org.kde.foo");
    QVERIFY(info.isValid());             // applet.isValid() path

    Data::ErrorInformation info2;
    info2.containment.id = QStringLiteral("99");
    QVERIFY(info2.isValid());            // containment.isValid() path
}

void DataTypesTest::error_codeConstantsAndNestedCompare()
{
    QCOMPARE(QString::fromLatin1(Data::Error::APPLETSWITHSAMEID), QStringLiteral("E103"));
    QCOMPARE(QString::fromLatin1(Data::Error::ORPHANEDPARENTAPPLETOFSUBCONTAINMENT), QStringLiteral("E107"));
    QCOMPARE(QString::fromLatin1(Data::Error::ORPHANEDSUBCONTAINMENT), QStringLiteral("W201"));
    QCOMPARE(QString::fromLatin1(Data::Error::APPLETANDCONTAINMENTWITHSAMEID), QStringLiteral("W205"));

    Data::Error e;
    e.id = QString::fromLatin1(Data::Error::APPLETSWITHSAMEID);
    e.name = QStringLiteral("duplicate id");
    QVERIFY(e.isValid());

    Data::ErrorInformation inf;
    inf.id = QStringLiteral("i1");
    inf.applet.id = QStringLiteral("org.kde.foo");
    e.information << inf;

    Data::Error copy = e;
    QVERIFY(copy == e);

    // mutating the nested information table breaks equality
    Data::ErrorInformation inf2;
    inf2.id = QStringLiteral("i2");
    inf2.applet.id = QStringLiteral("org.kde.bar");
    copy.information << inf2;
    QVERIFY(copy != e);
}

void DataTypesTest::layout_activityAndTemplateChecks()
{
    Data::Layout lay;
    lay.id = QStringLiteral("l1");
    lay.name = QStringLiteral("Layout 1");

    // single-entry sentinel checks
    lay.activities = QStringList{QString::fromLatin1(Data::Layout::ALLACTIVITIESID)};
    QVERIFY(lay.isOnAllActivities());
    QVERIFY(!lay.isForFreeActivities());

    lay.activities = QStringList{QString::fromLatin1(Data::Layout::FREEACTIVITIESID)};
    QVERIFY(lay.isForFreeActivities());
    QVERIFY(!lay.isOnAllActivities());

    // two entries → neither single-sentinel check matches
    lay.activities = QStringList{QString::fromLatin1(Data::Layout::ALLACTIVITIESID), QStringLiteral("extra")};
    QVERIFY(!lay.isOnAllActivities());
    QVERIFY(!lay.isForFreeActivities());

    // isTemporary keys off a /tmp id prefix
    Data::Layout tmp;
    tmp.id = QStringLiteral("/tmp/foo.layout.latte");
    QVERIFY(tmp.isTemporary());
    Data::Layout notmp;
    notmp.id = QStringLiteral("/home/u/foo.layout.latte");
    QVERIFY(!notmp.isTemporary());

    // isSystemTemplate: a template whose id is under neither tempPath nor homePath
    Data::Layout systmpl;
    systmpl.id = QStringLiteral("/usr/share/latte/templates/Default.layout.latte");
    systmpl.isTemplate = true;
    QVERIFY(systmpl.isSystemTemplate());

    Data::Layout hometmpl;
    hometmpl.id = QDir::homePath() + QStringLiteral("/.config/latte/My.layout.latte");
    hometmpl.isTemplate = true;
    QVERIFY(!hometmpl.isSystemTemplate());

    // not a template at all
    systmpl.isTemplate = false;
    QVERIFY(!systmpl.isSystemTemplate());

    // isNull / isEmpty
    Data::Layout nul;
    QVERIFY(nul.isNull());
    QVERIFY(nul.isEmpty());
    QVERIFY(!lay.isNull());

    // hasErrors / hasWarnings
    lay.errors = 0;
    lay.warnings = 0;
    QVERIFY(!lay.hasErrors());
    QVERIFY(!lay.hasWarnings());
    lay.errors = 2;
    lay.warnings = 1;
    QVERIFY(lay.hasErrors());
    QVERIFY(lay.hasWarnings());
}

void DataTypesTest::layout_operatorEqualExclusions()
{
    Data::Layout a;
    a.id = QStringLiteral("l1");
    a.name = QStringLiteral("Layout");
    a.color = QStringLiteral("blue");
    a.activities = QStringList{QStringLiteral("act1")};

    Data::Layout b = a;
    QVERIFY(a == b);

    // These fields are deliberately excluded from operator== (state, not data):
    // lastUsedActivity, isActive, isConsideredActive, errors, warnings.
    b.lastUsedActivity = QStringLiteral("somewhere");
    b.isActive = true;
    b.isConsideredActive = true;
    b.errors = 5;
    b.warnings = 9;
    QVERIFY(a == b);                     // still equal despite those differences

    // A real data field flips equality
    b.color = QStringLiteral("red");
    QVERIFY(a != b);
}

void DataTypesTest::view_stateMachine()
{
    Data::View v;
    // default state IsInvalid → not valid, not created
    QVERIFY(!v.isValid());
    QVERIFY(!v.isCreated());

    v.setState(Data::View::IsCreated);
    QVERIFY(v.isValid());
    QVERIFY(v.isCreated());
    QCOMPARE(v.state(), Data::View::IsCreated);

    v.setState(Data::View::OriginFromViewTemplate, QStringLiteral("/file.view.latte"), QStringLiteral("MyLayout"), QStringLiteral("MyView"));
    QVERIFY(v.hasViewTemplateOrigin());
    QVERIFY(!v.hasLayoutOrigin());
    QCOMPARE(v.originFile(), QStringLiteral("/file.view.latte"));
    QCOMPARE(v.originLayout(), QStringLiteral("MyLayout"));
    QCOMPARE(v.originView(), QStringLiteral("MyView"));

    v.setState(Data::View::OriginFromLayout);
    QVERIFY(v.hasLayoutOrigin());
    QVERIFY(!v.hasViewTemplateOrigin());

    // cloned vs original
    QVERIFY(v.isOriginal());
    QVERIFY(!v.isCloned());
    v.isClonedFrom = 7;
    QVERIFY(v.isCloned());
    QVERIFY(!v.isOriginal());

    // horizontal / vertical keys off edge
    v.edge = Plasma::Types::BottomEdge;
    QVERIFY(v.isHorizontal());
    QVERIFY(!v.isVertical());
    v.edge = Plasma::Types::LeftEdge;
    QVERIFY(v.isVertical());
    QVERIFY(!v.isHorizontal());

    // subcontainments membership
    v.subcontainments << Data::Generic(QStringLiteral("sub1"), QStringLiteral("Sub One"));
    QVERIFY(v.hasSubContainment(QStringLiteral("sub1")));
    QVERIFY(!v.hasSubContainment(QStringLiteral("nope")));
}

void DataTypesTest::view_operatorQStringMarkers()
{
    Data::View v(QStringLiteral("v1"), QStringLiteral("View One"));
    v.setState(Data::View::OriginFromLayout);

    // Both move flags set -> the combined up/down marker must win, not a single arrow.
    v.isMoveOrigin = true;
    v.isMoveDestination = true;
    const QString both = v;
    QVERIFY2(both.contains(QString::fromUtf8("↑↓")),
             qPrintable(QStringLiteral("combined move marker missing: %1").arg(both)));

    // Single-screen primary view: the Primary token appears exactly once.
    v.screensGroup = Latte::Types::SingleScreenGroup;
    v.onPrimary = true;
    const QString single = v;
    QCOMPARE(single.count(QStringLiteral("Primary")), 1);

    // A non-single-screen group must not get a stray Primary/Explicit suffix.
    v.screensGroup = Latte::Types::AllScreensGroup;
    const QString allScreens = v;
    QVERIFY(allScreens.contains(QStringLiteral("All Screens")));
    QCOMPARE(allScreens.count(QStringLiteral("Primary")), 0);
    QCOMPARE(allScreens.count(QStringLiteral("Explicit")), 0);
}

void DataTypesTest::screen_serializeRoundTrip()
{
    Data::Screen s;
    s.name = QStringLiteral("DP-1");
    s.geometry = QRect(10, 20, 1280, 720);

    QString serialized = s.serialize();
    QCOMPARE(serialized, QStringLiteral("DP-1:::10,20 1280x720"));

    // init() round-trips the serialized form back through the ::: splitter
    Data::Screen back;
    back.init(QStringLiteral("3"), serialized);
    QCOMPARE(back.id, QStringLiteral("3"));
    QCOMPARE(back.name, QStringLiteral("DP-1"));
    QCOMPARE(back.geometry, QRect(10, 20, 1280, 720));

    // the (id, serialized) ctor delegates to init()
    Data::Screen ctor(QStringLiteral("5"), serialized);
    QCOMPARE(ctor.id, QStringLiteral("5"));
    QCOMPARE(ctor.name, QStringLiteral("DP-1"));
    QCOMPARE(ctor.geometry, QRect(10, 20, 1280, 720));

    // equality excludes isActive/isRemovable (state, not data)
    Data::Screen eq = back;
    eq.isActive = true;
    eq.isRemovable = true;
    QVERIFY(eq == back);
    eq.geometry = QRect(0, 0, 1, 1);
    QVERIFY(eq != back);
}

void DataTypesTest::screen_isScreensGroup()
{
    Data::Screen all;
    all.id = QString::number(Data::Screen::ONALLSCREENSID);
    QVERIFY(all.isScreensGroup());

    Data::Screen allSecondary;
    allSecondary.id = QString::number(Data::Screen::ONALLSECONDARYSCREENSID);
    QVERIFY(allSecondary.isScreensGroup());

    Data::Screen primary;
    primary.id = QString::number(Data::Screen::ONPRIMARYID);
    QVERIFY(!primary.isScreensGroup());

    Data::Screen ordinary;
    ordinary.id = QStringLiteral("3");
    QVERIFY(!ordinary.isScreensGroup());
}

void DataTypesTest::viewsTable_hasContainmentIdRecursion()
{
    Data::ViewsTable views;

    Data::View v1(QStringLiteral("100"), QStringLiteral("View A"));
    v1.subcontainments << Data::Generic(QStringLiteral("201"), QStringLiteral("Sub of A"));
    Data::View v2(QStringLiteral("101"), QStringLiteral("View B"));

    views << v1 << v2;

    // top-level id
    QVERIFY(views.hasContainmentId(QStringLiteral("100")));
    QVERIFY(views.hasContainmentId(QStringLiteral("101")));
    // nested subcontainment id (the recursion this method exists for)
    QVERIFY(views.hasContainmentId(QStringLiteral("201")));
    // absent
    QVERIFY(!views.hasContainmentId(QStringLiteral("999")));
}

void DataTypesTest::viewsTable_operatorEqual()
{
    Data::ViewsTable lhs;
    lhs << Data::View(QStringLiteral("a"), QStringLiteral("A"))
        << Data::View(QStringLiteral("b"), QStringLiteral("B"));

    Data::ViewsTable rhs = lhs;
    QVERIFY(lhs == rhs);
    QVERIFY(!(lhs != rhs));

    //! isInitialized is not a row, but it is half of this comparison: Views::hasChangedData()
    //! is nothing but operator!=, so a views table that has been populated must not compare
    //! equal to one that never was.
    rhs.isInitialized = true;
    QVERIFY(lhs != rhs);
    lhs.isInitialized = true;
    QVERIFY(lhs == rhs);

    // fewer rows, same flag
    Data::ViewsTable shorter;
    shorter.isInitialized = true;
    shorter << Data::View(QStringLiteral("a"), QStringLiteral("A"));
    QVERIFY(lhs != shorter);

    // same ids and count, one row edited
    Data::ViewsTable renamed = lhs;
    renamed[QStringLiteral("b")].name = QStringLiteral("Renamed");
    QVERIFY(lhs != renamed);

    // same count, one id swapped out
    Data::ViewsTable swapped;
    swapped.isInitialized = true;
    swapped << Data::View(QStringLiteral("a"), QStringLiteral("A"))
            << Data::View(QStringLiteral("z"), QStringLiteral("B"));
    QVERIFY(lhs != swapped);

    // empty tables still answer through the flag
    Data::ViewsTable emptyLhs;
    Data::ViewsTable emptyRhs;
    QVERIFY(emptyLhs == emptyRhs);
    emptyRhs.isInitialized = true;
    QVERIFY(emptyLhs != emptyRhs);
}

void DataTypesTest::viewsTable_subtractedAndOnlyOriginals()
{
    Data::ViewsTable lhs;
    lhs << Data::View(QStringLiteral("a"), QStringLiteral("A"))
        << Data::View(QStringLiteral("b"), QStringLiteral("B"))
        << Data::View(QStringLiteral("c"), QStringLiteral("C"));

    Data::ViewsTable rhs;
    rhs << Data::View(QStringLiteral("a"), QStringLiteral("A"))
        << Data::View(QStringLiteral("c"), QStringLiteral("C"));

    Data::ViewsTable diff = lhs.subtracted(rhs);
    QCOMPARE(diff.rowCount(), 1);
    QVERIFY(diff.containsId(QStringLiteral("b")));

    // identical tables subtract to empty
    Data::ViewsTable same = lhs.subtracted(lhs);
    QVERIFY(same.isEmpty());

    // a subset subtracts to empty as well; this is what the save path hands to removeView()
    QVERIFY(rhs.subtracted(lhs).isEmpty());

    // onlyOriginals filters out cloned views
    Data::View original(QStringLiteral("o"), QStringLiteral("Original"));
    Data::View cloned(QStringLiteral("cl"), QStringLiteral("Cloned"));
    cloned.isClonedFrom = 5;             // makes isOriginal() false
    Data::ViewsTable mixed;
    mixed << original << cloned;
    Data::ViewsTable origs = mixed.onlyOriginals();
    QCOMPARE(origs.rowCount(), 1);
    QVERIFY(origs.containsId(QStringLiteral("o")));
    QVERIFY(!origs.containsId(QStringLiteral("cl")));
}

void DataTypesTest::viewsTable_appendTemporaryView()
{
    Data::ViewsTable views;
    Data::View v(QStringLiteral("real"), QStringLiteral("Real"));

    views.appendTemporaryView(v);
    QCOMPARE(views.rowCount(), 1);
    QCOMPARE(views[uint(0)].id, QStringLiteral("temp:1"));

    views.appendTemporaryView(v);
    QCOMPARE(views.rowCount(), 2);
    QCOMPARE(views[uint(1)].id, QStringLiteral("temp:2"));
}

void DataTypesTest::layoutsTable_subtractedAndFreeActivities()
{
    Data::LayoutsTable lhs;
    Data::Layout a; a.id = QStringLiteral("a"); a.name = QStringLiteral("A");
    Data::Layout b; b.id = QStringLiteral("b"); b.name = QStringLiteral("B");
    Data::Layout c; c.id = QStringLiteral("c"); c.name = QStringLiteral("C");
    lhs << a << b << c;

    Data::LayoutsTable rhs;
    rhs << a << c;

    Data::LayoutsTable diff = lhs.subtracted(rhs);
    QCOMPARE(diff.rowCount(), 1);
    QVERIFY(diff.containsId(QStringLiteral("b")));

    // identical tables subtract to empty
    QVERIFY(lhs.subtracted(lhs).isEmpty());
    // so does a subset, which is the same answer reached row by row
    QVERIFY(rhs.subtracted(lhs).isEmpty());

    // setLayoutForFreeActivities writes the free-activities sentinel into the matched row
    lhs.setLayoutForFreeActivities(QStringLiteral("b"));
    QVERIFY(lhs[QStringLiteral("b")].isForFreeActivities());
    // unmatched id is a no-op (no crash, others untouched)
    lhs.setLayoutForFreeActivities(QStringLiteral("missing"));
    QVERIFY(lhs[QStringLiteral("a")].activities.isEmpty());
}

void DataTypesTest::screenIdSentinels()
{
    QCOMPARE(Data::Screen::FIRSTSCREENID, 10);
    QCOMPARE(Data::Screen::NOSCREENID, -1);
    QCOMPARE(Data::View().screen, Data::Screen::FIRSTSCREENID);
    // QVERIFY: QCOMPARE would format the enum through the namespace meta-object, which this target does not compile
    QVERIFY(Data::Layout().backgroundStyle == Layout::ColorBackgroundStyle);
}

void DataTypesTest::preferences_defaultsMatchTheConstants()
{
    using Latte::Data::Preferences;
    const Preferences p;

    QCOMPARE(p.badgeStyle3D, Preferences::BADGE3DSTYLE);
    QCOMPARE(p.layoutsInformationWindow, Preferences::LAYOUTSINFORMATIONWINDOW);
    QCOMPARE(p.autostart, Preferences::AUTOSTART);
    QCOMPARE(p.borderlessMaximized, Preferences::BORDERLESSMAXIMIZED);
    QCOMPARE(p.contextMenuAlwaysActions, Latte::Data::ContextMenu::ACTIONSALWAYSVISIBLE);
    QCOMPARE(p.isAvailableGeometryBroadcastedToPlasma, Preferences::ISAVAILABLEGEOMETRYBROADCASTEDTOPLASMA);
    QCOMPARE(p.metaPressForAppLauncher, Preferences::METAPRESSFORAPPLAUNCHER);
    QCOMPARE(p.metaHoldForBadges, Preferences::METAHOLDFORBADGES);
    QCOMPARE(p.parabolicSpread, Preferences::PARABOLICSPREAD);
    QCOMPARE(p.screensDelay, Preferences::SCREENSDELAY);
    QCOMPARE(p.thicknessMarginInfluence, Preferences::THICKNESSMARGININFLUENCE);

    QVERIFY(p.inDefaultValues());
    const Preferences other;
    QVERIFY(p == other);
    QVERIFY(!(p != other));
}

void DataTypesTest::preferences_everyFieldCounts_data()
{
    QTest::addColumn<int>("field");

    QTest::newRow("badgeStyle3D") << 0;
    QTest::newRow("layoutsInformationWindow") << 1;
    QTest::newRow("autostart") << 2;
    QTest::newRow("borderlessMaximized") << 3;
    QTest::newRow("contextMenuAlwaysActions") << 4;
    QTest::newRow("isAvailableGeometryBroadcastedToPlasma") << 5;
    QTest::newRow("metaPressForAppLauncher") << 6;
    QTest::newRow("metaHoldForBadges") << 7;
    QTest::newRow("parabolicSpread") << 8;
    QTest::newRow("thicknessMarginInfluence") << 9;
    QTest::newRow("screensDelay") << 10;
}

//! operator==, inDefaultValues() and setToDefaults() each list every member by hand,
//! so a member dropped from one of them only shows when that member alone is changed.
void DataTypesTest::preferences_everyFieldCounts()
{
    using Latte::Data::Preferences;
    QFETCH(int, field);

    const Preferences pristine;
    Preferences changed;
    changePreferencesField(field, changed);

    QVERIFY(!(changed == pristine));
    QVERIFY(changed != pristine);
    QVERIFY(!changed.inDefaultValues());

    Preferences copied(changed);
    QVERIFY(copied == changed);
    Preferences assigned;
    assigned = changed;
    QVERIFY(assigned == changed);

    changed.setToDefaults();
    QVERIFY(changed.inDefaultValues());
    QVERIFY(changed == pristine);
}

void DataTypesTest::uniqueIdInfo_everyFieldCounts_data()
{
    QTest::addColumn<int>("field");

    QTest::newRow("newId") << 0;
    QTest::newRow("newName") << 1;
    QTest::newRow("oldId") << 2;
    QTest::newRow("oldName") << 3;
}

void DataTypesTest::uniqueIdInfo_everyFieldCounts()
{
    using Latte::Data::UniqueIdInfo;
    QFETCH(int, field);

    const UniqueIdInfo pristine;
    QVERIFY(pristine.newId.isEmpty() && pristine.newName.isEmpty()
            && pristine.oldId.isEmpty() && pristine.oldName.isEmpty());
    QVERIFY(pristine == UniqueIdInfo());

    UniqueIdInfo changed;
    switch (field) {
    case 0:
        changed.newId = QStringLiteral("x");
        break;
    case 1:
        changed.newName = QStringLiteral("x");
        break;
    case 2:
        changed.oldId = QStringLiteral("x");
        break;
    case 3:
        changed.oldName = QStringLiteral("x");
        break;
    default:
        QFAIL("unknown field row");
    }

    QVERIFY(!(changed == pristine));
    QVERIFY(changed != pristine);

    const UniqueIdInfo copied(changed);
    QVERIFY(copied == changed);

    changed = pristine;
    QVERIFY(changed == pristine);
    QVERIFY(!(changed != pristine));
}

QTEST_GUILESS_MAIN(DataTypesTest)
#include "datatypestest.moc"
