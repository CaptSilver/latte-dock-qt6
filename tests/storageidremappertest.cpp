/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Pure unit tests for StorageIdRemapper — the id-assignment algorithm lifted
// from Storage::newUniqueIdsFile.  No KConfig, no Corona graph required.

#include "storageidremapper.h"

#include <QObject>
#include <QtTest>

using namespace Latte::Layouts;

#define QL(x) QStringLiteral(x)

//! Input with only the three id lists the algorithm started with, no preset containments.
static IdRemapInput plain(const QStringList &used, const QStringList &containments, const QStringList &applets)
{
    IdRemapInput input;
    input.usedIds = used;
    input.containmentIds = containments;
    input.appletIds = applets;
    return input;
}

//! Every id in [from, to), as the strings availableId() compares against.
static QStringList idRange(int from, int to)
{
    QStringList ids;
    ids.reserve(to - from);

    for (int i = from; i < to; ++i) {
        ids << QString::number(i);
    }

    return ids;
}

class StorageIdRemapperTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void availableId_findsFirstGapAtOrAboveBase();
    void availableId_exhaustionReturnsEmpty();
    void availableId_capIsMaxId();
    void remap_keepsHighFreeIdsUnchanged();
    void remap_firstFreshIdsStartAtTheBases();
    void remap_reassignsLowIds();
    void remap_reassignsCollidingUsedId();
    void remap_containmentsBeforeApplets_distinctRanges();
    void remap_appletAllocationSkipsContainmentAssignments();
    void remap_twoCycleCheckDoesNotCorruptNonCycleCase();
    void remap_emptyIdGetsFreshId();
    void mapped_passthroughForUnknownKey();
    void remap_orderKeyBehavior_unknownTokenMapsToEmpty();
    void remap_presetContainmentIdsAreKeptVerbatim();
    void remap_presetSwapIsNotCollapsedByTheTwoCycleFix();
    void remap_appletsAvoidPresetContainmentIds();
    void remap_otherContainmentsAvoidPresetIds();
    void remap_appletMovedOntoPresetKeyIsNotCollapsedByTheTwoCycleFix();
    void remap_reportsExhaustionForAnApplet();
    void remap_reportsExhaustionForAContainment();
    void remap_keepsAFreeIdAboveTheCapWhenEveryLowerIdIsTaken();
    void remap_reportsNoExhaustionOnAnOrdinaryInput();
};

void StorageIdRemapperTest::availableId_findsFirstGapAtOrAboveBase()
{
    // ({"12","13"},{},12) → "14": 12 taken, 13 taken, 14 is first gap
    QCOMPARE(StorageIdRemapper::availableId({QL("12"), QL("13")}, {}, 12), QL("14"));
    // ({},{},12) → "12": nothing taken, base is free
    QCOMPARE(StorageIdRemapper::availableId({}, {}, 12), QL("12"));
    // ({"40"},{"41"},40) → "42": 40 in all, 41 in assigned, 42 free
    QCOMPARE(StorageIdRemapper::availableId({QL("40")}, {QL("41")}, 40), QL("42"));
    // ({"5"},{},12) → "12": 5 is in all but below base; base=12 is free
    QCOMPARE(StorageIdRemapper::availableId({QL("5")}, {}, 12), QL("12"));
}

void StorageIdRemapperTest::availableId_exhaustionReturnsEmpty()
{
    // Only slot at base=31999 is taken; 32000 is the exclusive cap → exhausted
    QCOMPARE(StorageIdRemapper::availableId({QL("31999")}, {}, 31999), QL(""));
}

void StorageIdRemapperTest::availableId_capIsMaxId()
{
    const QString last = QString::number(StorageIdRemapper::MAXID - 1);

    // The last id below the cap is handed out while it is free, and is the end of the range once taken.
    QCOMPARE(StorageIdRemapper::availableId({}, {}, StorageIdRemapper::MAXID - 1), last);
    QCOMPARE(StorageIdRemapper::availableId({last}, {}, StorageIdRemapper::MAXID - 1), QString());
    // The cap itself is never handed out.
    QCOMPARE(StorageIdRemapper::availableId({}, {}, StorageIdRemapper::MAXID), QString());
}

