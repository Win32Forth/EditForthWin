#include "ForthStackCatalog.h"

#include "ForthStackEffect.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace ForthStackCatalog {
namespace {

bool allDigits(const QString &text) {
    if (text.isEmpty())
        return false;
    for (const QChar ch : text) {
        if (!ch.isDigit())
            return false;
    }
    return true;
}

// An empty tail is all digits. `d` and `ud` are two cells; `dup` is not.
bool digitsOrEmpty(const QString &text) {
    for (const QChar ch : text) {
        if (!ch.isDigit())
            return false;
    }
    return true;
}

QVector<Slot> slotsIn(const QString &text) {
    QVector<Slot> out;
    const QStringList parts = text.split(QRegularExpression(QStringLiteral("[ \\t\\n\\r]+")), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        if (part == QLatin1String("|") || part == QLatin1String("\\"))
            continue;
        out.append(Slot(part));
    }
    return out;
}

bool parseComment(const QString &comment, QString *shown, QVector<Slot> *inputs, QVector<Slot> *outputs) {
    QString body = comment.trimmed();
    const bool wrapped = body.startsWith(QLatin1Char('(')) && body.endsWith(QLatin1Char(')'));
    if (body.startsWith(QLatin1Char('(')))
        body.remove(0, 1);
    if (body.endsWith(QLatin1Char(')')))
        body.chop(1);
    const QStringList parts = body.split(QStringLiteral("--"));
    if (parts.size() < 2)
        return false;
    QString after;
    for (int i = 1; i < parts.size(); ++i) {
        if (i > 1)
            after += QStringLiteral("--");
        after += parts.at(i);
    }
    *shown = wrapped ? comment.trimmed()
                     : QStringLiteral("( %1 )").arg(body.trimmed());
    *inputs = slotsIn(parts.at(0));
    *outputs = slotsIn(after);
    return true;
}

struct Table {
    QVector<Word> words;
    QHash<QString, int> byName;
    QStringList problems;
};

const Table &table() {
    static const Table built = [] {
        Table out;
        QSet<QString> seen;
        const auto add = [&](const QString &name, const QString &comment, bool parsesAhead) {
            const QString key = name.toUpper();
            if (seen.contains(key)) {
                out.problems << QStringLiteral("duplicate %1").arg(key);
                return;
            }
            QString shown;
            QVector<Slot> inputs;
            QVector<Slot> outputs;
            if (!parseComment(comment, &shown, &inputs, &outputs)) {
                out.problems << QStringLiteral("unparsed %1 %2").arg(key, comment);
                return;
            }
            seen.insert(key);
            Word word;
            word.name = key;
            word.comment = shown;
            word.inputs = inputs;
            word.outputs = outputs;
            word.parsesAhead = parsesAhead;
            out.words.append(word);
        };
        const QStringList lines = ForthStackEffect::patternLineText().split(QLatin1Char('\n'));
        for (QString line : lines) {
            line = line.trimmed();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                continue;
            const int space = line.indexOf(QLatin1Char(' '));
            if (space < 0) {
                out.problems << QStringLiteral("no comment on %1").arg(line);
                continue;
            }
            add(line.left(space), line.mid(space).trimmed(), false);
        }
        const QList<QPair<QString, QString>> parsing = {
            {QStringLiteral("S\""), QStringLiteral("( -- c-addr u )")},
            {QStringLiteral("S\\\""), QStringLiteral("( -- c-addr u )")},
            {QStringLiteral("C\""), QStringLiteral("( -- c-addr )")},
            {QStringLiteral(".\""), QStringLiteral("( -- )")},
            {QStringLiteral(".("), QStringLiteral("( -- )")},
            {QStringLiteral("ABORT\""), QStringLiteral("( flag -- )")},
            {QStringLiteral("[']"), QStringLiteral("( -- xt )")},
            {QStringLiteral("'"), QStringLiteral("( -- xt )")},
            {QStringLiteral("CHAR"), QStringLiteral("( -- char )")},
            {QStringLiteral("[CHAR]"), QStringLiteral("( -- char )")},
        };
        for (const auto &extra : parsing)
            add(extra.first, extra.second, true);
        std::sort(out.words.begin(), out.words.end(), [](const Word &a, const Word &b) { return a.name < b.name; });
        for (int i = 0; i < out.words.size(); ++i)
            out.byName.insert(out.words.at(i).name, i);
        return out;
    }();
    return built;
}

} // namespace

QString Slot::kindOf(const QString &text) {
    QString stem = text.toLower();
    if (stem.startsWith(QLatin1Char('+')))
        stem.remove(0, 1);
    while (!stem.isEmpty() && stem.back().isDigit())
        stem.chop(1);
    return stem;
}

int Slot::cellsOf(const QString &text) {
    QString stem = text.toLower();
    if (stem.startsWith(QLatin1Char('+')))
        stem.remove(0, 1);
    if (stem.startsWith(QLatin1String("ud")) && digitsOrEmpty(stem.mid(2)))
        return 2;
    if (stem.startsWith(QLatin1Char('d')) && digitsOrEmpty(stem.mid(1)))
        return 2;
    return 1;
}

