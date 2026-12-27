#include "program.h"
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <cmath>

QString Check::description() const {
    return expected + (expected == "INF" ? "" : " Ω") + "  ±" + tolerance + "%   " + settle + " s";
}
QString Check::kind() const {
    if (expected == "INF") return "open";
    if (expected.toDouble() == 5 && tolerance.toDouble() == 100) return "continuity";
    return "resistance";
}

QByteArray Program::example() {
    QFile f(":/example.txt");
    if (!f.open(QIODevice::ReadOnly)) return {};
    return f.readAll();
}

void Program::copySetup(const Program &source) {
    header = source.header;
    footer = source.footer;
    crlf = source.crlf;
}

QString Program::componentScript() const {
    return header.section("    DefaultComponentScript,  ", 1, 1).section('\n', 0, 0);
}

bool Program::exampleSetup() const {
    static const auto demo = templateHeader(QString::fromLatin1(example()));
    return header == demo;
}

QStringList Program::unusedPins() const {
    QSet<QString> used;
    for (const auto &c : checks) {
        used.insert(c.from);
        used.insert(c.to);
    }
    QStringList unused;
    for (const auto &pin : rows + columns)
        if (!used.contains(pin)) unused << pin;
    return unused;
}

QString Program::exportError() const {
    if (checks.isEmpty()) return tr("Add at least one measurement before exporting.");
    for (const auto &pin : unusedPins()) {
        if (labels.contains(pin))
            return tr("%1 has a name but no measurement. Add a check or clear its name before exporting.").arg(pin);
    }
    return {};
}

// Only the station-local component directive varies. Keep it opaque and
// byte-identical on export. Never resolve its path or execute its contents.
QString Program::templateHeader(const QString &input) {
    static const auto reference = QString::fromLatin1(example());
    const QString start = "\nINSTRUCTIONS\nBEGIN\n";
    const QString key = "    DefaultComponentScript,  ";
    const auto i = reference.indexOf(key);
    const auto directiveStart = input.indexOf(key);
    const auto end = reference.indexOf(start);
    if (i < 0 || end <= i || directiveStart < 0) return {};
    const auto eol = input.indexOf('\n', directiveStart);
    if (eol < 0 || eol - directiveStart > 320) return {};
    const auto value = input.mid(directiveStart + key.size(), eol - directiveStart - key.size());
    static const QRegularExpression directive(
        R"(^[A-Za-z]:\\(?:[A-Za-z0-9_()-][A-Za-z0-9_() .-]*\\)*[A-Za-z0-9_-][A-Za-z0-9_ .-]*\.[Cc][Mm][Pp],  [A-Z0-9]{6},  [0-9]{1,10},\z)");
    if (!directive.match(value).hasMatch()) return {};
    QString header = reference.first(end + start.size());
    header.replace(i, reference.indexOf('\n', i) - i, key + value);
    return header;
}

int Program::index(const QString &from, const QString &to) const {
    for (qsizetype i = 0; i < checks.size(); ++i)
        if (checks[i].from == from && checks[i].to == to) return i;
    return -1;
}

QString Program::parse(QByteArray data) {
    *this = Program();
    const auto original = data;
    crlf = data.contains("\r\n");
    if (crlf) data.replace("\r\n", "\n");
    const QString input = QString::fromLatin1(data);

    // Match fixed LV settings exactly, including the zero-voltage HiPot block.
    static const auto reference = QString::fromLatin1(example());
    const QString end = "END\n\nHIPOT_PARAMETERS\n";
    const QString labelsStart = "\nCUSTOM_LABELS\nBEGIN\n";
    header = templateHeader(input);
    footer = reference.mid(reference.indexOf(end),
                           reference.indexOf(labelsStart) + labelsStart.size() - reference.indexOf(end));
    if (header.isEmpty() || !reference.contains(end) || !reference.contains(labelsStart) ||
        !input.startsWith(header) || !input.contains(footer) || !input.endsWith("END\n"))
        return tr("Open a supported low-voltage Learn export. Other templates and incomplete files are "
                  "unsupported.");

    // Pin labels occur in both quoted component arguments and CUSTOM_LABELS.
    // Reject disagreements rather than using the last occurrence.
    static const QRegularExpression instruction(
        R"rx(^    CUSTOMCOMPONENT,   cmpCoilRes, """(J1-0(?:0[1-9]|1[0-9]|2[0-5]))(?: \(([^()"]+)\))?"", ""(J2-0(?:0[1-9]|1[0-9]|2[0-5]))(?: \(([^()"]+)\))?"", ""([^"]+)"", ([^,]+), ([^"]+)", LABEL, (\1-\3|cmpCoilRes\(\.\.[0-9A-FHJKLMNPR-Z]{6}\.\.\))$)rx");
    const auto blockEnd = input.indexOf(footer, header.size());
    if (blockEnd <= header.size() || input[blockEnd - 1] != '\n') return tr("The program has no complete checks.");
    const auto lines = input.mid(header.size(), blockEnd - header.size() - 1).split('\n');
    QSet<QString> seen;
    QMap<QString, QString> embedded;
    int lineNumber = header.count('\n');
    for (const auto &line : lines) {
        ++lineNumber;
        const auto match = instruction.match(line);
        if (!match.hasMatch()) return tr("Unsupported check on line %1.").arg(lineNumber);
        Check c{match.captured(1), match.captured(3), match.captured(5),
                match.captured(6), match.captured(7), match.captured(8)};
        if (seen.contains(c.id())) return tr("Duplicate pair %1.").arg(c.id());
        seen.insert(c.id());
        for (int n : {1, 3}) {
            const auto pin = match.captured(n), name = match.captured(n + 1);
            if (embedded.contains(pin) && embedded.value(pin) != name)
                return tr("Conflicting signal names for %1.").arg(pin);
            embedded[pin] = name;
        }
        checks.append(c);
    }
    for (auto it = embedded.cbegin(); it != embedded.cend(); ++it) {
        (it.key().startsWith("J1-") ? rows : columns).append(it.key());
        if (!it.value().isEmpty()) labels[it.key()] = it.value();
    }
    if (auto e = validate(); !e.isEmpty()) return e;
    // This comparison also catches missing, unreferenced or repeated labels,
    // mixed newlines, trailing instructions and noncanonical number spelling.
    if (bytes() != original) return tr("The label block or file formatting differs from the learned checks.");
    return {};
}

