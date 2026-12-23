#include "hipot.h"
#include "program.h"
#include <QRegularExpression>
#include <QSet>

namespace {
// Compare repeated settings by value. The header can say 2 ms while the
// Standard Settings block says 2.0 ms. Keep units explicit in both places.
// Compare the full decimal precision without floating-point rounding.
// At most 9 integral and 9 fractional digits fit in a 64-bit integer.
quint64 quantity(const QString &text, const QStringList &units) {
    static const QRegularExpression pattern(R"(^([0-9]{1,9})(?:\.([0-9]{1,9}))? ([a-zA-Z]+)\z)");
    const auto m = pattern.match(text);
    if (!m.hasMatch() || !units.contains(m.captured(3))) return 0;
    return m.captured(1).toULongLong() * 1000000000ULL + m.captured(2).leftJustified(9, '0').toUInt();
}
bool same(const QString &a, const QString &b, const QStringList &units) {
    const auto value = quantity(a, units);
    return value != 0 && value == quantity(b, units) && a.section(' ', 1) == b.section(' ', 1);
}
} // namespace

QVariantMap inspectHipot(QByteArray bytes) {
    if (bytes.contains("\r\n")) {
        if (bytes.count("\r\n") != bytes.count('\n')) return {};
        bytes.replace("\r\n", "\n");
    }
    if (bytes.contains('\r')) return {};
    const auto input = QString::fromLatin1(bytes);
    const auto reference = Program::templateHeader(input);
    if (reference.isEmpty()) return {};
    const auto start = input.indexOf("\nINSTRUCTIONS\nBEGIN\n");
    if (start < 0) return {};
    const auto header = input.first(start).split('\n');
    const auto base = reference.first(reference.indexOf("\nINSTRUCTIONS\nBEGIN\n")).split('\n');
    if (header.size() != base.size()) return {};

    const QSet<QString> fields = {"HIPOTASSEMBLY",
                                  "HIPOT_WAITFORBUTTON",
                                  "SIGNATURE_HIPOT_SAFETY_SWITCH",
                                  "LV_MODE",
                                  "WIRERES",
                                  "SHORTSRES",
                                  "COMPONENT_RESISTANCE",
                                  "DW_VOLTAGE",
                                  "IR_VOLTAGE",
                                  "DW_CURRENT",
                                  "DW_DWELL",
                                  "IR_RESISTANCE",
                                  "IR_TESTTIME"};
    QMap<QString, QString> settings;
    for (int i = 0; i < base.size(); ++i) {
        const auto key = base[i].section(',', 0, 0).trimmed();
        if (!fields.contains(key)) {
            if (header[i] != base[i]) return {};
            continue;
        }
        if (!header[i].startsWith("    " + key + " , ") || header[i].count(',') != 1) return {};
        settings[key] = header[i].section(',', 1).trimmed();
    }
    const QStringList flags{"On", "Off"};
    const QStringList ohms{"Ohm", "kOhm", "MOhm"};
    if (settings["HIPOTASSEMBLY"] != "On" || settings["LV_MODE"] != "0" ||
        !flags.contains(settings["HIPOT_WAITFORBUTTON"]) ||
        !flags.contains(settings["SIGNATURE_HIPOT_SAFETY_SWITCH"]) || !quantity(settings["WIRERES"], ohms) ||
        !quantity(settings["SHORTSRES"], ohms) || !quantity(settings["COMPONENT_RESISTANCE"], ohms))
        return {};

    // Strictly isolate the WIRE-only DC profile. No mixed instructions,
    // secondary profiles or executable directives are interpreted.
    const auto body = input.mid(start + QString("\nINSTRUCTIONS\nBEGIN\n").size());
    const auto parts = body.split("END\n\nHIPOT_PARAMETERS\nBEGIN\n");
    if (parts.size() != 2 || !parts[0].endsWith('\n')) return {};
    const auto tail = parts[1].split("\nEND\n\nCUSTOM_LABELS\nBEGIN\n");
    if (tail.size() != 2 || !tail[1].endsWith("END\n")) return {};
    auto profile = tail[0].split(',');
    for (auto &v : profile)
        v = v.trimmed();
    if (tail[0].contains('\n') || profile.size() != 10 || profile[0] != "Standard Settings" ||
        profile[1] != "DC" || profile[8] != "FALSE" || profile[9] != "0.0 ms" ||
        !same(profile[2], settings["DW_VOLTAGE"], {"V", "kV"}) ||
        !same(profile[3], settings["DW_CURRENT"], {"uA", "mA"}) ||
        !same(profile[4], settings["DW_DWELL"], {"ms", "s"}) ||
        !same(profile[5], settings["IR_VOLTAGE"], {"V", "kV"}) ||
        !same(profile[6], settings["IR_RESISTANCE"], ohms) ||
        !same(profile[7], settings["IR_TESTTIME"], {"ms", "s"}))
        return {};

    static const QRegularExpression wire(
        R"(^    WIRE, +(J1-0(?:0[1-9]|1[0-9]|2[0-5])), +(J2-0(?:0[1-9]|1[0-9]|2[0-5])), +([^,]+)\z)");
    QMap<QString, QSet<QString>> adjacent;
    int count = 0;
    for (const auto &line : parts[0].chopped(1).split('\n')) {
        const auto match = wire.match(line);
        const auto a = match.captured(1), b = match.captured(2);
        if (!match.hasMatch() || !same(match.captured(3), settings["WIRERES"], ohms) ||
            adjacent.value(a).contains(b))
            return {};
        adjacent[a].insert(b);
        adjacent[b].insert(a);
        ++count;
    }
    QVariantMap labels;
    const auto labelBlock = tail[1].chopped(4);
    if (!labelBlock.isEmpty()) {
        if (!labelBlock.endsWith('\n')) return {};
        static const QRegularExpression label(
            R"(^ +(J[12]-0(?:0[1-9]|1[0-9]|2[0-5])), +([A-Za-z0-9_+./#-][A-Za-z0-9_+./# -]*)\z)");
        for (const auto &line : labelBlock.chopped(1).split('\n')) {
            const auto m = label.match(line);
            if (!m.hasMatch() || labels.contains(m.captured(1))) return {};
            labels[m.captured(1)] = m.captured(2);
        }
    }

    // A bus may have many WIRE instructions. Show each connected group once.
    QVariantList nets;
    while (!adjacent.isEmpty()) {
        QStringList pending{adjacent.firstKey()}, pins;
        while (!pending.isEmpty()) {
            const auto pin = pending.takeLast();
            if (!adjacent.contains(pin)) continue;
            pins.append(pin);
            pending.append(adjacent.take(pin).values());
        }
        pins.sort();
        nets.append(pins);
    }
    return {{"readOnly", true},
            {"tester", "4250"},
            {"waveform", "DC"},
            {"dwVoltage", profile[2]},
            {"dwCurrent", profile[3]},
            {"dwDwell", profile[4]},
            {"irVoltage", profile[5]},
            {"irResistance", profile[6]},
            {"irTime", profile[7]},
            {"waitForButton", settings["HIPOT_WAITFORBUTTON"] == "On"},
            {"safetySwitch", settings["SIGNATURE_HIPOT_SAFETY_SWITCH"] == "On"},
            {"wireResistance", settings["WIRERES"]},
            {"shortsResistance", settings["SHORTSRES"]},
            {"wireCount", count},
            {"nets", nets},
            {"labels", labels}};
}
