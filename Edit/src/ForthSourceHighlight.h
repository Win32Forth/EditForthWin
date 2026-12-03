#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// Classify a Forth buffer: comments, numbers, defining words, and standard words.
// Ranges are UTF-16 indexes, the same indexes QString and QTextCursor use.
namespace ForthSourceHighlight {

enum class Kind { Comment, String, Number, Definition, Conditional, Documented, Plain };

struct Run {
    int location = 0;
    int length = 0;
    Kind kind = Kind::Plain;
    QString tip;
};

QVector<Run> paint(const QString &text);
QStringList selfCheckFailures();

} // namespace ForthSourceHighlight
