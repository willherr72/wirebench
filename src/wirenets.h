#pragma once
#include <QCoreApplication>
#include <QMap>
#include <QStringList>

// A standalone net is a numbered group, including any continuation lines.
// The numbers are file delimiters. They do not imply pairwise WIRE steps.
class WireNets {
    Q_DECLARE_TR_FUNCTIONS(WireNets)
  public:
    using Groups = QMap<int, QStringList>;
    void readLine(const QString &code, int index);
    void finish();
    const Groups &groups() const { return members; }
    QStringList rows() const;
    QStringList changesFrom(const WireNets &base) const;
    QString parseDraft(const QStringList &rows, const QStringList &allowed, Groups &result) const;
    void rewrite(QStringList &lines, const Groups &next) const;

  private:
    Groups members;
    QMap<int, QList<int>> locations;
    bool ambiguous = false, components = false;
};
