#pragma once
#include "program.h"
#include <QJsonArray>
#include <QJsonObject>

// A single event 2 -> event 3 transfer from WBREAD.LUA. No serial commands.
// Expose data only once every check and the tester's cable status are present.
class CoilCapture {
  public:
    explicit CoilCapture(const Program &program) : program(program) {}
    void line(QByteArray bytes);
    bool complete() const { return !cable.isEmpty(); }
    QJsonObject result() const;

  private:
    const Program &program;
    QByteArray run, cable;
    QString serial, signature;
    QJsonArray rows;
    int failures = 0, errors = 0;
    void addRow(const QList<QByteArray> &fields);
};