void StorageIdRemapperTest::remap_firstFreshIdsStartAtTheBases()
{
    const QString cBase = QString::number(StorageIdRemapper::CONTAINMENTIDBASE);
    const QString aBase = QString::number(StorageIdRemapper::APPLETIDBASE);
    const QString belowC = QString::number(StorageIdRemapper::CONTAINMENTIDBASE - 1);
    const QString belowA = QString::number(StorageIdRemapper::APPLETIDBASE - 1);

    // Ids below each base get the base itself.
    IdRemap low = StorageIdRemapper::remap(plain({}, {belowC}, {belowA}));
    QCOMPARE(low.assigned.value(belowC), cBase);
    QCOMPARE(low.assigned.value(belowA), aBase);

    // Ids at the base are kept.
    IdRemap kept = StorageIdRemapper::remap(plain({}, {cBase}, {aBase}));
    QCOMPARE(kept.assigned.value(cBase), cBase);
    QCOMPARE(kept.assigned.value(aBase), aBase);
}

void StorageIdRemapperTest::remap_keepsHighFreeIdsUnchanged()
{
    // usedIds empty → no collisions; containment 12 and applet 40 keep themselves
    IdRemap r = StorageIdRemapper::remap(plain({}, {QL("12")}, {QL("40")}));
    QCOMPARE(r.assigned.value(QL("12")), QL("12"));
    QCOMPARE(r.assigned.value(QL("40")), QL("40"));
}

void StorageIdRemapperTest::remap_reassignsLowIds()
{
    // Containment "1" < 12 → reassigned to 12 (lowest free containment base).
    // Applet "5" < 40 → reassigned to 40 (lowest free applet base).
    IdRemap r = StorageIdRemapper::remap(plain({}, {QL("1")}, {QL("5")}));
    QCOMPARE(r.assigned.value(QL("1")), QL("12"));
    QCOMPARE(r.assigned.value(QL("5")), QL("40"));
}

void StorageIdRemapperTest::remap_reassignsCollidingUsedId()
{
    // Destination already has id "12"; importing a containment also numbered "12"
    // must receive the next free id (13).
    IdRemap r = StorageIdRemapper::remap(plain({QL("12")}, {QL("12")}, {}));
    QCOMPARE(r.assigned.value(QL("12")), QL("13"));
}

void StorageIdRemapperTest::remap_containmentsBeforeApplets_distinctRanges()
{
    // Low-numbered containments/applets all get fresh ids from their respective bases.
    // Containments: "1"→12, "2"→13.  Applets: "3"→40, "4"→41.
    IdRemap r = StorageIdRemapper::remap(plain({}, {QL("1"), QL("2")}, {QL("3"), QL("4")}));
    QCOMPARE(r.assigned.value(QL("1")), QL("12"));
    QCOMPARE(r.assigned.value(QL("2")), QL("13"));
    QCOMPARE(r.assigned.value(QL("3")), QL("40"));
    QCOMPARE(r.assigned.value(QL("4")), QL("41"));
}

void StorageIdRemapperTest::remap_appletAllocationSkipsContainmentAssignments()
{
    // Containment "50" keeps id "50" (assignedIds=["50"]).
    // Applet "50": 50 >= 40 ✓, not in usedIds ✓, but "50" IS in assignedIds
    // → goes to availableId([], ["50"], 40) → "40".
    // The applet pass overwrites the "50" key in assigned, so assigned["50"]="40".
    IdRemap r = StorageIdRemapper::remap(plain({}, {QL("50")}, {QL("50")}));
    QCOMPARE(r.assigned.value(QL("50")), QL("40"));
}

