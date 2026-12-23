// Cirris CTL User Guide 2021.4.0. Keep the command vocabulary closed.
// A program file, a tester response or an arbitrary string must never become a command.
#include "ctl.h"
#include "backend.h"
#include "coilcapture.h"
#include "coilpreview.h"
#include <QDeadlineTimer>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTextStream>
#include <asm/termbits.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
const char help[] = R"(wirebench ctl preview LEARN.txt
wirebench ctl capture PORT LEARN.txt [--trace NEW.wb1]
wirebench ctl decode TRACE.wb1 LEARN.txt
wirebench ctl ports
wirebench ctl probe PORT [--rs232]
wirebench ctl adapters PORT [--rs232]
wirebench ctl scripts PORT [--rs232]
wirebench ctl programs PORT [--rs232]
wirebench ctl read PORT SLOT [--rs232]
wirebench ctl values PORT [--rs232]
wirebench ctl resistance PORT J1-001 J2-001 --unpowered [--rs232]

capture listens for one WBREAD.LUA report on a dedicated 115200 8N1
serial port. Start listening before the LV test. No CTL commands are sent.
--trace saves raw input to a new file. decode verifies a saved WB1
report offline. Both require the matching Learn file.
Exit codes are 0 pass, 1 invalid transfer, 2 failed test, 3 measurement fault.

For CTL use a dedicated, idle 4200/4250 in local mode. PORT is an explicit /dev path.
USB is the default. --rs232 selects 9600 8N1. Commands return JSON.
preview maps a validated LV file to proposed standalone component calls offline.
ports lists possible serial ports without opening any. probe reports identity,
version and (4250) GETV capability. programs lists memory. read fetches one
memory slot. values requests the previous test's SPC data, which may be stale.
Only resistance applies a measurement current. Use a verified passive,
unpowered fixture. This is a spot reading without cmpCoilRes settling or scoring.
No commands upload, run stored programs, change options or start high voltage.
)";

volatile sig_atomic_t cancelled = 0;
void cancel(int) { cancelled = 1; }

[[noreturn]] void systemError(const QString &what) {
    const int code = errno;
    throw what + ": " + QString::fromLocal8Bit(strerror(code));
}

// Linux termios2 is needed for the 42xx USB line-coding selector (guide p. 5).
enum class Mode { Usb, Rs232, Lua };
struct Port {
    int fd = -1;
    termios2 saved{};
    bool exclusive = false, configured = false;
    QFile trace;
    QByteArray buffer;
    QDeadlineTimer deadline;

    ~Port() {
        if (fd < 0)
            return;
        if (configured)
            ioctl(fd, TCSETS2, &saved);
        if (exclusive)
            ioctl(fd, TIOCNXCL);
        close(fd);
    }

