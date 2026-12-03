#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// Host-owned Ask Forth session file. The model never rewrites the header.
// Earlier drafts are line comments, so INCLUDE loads only the newest section.
// An F-PC \\ block comment ends at the next {, so old drafts are not wrapped that way.
namespace AskForthSession {

struct Entry {
    bool note = false;
    QString text;
    QString reference;
};

struct Document {
    QVector<Entry> entries;
    QString archive;
    QString live;
};

Document parse(const QString &text);
QString renderHeader(const QString &model, const QString &temperature, const QStringList &settingLines,
                     const QString &sessionReference, const QVector<Entry> &entries);
QString renderPrefix(const QString &header, const QString &archive);
QString archiveLive(const QString &live);
QString combineArchive(const QString &existing, const QString &added);
QString sanitizeLive(const QString &text, bool closeParens);
QString agentEnhanceNote(const QString &transcript);

struct Preface {
    QString text;
    bool clipped = false;
};

struct Excerpt {
    QString text;
    bool clipped = false;
};

struct TextWindow {
    QString text;
    int startLine = 0;
    int endLine = 0;
    int lineCount = 0;
};

struct SkillSplit {
    QString skill;
    QString rest;
};

// Newest three prompts stay in full. Older prompts are one line.
// A long prompt or live section keeps its end.
Preface modelPreface(const QVector<Entry> &entries, const QString &previousLive);
Excerpt referenceExcerpt(const QString &path, const QString &contents, bool readable, const QString &window,
                         int startLine, int endLine, int lineCount);
Excerpt cappedInstructions(const QString &text);
TextWindow excerptAroundCaret(const QString &text, int caret, int selectionEnd = -1, int radiusLines = 40);
bool hasEarlierDraft(const QString &text);
bool promotePreviousDraft(const QString &archive, const QString &live, QString *archiveOut, QString *liveOut);
QString replacingBody(const QString &text, const QString &archive, const QString &live);
QString searchReference(const QString &query, const QString &path, const QString &contents, int maxHits = 8,
                        int contextLines = 2);
QString sessionMenuLabel(const QString &text, const QString &filename);
QString oneLine(const QString &text, int limit);
SkillSplit splitPrompt(const QString &prompt);
QString skillTitle(const QString &id);
QString skillBuiltin(const QString &id);
QString defaultInstructions();
QString referenceContextBlock(const QString &path, const QString &contents, bool readable);
QString lastReference(const QVector<Entry> &entries);

} // namespace AskForthSession
