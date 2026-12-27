#include "backend.h"

#include <QRegularExpression>
#include <QSet>

namespace {
// Parse physical position numbers, not offsets into the visible matrix.
// A connector may be sparse, for example "1-12, 25".
bool positions(const QString &text, const QString &side, QStringList &pins) {
    static const QRegularExpression range(R"(^([0-9]{1,3})(?:\s*-\s*([0-9]{1,3}))?\z)");
    if (text.size() > 256) return false;
    if (text.trimmed().isEmpty()) return true;
    for (const auto &part : text.split(',')) {
        const auto match = range.match(part.trimmed());
        if (!match.hasMatch()) return false;
        const int first = match.captured(1).toInt();
        const int last = !match.captured(2).isEmpty() ? match.captured(2).toInt() : first;
        if (first < 1 || last > 25 || first > last) return false;
        for (int n = first; n <= last; ++n) {
            const auto pin = side + "-" + QString::number(n).rightJustified(3, '0');
            if (pins.contains(pin)) return false;
            pins << pin;
        }
    }
    pins.sort();
    return true;
}

void includePins(QStringList &axis, const QStringList &pins) {
    axis.append(pins);
    axis.removeDuplicates();
    axis.sort();
}
} // namespace

QString Backend::prepareMatrix(Program &next, const QVariantMap &options, QVariantMap *preview) const {
    const auto mode = options["mode"].toString();
    const bool expand = mode == "extend", matching = mode == "matching", blank = mode == "blank";
    if (!blank && (!lowVoltage() || (!expand && !matching && mode != "pairs")))
        return tr("Choose a low-voltage program and a measurement pattern.");

    QStringList rows, columns;
    const auto first = options["rows"].toString();
    if (!positions(first, "J1", rows) ||
        !positions(matching ? first : options["columns"].toString(), "J2", columns))
        return tr("Use positions 1–25 once per side, for example 1-12, 25.");
    if (expand) {
        if (rows.isEmpty() && columns.isEmpty()) return tr("Enter new pins, sockets or both.");
    } else if (rows.isEmpty() || columns.isEmpty()) {
        return matching ? tr("Enter the numbers to match.") : tr("Enter positions for both connectors.");
    }

    if (blank) {
        // Only the known LV envelope is reused. No sample or donor checks,
        // names, limits on individual pairs or step labels enter the draft.
        if (lowVoltage()) {
            next.copySetup(current());
        } else {
            static const Program example = [] {
                Program program;
                program.parse(Program::example());
                return program;
            }();
            if (example.checks.isEmpty()) return tr("Cannot read the built-in program template.");
            next.copySetup(example);
        }
    } else {
        next = current();
    }
    includePins(next.rows, rows);
    includePins(next.columns, columns);
    if (preview) {
        preview->insert("rowCount", next.rows.size());
        preview->insert("columnCount", next.columns.size());
    }
    if (blank) return {};

    const auto &base = current();
    QSet<QString> existing;
    for (const auto &check : base.checks) existing.insert(check.id());
    const auto expected = options["expected"].toString().trimmed().toUpper();
    const auto tolerance = options["tolerance"].toString().trimmed();
    const auto settle = options["settle"].toString().trimmed();
    int skipped = 0;
    QStringList added;
    // Extend covers the new strips and their intersection. Leave gaps in
    // the original rectangle untouched, even if the input overlaps it.
    for (const auto &from : expand ? next.rows : rows) {
        for (const auto &to : expand ? next.columns : columns) {
            if (expand && base.rows.contains(from) && base.columns.contains(to)) continue;
            if (matching && from.right(3) != to.right(3)) continue;
            Check check{from, to, expected, tolerance, settle, {}};
            if (existing.contains(check.id())) {
                ++skipped;
                continue;
            }
            added << check.id();
            next.checks.append(check);
        }
    }
    if (preview) {
        preview->insert("ids", added);
        preview->insert("skipped", skipped);
    }
    if (added.isEmpty())
        return expand ? tr("Those positions already exist. Use All pairs to fill gaps.")
                      : tr("All requested pairs already have measurements.");
    if (expected.isEmpty() || tolerance.isEmpty() || settle.isEmpty())
        return tr("Enter resistance or INF, tolerance and settle time for the new checks.");
    if (auto error = next.validate(); !error.isEmpty()) return error;
    if (preview) preview->insert("description", next.checks.last().description());
    return {};
}

QVariantMap Backend::previewMatrix(const QVariantMap &options) const {
    Program next;
    QVariantMap plan;
    const auto error = prepareMatrix(next, options, &plan);
    if (!error.isEmpty()) plan.insert("error", error);
    return plan;
}

bool Backend::applyMatrix(const QVariantMap &options) {
    Program next;
    if (const auto error = prepareMatrix(next, options, nullptr); !error.isEmpty()) return report(error);
    if (options["mode"] != "blank") return record(next);
    pending.clear();
    pendingBlank = std::move(next);
    if (dirty()) emit discardRequested();
    else confirmOpen();
    return true;
}
