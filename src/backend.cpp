#include "backend.h"
#include "names.h"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

Backend::Backend(FilePicker *picker) : chooser(picker) {
    if (!picker) return;
    connect(picker, &FilePicker::failed, this, &Backend::report);
    connect(picker, &FilePicker::openSelected, this, [this](const QUrl &url) {
        if (url.isLocalFile())
            requestOpen(url.toLocalFile());
        else
            report(tr("Choose a local text file."));
    });
    connect(picker, &FilePicker::namesSelected, this, [this](const QUrl &url) {
        if (!url.isLocalFile()) {
            report(tr("Choose a local text file."));
            return;
        }
        const auto input = NameSource::read(url.toLocalFile());
        if (input.contains("error")) report(input["error"].toString());
        else {
            clearMessage();
            emit namesReady(input);
        }
    });
    connect(picker, &FilePicker::exportSelected, this, [this](const QUrl &url) {
        if (history.isEmpty() || exporting.isEmpty() || exporting != documentBytes()) {
            report(tr("The program changed. Review it again before exporting."));
            return;
        }
        exporting.clear();
        if (url.isLocalFile())
            save(url.toLocalFile());
        else
            report(tr("Choose a local text file."));
    });
}
bool Backend::report(const QString &msg) {
    notice = msg;
    emit messageChanged();
    return false;
}
void Backend::choose() {
    if (chooser) chooser->openProgram();
}
void Backend::chooseNames() {
    if (chooser && canExport()) chooser->openNames();
}
void Backend::example() {
    requestOpen(":/example.txt");
}
void Backend::hipotExample() {
    requestOpen(":/hipot-example.txt");
}
void Backend::wirelistExample() {
    requestOpen(":/standalone-example.wir");
}
void Backend::requestOpen(const QString &path) {
    pending = path;
    if (dirty())
        emit discardRequested();
    else
        confirmOpen();
}
void Backend::confirmOpen() {
    load(pending, Mode::Auto);
}

bool Backend::load(const QString &path, Mode mode) {
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
        return report(tr("Cannot open %1.").arg(path));
    const auto bytes = file.read(1024 * 1024);
    if (!file.atEnd() || file.error() != QFile::NoError)
        return report(tr("Cannot read this file in full. The limit is 1 MiB."));
    Document next;
    const bool wir = QFileInfo(path).suffix().compare("wir", Qt::CaseInsensitive) == 0;
    if (mode == Mode::Standalone || (mode == Mode::Auto && wir)) {
        if (auto e = next.emplace<Wirelist>().parse(bytes); !e.isEmpty()) return report(e);
    } else if (mode == Mode::HiPot || (mode == Mode::Auto && bytes.contains("HIPOTASSEMBLY , On"))) {
        if (!next.emplace<HipotProgram>().parse(bytes))
            return report(tr("Expected a wire-only 4250 DC HiPot program with matching settings."));
    } else if (const auto error = std::get<Program>(next).parse(bytes); !error.isEmpty()) {
        return report(error);
    }
    source = path;
    saved = bytes;
    exporting.clear();
    history = {next};
    pos = 0;
    clearMessage();
    emit changed();
    emit loaded();
    return true;
}
bool Backend::canExport() const {
    return !history.isEmpty() && (!isHipot() || !std::get<HipotProgram>(history.at(pos)).readOnly());
}
QByteArray Backend::documentBytes() const {
    return std::visit([](const auto &p) { return p.bytes(); }, history.at(pos));
}
void Backend::exportCopy() {
    if (!chooser || !canExport()) return;
    QFileInfo file(source);
    QDir dir = source.startsWith(":/") ? QDir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation))
                                       : file.absoluteDir();
    exporting = documentBytes();
    chooser->exportProgram(QUrl::fromLocalFile(dir.filePath(file.completeBaseName() + (isStandalone() ? "-edited.wir" : "-edited.txt"))));
}
bool Backend::save(const QString &path) {
    if (history.isEmpty()) return report(tr("Open a program first."));
    if (!canExport()) return report(tr("This profile is outside the standard 4250 DC ranges and is read only."));
    QFileInfo info(path);
    if (info.exists() || info.isSymLink())
        return report(tr("Choose a new filename. Wirebench keeps existing files intact."));
    if (info.suffix().compare(isStandalone() ? "wir" : "txt", Qt::CaseInsensitive))
        return report(isStandalone() ? tr("Use a .wir filename.") : tr("Use a .txt filename."));
    const auto data = documentBytes();
    if (data.size() > 1024 * 1024) return report(tr("The exported program would exceed 1 MiB."));
    if (isStandalone()) {
        Wirelist check;
        const auto &currentWirelist = std::get<Wirelist>(history.at(pos));
        if (!check.parse(data).isEmpty() || check.names() != currentWirelist.names() ||
            check.nets().groups() != currentWirelist.nets().groups())
            return report(tr("The edited .wir did not pass verification."));
    } else if (isHipot()) {
        HipotProgram check;
        if (!check.parse(data) || check.readOnly() || check.view() != std::get<HipotProgram>(history.at(pos)).view())
            return report(tr("The edited HiPot profile did not pass verification."));
    } else {
        Program check;
        if (auto e = check.parse(data); !e.isEmpty()) return report(e);
    }
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        return report(tr("Export failed. %1").arg(file.errorString()));
    saved = data;
    emit changed();
    report(tr("Saved %1").arg(path));
    return true;
}
bool Backend::apply(const Program &next) {
    if (auto e = next.validate(); !e.isEmpty()) return report(e);
    return record(next);
}
bool Backend::updateHipot(const QVariantMap &settings) {
    return editHipot({settings, {}, std::nullopt});
}
bool Backend::updateNets(const QStringList &rows) {
    if (!isStandalone()) return report(tr("Open a standalone .wir file first."));
    auto next = std::get<Wirelist>(history.at(pos));
    const auto error = next.edit(std::get<Wirelist>(history.first()), {}, rows);
    if (!error.isEmpty()) return report(error);
    return record(next);
}
QVariantMap Backend::previewNets(const QStringList &rows) const {
    if (!isStandalone()) return {{"error", tr("Open a standalone .wir file first.")}};
    const auto &before = std::get<Wirelist>(history.at(pos));
    auto next = before;
    const auto error = next.edit(std::get<Wirelist>(history.first()), {}, rows);
    if (!error.isEmpty()) return {{"error", error}};
    return {{"changes", next.nets().changesFrom(before.nets())}};
}
bool Backend::updateWires(const QStringList &wires) {
    return editHipot({{}, {}, wires});
}
QVariantMap Backend::previewWires(const QStringList &wires) const {
    if (!isHipot()) return {{"error", tr("Open a wire-only 4250 DC HiPot file first.")}};
    const auto &base = std::get<HipotProgram>(history.at(pos));
    auto candidate = base;
    const auto error = candidate.edit(base, {{}, {}, wires});
    if (!error.isEmpty()) return {{"error", error}};
    return {{"netChanges", candidate.netChangesFrom(base)}, {"wireChanges", candidate.changesFrom(base)}};
}
bool Backend::editHipot(const HipotProgram::Edits &edits) {
    if (!isHipot()) return report(tr("Open a wire-only 4250 DC HiPot file first."));
    auto next = std::get<HipotProgram>(history.at(pos));
    const auto error = next.edit(std::get<HipotProgram>(history.first()), edits);
    if (!error.isEmpty()) return report(error);
    return record(next);
}
bool Backend::record(const Document &next) {
    clearMessage();
    if (documentBytes() == std::visit([](const auto &p) { return p.bytes(); }, next)) return true;
    history.resize(pos + 1);
    history.append(next);
    ++pos;
    emit changed();
    return true;
}
bool Backend::updateNames(const QVariantMap &names) {
    if (history.isEmpty()) return false;
    Document next = history.at(pos);
    if (const auto error = prepareNames(next, names); !error.isEmpty()) return report(error);
    return record(next);
}

