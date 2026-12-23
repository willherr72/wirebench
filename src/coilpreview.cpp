#include "coilpreview.h"
#include "wirelist.h"
#include <QJsonArray>

// Review data only. Do not invent a tester signature, adapter IDs, netlist,
// SCRIPT path, CRC, timestamp or high-voltage preferences for a .wir file.
QJsonObject coilPreview(const Program &program) {
    QJsonArray checks, labels, warnings;
    int step = 0;
    auto legacyNumber = [](const QString &s) { return s.toDouble() < 10000 && s.section('.', 1).size() <= 4; };
    for (const auto &p : program.checks) {
        if (!legacyNumber(p.settle) || !legacyNumber(p.tolerance) || p.expected.size() > 30)
            warnings.append(p.id() + " exceeds the documented standalone parameter format.");
        // Keep the physical J labels. A template from the actual tester is
        // needed to establish whether its point tokens require quotation.
        checks.append(QString("%1 cmpCoilRes(\"%2\",\"%3\",\"%4\",%5,%6)")
                          .arg(++step)
                          .arg(p.from, p.to, p.expected, p.tolerance, p.settle));
    }
    for (auto it = program.labels.cbegin(); it != program.labels.cend(); ++it) {
        if (!Wirelist::validLabel(it.value()))
            warnings.append(it.key() + " needs a standalone-compatible label.");
        labels.append(it.key() + " = " + it.value());
    }
    return {{"purpose", "Offline review only. Confirm point syntax and script binding on the tester."},
            {"scriptCandidate", "WBCOIL.CMP"},
            {"eventScriptCandidate", "WBREAD.LUA"},
            {"checkComponents", checks},
            {"labels", labels},
            {"warnings", warnings},
            {"count", step},
            {"missingPairs", program.missing()}};
}