bool Slot::isCharLiteral(const QString &text) {
    return text.size() == 3 && text.front() == QLatin1Char('\'') && text.back() == QLatin1Char('\'');
}

bool Slot::isNumber(const QString &text) {
    QString stem = text;
    if (stem.startsWith(QLatin1Char('-')))
        stem.remove(0, 1);
    if (stem.endsWith(QLatin1Char('.')))
        stem.chop(1);
    return allDigits(stem);
}

Slot::Slot(const QString &text) : text(text), kind(kindOf(text)), cells(cellsOf(text)) {}

Slot Slot::fromTrace(const QString &text, int cells, bool literal) {
    Slot slot;
    slot.text = text;
    slot.cells = cells;
    if (isCharLiteral(text))
        slot.kind = QStringLiteral("char");
    else if (literal || isNumber(text))
        slot.kind = cells == 2 ? QStringLiteral("d") : QStringLiteral("n");
    else
        slot.kind = kindOf(text);
    return slot;
}

bool Slot::matches(const Slot &have, const Slot &want) {
    if (have.cells != want.cells)
        return false;
    if (want.kind == QLatin1String("x"))
        return true;
    return have.kind == want.kind;
}

Picture outsidePicture(const QString &note) {
    Picture picture;
    picture.note = note.isEmpty() ? QStringLiteral("Outside a colon definition.") : note;
    return picture;
}

QString Picture::headline() const {
    if (definition.isEmpty())
        return note.isEmpty() ? outsidePicture().note : note;
    if (!partial.isEmpty())
        return QStringLiteral("In : %1, typing %2").arg(definition, partial);
    if (word.isEmpty())
        return QStringLiteral("In : %1, at the start").arg(definition);
    return QStringLiteral("In : %1, after %2").arg(definition, word);
}

bool Word::fits(const QVector<Slot> &stack) const {
    if (stack.size() < inputs.size())
        return false;
    const int base = stack.size() - inputs.size();
    for (int i = 0; i < inputs.size(); ++i) {
        if (!Slot::matches(stack.at(base + i), inputs.at(i)))
            return false;
    }
    return true;
}

bool Word::applying(const QVector<Slot> &stack, QVector<Slot> *out) const {
    if (!fits(stack))
        return false;
    QVector<Slot> work = stack;
    QHash<QString, Slot> bound;
    for (int i = inputs.size() - 1; i >= 0; --i) {
        const Slot slot = work.takeLast();
        if (!bound.contains(inputs.at(i).text))
            bound.insert(inputs.at(i).text, slot);
    }
    for (const Slot &output : outputs) {
        if (bound.contains(output.text))
            work.append(bound.value(output.text));
        else
            work.append(output);
    }
    *out = work;
    return true;
}

const QVector<Word> &words() { return table().words; }

const Word *word(const QString &name) {
    const int index = table().byName.value(name.toUpper(), -1);
    if (index < 0)
        return nullptr;
    return &table().words.at(index);
}

QVector<Word> fitting(const QVector<Slot> &stack, const QString &prefix) {
    const QString stem = prefix.toUpper();
    QVector<Word> menu;
    for (const Word &entry : table().words) {
        if (!entry.fits(stack))
            continue;
        if (!stem.isEmpty() && !entry.name.startsWith(stem))
            continue;
        menu.append(entry);
    }
    std::sort(menu.begin(), menu.end(), [](const Word &a, const Word &b) {
        if (a.inputs.size() != b.inputs.size())
            return a.inputs.size() > b.inputs.size();
        return a.name < b.name;
    });
    return menu;
}