QString Backend::prepareNames(Document &document, const QVariantMap &names) const {
    if (isStandalone())
        return std::get<Wirelist>(document).edit(std::get<Wirelist>(history.first()), names);
    if (isHipot())
        return std::get<HipotProgram>(document).edit(std::get<HipotProgram>(history.first()), {{}, names, std::nullopt});
    auto &next = std::get<Program>(document);
    for (auto it = names.cbegin(); it != names.cend(); ++it) {
        const auto pin = it.key();
        if (!next.rows.contains(pin) && !next.columns.contains(pin))
            return tr("No checks use %1.").arg(pin);
        auto value = it.value().toString().trimmed();
        if (value.isEmpty())
            next.labels.remove(pin);
        else {
            if (!value.endsWith("-P") && !value.endsWith("-S")) value += next.suffix(pin);
            next.labels[pin] = value;
        }
    }
    if (next.labels != current().labels) next.generateLearnLabels();
    return next.validate();
}

QVariantMap Backend::previewNames(const QVariantMap &input, const QVariantMap &draft, bool replace,
                                  bool netnames, bool includeUnused) const {
    if (!canExport()) return {{"error", tr("Open an editable program first.")}};
    const auto doc = view();
    auto pendingNames = doc["labels"].toMap();
    for (auto it = draft.cbegin(); it != draft.cend(); ++it) pendingNames.insert(it.key(), it.value());
    const auto sourceNames = input[netnames ? "netnames" : "labels"].toMap();
    const auto pins = doc["rows"].toStringList() + doc["columns"].toStringList();
    const auto wired = doc["wiredPins"].toStringList();
    static const QRegularExpression hd25(R"(^J[12]-0(?:0[1-9]|1[0-9]|2[0-5])\z)");
    QStringList unmatched, kept;
    QVariantList rows;
    QVariantMap updates;
    for (auto it = sourceNames.cbegin(); it != sourceNames.cend(); ++it) {
        const auto pin = it.key();
        if (isHipot() ? !(wired.contains(pin) || (includeUnused && hd25.match(pin).hasMatch())) : !pins.contains(pin)) {
            unmatched << pin;
            continue;
        }
        const auto before = pendingNames[pin].toString().trimmed();
        auto name = it.value().toString().trimmed();
        if (name.isEmpty()) continue;
        if (!isStandalone()) {
            if (name.endsWith("-P", Qt::CaseInsensitive) || name.endsWith("-S", Qt::CaseInsensitive))
                name = name.chopped(2) + name.right(2).toUpper();
            else name += pin.startsWith("J1-") ? "-P" : "-S";
        }
        if (before == name || (!replace && !before.isEmpty())) {
            kept << pin;
            continue;
        }
        updates[pin] = name;
        pendingNames[pin] = name;
        rows << QVariantMap{{"pin", pin}, {"before", before}, {"after", name}};
    }
    Document candidate = history.at(pos);
    return {{"updates", updates}, {"rows", rows}, {"unmatched", unmatched}, {"kept", kept},
            {"error", prepareNames(candidate, pendingNames)}};
}
bool Backend::updatePair(int i, QString expected, QString tolerance, QString settle) {
    if (history.isEmpty() || isHipot() || isStandalone() || i < 0 || i >= current().checks.size()) return report(tr("Select an existing pair."));
    Program next = current();
    auto &c = next.checks[i];
    c.expected = expected.trimmed().toUpper();
    c.tolerance = tolerance.trimmed();
    c.settle = settle.trimmed();
    if (c.description() != current().checks[i].description()) next.generateLearnLabels();
    return apply(next);
}
bool Backend::regenerateLabel(int i) {
    if (history.isEmpty() || isHipot() || isStandalone() || i < 0 || i >= current().checks.size())
        return report(tr("Select an existing pair."));
    Program next = current();
    next.checks[i].fixedLabel.clear();
    return apply(next);
}
bool Backend::regenerateLabels() {
    if (history.isEmpty() || isHipot() || isStandalone()) return report(tr("Select an existing pair."));
    Program next = current();
    for (auto &check : next.checks) check.fixedLabel.clear();
    return apply(next);
}
void Backend::undo() {
    if (canUndo()) {
        --pos;
        clearMessage();
        emit changed();
    }
}
void Backend::redo() {
    if (canRedo()) {
        ++pos;
        clearMessage();
        emit changed();
    }
}

