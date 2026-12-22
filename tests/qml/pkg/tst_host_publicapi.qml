// Applets only ever see host.publicApi, which is a hand-written alias list per ability. A member
// added to a definition without its alias reads as `undefined` for every client while the
// containment, which reads the host directly, keeps working. This compares the two lists.
import QtQuick
import QtTest
import Stage 1.0

TestCase {
    id: root
    name: "HostPublicApiParity"
    when: windowShown
    visible: true
    width: 100
    height: 50

    // Baseline for subtracting what every Item has from what the definition adds.
    Item { id: plainItem }

    function instantiate(url) {
        const c = Qt.createComponent(url);
        verify(c.status === Component.Ready, "compile failed: " + c.errorString());
        const obj = createTemporaryObject(c, root, {});
        verify(obj, "instantiate failed: " + url);
        return obj;
    }

    function ownMembers(definition) {
        const base = {};
        for (var b in plainItem) {
            base[b] = true;
        }
        const own = {};
        for (var k in definition) {
            if (!base[k]) {
                own[k] = true;
            }
        }
        // <name>Changed is the notify signal of <name>, not a member of its own.
        const names = [];
        for (var n in own) {
            if (n.endsWith("Changed") && own[n.substring(0, n.length - 7)]) {
                continue;
            }
            names.push(n);
        }
        return names;
    }

    function test_publicApiCoversDefinition() {
        // mustSee proves the enumeration reaches the kind of member that row cares about (a
        // function for ThinTooltip), so an empty or partial for..in cannot pass for parity.
        // hostOnly members flow from the client to the containment (the plasmoid sets
        // local.requirements / local.showIsBlocked), so the host does not publish them back.
        const rows = [
            { ability: "Animations", mustSee: "requirements", hostOnly: ["requirements"] },
            { ability: "Containment", mustSee: "isFirstAppletInContainment", hostOnly: [] },
            { ability: "Debug", mustSee: "eventsSinkEnabled", hostOnly: [] },
            { ability: "Environment", mustSee: "isGraphicsSystemAccelerated", hostOnly: [] },
            { ability: "Indicators", mustSee: "isEnabled", hostOnly: [] },
            { ability: "Metrics", mustSee: "mask", hostOnly: [] },
            { ability: "MyView", mustSee: "groupId", hostOnly: [] },
            { ability: "ThinTooltip", mustSee: "show", hostOnly: ["showIsBlocked"] }
        ];

        const misses = [];
        for (var r = 0; r < rows.length; ++r) {
            const row = rows[r];
            const definition = instantiate(Stage.qmlModule("org/kde/latte/abilities/definition/" + row.ability + ".qml"));
            const host = instantiate(Stage.qmlModule("org/kde/latte/abilities/host/" + row.ability + ".qml"));
            const own = ownMembers(definition);

            verify(own.length > 0, row.ability + ": enumerated no definition members");
            verify(own.indexOf(row.mustSee) >= 0, row.ability + ": enumeration did not reach " + row.mustSee);
            verify(host.publicApi, row.ability + ": host has no publicApi");

            for (var i = 0; i < own.length; ++i) {
                const name = own[i];
                if (row.hostOnly.indexOf(name) >= 0) {
                    if (name in host.publicApi) {
                        misses.push(row.ability + "." + name + " is listed host-only but publicApi has it");
                    }
                } else if (!(name in host.publicApi)) {
                    misses.push(row.ability + "." + name + " is missing from publicApi: alias it, or list it as host-only");
                }
            }
            for (var h = 0; h < row.hostOnly.length; ++h) {
                if (own.indexOf(row.hostOnly[h]) < 0) {
                    misses.push(row.ability + "." + row.hostOnly[h] + " is listed host-only but the definition has no such member");
                }
            }
        }
        verify(misses.length === 0, misses.join(", "));
    }
}
