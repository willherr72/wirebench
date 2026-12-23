#include "wirelist.h"
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace {
QString pinId(const QRegularExpressionMatch &match) {
    return match.captured(1) + "-" + match.captured(2).rightJustified(3, '0');
}
} // namespace

bool Wirelist::validLabel(const QString &name) {
    static const QRegularExpression label(R"(^[A-Za-z_-][A-Za-z0-9_-]{0,29}\z)");
    static const QRegularExpression address(R"(^[Jj][0-9]+-[0-9]+\z)");
    return label.match(name).hasMatch() && !address.match(name).hasMatch();
}

QString Wirelist::parse(const QByteArray &input) {
    *this = {};
    const auto invalid = tr("Expected a standalone 4200 Series .wir with numeric J1/J2 points.");
    if (input.contains("\r\n") && input.count("\r\n") != input.count('\n')) return invalid;
    const auto text = QString::fromLatin1(input).replace("\r\n", "\n");
    if (text.contains(QRegularExpression(R"([\x00-\x08\x0b-\x1f\x7f])"))) return invalid;
    static const QRegularExpression point(R"((?<![\w-])(J[12])-(\d{1,3})(?![\w-]))");
    static const QRegularExpression assignment(R"(^(J[12])-(\d{1,3})\s*=\s*(\S+)\z)");
    static const QRegularExpression start(R"(^\([A-Za-z0-9_-]+\z)");
    static const QRegularExpression adapter(R"(^(J[12])\s+[A-Za-z0-9_-]+\z)");
    const QString signaturePrefix = "WIRE LIST SIGNATURE:";
    static const QRegularExpression numbered(R"(^\d+\s)");
    const auto lines = text.split('\n');
    QSet<QString> adapters, observed;
    bool started = false, signature = false, closed = false, continuation = false;
    for (int i = 0; i < lines.size(); ++i) {
        const auto line = lines[i].section('*', 0, 0).trimmed();
        if (line.isEmpty()) {
            if (header < 0 && insertAt == i && lines[i].trimmed().isEmpty()) ++insertAt;
            continue;
        }
        if (closed) return invalid;
        if (!started) {
            if (!start.match(line).hasMatch()) return invalid;
            started = true;
        } else if (line == ")") {
            closed = true;
        } else if (line == "LABELS") {
            if (header >= 0 || !signature || lines[i].contains('*')) return invalid;
            header = i;
            insertAt = i + 1;
        } else if (header >= 0) {
            const auto m = assignment.match(line);
            if (!m.hasMatch() || m.captured(2).toInt() == 0 || !adapters.contains(m.captured(1)) ||
                lines[i].contains('*') || !validLabel(m.captured(3)) || labels.contains(pinId(m)))
                return tr("Invalid or ambiguous .wir label on line %1.").arg(i + 1);
            const auto pin = pinId(m);
            assignments.insert(pin, i);
            labels.insert(pin, m.captured(3));
            insertAt = i + 1;
        } else if (!signature) {
            const auto m = adapter.match(line);
            if (m.hasMatch()) adapters.insert(m.captured(1));
            if (line.startsWith(signaturePrefix) && line.size() > signaturePrefix.size()) signature = true;
        } else {
            if (line.startsWith("LABELS", Qt::CaseInsensitive) || line.startsWith(signaturePrefix) ||
                line.startsWith('(') || assignment.match(line).hasMatch())
                return invalid;
            connections.readLine(line, i);
            // Points in numbered nets, continuation lines and component calls
            // are eligible. Never infer a connector's population from its ID.
            const bool row =
                numbered.match(line).hasMatch() || (continuation && point.match(line).capturedStart() == 0);
            continuation = false;
            if (row) {
                for (auto it = point.globalMatch(line); it.hasNext();) {
                    const auto m = it.next();
                    if (!adapters.contains(m.captured(1)) || m.captured(2).toInt() == 0) return invalid;
                    observed.insert(pinId(m));
                    continuation = true;
                }
            }
            insertAt = i + 1;
        }
    }
    if (!closed || !signature || observed.isEmpty()) return invalid;
    connections.finish();
    points = observed.values();
    points.sort();
    data = input;
    return {};
}