QVariantMap Backend::view() const {
    if (history.isEmpty()) return {};
    if (isStandalone()) {
        auto info = std::get<Wirelist>(history.at(pos)).view(std::get<Wirelist>(history.first()));
        info["file"] = QFileInfo(source).fileName();
        return info;
    }
    if (isHipot()) {
        const auto &p = std::get<HipotProgram>(history.at(pos));
        auto info = p.view();
        info["file"] = QFileInfo(source).fileName();
        const auto &base = std::get<HipotProgram>(history.first());
        info["changes"] = p.changesFrom(base);
        info["netChanges"] = p.netChangesFrom(base);
        return info;
    }
    const auto &p = current(), &base = std::get<Program>(history.first());
    QVariantList pairs;
    QVariantMap ids, labels;
    QStringList changes, labelChanges;
    int opens = 0, wires = 0, edited = 0, differentLabels = 0;
    for (const auto &pin : p.rows + p.columns) {
        auto name = p.labels.value(pin), original = base.labels.value(pin);
        if (!name.isEmpty()) labels.insert(pin, name);
        if (name != original)
            changes << pin + "     " + (original.isEmpty() ? "—" : original) + "   →   " +
                           (name.isEmpty() ? "—" : name);
    }
    int i = 0;
    for (const auto &c : p.checks) {
        const auto original = base.checks[i].description();
        const auto before = base.stepLabel(base.checks[i]);
        const auto generated = p.generatedLabel(c);
        const auto label = c.fixedLabel.isEmpty() ? generated : c.fixedLabel;
        differentLabels += label != generated;
        if (label != before) labelChanges << c.id() + "     " + before + "   →   " + label;
        const auto kind = c.kind();
        opens += kind == "open";
        wires += kind == "continuity";
        bool changed = c.description() != original;
        if (changed) {
            changes << c.id() + "     " + original + "   →   " + c.description();
            ++edited;
        }
        ids.insert(c.id(), i++);
        pairs.append(QVariantMap{{"from", c.from},
                                 {"to", c.to},
                                 {"stepLabel", label},
                                 {"generatedLabel", generated},
                                 {"expected", c.expected},
                                 {"tolerance", c.tolerance},
                                 {"settle", c.settle},
                                 {"kind", kind},
                                 {"original", original},
                                 {"edited", changed},
                                 {"description", c.description()}});
    }
    return {{"file", QFileInfo(source).fileName()},
            {"rows", p.rows},
            {"columns", p.columns},
            {"pairs", pairs},
            {"ids", ids},
            {"labels", labels},
            {"changes", changes},
            {"labelChanges", labelChanges},
            {"differentLabels", differentLabels},
            {"edited", edited},
            {"missing", p.missing()},
            {"open", opens},
            {"continuity", wires},
            {"resistance", i - opens - wires},
            {"unnamed", p.rows.size() + p.columns.size() - p.labels.size()}};
}
