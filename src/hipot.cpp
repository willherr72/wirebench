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

// Order matches the six numeric fields after "Standard Settings, DC".
// Fixed editor units and limits from the 4200 Series manual §10.3.
// Extended voltage options cannot be established from the file.
struct Parameter {
    QString key, header, unit;
    int minimum, maximum;
};
const Parameter parameters[] = {
    {"dwVoltage", "DW_VOLTAGE", "V", 50, 1500},
    {"dwCurrent", "DW_CURRENT", "uA", 100, 1500},
    {"dwDwell", "DW_DWELL", "ms", 10, 120000},
    {"irVoltage", "IR_VOLTAGE", "V", 50, 1500},
    {"irResistance", "IR_RESISTANCE", "MOhm", 5, 1000},
    {"irTime", "IR_TESTTIME", "ms", 2, 120000},
};

// Convert only validated positive decimal quantities. Shift the decimal point
// exactly, so a value just outside the accepted range cannot round into it.
QString inEditorUnits(const QString &text) {
    const auto unit = text.section(' ', 1);
    const int shift = unit == "kV" || unit == "mA" || unit == "s" ? 3
                      : unit == "Ohm" ? -6 : unit == "kOhm" ? -3 : 0;
    QString digits = text.section(' ', 0, 0);
    int point = digits.section('.', 0, 0).size() + shift;
    digits.remove('.');
    if (point <= 0) {
        digits.prepend(QString(1 - point, '0'));
        point = 1;
    }
    digits = digits.leftJustified(point, '0');
    digits.insert(point, '.');
    while (digits.endsWith('0')) digits.chop(1);
    if (digits.endsWith('.')) digits.chop(1);
    while (digits.startsWith('0') && digits.size() > 1 && digits.at(1) != '.') digits.remove(0, 1);
    return digits;
}

bool inRange(const Parameter &param, const QString &value) {
    const auto n = quantity(value + " " + param.unit, {param.unit});
    return n >= param.minimum * 1000000000ULL && n <= param.maximum * 1000000000ULL;
}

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
    QStringList wires;
    for (const auto &line : parts[0].chopped(1).split('\n')) {
        const auto match = wire.match(line);
        const auto a = match.captured(1), b = match.captured(2);
        if (!match.hasMatch() || !same(match.captured(3), settings["WIRERES"], ohms) ||
            adjacent.value(a).contains(b))
            return {};
        adjacent[a].insert(b);
        adjacent[b].insert(a);
        wires << a + "," + b;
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

    const QStringList wiredPins = adjacent.keys();
    QStringList unusedLabels;
    for (const auto &pin : labels.keys())
        if (!adjacent.contains(pin)) unusedLabels << pin;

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
    bool readOnly = false;
    QVariantMap values;
    for (int i = 0; i < int(std::size(parameters)); ++i) {
        const auto &param = parameters[i];
        const auto value = inEditorUnits(profile[i + 2]);
        values[param.key] = value;
        if (!inRange(param, value)) readOnly = true;
    }
    return {{"readOnly", readOnly},
            {"settings", values},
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
            {"componentResistance", settings["COMPONENT_RESISTANCE"]},
            {"wireCount", wires.size()},
            {"wires", wires},
            {"wiredPins", wiredPins},
            {"unusedLabels", unusedLabels},
            {"nets", nets},
            {"labels", labels}};
}
} // namespace

bool HipotProgram::parse(const QByteArray &bytes) {
    const auto parsed = inspectHipot(bytes);
    if (parsed.isEmpty()) return false;
    data = bytes;
    info = parsed;
    return true;
}

