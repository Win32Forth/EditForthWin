#pragma once

#include <QString>
#include <QStringList>

// Forth 2012 word entries from System/Reference, for editor highlighting.
namespace ForthGlossary {

struct Entry {
    QString word;
    QString wordset;
    QString stack;
    QString summary;
    QString tip() const;
};

// Case-insensitive. Null when the reference files have no such word.
const Entry *entry(const QString &word);
QStringList selfCheckFailures();

} // namespace ForthGlossary