QString Program::validate() const {
    static const QRegularExpression signal(R"(^[A-Za-z0-9_+./#-][A-Za-z0-9_+./# -]*-[PS]$)");
    static const QRegularExpression decimal(R"(^(?:[0-9]+(?:\.[0-9]+)?|\.[0-9]+)\z)");
    auto number = [](const QString &s) {
        bool ok = false;
        double n = s.toDouble(&ok);
        return ok && std::isfinite(n) && decimal.match(s).hasMatch();
    };
    QSet<QString> used;
    for (auto i = labels.cbegin(); i != labels.cend(); ++i) {
        const auto name = i.value();
        if ((!rows.contains(i.key()) && !columns.contains(i.key())) || !signal.match(name).hasMatch() ||
            !name.endsWith(suffix(i.key())))
            return tr("Check %1. Use a signal name such as GND%2.").arg(i.key(), suffix(i.key()));
        // Report matrices fold THROUGH into THRU.
        QString shortName = name.toUpper().replace("THROUGH", "THRU");
        if (used.contains(shortName)) return tr("Duplicate report name %1.").arg(shortName);
        used.insert(shortName);
    }
    for (const auto &c : checks) {
        if (c.expected != "INF" && (!number(c.expected) || c.expected.toDouble() > 680000))
            return tr("%1 needs 0 to 680000 ohms or INF.").arg(c.id());
        if (!number(c.tolerance) || c.tolerance.toDouble() > 100)
            return tr("%1 needs a tolerance from 0 to 100 percent.").arg(c.id());
        if (!number(c.settle)) return tr("%1 needs a nonnegative settle time in seconds.").arg(c.id());
    }
    return {};
}

void Program::generateLearnLabels() {
    for (auto &c : checks)
        if (c.fixedLabel == c.id()) c.fixedLabel.clear();
}

QString Program::arguments(const Check &c) const {
    auto point = [&](const QString &pin) {
        return labels.contains(pin) ? pin + " (" + labels.value(pin) + ")" : pin;
    };
    return QStringLiteral("\"%1\", \"%2\", \"%3\", %4, %5")
        .arg(point(c.from), point(c.to), c.expected, c.tolerance, c.settle);
}

// Empirical Easy-Wire display label for the ASCII cmpCoilRes argument format.
// The initial state includes the fixed component prefix. The closing ')' and
// decimal spelling matter. CSV escaping belongs only to the outer file.
static QString coilLabel(const QString &args) {
    constexpr quint32 feedback[] = {0x5fe57bc5, 0x3fcaf78a, 0x6dc7ad95, 0x5b8f5b2a,
                                    0x254cf4d5, 0x58cbab2b, 0x31975656, 0x717cee2d};
    constexpr char alphabet[] = "0123456789ABCDEFHJKLMNPRSTUVWXYZ";
    quint32 state = 0x2dd18ca9;
    for (const auto ch : args + ')') {
        const quint32 mixed = state ^ ch.unicode();
        state = (mixed >> 8) ^ 0x1328e3fb;
        for (int bit = 0; bit < 8; ++bit)
            if (mixed & (1u << bit)) state ^= feedback[bit];
        if (qPopulationCount(mixed & 0x56000000u) % 2) state ^= 1u << 23;
    }
    QString code;
    for (int shift = 0; shift < 30; shift += 5) code += alphabet[(state >> shift) & 31];
    return "cmpCoilRes(.." + code + "..)";
}

QString Program::generatedLabel(const Check &c) const {
    return coilLabel(arguments(c));
}

QString Program::stepLabel(const Check &c) const {
    return c.fixedLabel.isEmpty() ? generatedLabel(c) : c.fixedLabel;
}

QByteArray Program::bytes() const {
    QString text = header;
    for (const auto &c : checks) {
        auto args = arguments(c);
        const auto label = c.fixedLabel.isEmpty() ? coilLabel(args) : c.fixedLabel;
        text += QStringLiteral("    CUSTOMCOMPONENT,   cmpCoilRes, \"%1\", LABEL, %2\n")
                    .arg(args.replace('"', "\"\""), label);
    }
    text += footer;
    for (auto it = labels.cbegin(); it != labels.cend(); ++it)
        text += "     " + it.key() + ", " + it.value() + "\n";
    text += "END\n";
    if (crlf) text.replace("\n", "\r\n");
    return text.toLatin1();
}
