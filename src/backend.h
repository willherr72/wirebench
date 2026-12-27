#pragma once
#include "program.h"
#include "hipot.h"
#include "wirelist.h"
#include "filepicker.h"
#include <optional>
#include <variant>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap view READ view NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
  public:
    explicit Backend(FilePicker *picker = nullptr, const QString &templatesDirectory = {});
    QVariantMap view() const;
    QString message() const { return notice; }
    bool dirty() const { return !history.isEmpty() && documentBytes() != saved; }
    bool canUndo() const { return pos > 0; }
    bool canRedo() const { return pos + 1 < history.size(); }
    const Program &current() const { return std::get<Program>(history.at(pos)); }
    enum class Mode { LowVoltage, HiPot, Standalone, Auto };
    bool load(const QString &path, Mode mode = Mode::LowVoltage);
    bool save(const QString &path);
    Q_INVOKABLE void choose();
    Q_INVOKABLE void chooseComparison();
    QVariantMap compareWith(const QString &referencePath) const;
    Q_INVOKABLE void chooseNames();
    Q_INVOKABLE void chooseSetup();
    Q_INVOKABLE QVariantMap previewMatrix(const QVariantMap &options) const;
    Q_INVOKABLE bool applyMatrix(const QVariantMap &options);
    Q_INVOKABLE QStringList pinTemplates() const;
    Q_INVOKABLE QString saveTemplate(const QString &title, const QVariantMap &draft) const;
    Q_INVOKABLE QVariantMap readTemplate(const QString &title) const;
    Q_INVOKABLE QString removeTemplate(const QString &title) const;
    Q_INVOKABLE QVariantMap previewNames(const QVariantMap &input, const QVariantMap &draft, bool replace,
                                         bool netnames, bool includeUnused) const;
    Q_INVOKABLE void confirmOpen();
    Q_INVOKABLE void example();
    Q_INVOKABLE void hipotExample();
    Q_INVOKABLE void wirelistExample();
    Q_INVOKABLE void exportCopy();
    Q_INVOKABLE bool updateHipot(const QVariantMap &settings);
    Q_INVOKABLE bool updateNets(const QStringList &rows);
    Q_INVOKABLE QVariantMap previewNets(const QStringList &rows) const;
    Q_INVOKABLE bool updateWires(const QStringList &wires);
    Q_INVOKABLE QVariantMap previewWires(const QStringList &wires) const;
    bool editHipot(const HipotProgram::Edits &edits);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE bool updateNames(const QVariantMap &names);
    Q_INVOKABLE bool updatePair(int i, QString expected, QString tolerance, QString settle);
    Q_INVOKABLE QVariantMap previewPairs(const QList<int> &indices, const QVariantMap &fields,
                                         const QStringList &empty = {}) const;
    Q_INVOKABLE bool updatePairs(const QList<int> &indices, const QVariantMap &fields,
                                 const QStringList &empty = {});
    Q_INVOKABLE bool regenerateLabel(int i);
    Q_INVOKABLE bool regenerateLabels();
    Q_INVOKABLE void clearMessage() { report({}); }
  signals:
    void changed();
    void loaded();
    void namesReady(const QVariantMap &input);
    void comparisonReady(const QVariantMap &result);
    void messageChanged();
    void discardRequested();

  private:
    using Document = std::variant<Program, HipotProgram, Wirelist>;
    bool report(const QString &msg);
    bool apply(const Program &next);
    void requestOpen(const QString &path);
    void replaceDocument(const QString &path, const QByteArray &bytes, const Document &next);
    QString prepareMatrix(Program &next, const QVariantMap &options, QVariantMap *preview) const;
    bool lowVoltage() const { return !history.isEmpty() && std::holds_alternative<Program>(history.at(pos)); }
    FilePicker *chooser;
    QString templatesDirectory;
    QString templatePath(const QString &title) const;
    QString preparePairs(Program &next, const QList<int> &indices, const QVariantMap &fields,
                         const QStringList &empty) const;
    QString source, notice, pending;
    std::optional<Program> pendingBlank;
    QByteArray saved, exporting;
    QString prepareNames(Document &next, const QVariantMap &names) const;
    bool isStandalone() const { return !history.isEmpty() && std::holds_alternative<Wirelist>(history.at(pos)); }
    bool isHipot() const { return !history.isEmpty() && std::holds_alternative<HipotProgram>(history.at(pos)); }
    bool canExport() const;
    QByteArray documentBytes() const;
    bool record(const Document &next);
    QList<Document> history;
    int pos = -1;
};
