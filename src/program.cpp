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
        R"rx(^    CUSTOMCOMPONENT,   cmpCoilRes, """(J1-0(?:0[1-9]|1[0-9]|2[0-5]))(?: \(([^()"]+)\))?"", ""(J2-0(?:0[1-9]|1[0-9]|2[0-5]))(?: \(([^()"]+)\))?"", ""([^"]+)"", ([^,]+), ([^"]+)", LABEL, \1-\3$)rx");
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
        Check c{match.captured(1), match.captured(3), match.captured(5), match.captured(6), match.captured(7)};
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

QByteArray Program::bytes() const {
    auto point = [&](const QString &pin) {
        return labels.contains(pin) ? pin + " (" + labels.value(pin) + ")" : pin;
    };
    QString text = header;
    for (const auto &c : checks) {
        text +=
            QStringLiteral(
                "    CUSTOMCOMPONENT,   cmpCoilRes, \"\"\"%1\"\", \"\"%2\"\", \"\"%3\"\", %4, %5\", LABEL, %6\n")
                .arg(point(c.from), point(c.to), c.expected, c.tolerance, c.settle, c.id());
    }
    text += footer;
    for (auto it = labels.cbegin(); it != labels.cend(); ++it)
        text += "     " + it.key() + ", " + it.value() + "\n";
    text += "END\n";
    if (crlf) text.replace("\n", "\r\n");
    return text.toLatin1();
}