QString HipotProgram::edit(const HipotProgram &original, const Edits &edits) {
    if (original.readOnly() || readOnly())
        return tr("This profile is outside the standard 4250 DC ranges and is read only.");
    const auto baseline = original.info["settings"].toMap();
    auto settings = info["settings"].toMap();
    for (auto it = edits.settings.cbegin(); it != edits.settings.cend(); ++it) {
        if (!settings.contains(it.key())) return tr("Unknown HiPot setting %1.").arg(it.key());
        settings[it.key()] = it.value().toString();
    }

    const auto wires = edits.wires.value_or(info["wires"].toStringList());
    if (wires.isEmpty()) return tr("Keep at least one WIRE instruction.");
    static const QRegularExpression pinId(R"(^J[12]-0(?:0[1-9]|1[0-9]|2[0-5])\z)");
    QSet<QString> seen;
    for (const auto &wire : wires) {
        const auto pins = wire.split(',');
        if (pins.size() != 2 || !pins[0].startsWith("J1-") || !pins[1].startsWith("J2-") ||
            !pinId.match(pins[0]).hasMatch() || !pinId.match(pins[1]).hasMatch())
            return tr("Select a J1 pin and a J2 pin from 001 to 025.");
        if (seen.contains(wire)) return tr("A WIRE instruction already connects %1.").arg(wire);
        seen.insert(wire);
    }

    auto labels = info["labels"].toMap();
    static const QRegularExpression signal(R"(^[A-Za-z0-9_+./#-][A-Za-z0-9_+./# -]*-[PS]\z)");
    for (auto it = edits.names.cbegin(); it != edits.names.cend(); ++it) {
        const auto pin = it.key();
        if (!pinId.match(pin).hasMatch()) return tr("Unknown pin %1.").arg(pin);
        const auto raw = it.value().toString();
        if (raw == labels.value(pin).toString()) continue;
        auto name = raw.trimmed();
        const auto suffix = pin.startsWith("J1-") ? "-P" : "-S";
        if (raw.contains('\r') || raw.contains('\n')) return tr("Use a single line for %1.").arg(pin);
        if (name.isEmpty()) {
            labels.remove(pin);
            continue;
        }
        if (name.endsWith("-P", Qt::CaseInsensitive) || name.endsWith("-S", Qt::CaseInsensitive))
            name = name.chopped(2) + name.right(2).toUpper();
        else
            name += suffix;
        if (!name.endsWith(suffix) || !signal.match(name).hasMatch())
            return tr("Check %1. Use a signal name such as GND%2.").arg(pin, suffix);
        labels[pin] = name;
    }
    if (labels != info["labels"].toMap()) {
        QSet<QString> used;
        for (const auto &value : labels) {
            const auto name = value.toString().trimmed().toUpper().replace("THROUGH", "THRU");
            if (used.contains(name)) return tr("Duplicate report name %1.").arg(name);
            used.insert(name);
        }
    }

    // Start from the original each time. Restoring a setting also restores its
    // original units, precision and spacing in both places (e.g. 2 vs 2.0 ms).
    const bool crlf = original.data.contains("\r\n");
    auto lines = QString::fromLatin1(original.data).replace("\r\n", "\n").split('\n');
    const int end = lines.indexOf("INSTRUCTIONS");
    const int index = lines.indexOf("HIPOT_PARAMETERS") + 2;
    auto profile = lines[index].split(',');
    for (int i = 0; i < int(std::size(parameters)); ++i) {
        const auto &p = parameters[i];
        const auto requested = settings[p.key].toString();
        if (!inRange(p, requested))
            return tr("%1 must be a decimal from %2 to %3 %4.").arg(p.header).arg(p.minimum).arg(p.maximum).arg(p.unit);
        const auto value = inEditorUnits(requested + " " + p.unit);
        settings[p.key] = value;
        if (value == baseline[p.key].toString()) continue;
        const auto replacement = value + " " + p.unit;
        const auto prefix = "    " + p.header + " , ";
        for (int row = 0; row < end; ++row) {
            if (!lines[row].startsWith(prefix)) continue;
            const auto old = lines[row].mid(prefix.size()).trimmed();
            lines[row].replace(lines[row].indexOf(old, prefix.size()), old.size(), replacement);
            break;
        }
        auto &cell = profile[i + 2];
        const auto old = cell.trimmed();
        cell.replace(cell.indexOf(old), old.size(), replacement);
    }
    lines[index] = profile.join(',');
    // Replace the later section first to keep the earlier line offsets valid.
    // Preserve existing label order and spelling, including legacy unsuffixed names.
    const auto originalLabels = original.info["labels"].toMap();
    if (labels != originalLabels) {
        const auto begin = lines.indexOf("CUSTOM_LABELS") + 2;
        const auto stop = lines.indexOf("END", begin);
        QMap<QString, QString> rawLines;
        QStringList order;
        for (auto i = begin; i < stop; ++i) {
            const auto pin = lines[i].section(',', 0, 0).trimmed();
            if (labels.contains(pin)) {
                order << pin;
                rawLines[pin] = lines[i];
            }
        }
        for (const auto &pin : labels.keys()) {
            if (rawLines.contains(pin)) continue;
            int at = 0;
            while (at < order.size() && order[at] < pin) ++at;
            order.insert(at, pin);
        }
        QStringList block;
        for (const auto &pin : order)
            block << (labels[pin] == originalLabels.value(pin) ? rawLines[pin]
                        : "     " + pin + ", " + labels[pin].toString());
        lines = lines.mid(0, begin) + block + lines.mid(stop);
    }

    const auto originalWires = original.info["wires"].toStringList();
    if (wires != originalWires) {
        const int begin = end + 2;
        QMap<QString, QString> rawLines;
        for (int i = 0; i < originalWires.size(); ++i) rawLines[originalWires[i]] = lines[begin + i];
        QStringList block;
        for (const auto &wire : wires) {
            const auto pins = wire.split(',');
            block << rawLines.value(wire, "    WIRE,   " + pins[0] + ",  " + pins[1] + ", " +
                                          original.info["wireResistance"].toString());
        }
        lines = lines.mid(0, begin) + block + lines.mid(begin + originalWires.size());
    }

    const auto draft = lines.join(crlf ? "\r\n" : "\n").toLatin1();
    if (draft.size() > 1024 * 1024) return tr("The edited file exceeds 1 MiB.");
    HipotProgram checked;
    if (!checked.parse(draft) || checked.readOnly() || checked.info["settings"].toMap() != settings ||
        checked.info["wires"].toStringList() != wires || checked.info["labels"].toMap() != labels)
        return tr("The edited HiPot profile did not pass verification.");
    *this = checked;
    return {};
}

