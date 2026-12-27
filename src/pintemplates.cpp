#include "backend.h"
#include "names.h"
#include <QDir>
#include <QFile>
#include <QRegularExpression>

QString Backend::templatePath(const QString &title) const {
    // A template is also a portable input for Copy names from file.
    static const QRegularExpression valid(
        QStringLiteral(R"(^[\p{L}\p{N}][\p{L}\p{M}\p{N} _.-]{0,59}\z)"));
    if (!valid.match(title).hasMatch() || title != title.trimmed()) return {};
    return QDir(templatesDirectory).filePath(title + ".txt");
}

QStringList Backend::pinTemplates() const {
    QStringList result;
    const QDir dir(templatesDirectory);
    const auto files = dir.entryInfoList({"*.txt"}, QDir::Files | QDir::NoSymLinks | QDir::CaseSensitive,
                                         QDir::Name | QDir::IgnoreCase);
    for (const auto &file : files) {
        const auto title = file.completeBaseName();
        if (!templatePath(title).isEmpty()) result << title;
    }
    return result;
}

QString Backend::saveTemplate(const QString &title, const QVariantMap &draft) const {
    if (!canExport()) return tr("Open an editable program first.");
    const auto path = templatePath(title);
    if (path.isEmpty()) return tr("Use 1–60 letters, numbers, spaces, dots, hyphens or underscores. Start with a letter or number.");

    // Validate against the destination without committing the pin dialog or
    // changing the program's original bytes, history or export state.
    Document next = history.at(pos);
    if (auto error = prepareNames(next, draft); !error.isEmpty()) return error;
    QVariantMap names;
    if (isStandalone()) names = std::get<Wirelist>(next).names();
    else if (isHipot()) names = std::get<HipotProgram>(next).view()["labels"].toMap();
    else {
        const auto &pins = std::get<Program>(next).labels;
        for (auto i = pins.cbegin(); i != pins.cend(); ++i) names.insert(i.key(), i.value());
    }
    if (names.isEmpty()) return tr("Enter at least one pin name first.");
    QByteArray text;
    for (auto i = names.cbegin(); i != names.cend(); ++i) {
        const auto value = i.value().toString();
        if (value.contains(QRegularExpression("[,=\\r\\n]")) || value != value.trimmed())
            return tr("Check the name on %1.").arg(i.key());
        text += i.key().toLatin1() + ", " + value.toLatin1() + '\n';
    }
    if (text.size() > 1024 * 1024) return tr("The template exceeds 1 MiB.");
    if (!QDir().mkpath(templatesDirectory)) return tr("Cannot create the pin template folder.");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        if (QFileInfo::exists(path)) return tr("That template already exists. Choose another name.");
        return tr("Cannot save the template. %1").arg(file.errorString());
    }
    if (file.write(text) != text.size() || !file.flush()) {
        const auto error = file.errorString();
        file.remove();
        return tr("Cannot save the template. %1").arg(error);
    }
    return {};
}

QVariantMap Backend::readTemplate(const QString &title) const {
    const auto path = templatePath(title);
    if (path.isEmpty() || QFileInfo(path).isSymLink()) return {{"error", tr("Choose a pin template.")}};
    return NameSource::read(path);
}

QString Backend::removeTemplate(const QString &title) const {
    const auto path = templatePath(title);
    if (path.isEmpty() || QFileInfo(path).isSymLink() || !QFile::remove(path))
        return tr("Cannot remove this pin template.");
    return {};
}