QStringList checkFailures() {
    QStringList fails = table().problems;
    const auto fail = [&](const QString &message) { fails << message; };
    QStringList lines;
    for (QString line : ForthStackEffect::patternLineText().split(QLatin1Char('\n'))) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        lines << line;
    }
    int plain = 0;
    for (const Word &entry : words()) {
        if (!entry.parsesAhead)
            ++plain;
    }
    if (plain != lines.size())
        fail(QStringLiteral("pattern rows %1 != lines %2").arg(plain).arg(lines.size()));
    for (const QString &line : lines) {
        const int space = line.indexOf(QLatin1Char(' '));
        if (space < 0) {
            fail(QStringLiteral("no name %1").arg(line));
            continue;
        }
        const QString name = line.left(space).toUpper();
        const Word *found = word(name);
        if (found == nullptr) {
            fail(QStringLiteral("missing %1").arg(name));
            continue;
        }
        if (found->parsesAhead)
            fail(QStringLiteral("%1 marked parsing").arg(name));
        if (found->comment != line.mid(space).trimmed())
            fail(QStringLiteral("%1 comment drifted").arg(name));
    }
    const Word *type = word(QStringLiteral("TYPE"));
    const Word *dup = word(QStringLiteral("DUP"));
    const Word *plus = word(QStringLiteral("+"));
    const Word *equal = word(QStringLiteral("="));
    const Word *cr = word(QStringLiteral("CR"));
    const Word *compare = word(QStringLiteral("COMPARE"));
    const Word *stoD = word(QStringLiteral("S>D"));
    const Word *dplus = word(QStringLiteral("D+"));
    const Word *at = word(QStringLiteral("@"));
    const Word *quote = word(QStringLiteral("S\""));
    if (type == nullptr || dup == nullptr || plus == nullptr || equal == nullptr || cr == nullptr ||
        compare == nullptr || stoD == nullptr || dplus == nullptr || at == nullptr || quote == nullptr) {
        fail(QStringLiteral("missing a checked word"));
        return fails;
    }
    if (type->inputs.size() != 2 || type->inputs.at(0).kind != QLatin1String("c-addr") ||
        type->inputs.at(1).kind != QLatin1String("u") || !type->outputs.isEmpty())
        fail(QStringLiteral("TYPE picture %1").arg(type->comment));
    if (!quote->parsesAhead || quote->outputs.size() != 2 || quote->outputs.at(0).kind != QLatin1String("c-addr"))
        fail(QStringLiteral("S\" picture"));
    if (word(QStringLiteral("type")) == nullptr || word(QStringLiteral("type"))->name != QLatin1String("TYPE"))
        fail(QStringLiteral("lookup is case-sensitive"));
    if (word(QStringLiteral("ZORCH")) != nullptr)
        fail(QStringLiteral("ZORCH is in the table"));
    const Slot addr(QStringLiteral("c-addr"));
    const Slot count(QStringLiteral("u"));
    const QVector<Slot> pair{addr, count};
    QVector<Slot> after;
    if (!type->fits(pair) || !type->applying(pair, &after) || !after.isEmpty())
        fail(QStringLiteral("TYPE did not consume c-addr u"));
    if (equal->fits(pair))
        fail(QStringLiteral("= accepted c-addr u"));
    if (!dup->fits(QVector<Slot>{addr}) || !dup->applying(QVector<Slot>{addr}, &after) || after != QVector<Slot>{addr, addr})
        fail(QStringLiteral("DUP did not keep c-addr"));
    if (dup->fits({}))
        fail(QStringLiteral("DUP fit an empty stack"));
    if (!plus->applying({Slot(QStringLiteral("n1")), Slot(QStringLiteral("n2"))}, &after) || after.size() != 1 ||
        after.at(0).text != QLatin1String("n3"))
        fail(QStringLiteral("+ picture"));
    if (!stoD->applying({Slot(QStringLiteral("n"))}, &after) || after.size() != 1 || after.at(0).kind != QLatin1String("d") ||
        after.at(0).cells != 2)
        fail(QStringLiteral("S>D"));
    const QVector<Slot> fours{Slot(QStringLiteral("n1")), Slot(QStringLiteral("n2")), Slot(QStringLiteral("n3")),
                              Slot(QStringLiteral("n4"))};
    if (dplus->fits(fours))
        fail(QStringLiteral("D+ accepted four singles"));
    if (!dplus->fits({Slot(QStringLiteral("d1")), Slot(QStringLiteral("d2"))}))
        fail(QStringLiteral("D+ rejected two doubles"));
    if (!at->applying({Slot(QStringLiteral("a-addr"))}, &after) || after != QVector<Slot>{Slot(QStringLiteral("x"))})
        fail(QStringLiteral("@"));
    QVector<Slot> fetched = after;
    fetched.append(count);
    if (type->fits(fetched))
        fail(QStringLiteral("TYPE accepted x u"));
    const QVector<Word> menu = fitting(pair);
    int typeAt = -1;
    int dupAt = -1;
    int crAt = -1;
    for (int i = 0; i < menu.size(); ++i) {
        if (menu.at(i).name == QLatin1String("TYPE"))
            typeAt = i;
        if (menu.at(i).name == QLatin1String("DUP"))
            dupAt = i;
        if (menu.at(i).name == QLatin1String("CR"))
            crAt = i;
        if (menu.at(i).name == QLatin1String("=") || menu.at(i).name == QLatin1String("COMPARE"))
            fail(QStringLiteral("menu offered = or COMPARE for c-addr u"));
    }
    if (typeAt < 0 || dupAt < 0 || crAt < 0)
        fail(QStringLiteral("menu missed TYPE, DUP, or CR"));
    else if (!(typeAt < dupAt && dupAt < crAt))
        fail(QStringLiteral("menu order TYPE DUP CR"));
    if (!compare->fits({addr, count, Slot(QStringLiteral("c-addr2")), Slot(QStringLiteral("u2"))}))
        fail(QStringLiteral("COMPARE rejected two strings"));
    const QVector<Word> bare = fitting({});
    for (const Word &entry : bare) {
        if (entry.name == QLatin1String("DUP") || entry.name == QLatin1String("TYPE"))
            fail(QStringLiteral("empty stack offered DUP or TYPE"));
    }
    bool sawQuote = false;
    for (const Word &entry : bare) {
        if (entry.name == QLatin1String("S\""))
            sawQuote = true;
    }
    if (!sawQuote)
        fail(QStringLiteral("empty stack missed S\""));
    if (!cr->fits(pair) || !cr->applying(pair, &after) || after != pair)
        fail(QStringLiteral("CR changed the stack"));
    return fails;
}

} // namespace ForthStackCatalog
