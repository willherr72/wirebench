#include "names.h"
#include "wirelist.h"
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

QVariantMap NameSource::read(const QString &path) {
    const QFileInfo info(path);
    QFile file(path);
    auto fail = [](const QString &error) { return QVariantMap{{"error", error}}; };
    if (!info.isFile() || !file.open(QIODevice::ReadOnly)) return fail(tr("Cannot open %1.").arg(path));
    auto bytes = file.read(1024 * 1024);
    if (!file.atEnd() || file.error() != QFile::NoError)
        return fail(tr("Cannot read this file in full. The limit is 1 MiB."));
    QVariantMap labels, nets;
    if (info.suffix().compare("wir", Qt::CaseInsensitive) == 0) {
        Wirelist wir;
        if (const auto error = wir.parse(bytes); !error.isEmpty()) return fail(error);
        labels = wir.names();
    } else {
        if (bytes.startsWith("\xef\xbb\xbf")) bytes.remove(0, 3);
        auto text = QString::fromLatin1(bytes).replace("\r\n", "\n");
        if (bytes.contains('\0') || text.contains('\r')) return fail(tr("Choose a local text file."));
        const auto lines = text.split('\n');
        static const QRegularExpression custom(R"(^(J\d+-\d{1,3})\s*[,=]\s*([^,=]*)$)");
        static const QRegularExpression net(R"(^([^,]*)\s*,\s*(J\d+-\d{1,3})$)");
        static const QRegularExpression embedded("\"\"(J\\d+-\\d{1,3}) \\(([^()\"]+)\\)\"\"");
        static const QRegularExpression component(R"(^CUSTOMCOMPONENT\s*,\s*cmpCoilRes\s*,)");
        static const QRegularExpression sections(R"(^\s*(?:NETNAMES|CUSTOM_LABELS|INSTRUCTIONS)\s*$)");
        // A plain pin list is valid only if the whole file is a list. In an
        // export, never treat connector metadata or unrelated settings as names.
        const bool list = lines.indexOf(sections) < 0;
        auto normalize = [](const QString &pin) {
            return pin.section('-', 0, 0) + "-" + pin.section('-', 1).rightJustified(3, '0');
        };
        QString section;
        bool begin = false;
        QSet<QString> seen, assigned;
        QVariantMap inlineNames;
        for (int i = 0; i < lines.size(); ++i) {
            const auto line = lines[i].trimmed();
            if (line.isEmpty()) continue;
            auto malformed = [&] { return fail(tr("Check the name source at line %1.").arg(i + 1)); };
            if (sections.match(line).hasMatch()) {
                if (!section.isEmpty() || seen.contains(line)) return malformed();
                assigned.clear();
                seen.insert(line);
                section = line;
                begin = true;
            } else if (begin) {
                if (line != "BEGIN") return malformed();
                begin = false;
            } else if (line == "END" && !section.isEmpty()) {
                section.clear();
            } else if (section == "INSTRUCTIONS") {
                if (!component.match(line).hasMatch()) continue;
                for (auto it = embedded.globalMatch(line); it.hasNext();) {
                    const auto m = it.next();
                    const auto pin = normalize(m.captured(1)), name = m.captured(2).trimmed();
                    if (inlineNames.contains(pin) && inlineNames[pin] != name)
                        return fail(tr("Conflicting signal names for %1.").arg(pin));
                    if (!name.isEmpty()) inlineNames.insert(pin, name);
                }
            } else if (section == "CUSTOM_LABELS" || section == "NETNAMES" || list) {
                const bool isNet = section == "NETNAMES";
                const auto m = (isNet ? net : custom).match(line);
                if (!m.hasMatch()) return malformed();
                const auto pin = normalize(m.captured(isNet ? 2 : 1)), name = m.captured(isNet ? 1 : 2).trimmed();
                auto &target = isNet ? nets : labels;
                if (assigned.contains(pin)) return fail(tr("Repeated pin %1 in the name source.").arg(pin));
                assigned.insert(pin);
                if (!name.isEmpty()) target.insert(pin, name);
            }
        }
        if (!section.isEmpty()) return fail(tr("Incomplete %1 section.").arg(section));
        for (auto it = inlineNames.cbegin(); it != inlineNames.cend(); ++it) {
            if (labels.contains(it.key()) && labels[it.key()] != it.value())
                return fail(tr("Conflicting signal names for %1.").arg(it.key()));
            labels.insert(it.key(), it.value());
        }
    }
    if (labels.isEmpty() && nets.isEmpty()) return fail(tr("This file has no pin labels or net names to copy."));
    return {{"file", info.fileName()}, {"labels", labels}, {"netnames", nets}};
}