void StorageIdRemapperTest::remap_twoCycleCheckDoesNotCorruptNonCycleCase()
{
    // The "PROBLEM APPEARED" 2-cycle fix fires when assigned[assigned[X]] == X for X != assigned[X].
    // Exhaustive analysis (see report) shows natural inputs cannot trigger this condition with the
    // current algorithm: any id that forces a remap is either < base (so unavailable as a return
    // value) or in usedIds (so excluded from availableId returns). The fix is defensive dead code.
    //
    // This test verifies the fix does NOT corrupt a near-cycle: X→Y where Y is also a key in
    // assigned, but assigned[Y] != X (no true cycle).
    //
    // usedIds={"12"}, containmentIds={"12","13"}:
    // "12": in usedIds → availableId({"12"}, [], 12) → "13". assigned["12"]="13". assignedIds=["13"]
    // "13": 13>=12 ✓, not in usedIds ✓, "13" IS in assignedIds → availableId({"12"}, ["13"], 12)
    //       → i=12: in all, i=13: in assigned, i=14 → "14". assigned["13"]="14".
    // 2-cycle check "12": value="13", assigned["13"]="14" ≠ "12" → no fix fires.
    IdRemap r = StorageIdRemapper::remap(plain({QL("12")}, {QL("12"), QL("13")}, {}));
    QCOMPARE(r.assigned.value(QL("12")), QL("13"));
    QCOMPARE(r.assigned.value(QL("13")), QL("14"));
}

void StorageIdRemapperTest::remap_emptyIdGetsFreshId()
{
    // Empty string → toInt() == 0, which is < 12 → gets a fresh id from base 12.
    IdRemap r = StorageIdRemapper::remap(plain({}, {QL("")}, {}));
    QCOMPARE(r.assigned.value(QL("")), QL("12"));
}

void StorageIdRemapperTest::mapped_passthroughForUnknownKey()
{
    // IdRemap::mapped() passes through ids not in the assignment map.
    IdRemap r;
    QCOMPARE(r.mapped(QL("99")), QL("99"));
}

void StorageIdRemapperTest::remap_orderKeyBehavior_unknownTokenMapsToEmpty()
{
    // In Storage::newUniqueIdsFile the order-key rewrite does `assigned[token]` (operator[]),
    // which INSERTS an empty QString for unknown tokens.  The adapter uses
    // r.assigned.value(token, QString()) to stay output-equivalent without the
    // side-effecting insert — unknown token → "".
    //
    // Verify: a token that is NOT in containmentIds/appletIds is absent from
    // r.assigned, so r.assigned.value(token, QString()) returns "".
    IdRemap r = StorageIdRemapper::remap(plain({}, {QL("12")}, {QL("40")}));
    // "99" was never an original id → not in assigned
    QVERIFY(!r.assigned.contains(QL("99")));
    QCOMPARE(r.assigned.value(QL("99"), QString()), QString());
    // Confirm value() returns "" without inserting (const access, no side effect):
    int sizeBefore = r.assigned.size();
    QString got = r.assigned.value(QL("99"), QString());
    QCOMPARE(got, QString());
    QCOMPARE(r.assigned.size(), sizeBefore); // no insert happened
}

void StorageIdRemapperTest::remap_presetContainmentIdsAreKeptVerbatim()
{
    // The containments were already created (by the corona) and own these ids; the
    // remap must not second-guess them, even when they are below the usual base.
    IdRemapInput input;
    input.containmentIds = {QL("12"), QL("20")};
    input.presetContainmentIds = {{QL("12"), QL("5")}, {QL("20"), QL("31")}};

    IdRemap r = StorageIdRemapper::remap(input);

    QCOMPARE(r.assigned.value(QL("12")), QL("5"));
    QCOMPARE(r.assigned.value(QL("20")), QL("31"));
}

void StorageIdRemapperTest::remap_presetSwapIsNotCollapsedByTheTwoCycleFix()
{
    // The preset ids are decisions the corona already made, so they stay even when
    // they look like a swap: "10" maps to 9 and "9" to 10. The two-cycle fix would
    // turn that into the identity and point both references at the wrong containment.
    IdRemapInput input;
    input.containmentIds = {QL("10"), QL("9")};
    input.presetContainmentIds = {{QL("10"), QL("9")}, {QL("9"), QL("10")}};

    IdRemap r = StorageIdRemapper::remap(input);

    QCOMPARE(r.assigned.value(QL("10")), QL("9"));
    QCOMPARE(r.assigned.value(QL("9")), QL("10"));
}

