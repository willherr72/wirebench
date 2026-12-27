#include "cli.h"
#include "names.h"
#include "ctl.h"
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTextStream>
#include <QRegularExpression>

int cli(QStringList args) {
    if (args.value(0) == "ctl") return ctl(args.mid(1));
    QTextStream out(stdout), err(stderr);
    const bool json = args.removeAll("--json");
    const QString usage = "wirebench [open] [FILE]\nwirebench check FILE [--json]\n"
                          "wirebench compare REFERENCE CURRENT [--json]\n"
                          "wirebench new OUTPUT [--setup INPUT] ADDITIONS [--name PIN=SIGNAL] [--json]\n"
                          "wirebench export INPUT OUTPUT [--name PIN=SIGNAL] [--pair "
                          "J1-001,J2-001,OHMS|INF,PERCENT,SECONDS] [ADDITIONS] [--regenerate-labels] [--json]\n"
                          "  ADDITIONS: --add-pair J1-001,J2-001,OHMS|INF,PERCENT,SECONDS\n"
                          "             --add-grid PINS,SOCKETS,OHMS|INF,PERCENT,SECONDS\n"
                          "             --matching POSITIONS,OHMS|INF,PERCENT,SECONDS\n"
                          "             --extend NEW_PINS,NEW_SOCKETS,OHMS|INF,PERCENT,SECONDS\n"
                          "wirebench hipot INPUT [--output NEW.txt] [--dw-voltage V] [--dw-current uA] "
                          "[--dw-dwell ms] [--ir-voltage V] [--ir-resistance MOhm] [--ir-time ms] "
                          "[--name PIN=SIGNAL] [--add-wire J1-PIN,J2-PIN] [--remove-wire J1-PIN,J2-PIN] "
                          "[--replace-wire OLD_J1,OLD_J2,NEW_J1,NEW_J2] [--json]\n"
                          "wirebench wir FILE.wir [--name PIN=LABEL] [--set-net N=PIN,PIN,...] "
                          "[--remove-net N] [--output NEW.wir] [--json]\n"
                          "wirebench copy-names SOURCE TARGET [--netnames] [--replace] [--include-unused] "
                          "[--output NEW] [--json]\n"
                          "wirebench ctl --help\n"
                          "wirebench skill install [--json]\n";
    auto fail = [&](const QString &s) {
        if (json)
            err << QJsonDocument::fromVariant(QVariantMap{{"error", s}}).toJson(QJsonDocument::Compact) << '\n';
        else
            err << s << '\n';
        return 1;
    };
    if (args == QStringList{"--help"} || args == QStringList{"-h"}) {
        out << usage;
        return 0;
    }
    if (args == QStringList{"--version"}) {
        out << "wirebench " << WIREBENCH_VERSION << '\n';
        return 0;
    }
    if (args == QStringList{"skill", "install"}) {
        QString path = QDir::homePath() + "/.agents/skills/wirebench";
        QFile source(":/SKILL.md"), dest(path + "/SKILL.md");
        if (!source.open(QIODevice::ReadOnly) || !QDir().mkpath(path) ||
            !dest.open(QIODevice::NewOnly | QIODevice::WriteOnly) || dest.write(source.readAll()) != source.size())
            return fail("Cannot install skill. Check for an existing SKILL.md.");
        out << (json ? "{\"installed\":true}" : path) << '\n';
        return 0;
    }
    if (args.value(0) == "compare") {
        if (args.size() != 3) return fail(usage);
        Backend b;
        if (!b.load(args[2], Backend::Mode::Auto)) return fail(b.message());
        const auto result = b.compareWith(args[1]);
        if (result.contains("error")) return fail(result["error"].toString());
        if (json) {
            out << QJsonDocument::fromVariant(result).toJson(QJsonDocument::Compact) << '\n';
        } else {
            out << args[1] << " → " << args[2] << '\n' << result["scope"].toString() << '\n';
            out << (result["identical"].toBool() ? "Identical files" : "Files differ") << '\n';
            for (const auto key : {"values", "names", "codes", "other"}) {
                const auto items = result[key].toList();
                if (items.isEmpty()) continue;
                out << key << " (" << items.size() << ")\n";
                for (const auto &item : items) {
                    const auto row = item.toMap();
                    out << row["field"].toString() << "    " << row["before"].toString()
                        << " → " << row["after"].toString() << '\n';
                }
            }
        }
        return 0;
    }
    if (args.value(0) == "wir" || args.value(0) == "copy-names") {
        const bool copy = args[0] == "copy-names";
        const int first = copy ? 3 : 2;
        if (args.size() < first) return fail(usage);
        Backend b;
        if (!b.load(args[first-1], copy ? Backend::Mode::Auto : Backend::Mode::Standalone)) return fail(b.message());
        bool replace = false, nets = false, unused = false;
        QString output;
        QVariantMap names;
        QMap<int, QString> netEdits;
        for (int i = first; i < args.size(); ++i) {
            const auto option = args[i];
            const auto value = args.value(i+1);
            if (copy && option == "--replace") replace = true;
            else if (copy && option == "--netnames") nets = true;
            else if (copy && option == "--include-unused") unused = true;
            else if (value.isEmpty() || value.startsWith("--")) return fail(usage);
            else if (option == "--output" && output.isEmpty()) {
                output = value;
                ++i;
            } else if (!copy && (option == "--set-net" || option == "--remove-net")) {
                const bool remove = option == "--remove-net";
                const auto number = value.section('=', 0, 0);
                if (!QRegularExpression("^[0-9]+$").match(number).hasMatch() || number.toInt() <= 0 ||
                    value.count('=') != (remove ? 0 : 1)) return fail(usage);
                const int id = number.toInt();
                if (netEdits.contains(id)) return fail("Repeated net number.");
                const auto pins = value.section('=', 1).split(',');
                if (!remove && (pins.size() < 2 || pins.contains("") || value.contains(QRegularExpression("\\s"))))
                    return fail(usage);
                netEdits[id] = remove ? QString() : QString::number(id) + " " + pins.join(" ");
                ++i;
            } else if (!copy && option == "--name" && value.count('=') == 1) {
                const auto pin = value.section('=', 0, 0);
                if (names.contains(pin)) return fail("Repeated pin name.");
                names[pin] = value.section('=', 1);
                ++i;
            } else return fail(usage);
        }
        if (!netEdits.isEmpty()) {
            QMap<int, QString> groups;
            for (const auto &line : b.view()["netRows"].toStringList())
                groups[line.section(' ', 0, 0).toInt()] = line;
            for (auto it = netEdits.cbegin(); it != netEdits.cend(); ++it) {
                if (it.value().isEmpty()) {
                    if (!groups.remove(it.key())) return fail("No such net to remove.");
                } else groups[it.key()] = it.value();
            }
            if (!b.updateNets(groups.values())) return fail(b.message());
        }
        QVariantMap summary;
        if (copy) {
            const auto input = NameSource::read(args[1]);
            if (input.contains("error")) return fail(input["error"].toString());
            if (nets && input["netnames"].toMap().isEmpty()) return fail("No NETNAMES in the source.");
            if (unused && !b.view().contains("wiredPins")) return fail("--include-unused requires a HiPot target.");
            nets = nets || input["labels"].toMap().isEmpty();
            summary = b.previewNames(input, {}, replace, nets, unused);
            if (!summary["error"].toString().isEmpty()) return fail(summary["error"].toString());
            summary.remove("error");
            summary["source"] = args[1];
            summary["netnames"] = nets;
            names = summary["updates"].toMap();
            if (!output.isEmpty() && names.isEmpty()) return fail("No names to copy. No file written.");
        }
        if (!names.isEmpty() && !b.updateNames(names)) return fail(b.message());
        if (!output.isEmpty() && !b.save(output)) return fail(b.message());
        auto doc = b.view();
        if (!copy) {
            doc.remove("text");
            summary = doc;
        }
        summary["file"] = doc["file"];
        summary["changes"] = doc["changes"];
        if (doc.contains("labelChanges")) summary["labelChanges"] = doc["labelChanges"];
        if (!output.isEmpty()) summary["output"] = output;
        if (json) out << QJsonDocument::fromVariant(summary).toJson(QJsonDocument::Compact) << '\n';
        else {
            if (copy) {
                out << (nets ? "NETNAMES" : "Pin labels") << "    " << names.size() << " changes, "
                    << summary["kept"].toStringList().size() << " kept, "
                    << summary["unmatched"].toStringList().size() << " unmatched\n";
            } else {
                out << "Cirris .wir    " << doc["file"].toString() << '\n';
                if (!doc["canEditNets"].toBool()) out << "No supported net section. Labels only.\n";
                for (const auto &line : doc["netRows"].toStringList()) out << "  " << line << '\n';
                for (const auto &change : doc["netChanges"].toStringList()) out << change << '\n';
                if (!doc["netChanges"].toStringList().isEmpty())
                    out << "Check continuity, isolation and HiPot groups on the intended tester.\n";
                const auto labels = doc["labels"].toMap();
                for (const auto &pin : doc["rows"].toStringList() + doc["columns"].toStringList())
                    out << "  " << pin << "    " << labels.value(pin).toString() << '\n';
            }
            for (const auto &change : doc["changes"].toStringList()) out << change << '\n';
            if (!output.isEmpty()) out << b.message() << '\n';
            else out << "Preview only. No file written.\n";
        }
        return 0;
    }
    if (args.size() >= 2 && args[0] == "hipot") {
        Backend b;
        if (!b.load(args[1], Backend::Mode::HiPot)) return fail(b.message());
        const QMap<QString, QString> options = {
            {"--dw-voltage", "dwVoltage"}, {"--dw-current", "dwCurrent"}, {"--dw-dwell", "dwDwell"},
            {"--ir-voltage", "irVoltage"}, {"--ir-resistance", "irResistance"}, {"--ir-time", "irTime"}};
        QString output;
        HipotProgram::Edits edits;
        auto wires = b.view()["wires"].toStringList();
        for (int i = 2; i < args.size(); i += 2) {
            if (i + 1 >= args.size() || args[i+1].isEmpty() || args[i+1].startsWith("--")) return fail(usage);
            const auto option = args[i], value = args[i + 1];
            if (option == "--output" && output.isEmpty()) {
                output = value;
            } else if (option == "--name" && value.count('=') == 1) {
                const auto pin = value.section('=', 0, 0);
                if (edits.names.contains(pin)) return fail("Repeated pin name.");
                edits.names[pin] = value.section('=', 1);
            } else if (option == "--add-wire" || option == "--remove-wire" || option == "--replace-wire") {
                const bool replace = option == "--replace-wire";
                if (value.count(',') != (replace ? 3 : 1)) return fail(usage);
                const auto pair = value.section(',', 0, 1);
                const auto index = wires.indexOf(pair);
                if (option == "--add-wire") {
                    if (index >= 0) return fail("Duplicate wire " + pair);
                    wires.append(pair);
                } else if (index < 0) {
                    return fail("No WIRE instruction connects " + pair);
                } else if (replace) {
                    const auto replacement = value.section(',', 2);
                    if (pair != replacement && wires.contains(replacement)) return fail("Duplicate wire " + replacement);
                    wires[index] = replacement;
                } else {
                    wires.removeAt(index);
                }
                edits.wires = wires;
            } else {
                const auto key = options.value(option);
                if (key.isEmpty() || edits.settings.contains(key)) return fail(usage);
                edits.settings[key] = value;
            }
        }
        const bool changed = !edits.settings.isEmpty() || !edits.names.isEmpty() || edits.wires.has_value();
        if (changed && !b.editHipot(edits)) return fail(b.message());
        if (!output.isEmpty() && !b.save(output)) return fail(b.message());
        auto v = b.view();
        if (!output.isEmpty()) v["output"] = output;
        if (json) out << QJsonDocument::fromVariant(v).toJson(QJsonDocument::Compact) << '\n';
        else {
            out << "Cirris 4250 DC HiPot    Offline. Hardware protections unverified.\n"
                << "Dielectric withstand    " << v["dwVoltage"].toString() << "    "
                << v["dwCurrent"].toString() << "    " << v["dwDwell"].toString() << '\n'
                << "Insulation resistance  " << v["irVoltage"].toString() << "    "
                << v["irResistance"].toString() << "    " << v["irTime"].toString() << '\n'
                << "Wait for button    " << (v["waitForButton"].toBool() ? "On" : "Off")
                << "    Safety switch    " << (v["safetySwitch"].toBool() ? "On" : "Off") << '\n'
                << "WIRE instructions    " << v["wireCount"].toInt() << "    Nets    " << v["nets"].toList().size() << '\n';
            const auto labels = v["labels"].toMap();
            for (const auto &net : v["nets"].toList()) {
                for (const auto &pin : net.toStringList()) {
                    out << "  " << pin;
                    if (labels.contains(pin)) out << " (" << labels[pin].toString() << ")";
                }
                out << '\n';
            }
            for (const auto &pin : v["unusedLabels"].toStringList())
                out << "Unconnected label    " << pin << " (" << labels[pin].toString() << ")\n";
            for (const auto &change : v["netChanges"].toStringList()) out << change << '\n';
            for (const auto &change : v["changes"].toStringList()) out << change << '\n';
            if (v["readOnly"].toBool()) out << "Outside standard 4250 DC ranges. Read only.\n";
            else if (!output.isEmpty()) out << b.message() << '\n';
            else if (changed) out << "Preview only. No file written.\n";
        }
        return 0;
    }
    const bool create = args.value(0) == "new";
    const bool write = create || args.value(0) == "export";
    if ((write && args.size() < 3) || (!write && (args.size() != 2 || args[0] != "check"))) return fail(usage);
    const auto output = args.value(create ? 1 : 2);
    Backend b;
    if (!create && !b.load(args[1])) return fail(b.message());
    if (write) {
        QVariantMap names;
        bool regenerate = false, needGrid = create;
        int i = create ? 2 : 3;
        if (create && args.value(i) == "--setup") {
            if (!b.load(args.value(i + 1))) return fail(b.message());
            i += 2;
        }
        while (i < args.size()) {
            const auto option = args[i++];
            if (option == "--regenerate-labels" && !regenerate) {
                regenerate = true;
                continue;
            }
            const auto val = args.value(i++);
            if (option == "--name" && val.contains('=')) {
                auto pin = val.section('=', 0, 0);
                if (names.contains(pin)) return fail("Repeated pin name.");
                names[pin] = val.section('=', 1);
            } else if (option == "--pair" && !needGrid && val.count(',') == 4) {
                auto p = val.split(',');
                if (!b.updatePair(b.current().index(p[0], p[1]), p[2], p[3], p[4])) return fail(b.message());
            } else if (option == "--add-pair" || option == "--add-grid" || option == "--matching" || option == "--extend") {
                auto p = val.split(',');
                if (option == "--matching") p.prepend(p.value(0));
                if (p.size() != 5 || (needGrid && option == "--extend")) return fail(usage);
                if (option == "--add-pair") {
                    static const QRegularExpression pair(R"(^J1-([0-9]{3}),J2-([0-9]{3})\z)");
                    const auto match = pair.match(p[0] + "," + p[1]);
                    if (!match.hasMatch()) return fail(usage);
                    p[0] = match.captured(1);
                    p[1] = match.captured(2);
                }
                if (needGrid) {
                    if (!b.applyMatrix({{"mode", "blank"}, {"rows", p[0]}, {"columns", p[1]}}))
                        return fail(b.message());
                    needGrid = false;
                }
                const auto mode = option == "--extend" ? "extend" : option == "--matching" ? "matching" : "pairs";
                if (!b.applyMatrix({{"mode", mode}, {"rows", p[0]}, {"columns", p[1]},
                                    {"expected", p[2]}, {"tolerance", p[3]}, {"settle", p[4]}}))
                    return fail(b.message());
            } else
                return fail(usage);
        }
        if (needGrid) return fail(usage);
        if (!b.updateNames(names) || (regenerate && !b.regenerateLabels()) || !b.save(output))
            return fail(b.message());
    }
    auto summary = b.view();
    summary.remove("ids");
    summary["count"] = b.current().checks.size();
    if (write) summary["output"] = output;
    if (json)
        out << QJsonDocument::fromVariant(summary).toJson(QJsonDocument::Compact) << '\n';
    else {
        out << summary["file"].toString() << "    " << b.current().checks.size() << " checks, "
            << summary["open"].toInt() << " open, " << summary["continuity"].toInt() << " continuity, "
            << summary["resistance"].toInt() << " resistance\n"
            << summary["unnamed"].toInt() << " unnamed pins, " << summary["missing"].toInt()
            << " missing pairs in grid\n";
        if (write) {
            if (summary["exampleSetup"].toBool()) out << "Example script. For offline use only.\n";
            out << summary["labelChanges"].toStringList().size() << " step labels changed\n";
            out << b.message() << '\n';
        }
    }
    return 0;
}
