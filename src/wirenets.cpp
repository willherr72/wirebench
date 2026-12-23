#include "wirenets.h"
#include <QRegularExpression>
#include <QSet>
#include <utility>

namespace {
QString point(const QString &token) {
    static const QRegularExpression pattern(R"(^(J[12])-(\d{1,3})\z)");
    const auto m = pattern.match(token);
    if (!m.hasMatch() || m.captured(2).toInt() == 0) return {};
    return m.captured(1) + "-" + m.captured(2).rightJustified(3, '0');
}

int number(const QString &token) {
    static const QRegularExpression digits(R"(^[0-9]+\z)");
    return digits.match(token).hasMatch() ? token.toInt() : 0;
}

QString row(int id, const QStringList &pins) { return QString::number(id) + "  " + pins.join("  "); }
} // namespace

void WireNets::readLine(const QString &code, int index) {
    if (ambiguous || components) return;
    if (code == "CHECK COMPONENTS") {
        components = true;
        return;
    }
    auto fields = code.simplified().split(' ');
    const int id = number(fields.first());
    if (id > 0) {
        if (!members.isEmpty() && id <= members.lastKey()) {
            ambiguous = true;
            return;
        }
        members.insert(id, {});
        fields.removeFirst();
    } else if (members.isEmpty()) {
        // No net header. A parameter (e.g. HIPOT VOLTAGE) may precede the
        // first number. A stray point or bad delimiter is ambiguous.
        static const QRegularExpression suspect(R"(^[0-9+-]|\bJ[0-9]+-)");
        ambiguous = suspect.match(code).hasMatch();
        return;
    }
    if (fields.isEmpty()) ambiguous = true;
    for (const auto &field : fields) {
        const auto pin = point(field);
        if (pin.isEmpty()) {
            ambiguous = true;
            return;
        }
        members.last().append(pin);
    }
    if (!ambiguous) locations[members.lastKey()].append(index);
}

void WireNets::finish() {
    QSet<QString> used;
    for (const auto &pins : std::as_const(members)) {
        if (pins.size() < 2) ambiguous = true;
        for (const auto &pin : pins) {
            if (used.contains(pin)) ambiguous = true;
            used.insert(pin);
        }
    }
    if (ambiguous) {
        members.clear();
        locations.clear();
    }
}

QStringList WireNets::rows() const {
    QStringList result;
    for (auto it = members.cbegin(); it != members.cend(); ++it) result << row(it.key(), it.value());
    return result;
}

QStringList WireNets::changesFrom(const WireNets &base) const {
    QStringList result;
    auto all = base.members;
    all.insert(members);
    for (int id : all.keys()) {
        const auto before = base.members.value(id), after = members.value(id);
        if (before != after)
            result << tr("Net %1    %2    →    %3")
                          .arg(id)
                          .arg(before.isEmpty() ? "—" : before.join("  "),
                               after.isEmpty() ? "—" : after.join("  "));
    }
    return result;
}

QString WireNets::parseDraft(const QStringList &rows, const QStringList &allowed, Groups &result) const {
    if (members.isEmpty()) return tr("This wirelist has no supported net section. Only labels can be edited.");
    const QSet<QString> known(allowed.cbegin(), allowed.cend());
    QSet<QString> used;
    result.clear();
    for (int i = 0; i < rows.size(); ++i) {
        const auto line = rows[i].simplified();
        if (line.isEmpty()) continue;
        auto fields = line.split(' ');
        const int id = number(fields.takeFirst());
        if (!id || (!result.isEmpty() && id <= result.lastKey()) || fields.size() < 2)
            return tr("Line %1 needs a positive net number in ascending order and at least two pins.").arg(i + 1);
        for (const auto &token : fields) {
            const auto pin = point(token);
            if (!known.contains(pin)) return tr("Line %1 has a pin outside the opened wirelist.").arg(i + 1);
            if (used.contains(pin)) return tr("%1 appears more than once in the nets.").arg(pin);
            used.insert(pin);
            result[id].append(pin);
        }
    }
    return result.isEmpty() ? tr("Keep at least one net.") : QString();
}

void WireNets::rewrite(QStringList &lines, const Groups &next) const {
    if (members == next) return;
    // Keep unchanged nets byte-exact. Replace only the data on a changed
    // group's lines. Preserve comments, including those on deleted rows.
    QStringList output;
    int cursor = 0;
    auto added = next.cbegin();
    for (auto it = locations.cbegin(); it != locations.cend(); ++it) {
        const int id = it.key();
        const auto &indexes = it.value();
        while (cursor < indexes.first()) output << lines[cursor++];
        while (added != next.cend() && added.key() < id) {
            output << row(added.key(), added.value());
            ++added;
        }
        const bool keep = added != next.cend() && added.key() == id;
        const bool unchanged = keep && added.value() == members.value(id);
        for (int index : indexes) {
            while (cursor < index) output << lines[cursor++];
            const auto &line = lines[cursor++];
            if (unchanged) {
                output << line;
                continue;
            }
            const auto code = line.section('*', 0, 0);
            const auto data = code.trimmed();
            const int from = code.indexOf(data);
            QString replacement;
            if (keep && index == indexes.first()) replacement = row(id, added.value());
            if (!replacement.isEmpty() || line.contains('*'))
                output << line.left(from) + replacement + line.mid(from + data.size());
        }
        if (keep) ++added;
    }
    for (; added != next.cend(); ++added) output << row(added.key(), added.value());
    output += lines.mid(cursor);
    lines = output;
}