QString Wirelist::edit(const Wirelist &original, const QVariantMap &updates,
                       const std::optional<QStringList> &rows) {
    auto groups = connections.groups();
    if (rows) {
        const auto available = original.points + original.labels.keys();
        if (const auto error = original.connections.parseDraft(*rows, available, groups); !error.isEmpty())
            return error;
    }
    auto next = labels;
    for (auto it = updates.cbegin(); it != updates.cend(); ++it) {
        const auto pin = it.key(), name = it.value().toString().trimmed();
        if (!original.points.contains(pin) && !original.labels.contains(pin)) return tr("Unknown pin %1.").arg(pin);
        if (name.isEmpty())
            next.remove(pin);
        else if (!validLabel(name))
            return tr("Invalid .wir label for %1. Use 1–30 letters, digits, _ or -. Avoid leading digits and pin "
                      "addresses.")
                .arg(pin);
        else
            next[pin] = name;
    }
    if (next == labels && groups == connections.groups()) return {};
    if (next == original.labels && groups == original.connections.groups()) {
        *this = original;
        return {};
    }
    QSet<QString> seen;
    for (const auto &name : next) {
        const auto key = name.toString().toUpper();
        if (seen.contains(key)) return tr("Duplicate .wir label %1.").arg(name.toString());
        seen.insert(key);
    }
    // Rebuild from the original so undoing an edit restores exact spacing.
    // Label edits come first, so the original net line numbers are still valid.
    const QString newline = original.data.contains("\r\n") ? "\r\n" : "\n";
    auto lines = QString::fromLatin1(original.data).split(newline);
    QStringList additions;
    if (original.header < 0 && !next.isEmpty()) additions << "LABELS";
    for (auto it = next.cbegin(); it != next.cend(); ++it) {
        if (!original.labels.contains(it.key()))
            additions << it.key() + " = " + it.value().toString();
        else if (it.value() != original.labels.value(it.key())) {
            auto &line = lines[original.assignments.value(it.key())];
            const auto oldName = original.labels.value(it.key()).toString();
            line.replace(line.lastIndexOf(oldName), oldName.size(), it.value().toString());
        }
    }
    for (int i = additions.size() - 1; i >= 0; --i) lines.insert(original.insertAt, additions[i]);
    QList<int> removed;
    for (auto it = original.assignments.cbegin(); it != original.assignments.cend(); ++it)
        if (!next.contains(it.key())) removed.append(it.value());
    std::sort(removed.begin(), removed.end(), std::greater<int>());
    for (int i : removed) lines.removeAt(i);
    if (next.isEmpty() && !original.labels.isEmpty()) lines.removeAt(original.header);
    original.connections.rewrite(lines, groups);
    Wirelist check;
    const auto output = lines.join(newline).toLatin1();
    if (output.size() > 1024 * 1024 || !check.parse(output).isEmpty() || check.labels != next ||
        check.connections.groups() != groups ||
        (groups == original.connections.groups() && check.points != original.points))
        return tr("The edited .wir did not pass verification.");
    *this = check;
    return {};
}

QVariantMap Wirelist::view(const Wirelist &original) const {
    QStringList pins = original.points + original.labels.keys(), rows, columns, changes;
    pins.removeDuplicates();
    pins.sort();
    for (const auto &pin : pins) {
        (pin.startsWith("J1-") ? rows : columns).append(pin);
        if (labels.value(pin) != original.labels.value(pin))
            changes << pin + "     " + original.labels.value(pin, "—").toString() + "   →   " +
                           labels.value(pin, "—").toString();
    }
    QVariantList nets;
    const auto &groups = connections.groups();
    for (auto it = groups.cbegin(); it != groups.cend(); ++it)
        nets << QVariantMap{{"number", it.key()}, {"pins", it.value()}};
    return {{"standalone", true},
            {"rows", rows},
            {"columns", columns},
            {"nets", nets},
            {"netRows", connections.rows()},
            {"canEditNets", !groups.isEmpty()},
            {"netChanges", connections.changesFrom(original.connections)},
            {"labels", labels},
            {"changes", changes},
            {"text", QString::fromLatin1(data).replace("\r\n", "\n")}};
}