QStringList HipotProgram::changesFrom(const HipotProgram &original) const {
    QStringList changes;
    for (const auto &p : parameters) {
        const auto before = original.info[p.key].toString();
        const auto after = info[p.key].toString();
        if (before != after) changes << p.header + "     " + before + "   →   " + after;
    }
    const auto oldWires = original.info["wires"].toStringList(), wires = info["wires"].toStringList();
    QStringList retained, previous;
    for (int i = 0; i < oldWires.size(); ++i) {
        if (wires.contains(oldWires[i])) previous << oldWires[i];
        else changes << tr("Remove WIRE %1    %2").arg(i + 1).arg(oldWires[i]);
    }
    for (int i = 0; i < wires.size(); ++i) {
        if (oldWires.contains(wires[i])) retained << wires[i];
        else changes << tr("Add WIRE %1    %2").arg(i + 1).arg(wires[i]);
    }
    if (retained != previous) changes << tr("WIRE instruction order changed.");
    const auto before = original.info["labels"].toMap(), after = info["labels"].toMap();
    QStringList pins = before.keys() + after.keys();
    pins.removeDuplicates();
    pins.sort();
    for (const auto &pin : pins) {
        if (before.value(pin) != after.value(pin))
            changes << pin + "     " + before.value(pin, "—").toString() + "   →   " + after.value(pin, "—").toString();
    }
    return changes;
}

QStringList HipotProgram::netChangesFrom(const HipotProgram &original) const {
    const auto before = original.info["nets"].toList(), after = info["nets"].toList();
    QStringList changes;
    QStringList disconnected;
    const auto now = info["wiredPins"].toStringList();
    for (const auto &pin : original.info["wiredPins"].toStringList())
        if (!now.contains(pin)) disconnected << pin;
    if (!disconnected.isEmpty()) changes << tr("Disconnected    %1").arg(disconnected.join(", "));
    for (const auto &net : before)
        if (!after.contains(net)) changes << tr("Previous net    %1").arg(net.toStringList().join(", "));
    for (const auto &net : after)
        if (!before.contains(net)) changes << tr("New net    %1").arg(net.toStringList().join(", "));
    if (changes.isEmpty() && info["wires"] != original.info["wires"])
        changes << tr("Wire steps changed. The connected groups are unchanged.");
    return changes;
}