    void connect(const QString &name, Mode mode) {
        QString path = QFileInfo(name).canonicalFilePath();
        static const QRegularExpression serial(R"(^/dev/(?:tty(?:USB|ACM|S)|pts/)[0-9]+\z)");
        if (!name.startsWith("/dev/") || !serial.match(path).hasMatch())
            throw QString("Select an existing serial port under /dev. Use wirebench ctl ports.");
        const int access = mode == Mode::Lua ? O_RDONLY : O_RDWR;
        fd = open(QFile::encodeName(path).constData(), access | O_NOCTTY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
        if (fd < 0)
            systemError("Open " + name);
        if (flock(fd, LOCK_EX | LOCK_NB) != 0 || ioctl(fd, TIOCEXCL) != 0)
            systemError("Lock " + name);
        exclusive = true;
        if (ioctl(fd, TCGETS2, &saved) != 0)
            systemError("Read serial settings");
        termios2 options{};
        options.c_cflag = CS8 | CREAD | CLOCAL |
                          (mode == Mode::Lua     ? B115200
                           : mode == Mode::Rs232 ? B9600
                                                 : BOTHER);
        options.c_ispeed = options.c_ospeed = mode == Mode::Lua     ? 115200u
                                              : mode == Mode::Rs232 ? 9600u
                                                                    : 0xBADBEEFu;
        options.c_cc[VMIN] = 1;
        if (ioctl(fd, TCSETS2, &options) != 0)
            systemError("Set serial speed");
        configured = true;
        termios2 actual{};
        if (ioctl(fd, TCGETS2, &actual) != 0)
            systemError("Check serial speed");
        if (actual.c_ispeed != options.c_ispeed || actual.c_ospeed != options.c_ospeed)
            throw QString("Driver did not accept exact serial speed %1.").arg(options.c_ospeed);
        int pending;
        if (ioctl(fd, FIONREAD, &pending) != 0)
            systemError("Check idle port");
        if (pending)
            throw QString("Port has pending data. Use an idle tester in local mode.");
    }

    void wait(short events) {
        if (cancelled)
            throw QString("Serial request interrupted.");
        pollfd p{fd, events, 0};
        int n = poll(&p, 1, int(deadline.remainingTime()));
        if (cancelled)
            throw QString("Serial request interrupted.");
        if (n < 0)
            systemError("Wait for tester");
        if (!n)
            throw QString("Timed out waiting for serial data.");
        if (!(p.revents & events))
            throw QString("Serial connection lost.");
    }

    void send(QByteArray cmd, int timeout = 2400) {
        deadline = QDeadlineTimer(timeout);
        if (!buffer.trimmed().isEmpty())
            throw QString("Unexpected trailing CTL data.");
        buffer.clear();
        cmd += '\r';
        wait(POLLOUT);
        ssize_t n = write(fd, cmd.constData(), cmd.size());
        if (n < 0)
            systemError("Write command");
        if (n != cmd.size())
            throw QString("Incomplete CTL write.");
    }

    char next(bool whitespace = false) {
        for (;;) {
            if (deadline.hasExpired())
                throw QString("Timed out receiving serial data.");
            if (buffer.isEmpty()) {
                wait(POLLIN);
                char data[4096];
                ssize_t n = ::read(fd, data, sizeof(data));
                if (n < 0)
                    systemError("Read reply");
                if (!n)
                    throw QString("Serial connection closed.");
                if (trace.isOpen() && (trace.write(data, n) != n || !trace.flush()))
                    throw QString("Failed to save incoming serial bytes.");
                buffer.append(data, n);
            }
            char ch = buffer.front();
            buffer.remove(0, 1);
            if (ch == '\r' || ch == '\n' || ch == ' ' || ch == '\t') {
                if (whitespace)
                    return ch;
                continue;
            }
            if ((unsigned char)ch < 32 || (unsigned char)ch > 126)
                throw QString("Non-ASCII serial response. Check the serial settings.");
            return ch;
        }
    }

    // STAT returns a single status character or a (possibly multi-line)
    // parenthesized value. Quoted text in a wirelist can itself contain ')'.
    QByteArray status(char start) {
        if (start != '(') {
            if (start == 'T' || start == 'F')
                return QByteArray(1, start);
            throw QString("Unexpected STAT prefix '%1'.").arg(QChar::fromLatin1(start));
        }
        QByteArray result;
        int depth = 1;
        bool quoted = false;
        while (result.size() < 1024 * 1024) {
            char c = next(true);
            if (c == '"')
                quoted = !quoted;
            if (!quoted && c == '(')
                ++depth;
            if (!quoted && c == ')' && --depth == 0)
                return result;
            result += c;
        }
        throw QString("CTL response exceeds 1 MiB.");
    }

    char command(const QByteArray &cmd) {
        send(cmd);
        char ack = next();
        if (ack != 'T' && ack != 'F')
            throw QString("Unexpected acknowledgement for %1 (%2).")
                .arg(QString::fromLatin1(cmd), QChar::fromLatin1(ack));
        return ack;
    }

    QByteArray query(const QByteArray &cmd, char *reply = nullptr) {
        char ack = command(cmd);
        send("STAT", 15000);
        auto data = status(next());
        if (reply)
            *reply = ack;
        else if (ack != 'T')
            throw QString("CTL %1 returned F: %2")
                .arg(QString::fromLatin1(cmd), QString::fromLatin1(data.left(300)));
        return data;
    }

    // MVAL may use a bare row count and CR/LF records (guide pp. 27-28).
    // Preserve type numbers and values verbatim. No pass/fail inference.
    QJsonArray values() {
        char ack = command("MVAL(1)");
        send("STAT", 30000);
        char start = next();
        if (ack != 'T')
            throw QString("MVAL failed. Check SPC and Values ON. %1").arg(QString::fromLatin1(status(start)));
        QList<QByteArray> lines;
        auto line = [&](char c) {
            QByteArray text;
            while (c != '\r' && c != '\n') {
                if (text.size() >= 512)
                    throw QString("Oversized MVAL record.");
                text += c;
                c = next(true);
            }
            return text.trimmed();
        };
        bool wrapped = start == '(';
        if (wrapped) {
            for (const auto &s : status(start).replace('\r', '\n').split('\n'))
                if (!s.trimmed().isEmpty())
                    lines.append(s.trimmed());
        } else
            lines.append(line(start));
        bool ok = false;
        int count = lines.isEmpty() ? -1 : lines.takeFirst().toInt(&ok);
        if (!ok || count < 0 || count > 65535 || (wrapped && count != lines.size()))
            throw QString("Bad MVAL record count.");
        QJsonArray records;
        for (int i = 0; i < count; ++i) {
            auto fields = (wrapped ? lines.at(i) : line(next())).split(',');
            if (fields.size() != 4 || fields[0].trimmed().isEmpty() || fields[1].trimmed().isEmpty() ||
                fields[2].trimmed().isEmpty() || fields[3].trimmed().isEmpty())
                throw QString("Bad MVAL record.");
            records.append(QJsonObject{{"type", QString::fromLatin1(fields[0])},
                                       {"from", QString::fromLatin1(fields[1])},
                                       {"to", QString::fromLatin1(fields[2])},
                                       {"value", QString::fromLatin1(fields[3])}});
        }
        return records;
    }
};

QJsonObject execute(Port &port, const QStringList &args) {
    const auto op = args.first();
    const auto id = QString::fromLatin1(port.query("IDEN")).trimmed();
    static const QRegularExpression modelPattern(
        R"(^(?:(?:CIRRIS|SIGNATURE)\s+)*(4200|4250)(?:\s+([1-9][0-9]{0,3})(?:\s+(?:TEST )?POINTS)?)?\z)",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = modelPattern.match(id);
    const auto model = match.captured(1);
    if (model.isEmpty() || match.captured(2).toInt() > 1024)
        throw QString("Unrecognized tester identity '%1'. No operation attempted.").arg(id.left(150));
    const auto firmware = QString::fromLatin1(port.query("VERS")).trimmed();
    if (firmware.isEmpty() || !firmware.contains(QRegularExpression("[0-9]")))
        throw QString("Missing firmware version.");
    QJsonObject result{{"identity", id}, {"model", model}, {"firmware", firmware}};
    if (op == "probe" && model == "4250") {
        // GETV is a scanner capability query only. Never use its response to start a test.
        char ack;
        auto data = QString::fromLatin1(port.query("GETV", &ack)).trimmed();
        result["getv"] = data;
        result["getvAck"] = QString(QChar::fromLatin1(ack));
    } else if (op == "adapters") {
        char ack;
        result["adapters"] = QString::fromLatin1(port.query("A_GE", &ack));
        result["adapterAck"] = QString(QChar::fromLatin1(ack));
    } else if (op == "scripts") {
        // The guide's F_LI example shows a direct list. Also handle
        // the usual acknowledgement followed by a STAT query.
        port.send("F_LI(\"*.cmp\")");
        const char reply = port.next();
        if (reply == 'T') {
            port.send("STAT", 15000);
            result["components"] = QString::fromLatin1(port.status(port.next()));
        } else if (reply == '(') {
            result["components"] = QString::fromLatin1(port.status(reply));
        } else
            throw QString("F_LI did not return a component list.");
    } else if (op == "programs") {
        result["memory"] = QString::fromLatin1(port.query("M_LI"));
    } else if (op == "read") {
        result["slot"] = args[2].toInt();
        result["wirelistStatus"] =
            QString::fromLatin1(port.query("M_GE(" + QByteArray::number(args[2].toInt()) + ")"));
    } else if (op == "values") {
        result["previousTestValues"] = port.values();
    } else if (op == "resistance") {
        char ack;
        auto data = port.query("RESI(" + args[2].toLatin1() + " " + args[3].toLatin1() + ")", &ack);
        result["source"] = args[2];
        result["sink"] = args[3];
        result["thresholdAck"] = QString(QChar::fromLatin1(ack));
        result["rawStatus"] = QString::fromLatin1(data);
    }
    return result;
}

void handleInterrupts() {
    struct sigaction action{};
    action.sa_handler = cancel;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
}

QJsonObject report(const QStringList &args) {
    Backend backend;
    if (!backend.load(args[2]))
        throw backend.message();
    CoilCapture capture(backend.current());
    const bool live = args[0] == "capture";
    if (live) {
        Port port;
        port.connect(args[1], Mode::Lua);
        if (args.size() == 5) {
            port.trace.setFileName(args[4]);
            if (!port.trace.open(QIODevice::WriteOnly | QIODevice::NewOnly,
                                 QFileDevice::ReadOwner | QFileDevice::WriteOwner))
                throw QString("Cannot create trace. Choose a new filename in a writable directory.");
        }
        handleInterrupts();
        QTextStream(stderr) << "Listening for WBREAD.LUA on " << args[1] << " (115200 8N1).\n";
        port.deadline = QDeadlineTimer(120000);
        bool started = false;
        while (!capture.complete()) {
            QByteArray line;
            do {
                if (line.size() >= 248)
                    throw QString("Oversized Lua record.");
                if (port.deadline.hasExpired())
                    throw QString("Timed out awaiting Lua report.");
                line.append(port.next(true));
            } while (!line.endsWith('\n'));
            capture.line(line);
            if (!started) {
                started = true;
                port.deadline = QDeadlineTimer(180000);
            }
        }
        if (!port.buffer.isEmpty())
            throw QString("Unexpected trailing Lua data.");
    } else {
        QFile file(args[1]);
        if (!QFileInfo(file).isFile() || !file.open(QIODevice::ReadOnly))
            throw QString("Cannot open Lua report file.");
        while (!file.atEnd())
            capture.line(file.readLine(250));
        if (file.error() != QFile::NoError)
            throw file.errorString();
    }
    auto data = capture.result();
    data["source"] = live ? "serial" : "replay";
    return data;
}

QJsonObject run(QStringList args) {
    if ((args.size() == 3 && (args[0] == "capture" || args[0] == "decode")) ||
        (args.size() == 5 && args[0] == "capture" && args[3] == "--trace"))
        return report(args);
    if (args.size() == 2 && args[0] == "preview") {
        Backend backend;
        if (!backend.load(args[1]))
            throw backend.message();
        return coilPreview(backend.current());
    }
    if (args == QStringList{"ports"}) {
        QJsonArray candidates;
        for (auto folder : {"/dev/serial/by-id", "/dev"}) {
            QDir dir(folder);
            auto names =
                dir.entryList(dir.path() == "/dev" ? QStringList{"ttyACM*", "ttyUSB*"} : QStringList{"*"},
                              QDir::System | QDir::Files, QDir::Name);
            for (const auto &name : names)
                candidates.append(dir.filePath(name));
        }
        return {{"unverifiedPorts", candidates}};
    }
    const auto op = args.value(0);
    const bool rs232 = args.removeOne("--rs232");
    static const QRegularExpression slot(R"(^[1-9][0-9]{0,5}\z)");
    static const QRegularExpression point(R"(^J[1-9][0-9]?-(?!000)[0-9]{3}\z)");
    const bool simple =
        (op == "probe" || op == "adapters" || op == "scripts" || op == "programs" || op == "values") &&
        args.size() == 2;
    const bool fetch = op == "read" && args.size() == 3 && slot.match(args[2]).hasMatch();
    const bool spot = op == "resistance" && args.size() == 5 && args[4] == "--unpowered" &&
                      point.match(args[2]).hasMatch() && point.match(args[3]).hasMatch() && args[2] != args[3];
    if (!simple && !fetch && !spot)
        throw QString("Invalid arguments. See wirebench ctl --help.");
    Port port;
    port.connect(args[1], rs232 ? Mode::Rs232 : Mode::Usb);
    handleInterrupts();
    try {
        port.send("");
        if (port.next() != '*')
            throw QString("Expected a fresh CTL '*' handshake.");
    } catch (const QString &message) {
        throw message + " Check local mode and exclusive access on the tester.";
    }
    QJsonObject result;
    QString error;
    try {
        result = execute(port, args);
        if (!port.buffer.trimmed().isEmpty())
            throw QString("Unexpected extra CTL response data.");
    } catch (const QString &message) {
        error = message;
    }
    // Only return to LOCAL for sessions which we entered. Never retry a measurement.
    try {
        cancelled = 0;
        port.buffer.clear();
        if (port.command("EXIT") != 'T')
            throw QString("EXIT returned F.");
    } catch (const QString &message) {
        throw error + " " + message + " Unable to confirm EXIT. Check local mode on the tester.";
    }
    if (!error.isEmpty())
        throw error + " Check local mode on the tester.";
    return result;
}
} // namespace

int ctl(QStringList args) {
    args.removeOne("--json");
    if (args.isEmpty() || args == QStringList{"--help"}) {
        QTextStream(stdout) << help;
        return 0;
    }
    try {
        const auto data = run(args);
        QTextStream(stdout) << QJsonDocument(data).toJson();
        if (data["status"] == "FAIL")
            return 2;
        if (data["status"] == "ERROR")
            return 3;
        return 0;
    } catch (const QString &message) {
        QTextStream(stderr) << QJsonDocument(QJsonObject{{"error", message}}).toJson(QJsonDocument::Compact)
                            << '\n';
        return 1;
    }
}
