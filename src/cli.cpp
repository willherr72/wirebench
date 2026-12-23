#include "cli.h"
#include "ctl.h"
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTextStream>

int cli(QStringList args) {
    if (args.value(0) == "ctl") return ctl(args.mid(1));
    QTextStream out(stdout), err(stderr);
    const bool json = args.removeAll("--json");
    const QString usage = "wirebench [open] [FILE]\nwirebench check FILE [--json]\n"
                          "wirebench export INPUT OUTPUT [--name PIN=SIGNAL] [--pair "
                          "J1-001,J2-001,OHMS|INF,PERCENT,SECONDS] [--json]\n"
                          "wirebench hipot INPUT [--output NEW.txt] [--dw-voltage V] [--dw-current uA] "
                          "[--dw-dwell ms] [--ir-voltage V] [--ir-resistance MOhm] [--ir-time ms] [--json]\n"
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
    if (args.size() >= 2 && args[0] == "hipot") {
        Backend b;
        if (!b.load(args[1], Backend::Mode::HiPot)) return fail(b.message());
        const QMap<QString, QString> options = {
            {"--dw-voltage", "dwVoltage"}, {"--dw-current", "dwCurrent"}, {"--dw-dwell", "dwDwell"},
            {"--ir-voltage", "irVoltage"}, {"--ir-resistance", "irResistance"}, {"--ir-time", "irTime"}};
        QString output;
        QVariantMap edits;
        for (int i = 2; i < args.size(); i += 2) {
            if (i + 1 >= args.size() || args[i+1].isEmpty() || args[i+1].startsWith("--")) return fail(usage);
            if (args[i] == "--output" && output.isEmpty()) {
                output = args[i+1];
            } else {
                const auto key = options.value(args[i]);
                if (key.isEmpty() || edits.contains(key)) return fail(usage);
                edits[key] = args[i+1];
            }
        }
        if (!edits.isEmpty() && !b.updateHipot(edits)) return fail(b.message());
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
            for (const auto &net : v["nets"].toList()) out << "  " << net.toStringList().join("   ") << '\n';
            for (const auto &change : v["changes"].toStringList()) out << change << '\n';
            if (v["readOnly"].toBool()) out << "Outside standard 4250 DC ranges. Read only.\n";
            else if (!output.isEmpty()) out << b.message() << '\n';
            else if (!edits.isEmpty()) out << "Preview only. No file written.\n";
        }
        return 0;
    }
    const bool write = args.value(0) == "export";
    if ((write && args.size() < 3) || (!write && (args.size() != 2 || args[0] != "check"))) return fail(usage);
    Backend b;
    if (!b.load(args[1])) return fail(b.message());
    if (write) {
        QVariantMap names;
        for (int i = 3; i < args.size(); i += 2) {
            const auto val = args.value(i + 1);
            if (args[i] == "--name" && val.contains('=')) {
                auto pin = val.section('=', 0, 0);
                if (names.contains(pin)) return fail("Repeated pin name.");
                names[pin] = val.section('=', 1);
            } else if (args[i] == "--pair" && val.count(',') == 4) {
                auto p = val.split(',');
                if (!b.updatePair(b.current().index(p[0], p[1]), p[2], p[3], p[4])) return fail(b.message());
            } else
                return fail(usage);
        }
        if (!b.updateNames(names) || !b.save(args[2])) return fail(b.message());
    }
    auto summary = b.view();
    summary.remove("ids");
    summary["count"] = b.current().checks.size();
    if (write) summary["output"] = args[2];
    if (json)
        out << QJsonDocument::fromVariant(summary).toJson(QJsonDocument::Compact) << '\n';
    else {
        out << summary["file"].toString() << "    " << b.current().checks.size() << " checks, "
            << summary["open"].toInt() << " open, " << summary["continuity"].toInt() << " continuity, "
            << summary["resistance"].toInt() << " resistance\n"
            << summary["unnamed"].toInt() << " unnamed pins, " << summary["missing"].toInt()
            << " missing pairs in grid\n";
        if (write) out << b.message() << '\n';
    }
    return 0;
}
