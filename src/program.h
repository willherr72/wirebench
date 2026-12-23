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

// Only these fields can change. Neither an edit nor undo can change a test point,
// the orientation of a pair, the component path, or the tester settings.
class Program {
    Q_DECLARE_TR_FUNCTIONS(Program)
  public:
    static QByteArray example();
    static QString templateHeader(const QString &input);
    QString parse(QByteArray bytes);
    QString validate() const;
    QByteArray bytes() const;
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
