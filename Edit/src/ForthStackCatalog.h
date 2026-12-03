#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// Standard-word stack table for the Stack Picture panel.
// One row per word that has a single data-stack picture.
// Arguments are bottom to top. A double (d, ud) is one argument of two cells.
// The word `x` accepts any one-cell argument.
// An `x` already on the stack does not satisfy a more specific input.
//
// Absent on purpose: control-flow words, return-stack words, ?DUP, PICK, ROLL,
// EXECUTE, CATCH, EVALUATE, the floating-point word set, and defining words.
namespace ForthStackCatalog {

struct Slot {
    QString text;
    QString kind;
    int cells = 1;

    Slot() = default;
    explicit Slot(const QString &text);

    static Slot fromTrace(const QString &text, int cells, bool literal);
    static bool matches(const Slot &have, const Slot &want);
    static bool isCharLiteral(const QString &text);
    static bool isNumber(const QString &text);
    static QString kindOf(const QString &text);
    static int cellsOf(const QString &text);

    bool operator==(const Slot &o) const {
        return text == o.text && kind == o.kind && cells == o.cells;
    }
};

struct Picture {
    QString definition;
    QString word;
    QString partial;
    QString stackText;
    QVector<Slot> items;
    bool offersWords = false;
    QString note;

    bool showsColumns() const { return !definition.isEmpty(); }
    QString headline() const;
};

Picture outsidePicture(const QString &note = QString());

struct Word {
    QString name;
    QString comment;
    QVector<Slot> inputs;
    QVector<Slot> outputs;
    bool parsesAhead = false;

    bool fits(const QVector<Slot> &stack) const;
    // The stack after this word. An output name that repeats an input keeps that argument.
    bool applying(const QVector<Slot> &stack, QVector<Slot> *out) const;
};

const QVector<Word> &words();
const Word *word(const QString &name);
// Words whose inputs match the top of the stack. A word that consumes more sorts first.
QVector<Word> fitting(const QVector<Slot> &stack, const QString &prefix = QString());
QStringList checkFailures();

} // namespace ForthStackCatalog
