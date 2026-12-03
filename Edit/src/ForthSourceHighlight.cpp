#include "ForthSourceHighlight.h"

#include "ForthGlossary.h"

#include <QRegularExpression>
#include <QSet>

namespace ForthSourceHighlight {
namespace {

const QSet<QString> kDefinition = {QStringLiteral(":"), QStringLiteral(";"), QStringLiteral(":NONAME"),
                                   QStringLiteral("EXIT")};
const QSet<QString> kConditional = {
    QStringLiteral("IF"),    QStringLiteral("ELSE"),   QStringLiteral("THEN"),  QStringLiteral("BEGIN"),
    QStringLiteral("WHILE"), QStringLiteral("REPEAT"), QStringLiteral("UNTIL"), QStringLiteral("AGAIN"),
    QStringLiteral("CASE"),  QStringLiteral("OF"),     QStringLiteral("ENDOF"), QStringLiteral("ENDCASE"),
    QStringLiteral("DO"),    QStringLiteral("?DO"),    QStringLiteral("LOOP"),  QStringLiteral("+LOOP"),
    QStringLiteral("LEAVE"), QStringLiteral("UNLOOP"), QStringLiteral("FOR"),   QStringLiteral("NEXT")};
const QSet<QString> kNameFollowers = {
    QStringLiteral(":"),       QStringLiteral("VARIABLE"), QStringLiteral("2VARIABLE"), QStringLiteral("CONSTANT"),
    QStringLiteral("2CONSTANT"), QStringLiteral("VALUE"),  QStringLiteral("2VALUE"),    QStringLiteral("BUFFER:"),
    QStringLiteral("DEFER"),   QStringLiteral("MARKER"),   QStringLiteral("CREATE")};

bool isBreak(QChar ch) {
    return ch == QLatin1Char(' ') || ch == QLatin1Char('\t') || ch == QLatin1Char('\n') || ch == QLatin1Char('\r');
}

int endOfLine(const QString &text, int index) {
    while (index < text.size()) {
        const QChar ch = text.at(index);
        if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r'))
            break;
        ++index;
    }
    return index;
}

int endOfParen(const QString &text, int index, int depth) {
    while (index < text.size() && depth > 0) {
        const QChar ch = text.at(index);
        if (ch == QLatin1Char('('))
            ++depth;
        if (ch == QLatin1Char(')')) {
            --depth;
            ++index;
            if (depth <= 0)
                return index;
            continue;
        }
        ++index;
    }
    return index;
}

int endOfDelimiter(const QString &text, int index, QChar delimiter, bool escaped) {
    while (index < text.size()) {
        const QChar ch = text.at(index);
        if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r'))
            return index;
        if (escaped && ch == QLatin1Char('\\')) {
            ++index;
            if (index < text.size() && text.at(index) != QLatin1Char('\n') && text.at(index) != QLatin1Char('\r'))
                ++index;
            continue;
        }
        ++index;
        if (ch == delimiter)
            return index;
    }
    return index;
}

QString numberTip(const QString &token) {
    static const QRegularExpression integer(QStringLiteral("^[+-]?[0-9]+$"));
    static const QRegularExpression frac(QStringLiteral("^[+-]?[0-9]+\\.[0-9]*([eE][+-]?[0-9]+)?$"));
    static const QRegularExpression lead(QStringLiteral("^[+-]?\\.[0-9]+([eE][+-]?[0-9]+)?$"));
    static const QRegularExpression hex(QStringLiteral("^\\$[0-9A-Fa-f]+$"));
    static const QRegularExpression binary(QStringLiteral("^%[01]+$"));
    static const QRegularExpression decimal(QStringLiteral("^[#&][0-9]+$"));
    if (integer.match(token).hasMatch())
        return QStringLiteral("64-bit integer");
    if (frac.match(token).hasMatch() || lead.match(token).hasMatch())
        return QStringLiteral("floating-point number");
    if (hex.match(token).hasMatch())
        return QStringLiteral("hexadecimal integer");
    if (binary.match(token).hasMatch())
        return QStringLiteral("binary integer");
    if (decimal.match(token).hasMatch())
        return QStringLiteral("decimal integer");
    return QString();
}

void appendRun(QVector<Run> *runs, int start, int end, Kind kind, const QString &tip) {
    if (end <= start)
        return;
    Run run;
    run.location = start;
    run.length = end - start;
    run.kind = kind;
    run.tip = tip;
    runs->append(run);
}

void appendWord(QVector<Run> *runs, int start, int end, const QString &token) {
    const QString upper = token.toUpper();
    const ForthGlossary::Entry *entry = ForthGlossary::entry(token);
    const QString tip = entry == nullptr ? QString() : entry->tip();
    if (kDefinition.contains(upper))
        appendRun(runs, start, end, Kind::Definition, tip);
    else if (kConditional.contains(upper))
        appendRun(runs, start, end, Kind::Conditional, tip);
    else if (entry != nullptr)
        appendRun(runs, start, end, Kind::Documented, tip);
    else
        appendRun(runs, start, end, Kind::Plain, QString());
}

bool classifyWord(QVector<Run> *runs, const QString &token, const QString &upper, int start, int end) {
    const ForthGlossary::Entry *entry = ForthGlossary::entry(token);
    const QString tip = entry == nullptr ? QString() : entry->tip();
    if (kDefinition.contains(upper)) {
        appendRun(runs, start, end, Kind::Definition, tip);
        return true;
    }
    if (kConditional.contains(upper)) {
        appendRun(runs, start, end, Kind::Conditional, tip);
        return true;
    }
    if (entry != nullptr) {
        appendRun(runs, start, end, Kind::Documented, tip);
        return true;
    }
    return false;
}

} // namespace

QVector<Run> paint(const QString &text) {
    QVector<Run> runs;
    QSet<QString> defined;
    bool expectName = false;
    bool expectChar = false;
    int index = 0;
    const int count = text.size();
    while (index < count) {
        if (isBreak(text.at(index))) {
            ++index;
            continue;
        }
        const int start = index;
        while (index < count && !isBreak(text.at(index)))
            ++index;
        const QString token = text.mid(start, index - start);
        const QString upper = token.toUpper();
        if (upper == QLatin1String("\\")) {
            const int lineEnd = endOfLine(text, start);
            appendRun(&runs, start, lineEnd, Kind::Comment, QString());
            index = lineEnd;
            continue;
        }
        if (upper == QLatin1String("(")) {
            const int end = endOfParen(text, index, 1);
            appendRun(&runs, start, end, Kind::Comment, QString());
            index = end;
            continue;
        }
        if (upper == QLatin1String(".(")) {
            const int end = endOfDelimiter(text, index, QLatin1Char(')'), false);
            appendWord(&runs, start, index, token);
            if (end > index)
                appendRun(&runs, index, end, Kind::String, QString());
            index = end;
            continue;
        }
        if (upper == QLatin1String(".\"") || upper == QLatin1String(",\"") || upper == QLatin1String("S\"") ||
            upper == QLatin1String("C\"") || upper == QLatin1String("ABORT\"") || upper == QLatin1String("S\\\"")) {
            const int end = endOfDelimiter(text, index, QLatin1Char('"'), upper == QLatin1String("S\\\""));
            appendWord(&runs, start, index, token);
            if (end > index)
                appendRun(&runs, index, end, Kind::String, QString());
            index = end;
            continue;
        }
        if (expectChar) {
            expectChar = false;
            appendRun(&runs, start, index, Kind::Number, QStringLiteral("character"));
            continue;
        }
        if (expectName) {
            expectName = false;
            defined.insert(upper);
            appendRun(&runs, start, index, Kind::Plain, QStringLiteral("Defined in this file"));
            continue;
        }
        if (classifyWord(&runs, token, upper, start, index)) {
            if (kNameFollowers.contains(upper))
                expectName = true;
            if (upper == QLatin1String("CHAR") || upper == QLatin1String("[CHAR]"))
                expectChar = true;
            continue;
        }
        const QString numeric = numberTip(token);
        if (!numeric.isEmpty()) {
            appendRun(&runs, start, index, Kind::Number, numeric);
            continue;
        }
        appendRun(&runs, start, index, Kind::Plain, defined.contains(upper) ? QStringLiteral("Defined in this file") : QString());
    }
    return runs;
}

QStringList selfCheckFailures() {
    QStringList fails = ForthGlossary::selfCheckFailures();
    const QString sample = QStringLiteral(": cube ( n -- n )\n    dup dup * * ;\n42 cube .\n\\ comment\n.\" hi\"\n");
    const QVector<Run> runs = paint(sample);
    const auto textOf = [&](const Run &run) { return sample.mid(run.location, run.length); };
    const auto fail = [&](const QString &message) { fails << message; };
    if (runs.isEmpty() || textOf(runs.first()) != QLatin1String(":") || runs.first().kind != Kind::Definition) {
        fail(QStringLiteral("colon run missing"));
        return fails;
    }
    const Run *comment = nullptr;
    for (const Run &run : runs) {
        if (textOf(run).startsWith(QLatin1Char('('))) {
            comment = &run;
            break;
        }
    }
    if (comment == nullptr) {
        fail(QStringLiteral("stack comment missing"));
        return fails;
    }
    if (comment->kind != Kind::Comment || textOf(*comment) != QLatin1String("( n -- n )"))
        fail(QStringLiteral("stack comment [%1]").arg(textOf(*comment)));
    int dups = 0;
    for (const Run &run : runs) {
        if (textOf(run).compare(QStringLiteral("dup"), Qt::CaseInsensitive) != 0)
            continue;
        ++dups;
        if (run.kind != Kind::Documented || !run.tip.contains(QStringLiteral("x -- x x")))
            fail(QStringLiteral("dup run"));
    }
    if (dups != 2)
        fail(QStringLiteral("dup count %1").arg(dups));
    bool semi = false;
    bool exitOk = false;
    bool integer = false;
    bool dot = false;
    bool lineComment = false;
    bool string = false;
    int cubes = 0;
    for (const Run &run : runs) {
        const QString word = textOf(run);
        if (word == QLatin1String(";") && run.kind == Kind::Definition)
            semi = true;
        if (word == QLatin1String("42") && run.tip == QLatin1String("64-bit integer"))
            integer = true;
        if (word.compare(QStringLiteral("cube"), Qt::CaseInsensitive) == 0) {
            ++cubes;
            if (run.kind != Kind::Plain || run.tip != QLatin1String("Defined in this file"))
                fail(QStringLiteral("cube"));
        }
        if (word == QLatin1String(".") && run.kind == Kind::Documented)
            dot = true;
        if (word.startsWith(QLatin1Char('\\')) && run.kind == Kind::Comment)
            lineComment = true;
        if (word.contains(QStringLiteral("hi")) && run.kind == Kind::String)
            string = true;
    }
    if (!semi)
        fail(QStringLiteral("semicolon"));
    const QVector<Run> exitRun = paint(QStringLiteral("EXIT"));
    if (!exitRun.isEmpty() && exitRun.first().kind == Kind::Definition)
        exitOk = true;
    if (!exitOk)
        fail(QStringLiteral("EXIT should match ;"));
    const QString comma = QStringLiteral(",\" hi\"");
    bool commaString = false;
    for (const Run &run : paint(comma)) {
        if (comma.mid(run.location, run.length).contains(QStringLiteral("hi")) && run.kind == Kind::String)
            commaString = true;
    }
    if (!commaString)
        fail(QStringLiteral(",\" string"));
    const QString forNext = QStringLiteral("FOR NEXT");
    for (const Run &run : paint(forNext)) {
        if (run.kind != Kind::Conditional)
            fail(QStringLiteral("%1 should be conditional").arg(forNext.mid(run.location, run.length)));
    }
    if (!integer)
        fail(QStringLiteral("integer"));
    if (cubes != 2)
        fail(QStringLiteral("cube count"));
    if (!dot)
        fail(QStringLiteral("dot"));
    if (!lineComment)
        fail(QStringLiteral("line comment"));
    if (!string)
        fail(QStringLiteral("string"));
    const QString cond = QStringLiteral("IF ELSE THEN BEGIN WHILE REPEAT DUP");
    for (const Run &run : paint(cond)) {
        const QString word = cond.mid(run.location, run.length);
        if (word == QLatin1String("DUP")) {
            if (run.kind != Kind::Documented)
                fail(QStringLiteral("DUP should stay a normal word"));
        } else if (run.kind != Kind::Conditional) {
            fail(QStringLiteral("%1 should be conditional").arg(word));
        }
    }
    return fails;
}

} // namespace ForthSourceHighlight
