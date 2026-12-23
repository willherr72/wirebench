#include "coilcapture.h"
#include <QRegularExpression>
#include <cmath>

namespace {
double numeric(const QByteArray &text) {
    static const QRegularExpression decimal(R"(^-?(?:[0-9]+\.?[0-9]*|\.[0-9]+)(?:[eE][+-]?[0-9]+)?\z)");
    bool ok = false;
    double n = text.toDouble(&ok);
    if (!ok || !std::isfinite(n) || !decimal.match(QString::fromLatin1(text)).hasMatch())
        throw QString("Invalid number in Lua report.");
    return n;
}

// Same open threshold and inclusive bounds as the component. Do not turn
// disagreements between the instrument and the local definition into passes.
bool within(double ohms, const Check &check) {
    const bool open = std::abs(ohms) > 680000;
    if (check.expected == "INF")
        return open;
    double target = check.expected.toDouble(), band = check.tolerance.toDouble() / 100;
    return !open && ohms >= target * (1 - band) && ohms <= target * (1 + band);
}
} // namespace

void CoilCapture::line(QByteArray bytes) {
    if (complete())
        throw QString("Extra data after END. Supply exactly one Lua run.");
    if (!bytes.endsWith('\n') || bytes.size() > 248)
        throw QString("Truncated or oversized Lua record.");
    bytes.chop(1);
    if (bytes.endsWith('\r'))
        bytes.chop(1);
    const int split = bytes.lastIndexOf('|');
    if (split <= 0 || split > 240)
        throw QString("Invalid Lua record.");
    int a = 0, b = 0;
    for (int i = 0; i < split; ++i) {
        char c = bytes[i];
        if (c < 32 || c > 126)
            throw QString("Non-ASCII Lua record.");
        a = (a + c) % 255;
        b = (b + a) % 255;
    }
    if (bytes.mid(split + 1) != QByteArray::number(b * 256 + a))
        throw QString("Lua checksum mismatch. Discard this run.");
    auto fields = bytes.left(split).split('|');
    if (fields.size() < 3 || fields[0] != "WB1")
        throw QString("Unknown Lua protocol.");
    if (run.isEmpty()) {
        bool ok = false;
        int index = fields[2].toInt(&ok);
        if (fields[1] != "BEGIN" || fields.size() != 5 || !ok || index < 1 ||
            fields[2] != QByteArray::number(index))
            throw QString("Expected a fresh WB1 BEGIN record.");
        run = fields[2];
        serial = QString::fromLatin1(fields[3]);
        signature = QString::fromLatin1(fields[4]);
        return;
    }
    if (fields[2] != run)
        throw QString("Lua run number changed.");
    if (fields[1] == "ROW") {
        addRow(fields);
        return;
    }
    if (fields[1] == "ABORT" && fields.size() == 4)
        throw QString("Tester could not send the Lua results. %1").arg(QString::fromLatin1(fields[3]));
    if (fields[1] != "END" || fields.size() != 5 || (fields[4] != "0" && fields[4] != "-99"))
        throw QString("Expected a Lua row or final cable status.");
    if (fields[3] != QByteArray::number(rows.size()) || rows.size() != program.checks.size())
        throw QString("Incomplete Lua result. Got %1 of %2 expected checks.")
            .arg(rows.size())
            .arg(program.checks.size());
    cable = fields[4];
    if (cable == "0" && (errors || failures))
        throw QString("Cable status disagrees with the component failures.");
}

void CoilCapture::addRow(const QList<QByteArray> &f) {
    int step = int(rows.size()) + 1;
    if (f.size() != 12 || step > program.checks.size() || f[3] != QByteArray::number(step))
        throw QString("Missing, extra or out-of-order Lua row at step %1.").arg(step);
    const auto &check = program.checks[step - 1];
    if (f[4] != check.from.toLatin1() || f[5] != check.to.toLatin1() || f[6] != check.expected.toLatin1() ||
        numeric(f[7]) != check.tolerance.toDouble() || numeric(f[8]) != check.settle.toDouble())
        throw QString("Lua pins, limits or timing differ from %1 at step %2.").arg(check.id()).arg(step);

    auto node = [&](const QString &pin) { return program.labels.value(pin, pin).replace("THROUGH", "THRU"); };
    QJsonObject row{{"step", step},
                    {"pointName", check.id()},
                    {"from", check.from},
                    {"to", check.to},
                    {"node1", node(check.from)},
                    {"node2", node(check.to)},
                    {"expected", check.expected},
                    {"tolerance", check.tolerance.toDouble()},
                    {"settle", check.settle.toDouble()},
                    {"instruction", "cmpCoilRes"},
                    {"units", QStringLiteral("Ω")},
                    {"status", QString::fromLatin1(f[10])}};
    if (!f[11].isEmpty())
        row["errorMessage"] = QString::fromLatin1(f[11]);
    if (f[10] == "ERROR") {
        if (!f[9].isEmpty() || f[11].isEmpty())
            throw QString("Invalid measurement fault record.");
        row["measuredValue"] = QJsonValue::Null;
        ++errors;
    } else {
        const double value = numeric(f[9]);
        const bool pass = within(value, check);
        if (f[10] != (pass ? "PASS" : "FAIL") || pass != f[11].isEmpty())
            throw QString("Lua verdict disagrees with the reading for %1.").arg(check.id());
        if (!pass)
            ++failures;
        row["measuredValue"] = QString::fromLatin1(f[9]);
    }
    rows.append(row);
}

QJsonObject CoilCapture::result() const {
    if (!complete())
        throw QString("Incomplete Lua transfer. Missing END and cable status.");
    const auto status = errors ? "ERROR" : (cable == "0" ? "PASS" : "FAIL");
    QJsonObject output{{"status", status},
                       {"cableStatus", cable.toInt()},
                       {"run", run.toInt()},
                       {"testerSerial", serial},
                       {"wirelistSignature", signature},
                       {"count", rows.size()},
                       {"componentFailures", failures},
                       {"measurementErrors", errors},
                       {"unnamedPins", program.rows.size() + program.columns.size() - program.labels.size()}};
    // A fault cannot be scored as a resistance, including the -1 returned
    // to the instrument. Keep the entire faulted batch out of measuredValues.
    output[errors ? "diagnostics" : "measuredValues"] = rows;
    return output;
}
