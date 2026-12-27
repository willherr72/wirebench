#include "backend.h"
#include <QSet>

namespace {
// Keep electrical changes separate from the (often much longer) list of
// display-code changes produced by a single pin rename.
struct Comparison {
    QVariantList values, names, codes, other;

    static void add(QVariantList &rows, const QString &field, const QString &before, const QString &after) {
        if (before != after)
            rows.append(QVariantMap{{"field", field}, {"before", before}, {"after", after}});
    }

    static QStringList keys(const QVariantMap &a, const QVariantMap &b) {
        QStringList result = a.keys() + b.keys();
        result.removeDuplicates();
        result.sort();
        return result;
    }

    void pins(const QVariantMap &a, const QVariantMap &b) {
        for (const auto &pin : keys(a, b))
            add(names, pin, a.value(pin).toString(), b.value(pin).toString());
    }

    // Only compare the relative order of retained checks. One inserted
    // instruction must not make every later instruction look reordered.
    void order(const QStringList &before, const QStringList &after) {
        QSet<QString> common(before.begin(), before.end());
        common.intersect(QSet<QString>(after.begin(), after.end()));
        QStringList a, b;
        for (const auto &id : before) if (common.contains(id)) a << id;
        for (const auto &id : after) if (common.contains(id)) b << id;
        for (qsizetype i = 0; i < a.size(); ++i) {
            if (a[i] == b[i]) continue;
            add(other, Backend::tr("First change in check order"), a[i], b[i]);
            break;
        }
    }

    void checks(const QVariantList &before, const QVariantList &after) {
        auto byPair = [](const QVariantList &pairs, QStringList &sequence) {
            QVariantMap result;
            for (const auto &pair : pairs) {
                const auto entry = pair.toMap();
                const QString id = entry["from"].toString() + "-" + entry["to"].toString();
                sequence << id;
                result.insert(id, entry);
            }
            return result;
        };
        QStringList first, second;
        const auto a = byPair(before, first), b = byPair(after, second);
        for (const auto &id : keys(a, b)) {
            const auto x = a.value(id).toMap(), y = b.value(id).toMap();
            add(values, id, x["description"].toString(), y["description"].toString());
            if (!x.isEmpty() && !y.isEmpty())
                add(codes, id, x["stepLabel"].toString(), y["stepLabel"].toString());
        }
        order(first, second);
    }

    void hipot(const QVariantMap &a, const QVariantMap &b) {
        const auto first = a["wires"].toStringList(), second = b["wires"].toStringList();
        for (const auto &wire : first)
            if (!second.contains(wire)) add(values, "WIRE", wire, {});
        for (const auto &wire : second)
            if (!first.contains(wire)) add(values, "WIRE", {}, wire);
        order(first, second);
        const QMap<QString, QString> fields{
            {"dwVoltage", "DW_VOLTAGE"}, {"dwCurrent", "DW_CURRENT"}, {"dwDwell", "DW_DWELL"},
            {"irVoltage", "IR_VOLTAGE"}, {"irResistance", "IR_RESISTANCE"}, {"irTime", "IR_TESTTIME"},
            {"wireResistance", "WIRERES"}, {"shortsResistance", "SHORTSRES"},
            {"componentResistance", "COMPONENT_RESISTANCE"},
            {"waitForButton", "HIPOT_WAITFORBUTTON"}, {"safetySwitch", "SIGNATURE_HIPOT_SAFETY_SWITCH"}};
        for (auto i = fields.cbegin(); i != fields.cend(); ++i)
            add(values, i.value(), a[i.key()].toString(), b[i.key()].toString());
    }

    void nets(const WireNets::Groups &before, const WireNets::Groups &after) {
        auto all = before;
        all.insert(after);
        for (const auto n : all.keys())
            add(values, Backend::tr("Net %1").arg(n), before.value(n).join(", "), after.value(n).join(", "));
    }
};
} // namespace

QVariantMap Backend::compareWith(const QString &referencePath) const {
    if (history.isEmpty()) return {{"error", tr("Open a program first.")}};
    Backend reference;
    if (!reference.load(referencePath, Mode::Auto)) return {{"error", reference.message()}};
    if (reference.history.first().index() != history.at(pos).index())
        return {{"error", tr("Choose two programs of the same type to compare.")}};

    const auto a = reference.view(), b = view();
    const auto before = reference.documentBytes(), after = documentBytes();
    Comparison diff;
    diff.pins(a["labels"].toMap(), b["labels"].toMap());
    QString scope;
    if (isStandalone()) {
        const auto &first = std::get<Wirelist>(reference.history.first()).nets().groups();
        const auto &second = std::get<Wirelist>(history.at(pos)).nets().groups();
        if (first.isEmpty() || second.isEmpty())
            scope = tr("Pin names only. At least one wirelist has no readable net section.");
        else {
            diff.nets(first, second);
            scope = tr("Numbered nets and pin names only. Review components, signatures and settings separately.");
        }
    } else {
        if (isHipot()) {
            diff.hipot(a, b);
            scope = tr("Compares WIRE steps, pin names, test limits, start and safety flags.");
        } else {
            diff.checks(a["pairs"].toList(), b["pairs"].toList());
            scope = tr("Checks are matched by physical pin pair. Differences include decimal formatting, such as 0.03 and .03.");
        }
        Comparison::add(diff.other, tr("Component script"), a["componentScript"].toString(),
                        b["componentScript"].toString());
    }
    Comparison::add(diff.other, tr("Line endings"), before.contains("\r\n") ? "CRLF" : "LF",
                    after.contains("\r\n") ? "CRLF" : "LF");
    return {{"reference", a["file"]}, {"current", b["file"]}, {"identical", before == after},
            {"scope", scope}, {"values", diff.values}, {"names", diff.names},
            {"codes", diff.codes}, {"other", diff.other}};
}