void StorageIdRemapperTest::remap_appletsAvoidPresetContainmentIds()
{
    // Applet 40 would keep its id, but a containment now owns 40.
    IdRemapInput input;
    input.containmentIds = {QL("12")};
    input.appletIds = {QL("40")};
    input.presetContainmentIds = {{QL("12"), QL("40")}};

    IdRemap r = StorageIdRemapper::remap(input);

    QCOMPARE(r.assigned.value(QL("12")), QL("40"));
    QCOMPARE(r.assigned.value(QL("40")), QL("41"));
}

void StorageIdRemapperTest::remap_otherContainmentsAvoidPresetIds()
{
    // Only "13" has a preset id (12). "12" would keep itself, but that id now
    // belongs to another containment, so it moves on.
    IdRemapInput input;
    input.containmentIds = {QL("12"), QL("13")};
    input.presetContainmentIds = {{QL("13"), QL("12")}};

    IdRemap r = StorageIdRemapper::remap(input);

    QCOMPARE(r.assigned.value(QL("13")), QL("12"));
    QCOMPARE(r.assigned.value(QL("12")), QL("13"));
}

void StorageIdRemapperTest::remap_appletMovedOntoPresetKeyIsNotCollapsedByTheTwoCycleFix()
{
    // The file's containment "45" was created by the corona as 61, and the file also
    // has an applet "61". The applet has to move off 61 and lands on 45, so the two
    // look like a swap. Collapsing it would put the applet back on 61, the id the
    // containment owns, and leave the containment's own id mapped to 45.
    IdRemapInput input;
    input.usedIds = {QL("1"), QL("40"), QL("41"), QL("42"), QL("43"), QL("44"), QL("61")};
    input.containmentIds = {QL("45")};
    input.appletIds = {QL("61")};
    input.presetContainmentIds = {{QL("45"), QL("61")}};

    IdRemap r = StorageIdRemapper::remap(input);

    QCOMPARE(r.assigned.value(QL("45")), QL("61"));
    QCOMPARE(r.assigned.value(QL("61")), QL("45"));
}

void StorageIdRemapperTest::remap_reportsExhaustionForAnApplet()
{
    // every applet id is taken, so applet "2" has nowhere to go
    IdRemap r = StorageIdRemapper::remap(plain(idRange(StorageIdRemapper::APPLETIDBASE, StorageIdRemapper::MAXID), {}, {QL("2")}));

    QVERIFY(r.exhausted);
    QVERIFY(!r.assigned.values().contains(QString()));
}

void StorageIdRemapperTest::remap_reportsExhaustionForAContainment()
{
    IdRemap r = StorageIdRemapper::remap(plain(idRange(StorageIdRemapper::CONTAINMENTIDBASE, StorageIdRemapper::MAXID), {QL("1")}, {}));

    QVERIFY(r.exhausted);
    QVERIFY(!r.assigned.values().contains(QString()));
}

void StorageIdRemapperTest::remap_keepsAFreeIdAboveTheCapWhenEveryLowerIdIsTaken()
{
    // an id of the file at or above MAXID is kept when free: exhaustion is about fresh ids only
    IdRemap r = StorageIdRemapper::remap(plain(idRange(StorageIdRemapper::APPLETIDBASE, StorageIdRemapper::MAXID), {}, {QL("40000")}));

    QVERIFY(!r.exhausted);
    QCOMPARE(r.assigned.value(QL("40000")), QL("40000"));
}

void StorageIdRemapperTest::remap_reportsNoExhaustionOnAnOrdinaryInput()
{
    IdRemap r = StorageIdRemapper::remap(plain({}, {QL("1")}, {QL("5")}));

    QVERIFY(!r.exhausted);
}

QTEST_GUILESS_MAIN(StorageIdRemapperTest)

#include "storageidremappertest.moc"
