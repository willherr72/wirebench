#pragma once
#include <QCoreApplication>
#include <QMap>
#include <QVariant>

struct Check {
    QString from, to, expected, tolerance, settle;
    // Empty for an automatic label. Pair IDs always stay physical.
    QString fixedLabel;
    QString id() const { return from + "-" + to; }
    QString description() const;
    QString kind() const;
};

// Existing measurements keep their physical endpoints and order. New ones
// append to the instruction list. A draft may also have unused grid axes.
class Program {
    Q_DECLARE_TR_FUNCTIONS(Program)
  public:
    static QByteArray example();
    static QString templateHeader(const QString &input);
    QString parse(QByteArray bytes);
    QString validate() const;
    QByteArray bytes() const;
    void copySetup(const Program &source);
    QString componentScript() const;
    bool exampleSetup() const;
    QString exportError() const;
    QStringList unusedPins() const;
    void generateLearnLabels();
    QString generatedLabel(const Check &check) const;
    QString stepLabel(const Check &check) const;
    QStringList rows, columns;
    QList<Check> checks;
    QMap<QString, QString> labels;
    QString suffix(const QString &pin) const { return pin.startsWith("J1-") ? "-P" : "-S"; }
    int missing() const { return rows.size() * columns.size() - checks.size(); }
    int index(const QString &from, const QString &to) const;

  private:
    QString arguments(const Check &check) const;
    bool crlf = false;
    QString header, footer;
};
