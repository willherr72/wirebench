#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

QByteArray hipotExample() {
    QFile f(":/hipot-example.txt");
    if (!f.open(QIODevice::ReadOnly)) return {};
    return f.readAll();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class WirebenchTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void roundTrip() {
        auto original = Program::example();
        for (const auto &data: {original, QByteArray(original).replace("\n","\r\n")}) {
            Program p;
            QCOMPARE(p.parse(data),QString());
            QCOMPARE(p.checks.size(),169);
            QCOMPARE(p.missing(),0);
            QCOMPARE(p.checks[1].settle,QString("0.06"));
            QCOMPARE(p.bytes(),data);
        }
    }

    void preserveImportedStepLabels() {
        const auto mixed = Program::example().replace("LABEL, J1-001-J2-001", "LABEL, cmpCoilRes(..ABC123..)");
        for (const auto &data : {mixed, QByteArray(mixed).replace("\n", "\r\n")}) {
            Program p;
            QCOMPARE(p.parse(data), QString());
            QCOMPARE(p.bytes(), data);
        }
        for (const auto &bad : {"J1-001-J2-002", "cmpCoilRes(..12345..)", "cmpCoilRes(..12I456..)",
                                "cmpCoilRes(..ABC123..), EXTRA", "cmpCoilRes(ABC123)", ""}) {
            Program p;
            QVERIFY(!p.parse(QByteArray(mixed).replace("cmpCoilRes(..ABC123..)", bad)).isEmpty());
        }
    }

    void learnLabelsFollowNamesAndExactValues() {
        Backend b;
        b.example();
        QVERIFY(b.updateNames({{"J1-001", ""}}));
        QVERIFY(b.updatePair(0, "5", "100", "0.03"));
        QCOMPARE(b.current().bytes(), Program::example());
        QVERIFY(b.updateNames({{"J1-001", "GND"}, {"J2-001", "GND"}}));
        auto named = b.current().bytes();
        QCOMPARE(named.count("LABEL, cmpCoilRes(.."), 169);
        QVERIFY(named.contains("5\"\", 100, 0.03\", LABEL, cmpCoilRes(..63L2HA..)"));
        QVERIFY(named.contains("INF\"\", 20, 0.06\", LABEL, cmpCoilRes(..WX22LA..)"));
        QCOMPARE(b.view()["labelChanges"].toStringList().size(), 169);
        QCOMPARE(b.view()["edited"].toInt(), 0);
        QVERIFY(b.updatePair(0, "5", "100", ".03"));
        QVERIFY(b.current().bytes().contains("5\"\", 100, .03\", LABEL, cmpCoilRes(..JMX8ZW..)"));
        QVERIFY(b.updatePair(0, "330.5", "10", "0.12"));
        QVERIFY(b.current().bytes().contains("LABEL, cmpCoilRes(..P1EX1B..)"));
        b.undo();
        b.undo();
        QCOMPARE(b.current().bytes(), named);
        b.undo();
        QCOMPARE(b.current().bytes(), Program::example());
        b.redo();
        QCOMPARE(b.current().bytes(), named);
        QVERIFY(b.updateNames({{"J2-001", ""}}));
        QVERIFY(b.current().bytes().contains("LABEL, cmpCoilRes(..XXFB84..)"));
    }

    void preserveStationScriptMetadata() {
        auto example = Program::example();
        const QByteArray source = "C:\\Example\\CoilCheck.cmp,  DEMO00,  0,";
        const QByteArray target = "D:\\Station Test\\Custom_07.CMP,  ABC123,  1770000000,";
        auto edited = QByteArray(example).replace(source,target);
        QVERIFY(edited != example);
        Program p;
        QVERIFY(p.parse(edited).isEmpty());
        QCOMPARE(p.bytes(),edited);
        p.checks[0].expected = "2";
        QVERIFY(p.bytes().contains(target));
        for (const auto &bad : {QByteArray("D:\\..\\x.cmp,  ABC123,  1,"),QByteArray("D:\\script.exe,  ABC123,  1,"),
                               target + "\n    HIPOTASSEMBLY , On",target + " foo"})
            QVERIFY(!p.parse(QByteArray(example).replace(source,bad)).isEmpty());
    }

    void inspectWireOnlyHipot() {
        QTemporaryDir dir;
        Backend b;
        const auto path = dir.filePath("cable.txt");
        const auto sample = hipotExample();
        for (const auto &bytes : {sample,QByteArray(sample).replace("\n","\r\n")}) {
            QVERIFY(write(path,bytes));
            QVERIFY(!b.load(path));
            QVERIFY(b.load(path,Backend::Mode::Auto));
            auto info = b.view();
            QVERIFY(!info["readOnly"].toBool());
            QCOMPARE(info["wireCount"].toInt(),3);
            QCOMPARE(info["nets"].toList().size(),2);
            QCOMPARE(info["nets"].toList().first().toStringList(),QStringList({"J1-001","J1-002","J2-001"}));
            QCOMPARE(info["labels"].toMap()["J1-002"].toString(),QString("POWER-P"));
            QCOMPARE(info["dwVoltage"].toString(),QString("200 V"));
            QCOMPARE(info["irVoltage"].toString(),QString("150 V"));
            QVERIFY(info["waitForButton"].toBool());
            QVERIFY(info["safetySwitch"].toBool());
            QVERIFY(!b.updatePair(0,"5","20","0.01"));
            QVERIFY(!b.updateNames({{"J1-001","POWER"}}));
            QVERIFY(!b.updateHipot({{"waitForButton",false}}));
            QVERIFY(!b.updateHipot({{"safetySwitch",false}}));
            QVERIFY(!b.updateHipot({{"dwCurrent","200"},{"irVoltage","10"}}));
            QCOMPARE(b.view(),info);
            QVERIFY(!b.dirty() && !b.canUndo() && !b.canRedo());
        }
        const QByteArray wire = "    WIRE,   J1-001,  J2-001, 5.0 Ohm\n";
        for (const auto &bad : {QByteArray(sample).replace("4250","4200"),
                             QByteArray(sample).replace("DW_VOLTAGE , 200 V","DW_VOLTAGE , 20 V"),
                             QByteArray(sample).replace("DW_VOLTAGE , 200 V","DW_VOLTAGE , 200 kV"),
                             QByteArray(sample).replace("200 V","999999999.000000001 V")
                                               .replace(" , 999999999.000000001 V"," , 999999999.000000002 V"),
                             QByteArray(sample).replace("Standard Settings,  DC","Standard Settings,  AC"),
                             QByteArray(sample).replace("200 V","0 V"),QByteArray(sample).replace(wire,wire+wire),
                             QByteArray(sample).replace("WIRE,","CUSTOMCOMPONENT,"),
                             QByteArray(sample).replace("J1-025","J1-026"),sample+"EXTRA\n",Program::example()}) {
            QVERIFY(write(path,bad));
            QVERIFY(!b.load(path,Backend::Mode::HiPot));
        }
        b.example();
        QVERIFY(!b.view().contains("readOnly"));
        QCOMPARE(b.current().checks.size(),169);
    }

    void editHipotWiresAndNames() {
        Backend b;
        b.hipotExample();
        const auto original = b.view();
        auto wires = original["wires"].toStringList();
        QCOMPARE(wires.size(),3);
        QVERIFY(!b.updateWires({}));
        QVERIFY(!b.updateWires({"J1-003,J2-003\nEND"}));
        QVERIFY(!b.updateWires({"J1-003,J2-003","J1-003,J2-003"}));
        QVERIFY(!b.updateNames({{"J2-001","GND-P"}}));
        QVERIFY(!b.updateNames({{"J1-007","HIDDEN\n"}}));
        QVERIFY(!b.updateNames({{"J1-001","GND"},{"J1-004","gnd"}}));
        QVERIFY(b.previewWires({}).contains("error"));
        QVERIFY(!b.dirty() && !b.canUndo());
        wires[1] = "J1-025,J2-001";
        const auto preview = b.previewWires(wires);
        QVERIFY(!preview.contains("error"));
        QVERIFY(!preview["netChanges"].toStringList().isEmpty());
        QCOMPARE(original, b.view());
        QVERIFY(b.updateWires(wires));
        QCOMPARE(b.view()["nets"].toList().size(),1);
        QCOMPARE(b.view()["unusedLabels"].toStringList(),QStringList{"J1-002"});
        QCOMPARE(b.view()["netChanges"],preview["netChanges"]);
        QCOMPARE(b.view()["changes"],preview["wireChanges"]);
        QVERIFY(b.updateNames({{"J1-001","GND"},{"J2-001","GND"},{"J1-002",""}}));
        QCOMPARE(b.view()["labels"].toMap()["J1-001"].toString(),QString("GND-P"));
        QVERIFY(b.view()["unusedLabels"].toStringList().isEmpty());
        QVERIFY(b.updateHipot({{"irTime","12"}}));
        QCOMPARE(b.view()["wires"].toStringList(),wires);
        QCOMPARE(b.view()["labels"].toMap()["J2-001"].toString(),QString("GND-S"));
        QTemporaryDir dir;
        const auto path = dir.filePath("connections.txt");
        QVERIFY(b.save(path));
        Backend copy;
        QVERIFY(copy.load(path,Backend::Mode::Auto));
        for (const auto *key : {"wires","nets","labels","settings","waitForButton","safetySwitch"})
            QCOMPARE(b.view()[key],copy.view()[key]);
        b.undo();
        QCOMPARE(b.view()["irTime"],original["irTime"]);
        b.undo();
        QCOMPARE(b.view()["labels"],original["labels"]);
        b.undo();
        QCOMPARE(b.view(),original);
        for (int i=0; i<3; ++i) b.redo();
        QVERIFY(!b.dirty());
        QVERIFY(b.updateNames({{"J1-001",""},{"J2-001",""},{"J1-002","POWER"}}));
        QVERIFY(b.updateWires(original["wires"].toStringList()));
        QVERIFY(b.updateHipot({{"irTime","2"}}));
        QCOMPARE(b.view(),original);
        QVERIFY(b.dirty()); // The last saved copy contains the replacement wire.
        QSignalSpy discard(&b, &Backend::discardRequested);
        b.example();
        QCOMPARE(discard.count(),1);
        b.confirmOpen();
        QVERIFY(!b.updateWires(wires));
        QVERIFY(b.previewWires(wires).contains("error"));
    }

    void editHipotAndReopen() {
        QTemporaryDir dir;
        Backend b;
        const auto path = dir.filePath("cable.txt");
        const auto original = hipotExample().replace("200 V","0.20 kV").replace("\n","\r\n");
        QVERIFY(write(path,original));
        QVERIFY(b.load(path,Backend::Mode::Auto));
        const auto originalView = b.view();
        QVERIFY(b.updateHipot({{"dwVoltage","200.000"}}));
        QVERIFY(!b.dirty() && !b.canUndo());
        QVERIFY(b.updateHipot({{"dwVoltage","260"},{"irTime","8.5"}}));
        QVERIFY(b.canUndo() && b.dirty());
        QCOMPARE(b.view()["changes"].toStringList().size(),2);
        QVERIFY(!b.updateHipot({{"irTime","5\n    HIPOT_WAITFORBUTTON , Off"}}));
        QVERIFY(!b.updateHipot({{"irTime","6,  0"}}));
        QVERIFY(!b.updateHipot({{"frequency","AC"}}));
        QVERIFY(!b.updateHipot({{"irTime",""}}));
        QCOMPARE(b.view()["irTime"].toString(),QString("8.5 ms"));
        b.undo();
        QCOMPARE(b.view(),originalView);
        QVERIFY(!b.dirty() && b.canRedo());
        b.redo();
        QVERIFY(!b.save(path));
        const auto out = dir.filePath("draft.txt");
        QVERIFY(b.save(out));
        QVERIFY(!b.dirty());
        QFile f(out);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray expected = original;
        expected.replace("0.20 kV","260 V").replace("IR_TESTTIME , 2 ms","IR_TESTTIME , 8.5 ms")
                .replace("  2.0 ms,  FALSE","  8.5 ms,  FALSE");
        QCOMPARE(f.readAll(),expected);
        Backend reopened;
        QVERIFY(reopened.load(out,Backend::Mode::HiPot));
        QCOMPARE(reopened.view()["settings"],b.view()["settings"]);
        QCOMPARE(reopened.view()["nets"],originalView["nets"]);
        b.undo();
        QVERIFY(b.dirty());
        b.redo();
        QVERIFY(!b.dirty());
        QVERIFY(b.updateHipot({{"dwVoltage","200"},{"irTime","2"}}));
        QVERIFY(b.view()["changes"].toStringList().isEmpty());
        const auto restored = dir.filePath("restored.txt");
        QVERIFY(b.save(restored));
        QFile restoredFile(restored);
        QVERIFY(restoredFile.open(QIODevice::ReadOnly));
        QCOMPARE(restoredFile.readAll(),original);
        b.example();
        QVERIFY(!b.updateHipot({{"irVoltage","500"}}));
        QVERIFY(!b.dirty());
        b.hipotExample();
        QCOMPARE(b.view()["dwVoltage"],QString("200 V"));
    }

    void editAndReload() {
        QTemporaryDir dir;
        Backend b;
        b.example();
        QVERIFY(!b.dirty());
        QVERIFY(b.updateNames({{"J1-001","GND"},{"J2-001","GND-S"}}));
        QVERIFY(b.dirty());
        QCOMPARE(b.current().bytes().count("J1-001 (GND-P)"),13);
        QCOMPARE(b.current().bytes().count("J2-001 (GND-S)"),13);
        QVERIFY(b.current().bytes().contains("     J1-001, GND-P\n     J2-001, GND-S\n"));
        QVERIFY(b.updatePair(1,"330.5","10","0.12"));
        auto path=dir.filePath("out.txt");
        QVERIFY(b.save(path));
        QVERIFY(!b.dirty());
        b.undo();
        QVERIFY(b.dirty());
        QCOMPARE(b.current().checks[1].expected,QString("INF"));
        b.redo();
        QVERIFY(!b.dirty());
        Backend reload;
        QVERIFY(reload.load(path));
        QCOMPARE(reload.current().bytes(), b.current().bytes());
        QCOMPARE(reload.current().checks[1].expected,QString("330.5"));
        QCOMPARE(reload.current().checks[1].settle,QString("0.12"));
        QCOMPARE(reload.current().checks[1].tolerance,QString("10"));
        QVERIFY(reload.updateNames({{"J1-001",""},{"J2-001",""}}));
        QVERIFY(reload.updatePair(1,"inf","20","0.06"));
        QVERIFY(!reload.save(path));
        // Reopened codes belong to the imported file, even after edits.
        auto restored = reload.current().bytes();
        for (const auto &row : b.view()["pairs"].toList()) {
            const auto pair = row.toMap();
            const auto code = pair["stepLabel"].toByteArray();
            QVERIFY(code.startsWith("cmpCoilRes(.."));
            restored.replace(code, pair["from"].toByteArray() + "-" + pair["to"].toByteArray());
        }
        QCOMPARE(restored, Program::example());
        QVERIFY(reload.load(path));
        QCOMPARE(reload.current().bytes(),b.current().bytes());
    }

    void refuseInvalidEdits() {
        Backend b;
        b.example();
        QVERIFY(!b.updateNames({{"J1-001","GND-S"}}));
        QVERIFY(!b.updateNames({{"J1-001","A,B"}}));
        QVERIFY(!b.updateNames({{"J1-001","THRU"},{"J1-002","THROUGH"}}));
        QVERIFY(!b.updateNames({{"J1-017","NC"}}));
        QVERIFY(!b.updatePair(-1,"5","10","0.01"));
        QVERIFY(!b.updatePair(0,"680001","10","0.01"));
        QVERIFY(!b.updatePair(0,"5","101","0.01"));
        QVERIFY(!b.updatePair(0,"5","20","-1"));
        QVERIFY(!b.updatePair(0,"5","20","NaN"));
        QVERIFY(!b.updatePair(0,"5","2.1.3","0.03"));
        QVERIFY(!b.updatePair(0,"5,000","10","0.03"));
        QVERIFY(!b.dirty());
        QVERIFY(!b.canUndo());
        QVERIFY(b.updatePair(0,"680000","10",".03"));
    }

    void rejectUnexpectedChanges() {
        Program p;
        const auto data=Program::example();
        auto lines=data.split('\n');
        for (const auto &bad : {QByteArray(data).replace("DW_VOLTAGE , 0 mV","DW_VOLTAGE , 1.00 kV"),
            QByteArray(data).replace("  0 mV,","  1.00 kV,"),
            QByteArray(data).replace("cmpCoilRes","other"),
            QByteArray(data).replace("CUSTOM_LABELS\nBEGIN\n","CUSTOM_LABELS\nBEGIN\n     J1-001, X-P\n"),
            QByteArray(data).replace("J2-001","J2-002"), QByteArray(data).replace("J1-001","J1-026"),
            data.chopped(1),data+"\r\n",QByteArray("not a program")}) {
            QVERIFY(!p.parse(bad).isEmpty());
        }
        lines.removeAt(lines.indexOf("INSTRUCTIONS")+2);
        QVERIFY(p.parse(lines.join('\n')).isEmpty());
        QCOMPARE(p.missing(),1);
        QCOMPARE(p.index("J1-001","J2-001"),-1);
    }

    void pickerProtectsChanges() {
        class FakePicker : public FilePicker {
        public:
            QUrl suggestion;
            void openProgram() override {}
            void openNames() override {}
            void exportProgram(const QUrl &url) override {suggestion=url;}
        } picker;
        QTemporaryDir dir;
        Backend b(&picker);
        b.example();
        QVERIFY(b.updatePair(0,"120","10","0.05"));
        QSignalSpy discard(&b,&Backend::discardRequested);
        const auto path=dir.filePath("program.txt");
        QVERIFY(write(path,Program::example()));
        emit picker.openSelected(QUrl::fromLocalFile(path));
        QCOMPARE(discard.count(),1);
        QVERIFY(b.dirty());
        QCOMPARE(b.current().checks[0].expected,QString("120"));
        b.confirmOpen();
        QVERIFY(!b.dirty());
        b.exportCopy();
        QCOMPARE(picker.suggestion.toLocalFile(),dir.filePath("program-edited.txt"));
        QVERIFY(b.updatePair(3,"650","11","0.07"));
        emit picker.exportSelected(picker.suggestion);
        QVERIFY(!QFileInfo::exists(picker.suggestion.toLocalFile()));
        b.exportCopy();
        emit picker.exportSelected(picker.suggestion);
        QVERIFY(!b.dirty());
        QVERIFY(b.load(picker.suggestion.toLocalFile()));
        QCOMPARE(b.current().checks[3].expected,QString("650"));
        QVERIFY(b.load(path));
        QCOMPARE(b.current().bytes(),Program::example());

        const auto hvPath = dir.filePath("hipot.txt");
        QVERIFY(write(hvPath,hipotExample()));
        emit picker.openSelected(QUrl::fromLocalFile(hvPath));
        QVERIFY(b.updateHipot({{"irResistance","8"}}));
        b.exportCopy();
        QCOMPARE(picker.suggestion.toLocalFile(),dir.filePath("hipot-edited.txt"));
        QVERIFY(b.updateHipot({{"dwDwell","40"}}));
        emit picker.exportSelected(picker.suggestion);
        QVERIFY(!QFileInfo::exists(picker.suggestion.toLocalFile()));
        QVERIFY(b.dirty());
        b.exportCopy();
        emit picker.exportSelected(picker.suggestion);
        QVERIFY(!b.dirty());
        QVERIFY(b.load(picker.suggestion.toLocalFile(),Backend::Mode::HiPot));
        QCOMPARE(b.view()["irResistance"].toString(),QString("8 MOhm"));
        QCOMPARE(b.view()["dwDwell"].toString(),QString("40 ms"));
        QVERIFY(b.updateHipot({{"dwCurrent","110"}}));
        emit picker.openSelected(QUrl::fromLocalFile(path));
        QCOMPARE(discard.count(),2);
        QVERIFY(b.dirty());
        b.confirmOpen();
        QCOMPARE(b.current().bytes(),Program::example());

        b.wirelistExample();
        QCOMPARE(b.view()["nets"].toList().size(), 5);
        auto rows = b.view()["netRows"].toStringList();
        rows[0] = "1 J1-001 J2-002";
        rows[1] = "2 J1-002 J2-001";
        QVERIFY(b.updateNets(rows));
        b.exportCopy();
        QCOMPARE(QFileInfo(picker.suggestion.toLocalFile()).fileName(), "standalone-example-edited.wir");
        const auto drafted = b.view();
        const auto newPath = dir.filePath("copied.wir");
        emit picker.exportSelected(QUrl::fromLocalFile(newPath));
        QVERIFY(!b.dirty());
        QVERIFY(b.load(newPath, Backend::Mode::Auto));
        QCOMPARE(b.view()["nets"], drafted["nets"]);
        QCOMPARE(b.view()["labels"], drafted["labels"]);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        class Picker : public FilePicker {
          public:
            QUrl input;
            void openProgram() override {}
            void openNames() override { emit namesSelected(input); }
            void exportProgram(const QUrl &) override {}
        } picker;
        Backend backend(&picker);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        const auto path = dir.filePath("review.txt");
        QVERIFY(write(path,hipotExample()));
        QVERIFY(backend.load(path,Backend::Mode::Auto));
        auto *hv = item(window->contentItem(),"hipotReview");
        QVERIFY(hv);
        QTRY_VERIFY(hv->isVisible());
        auto *nets = item(window->contentItem(),"hipotNets");
        QVERIFY(nets);
        QTRY_COMPARE(nets->property("count").toInt(),2);
        QTest::keyClick(window,Qt::Key_S,Qt::ControlModifier);
        auto *review = window->findChild<QObject *>("review");
        QVERIFY(review);
        QTRY_VERIFY(review->property("opened").toBool());
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_VERIFY(!review->property("visible").toBool());
        auto *voltage = item(hv,"dwVoltage");
        QVERIFY(voltage);
        QTRY_COMPARE(voltage->property("text").toString(),QString("200"));
        voltage->forceActiveFocus();
        QTest::keyClick(window,Qt::Key_A,Qt::ControlModifier);
        QTest::keyClick(window,Qt::Key_1);
        QTest::keyClick(window,Qt::Key_S,Qt::ControlModifier);
        QVERIFY(!review->property("visible").toBool());
        QVERIFY(!backend.dirty());
        QVERIFY(!backend.message().isEmpty());
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_COMPARE(voltage->property("text").toString(),QString("200"));
        voltage->forceActiveFocus();
        QTest::keyClick(window,Qt::Key_A,Qt::ControlModifier);
        for (auto key : {Qt::Key_2,Qt::Key_5,Qt::Key_0}) QTest::keyClick(window,key);
        QTest::keyClick(window,Qt::Key_S,Qt::ControlModifier);
        QTRY_VERIFY(review->property("opened").toBool());
        QCOMPARE(backend.view()["dwVoltage"].toString(),QString("250 V"));
        QCOMPARE(backend.view()["changes"].toStringList().size(),1);
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_VERIFY(!review->property("visible").toBool());
        QTest::keyClick(window,Qt::Key_Z,Qt::ControlModifier);
        QTRY_VERIFY(!backend.dirty());
        QTRY_COMPARE(voltage->property("text").toString(),QString("200"));
        auto *wirePopup = window->findChild<QObject *>("wireEditor");
        QVERIFY(wirePopup);
        auto click = [&](const QString &name) {
            auto *button = item(window->contentItem(),name);
            QVERIFY(button && button->isVisible() && button->isEnabled());
            QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,
                              button->mapToScene(button->boundingRect().center()).toPoint());
        };
        const auto before = backend.view();
        const auto donor = dir.filePath("names.txt");
        QVERIFY(write(donor, "NETNAMES\nBEGIN\n  MOTOR, J1-001\nEND\nCUSTOM_LABELS\nBEGIN\n"
                             "  J1-001, RUN\n  J2-001, RUN\n  J1-002, SUPPLY\n  J2-005, BRAKE\nEND\n"));
        picker.input = QUrl::fromLocalFile(donor);
        auto *copy = window->findChild<QObject *>("copyNames");
        auto *pinDialog = window->findChild<QObject *>("pins");
        QVERIFY(copy && pinDialog);
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(pinDialog->property("opened").toBool());
        auto *draft = item(window->contentItem(), "pin-J1-001");
        QVERIFY(draft);
        draft->setProperty("text", "TEMP");
        click("copyFromFile");
        QTRY_VERIFY(copy->property("opened").toBool());
        auto *preview = item(window->contentItem(), "namePreview");
        QVERIFY(preview);
        QTRY_COMPARE(preview->property("count").toInt(), 1);
        click("replaceNames");
        QTRY_COMPARE(preview->property("count").toInt(), 3);
        click("includeUnused");
        QTRY_COMPARE(preview->property("count").toInt(), 4);
        click("useNets");
        QTRY_COMPARE(preview->property("count").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!copy->property("visible").toBool());
        QVERIFY(pinDialog->property("opened").toBool());
        QCOMPARE(draft->property("text").toString(), QString("TEMP"));
        QCOMPARE(backend.view(), before);
        click("copyFromFile");
        QTRY_VERIFY(copy->property("opened").toBool());
        QTRY_COMPARE(preview->property("count").toInt(), 1);
        click("useNames");
        QTRY_VERIFY(!copy->property("visible").toBool());
        QCOMPARE(draft->property("text").toString(), QString("TEMP"));
        QCOMPARE(item(window->contentItem(), "pin-J2-001")->property("text").toString(), QString("RUN-S"));
        QCOMPARE(backend.view(), before);
        click("applyNames");
        QTRY_VERIFY(!pinDialog->property("visible").toBool());
        QCOMPARE(backend.view()["labels"].toMap().size(), 3);
        backend.undo();
        QCOMPARE(backend.view(), before);
        QTest::keyClick(window,Qt::Key_E,Qt::ControlModifier);
        QTRY_VERIFY(wirePopup->property("opened").toBool());
        auto *to = item(window->contentItem(),"wireTo");
        QVERIFY(to);
        QCOMPARE(to->property("currentIndex").toInt(),0);
        to->setProperty("currentIndex",24);
        click("addWire");
        auto *steps = item(window->contentItem(),"wireSteps");
        QVERIFY(steps);
        QTRY_COMPARE(steps->property("count").toInt(),4);
        auto *wireChanges = item(window->contentItem(),"wireChanges");
        QVERIFY(wireChanges);
        QTRY_COMPARE(wireChanges->property("count").toInt(),4); // 2 old nets, the merged net and the added wire
        QCOMPARE(backend.view(),before);
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_VERIFY(!wirePopup->property("visible").toBool());
        QCOMPARE(backend.view(),before);
        click("editWires");
        QTRY_VERIFY(wirePopup->property("opened").toBool());
        QTRY_COMPARE(steps->property("count").toInt(),3);
        to->setProperty("currentIndex",24);
        click("replaceWire");
        click("applyWires");
        QTRY_VERIFY(!wirePopup->property("visible").toBool());
        QCOMPARE(backend.view()["wires"].toStringList()[0],QString("J1-001,J2-025"));
        QCOMPARE(backend.view()["netChanges"].toStringList().size(),4);
        QTest::keyClick(window,Qt::Key_S,Qt::ControlModifier);
        QTRY_VERIFY(review->property("opened").toBool());
        auto *details = item(window->contentItem(),"reviewChanges");
        QVERIFY(details);
        QTRY_COMPARE(details->property("count").toInt(),6); // 4 net changes plus the old and new steps
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_VERIFY(!review->property("visible").toBool());
        QTest::keyClick(window,Qt::Key_L,Qt::ControlModifier);
        auto *names = window->findChild<QObject *>("pins");
        QTRY_VERIFY(names->property("opened").toBool());
        auto *pin = item(window->contentItem(),"pin-J1-001");
        QVERIFY(pin);
        pin->setProperty("text","RETURN");
        QVERIFY(QMetaObject::invokeMethod(names,"fill"));
        click("applyNames");
        QTRY_VERIFY(!names->property("visible").toBool());
        QCOMPARE(backend.view()["labels"].toMap()["J1-001"].toString(),QString("RETURN-P"));
        QCOMPARE(backend.view()["labels"].toMap().size(),5);
        QTest::keyClick(window,Qt::Key_Z,Qt::ControlModifier);
        QTest::keyClick(window,Qt::Key_Z,Qt::ControlModifier);
        QTRY_COMPARE(backend.view(),before);
        click("editWires");
        QTRY_VERIFY(wirePopup->property("opened").toBool());
        click("removeWire");
        click("applyWires");
        QTRY_VERIFY(!wirePopup->property("visible").toBool());
        QCOMPARE(backend.view()["wireCount"].toInt(),2);
        backend.undo();
        QCOMPARE(backend.view(),before);
        const auto wir = dir.filePath("tester.WIR");
        QVERIFY(write(wir, "(ABCDEF-MULTI\nJ1 ABC123\nJ2 DEF456\nWIRE LIST SIGNATURE:TEST1\n"
                           "1 J1-001 J2-001\n2 J1-003 J2-003\n*Version:4\n)\n"));
        QVERIFY(backend.load(wir, Backend::Mode::Auto));
        QTRY_VERIFY(item(window->contentItem(), "standaloneReview")->isVisible());
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(pinDialog->property("opened").toBool());
        click("copyFromFile");
        QTRY_VERIFY(copy->property("opened").toBool());
        QTRY_COMPARE(preview->property("count").toInt(), 2);
        QVERIFY(!item(window->contentItem(), "useNames")->isEnabled()); // Both pins would be RUN.
        click("useNets");
        QTRY_COMPARE(preview->property("count").toInt(), 1);
        click("useNames");
        QTRY_VERIFY(!copy->property("visible").toBool());
        click("applyNames");
        QTRY_VERIFY(!pinDialog->property("visible").toBool());
        QCOMPARE(backend.view()["labels"].toMap()["J1-001"].toString(), QString("MOTOR"));
        QVERIFY(backend.dirty());
        const auto labeled = backend.view();
        auto *netDialog = window->findChild<QObject *>("netEditor");
        QVERIFY(netDialog);
        QTest::keyClick(window, Qt::Key_E, Qt::ControlModifier);
        QTRY_VERIFY(netDialog->property("opened").toBool());
        auto *editor = item(window->contentItem(), "standaloneDraft");
        auto *applyNets = item(window->contentItem(), "applyStandaloneNets");
        QVERIFY(editor && applyNets);
        QVERIFY(!applyNets->isEnabled());
        editor->setProperty("text", "1 J1-001 J2-003\n2 J1-003 J2-003");
        QTRY_VERIFY(!applyNets->isEnabled());
        QCOMPARE(backend.view(), labeled);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!netDialog->property("visible").toBool());
        QCOMPARE(backend.view(), labeled);
        click("editStandaloneNets");
        QTRY_VERIFY(netDialog->property("opened").toBool());
        editor->setProperty("text", "1 J1-001 J2-003\n2 J1-003 J2-001");
        QTRY_VERIFY(applyNets->isEnabled());
        QTRY_COMPARE(item(window->contentItem(), "netPreview")->property("count").toInt(), 2);
        click("applyStandaloneNets");
        QTRY_VERIFY(!netDialog->property("visible").toBool());
        QCOMPARE(backend.view()["netChanges"].toStringList().size(), 2);
        QCOMPARE(backend.view()["labels"], labeled["labels"]);
        const auto edited = backend.view();
        QVERIFY(backend.updateNames({{"J2-001", "ZERO"}}));
        QCOMPARE(backend.view()["nets"], edited["nets"]);
        backend.undo();
        QCOMPARE(backend.view(), edited);
        backend.undo();
        QCOMPARE(backend.view(), labeled);
        backend.redo();
        QCOMPARE(backend.view(), edited);
        backend.undo();
        backend.undo();
        QVERIFY(!backend.dirty());
        backend.example();
        QTRY_VERIFY(!hv->isVisible());
        QTRY_VERIFY(item(window->contentItem(),"expected"));
        // Wait for the inspector to be laid out after switching from .wir.
        QSignalSpy rendered(window, &QQuickWindow::frameSwapped);
        window->update();
        QVERIFY(rendered.wait());
        auto *label = item(window->contentItem(), "stepLabel");
        QVERIFY(label);
        QCOMPARE(label->property("text").toString(), QString("J1-001-J2-001"));
        click("regenerateLabel");
        QTRY_COMPARE(label->property("text").toString(), QString("cmpCoilRes(..KZJY8V..)"));
        QTRY_COMPARE(backend.current().bytes().count("LABEL, cmpCoilRes(.."), 1);
        QVERIFY(backend.current().bytes().contains("LABEL, cmpCoilRes(..KZJY8V..)"));
        QTest::keyClick(window,Qt::Key_S,Qt::ControlModifier);
        QTRY_VERIFY(review->property("opened").toBool());
        click("regenerateAllLabels");
        QTRY_COMPARE(backend.current().bytes().count("LABEL, cmpCoilRes(.."), 169);
        QTRY_COMPARE(item(window->contentItem(), "reviewChanges")->property("count").toInt(), 169);
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_VERIFY(!review->property("visible").toBool());
        backend.undo();
        QCOMPARE(backend.current().bytes().count("LABEL, cmpCoilRes(.."), 1);
        backend.undo();
        QVERIFY(!backend.dirty());
        auto *field=item(window->contentItem(),"expected");
        field->forceActiveFocus();
        QTest::keyClick(window,Qt::Key_A,Qt::ControlModifier);
        for (auto key : {Qt::Key_1,Qt::Key_2,Qt::Key_0}) QTest::keyClick(window,key);
        QTest::keyClick(window,Qt::Key_Return);
        QTRY_COMPARE(backend.current().checks[0].expected,QString("120"));
        QTest::keyClick(window,Qt::Key_Z,Qt::ControlModifier);
        QTRY_VERIFY(!backend.dirty());
        for (auto name: {"help","pins","review"}) {
            auto *dialog=window->findChild<QObject *>(name);
            QVERIFY(dialog);
            if (QByteArray(name)=="help") QTest::keyClick(window,Qt::Key_F1);
            else QTest::keyClick(window,QByteArray(name)=="pins" ? Qt::Key_L : Qt::Key_S,Qt::ControlModifier);
            QTRY_VERIFY(dialog->property("opened").toBool());
            QTest::keyClick(window,Qt::Key_Escape);
            QTRY_VERIFY(!dialog->property("visible").toBool());
        }
        auto *pinPopup=window->findChild<QObject *>("pins");
        QTest::keyClick(window,Qt::Key_L,Qt::ControlModifier);
        QTRY_VERIFY(pinPopup->property("opened").toBool());
        QTRY_VERIFY(window->activeFocusItem());
        QCOMPARE(window->activeFocusItem()->objectName(),QString("pin-J1-001"));
        for (auto key: {Qt::Key_G,Qt::Key_N,Qt::Key_D}) QTest::keyClick(window,key,Qt::ShiftModifier);
        QTest::keyClick(window,Qt::Key_Return);
        QCOMPARE(window->activeFocusItem()->objectName(),QString("pin-J2-001"));
        QVERIFY(QMetaObject::invokeMethod(pinPopup,"fill"));
        auto *applyNames=item(window->contentItem(),"applyNames");
        QVERIFY(applyNames);
        QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,applyNames->mapToScene(applyNames->boundingRect().center()).toPoint());
        QTRY_VERIFY(!pinPopup->property("visible").toBool());
        QCOMPARE(backend.current().labels.size(),26);
        QCOMPARE(backend.current().bytes().count("LABEL, cmpCoilRes(.."), 169);
        QCOMPARE(backend.view()["differentLabels"].toInt(), 0);
        QCOMPARE(backend.current().labels.value("J1-001").toLower(),QString("gnd-p"));
        QCOMPARE(backend.current().labels.value("J2-001"),QString("PIN01-S"));
        auto *discard=window->findChild<QObject *>("discard");
        QVERIFY(discard);
        window->close();
        QTRY_VERIFY(discard->property("opened").toBool());
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_VERIFY(!discard->property("visible").toBool());
        QVERIFY(window->isVisible());
        QVERIFY(backend.dirty());
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(WirebenchTests)
#include "wirebench_tests.moc"
