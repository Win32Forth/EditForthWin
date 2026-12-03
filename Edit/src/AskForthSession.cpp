#include "AskForthSession.h"

#include <QRegularExpression>
#include <QSet>

namespace AskForthSession {
namespace {

const QString kLive = QStringLiteral("\\ --- live ---");
const QString kDraft = QStringLiteral("\\ --- earlier draft ---");
constexpr int kContextCap = 16000;
constexpr int kRecentPrompts = 3;
constexpr int kPromptLineLimit = 160;
constexpr int kPromptBodyCap = 4000;
constexpr int kReferenceWindowCap = 8000;
constexpr int kInstructionCap = 4000;

struct Clip {
    QString text;
    bool clipped = false;
};

Clip clipTail(const QString &text, int cap, const QString &note) {
    if (text.size() <= cap)
        return Clip{text, false};
    return Clip{note + text.right(cap), true};
}

Clip clipHead(const QString &text, int cap, const QString &note) {
    if (text.size() <= cap)
        return Clip{text, false};
    return Clip{text.left(cap) + note, true};
}

QString normalize(const QString &text) {
    QString out = text;
    out.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    out.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return out;
}

QStringList splitLines(const QString &text) {
    return text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
}

QString trimNewlines(QString text) {
    while (text.startsWith(QLatin1Char('\n')))
        text.remove(0, 1);
    while (text.endsWith(QLatin1Char('\n')))
        text.chop(1);
    return text;
}

QString sanitizeHeader(const QString &text) {
    return normalize(text).replace(QLatin1Char('{'), QStringLiteral("(brace)"));
}

bool isExact(const QString &line, const QString &marker) {
    return line.trimmed() == marker;
}

QStringList splitDrafts(const QString &archive) {
    const QStringList lines = splitLines(normalize(trimNewlines(archive)));
    QVector<QStringList> blocks;
    QStringList current;
    bool saw = false;
    for (const QString &line : lines) {
        if (isExact(line, kDraft)) {
            if (saw && !current.isEmpty())
                blocks.append(current);
            current = QStringList{line};
            saw = true;
        } else if (saw) {
            current << line;
        }
    }
    if (saw && !current.isEmpty())
        blocks.append(current);
    QStringList out;
    for (const QStringList &block : blocks)
        out << block.join(QLatin1Char('\n'));
    return out;
}

QString uncommentDraft(const QString &block) {
    QStringList lines = splitLines(normalize(block));
    if (!lines.isEmpty() && isExact(lines.first(), kDraft))
        lines.removeFirst();
    QStringList body;
    for (const QString &line : lines) {
        if (line == QLatin1String("\\"))
            body << QString();
        else if (line.startsWith(QStringLiteral("\\ ")))
            body << line.mid(2);
        else
            body << line;
    }
    return trimNewlines(body.join(QLatin1Char('\n')));
}

bool isAgentNote(const QString &line) {
    return line.trimmed().startsWith(QStringLiteral("\\ Agent enhance:"));
}

bool isPromptStart(const QString &line) {
    const QString trimmed = line.trimmed();
    const QString prefix = QStringLiteral("\\ Prompt");
    if (!trimmed.startsWith(prefix))
        return false;
    const QString rest = trimmed.mid(prefix.size());
    if (rest == QLatin1String(":"))
        return true;
    if (!rest.startsWith(QLatin1Char(' ')))
        return false;
    const QString after = rest.mid(1);
    if (!after.endsWith(QLatin1Char(':')))
        return false;
    const QString number = after.left(after.size() - 1);
    if (number.isEmpty())
        return false;
    for (const QChar ch : number) {
        if (!ch.isDigit())
            return false;
    }
    return true;
}

QString referenceLabel(const QString &path) {
    const QString trimmed = path.trimmed();
    return trimmed.isEmpty() ? QStringLiteral("(none)") : trimmed;
}

QString parseReferenceLine(const QString &line) {
    const QString prefix = QStringLiteral("\\ Reference:");
    if (!line.startsWith(prefix))
        return QString();
    const QString value = line.mid(prefix.size()).trimmed();
    if (value.isEmpty() || value == QLatin1String("(none)"))
        return QString();
    return value;
}

QString promptBodyLine(const QString &line) {
    if (line == QLatin1String("\\"))
        return QString();
    if (line.startsWith(QStringLiteral("\\ ")))
        return line.mid(2);
    return QString();
}

bool hasPromptBody(const QString &line) {
    return line == QLatin1String("\\") || line.startsWith(QStringLiteral("\\ "));
}

QString storedPromptLine(const QString &rawLine) {
    const QString safe = sanitizeHeader(rawLine).replace(QLatin1Char('\n'), QLatin1Char(' '));
    if (safe.isEmpty())
        return QStringLiteral("\\");
    const QString line = QStringLiteral("\\ ") + safe;
    if (isPromptStart(line) || isAgentNote(line))
        return QStringLiteral("\\  ") + safe;
    return line;
}

QString storedNoteLine(const QString &note) {
    QString line = note.trimmed();
    if (line.isEmpty())
        return QStringLiteral("\\ Agent enhance: status=unknown");
    if (!line.startsWith(QLatin1Char('\\')))
        line = QStringLiteral("\\ ") + line;
    return sanitizeHeader(line);
}

QVector<Entry> parseEntries(const QStringList &header) {
    QVector<Entry> entries;
    int i = 0;
    while (i < header.size()) {
        const QString line = header.at(i);
        if (isPromptStart(line)) {
            ++i;
            QString reference;
            if (i < header.size() && header.at(i).startsWith(QStringLiteral("\\ Reference:"))) {
                reference = parseReferenceLine(header.at(i));
                ++i;
            }
            QStringList textLines;
            while (i < header.size()) {
                const QString current = header.at(i);
                if (isPromptStart(current) || isAgentNote(current))
                    break;
                if (hasPromptBody(current))
                    textLines << promptBodyLine(current);
                ++i;
            }
            Entry entry;
            entry.text = textLines.join(QLatin1Char('\n'));
            entry.reference = reference;
            entries.append(entry);
        } else if (isAgentNote(line)) {
            Entry entry;
            entry.note = true;
            entry.text = storedNoteLine(line);
            entries.append(entry);
            ++i;
        } else {
            ++i;
        }
    }
    return entries;
}

QString neutralizeMarker(const QString &line) {
    if (isExact(line, kLive) || isExact(line, kDraft))
        return QStringLiteral("\\ ") + line;
    return line;
}

bool firstTokenForbidden(const QString &line) {
    int i = 0;
    while (i < line.size() && (line.at(i) == QLatin1Char(' ') || line.at(i) == QLatin1Char('\t')))
        ++i;
    if (i >= line.size())
        return false;
    int end = i;
    while (end < line.size() && !line.at(end).isSpace())
        ++end;
    const QString token = line.mid(i, end - i);
    return token == QLatin1String("\\\\") || token == QLatin1String("\\\\S") || token == QLatin1String("\\S");
}

QString neutralizeCodeLine(const QString &line) {
    if (line.isEmpty())
        return line;
    if (isExact(line, kLive) || isExact(line, kDraft) || firstTokenForbidden(line))
        return QStringLiteral("\\ ") + line;
    return line;
}

QString commentProse(const QString &prose) {
    QString text = prose;
    if (text.startsWith(QLatin1Char('\n')))
        text.remove(0, 1);
    if (text.endsWith(QLatin1Char('\n')))
        text.chop(1);
    if (text.isEmpty())
        return QString();
    QStringList out;
    const QStringList lines = splitLines(text);
    for (const QString &line : lines) {
        if (line.isEmpty())
            out << QStringLiteral("\\");
        else if (line == QLatin1String("\\") || line.startsWith(QStringLiteral("\\ ")))
            out << neutralizeMarker(line);
        else
            out << neutralizeMarker(QStringLiteral("\\ ") + line);
    }
    return out.join(QLatin1Char('\n'));
}

QString sanitizeCode(const QString &code) {
    if (code.isEmpty())
        return QString();
    QStringList out;
    const QStringList lines = splitLines(code);
    for (const QString &line : lines)
        out << neutralizeCodeLine(line);
    return out.join(QLatin1Char('\n'));
}

struct Piece {
    bool code = false;
    QString text;
};

QVector<Piece> fencedPieces(const QString &text) {
    const QString fence = QStringLiteral("```");
    QVector<Piece> pieces;
    if (!text.contains(fence)) {
        Piece one;
        one.code = true;
        one.text = text;
        pieces.append(one);
        return pieces;
    }
    const QStringList parts = text.split(fence, Qt::KeepEmptyParts);
    for (int i = 0; i < parts.size(); ++i) {
        Piece piece;
        piece.code = (i % 2) == 1;
        piece.text = parts.at(i);
        if (piece.code) {
            const int newline = piece.text.indexOf(QLatin1Char('\n'));
            piece.text = newline < 0 ? QString() : piece.text.mid(newline + 1);
        }
        pieces.append(piece);
    }
    return pieces;
}

bool parenCommentIsOpen(const QString &text) {
    int state = 0;
    int index = 0;
    while (index < text.size()) {
        const QChar ch = text.at(index);
        if (state == 1) {
            if (ch == QLatin1Char('\n'))
                state = 0;
            ++index;
            continue;
        }
        if (state == 2) {
            if (ch == QLatin1Char(')'))
                state = 0;
            ++index;
            continue;
        }
        if (state == 3) {
            if (ch == QLatin1Char('"'))
                state = 0;
            else if (ch == QLatin1Char('\\') && index + 1 < text.size()) {
                index += 2;
                continue;
            }
            ++index;
            continue;
        }
        if (ch == QLatin1Char(' ') || ch == QLatin1Char('\t') || ch == QLatin1Char('\n') ||
            ch == QLatin1Char('\r')) {
            ++index;
            continue;
        }
        const int start = index;
        while (index < text.size()) {
            const QChar c = text.at(index);
            if (c == QLatin1Char(' ') || c == QLatin1Char('\t') || c == QLatin1Char('\n') ||
                c == QLatin1Char('\r'))
                break;
            ++index;
        }
        const QString token = text.mid(start, index - start);
        if (token == QLatin1String("\\"))
            state = 1;
        else if (token == QLatin1String("(") || token == QLatin1String(".("))
            state = 2;
        else if (token == QLatin1String(".\"") || token == QLatin1String("S\"") ||
                 token == QLatin1String("C\"") || token == QLatin1String("ABORT\"") ||
                 token == QLatin1String("S\\\""))
            state = 3;
    }
    return state == 2;
}

QString closeUnclosedParenComments(const QString &text) {
    if (!parenCommentIsOpen(text))
        return text;
    if (text.isEmpty())
        return QStringLiteral(")");
    if (text.back().isSpace())
        return text + QLatin1Char(')');
    return text + QStringLiteral(" )");
}

} // namespace

Document parse(const QString &text) {
    const QStringList lines = splitLines(normalize(text));
    QStringList header;
    QStringList body;
    bool sawCloser = false;
    for (const QString &line : lines) {
        if (!sawCloser && line.trimmed() == QLatin1String("{")) {
            sawCloser = true;
            continue;
        }
        if (sawCloser)
            body << line;
        else
            header << line;
    }
    Document doc;
    if (!sawCloser) {
        doc.live = trimNewlines(normalize(text));
        return doc;
    }
    doc.entries = parseEntries(header);
    int liveAt = -1;
    for (int i = body.size() - 1; i >= 0; --i) {
        if (isExact(body.at(i), kLive)) {
            liveAt = i;
            break;
        }
    }
    if (liveAt >= 0) {
        doc.archive = trimNewlines(body.mid(0, liveAt).join(QLatin1Char('\n')));
        doc.live = trimNewlines(body.mid(liveAt + 1).join(QLatin1Char('\n')));
    } else {
        doc.live = trimNewlines(body.join(QLatin1Char('\n')));
    }
    return doc;
}

QString renderHeader(const QString &model, const QString &temperature, const QStringList &settingLines,
                     const QString &sessionReference, const QVector<Entry> &entries) {
    const QString modelText = model.trimmed().isEmpty() ? QStringLiteral("(none)") : model.trimmed();
    QStringList lines;
    lines << QStringLiteral("\\\\ Ask Forth");
    lines << QStringLiteral("\\ Model: %1").arg(sanitizeHeader(modelText));
    lines << QStringLiteral("\\ Temperature: %1").arg(sanitizeHeader(temperature));
    for (const QString &raw : settingLines) {
        const QString safe = sanitizeHeader(raw).replace(QLatin1Char('\n'), QLatin1Char(' '));
        if (!safe.isEmpty())
            lines << QStringLiteral("\\ ") + safe;
    }
    lines << QStringLiteral("\\ Reference: %1").arg(sanitizeHeader(referenceLabel(sessionReference)));
    lines << QStringLiteral("\\ Earlier drafts are line comments. INCLUDE loads only the newest section.");
    lines << QStringLiteral("\\");
    int promptIndex = 0;
    for (const Entry &entry : entries) {
        if (!entry.note) {
            ++promptIndex;
            lines << QStringLiteral("\\ Prompt %1:").arg(promptIndex);
            lines << QStringLiteral("\\ Reference: %1").arg(sanitizeHeader(referenceLabel(entry.reference)));
            const QStringList parts = splitLines(normalize(entry.text));
            if (parts.isEmpty())
                lines << QStringLiteral("\\");
            else {
                for (const QString &part : parts)
                    lines << storedPromptLine(part);
            }
        } else {
            lines << storedNoteLine(entry.text);
        }
    }
    lines << QStringLiteral("{");
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QString renderPrefix(const QString &header, const QString &archive) {
    QString out = header;
    if (!out.endsWith(QLatin1Char('\n')))
        out += QLatin1Char('\n');
    const QString arch = trimNewlines(archive);
    if (!arch.isEmpty()) {
        out += QLatin1Char('\n');
        out += arch;
        out += QLatin1Char('\n');
    }
    out += QLatin1Char('\n');
    out += kLive;
    out += QLatin1Char('\n');
    return out;
}

QString archiveLive(const QString &live) {
    const QString core = trimNewlines(live);
    if (core.trimmed().isEmpty())
        return QString();
    QStringList out;
    out << kDraft;
    const QStringList lines = splitLines(core);
    for (const QString &line : lines)
        out << (line.isEmpty() ? QStringLiteral("\\") : QStringLiteral("\\ ") + line);
    return out.join(QLatin1Char('\n'));
}

QString combineArchive(const QString &existing, const QString &added) {
    const QString a = trimNewlines(existing);
    const QString b = trimNewlines(added);
    if (a.isEmpty())
        return b;
    if (b.isEmpty())
        return a;
    return a + QStringLiteral("\n\n") + b;
}

QString sanitizeLive(const QString &text, bool closeParens) {
    const QString normalized = normalize(text);
    QString out;
    const QVector<Piece> pieces = fencedPieces(normalized);
    for (const Piece &piece : pieces) {
        const QString rendered = piece.code ? sanitizeCode(piece.text) : commentProse(piece.text);
        if (rendered.isEmpty())
            continue;
        if (!out.isEmpty() && !out.endsWith(QLatin1Char('\n')))
            out += QLatin1Char('\n');
        out += rendered;
    }
    if (closeParens)
        out = closeUnclosedParenComments(out);
    return out;
}

QString agentEnhanceNote(const QString &transcript) {
    QString status;
    QString depth;
    int from = 0;
    while (true) {
        const int at = transcript.indexOf(QStringLiteral("status="), from);
        if (at < 0)
            break;
        int i = at + 7;
        const int numStart = i;
        if (i < transcript.size() && transcript.at(i) == QLatin1Char('-'))
            ++i;
        while (i < transcript.size() && transcript.at(i).isDigit())
            ++i;
        if (i > numStart) {
            status = transcript.mid(numStart, i - numStart);
            const int depthAt = transcript.indexOf(QStringLiteral("depth="), i);
            if (depthAt >= 0) {
                int d = depthAt + 6;
                const int depthStart = d;
                if (d < transcript.size() && transcript.at(d) == QLatin1Char('-'))
                    ++d;
                while (d < transcript.size() && transcript.at(d).isDigit())
                    ++d;
                if (d > depthStart)
                    depth = transcript.mid(depthStart, d - depthStart);
            }
        }
        from = i;
    }
    if (!status.isEmpty() && !depth.isEmpty())
        return QStringLiteral("\\ Agent enhance: status=%1 depth=%2").arg(status, depth);
    if (transcript.contains(QStringLiteral("DONE (failed)")))
        return QStringLiteral("\\ Agent enhance: status=failed");
    if (transcript.contains(QStringLiteral("DONE (ok)")))
        return QStringLiteral("\\ Agent enhance: status=0");
    return QStringLiteral("\\ Agent enhance: status=unknown");
}

Preface modelPreface(const QVector<Entry> &entries, const QString &previousLive) {
    Preface out;
    QStringList parts;
    parts << QStringLiteral(
        "This continues an Ask Forth session. Reply with only the new live Forth for the new request. "
        "Do not repeat the header, earlier prompts, or earlier drafts. The host comments out the previous "
        "live section; your reply is the only Forth INCLUDE loads.");
    struct Prompt {
        int index = 0;
        QString text;
        QString reference;
    };
    QVector<Prompt> prompts;
    for (const Entry &entry : entries) {
        if (entry.note)
            continue;
        Prompt item;
        item.index = prompts.size() + 1;
        item.text = entry.text;
        item.reference = entry.reference;
        prompts.append(item);
    }
    if (!prompts.isEmpty()) {
        const int olderCount = qMax(0, prompts.size() - kRecentPrompts);
        if (olderCount > 0) {
            out.clipped = true;
            QString lines = QStringLiteral("Earlier prompts (one line each):\n");
            for (int i = 0; i < olderCount; ++i)
                lines += QString::number(prompts.at(i).index) + QStringLiteral(". ") +
                         oneLine(prompts.at(i).text, kPromptLineLimit) + QLatin1Char('\n');
            while (lines.endsWith(QLatin1Char('\n')))
                lines.chop(1);
            parts << lines;
        }
        QString promptBlock;
        for (int i = olderCount; i < prompts.size(); ++i) {
            if (!promptBlock.isEmpty())
                promptBlock += QLatin1Char('\n');
            promptBlock += QString::number(prompts.at(i).index) + QStringLiteral(". ");
            if (!prompts.at(i).reference.isEmpty())
                promptBlock += QStringLiteral("[reference: %1] ").arg(prompts.at(i).reference);
            const Clip body = clipTail(prompts.at(i).text, kPromptBodyCap,
                                       QStringLiteral("[earlier prompt text omitted — showing the end]\n"));
            if (body.clipped)
                out.clipped = true;
            promptBlock += body.text;
        }
        parts << QStringLiteral("Earlier prompts:\n") + promptBlock;
    }
    const QString live = trimNewlines(previousLive);
    if (!live.trimmed().isEmpty()) {
        const Clip body = clipTail(live, kContextCap,
                                   QStringLiteral("[earlier live Forth omitted — showing the end]\n"));
        if (body.clipped)
            out.clipped = true;
        parts << QStringLiteral("Previous live Forth:\n") + body.text;
    }
    out.text = parts.join(QStringLiteral("\n\n"));
    return out;
}

Excerpt referenceExcerpt(const QString &path, const QString &contents, bool readable, const QString &window,
                         int startLine, int endLine, int lineCount) {
    if (!readable) {
        return Excerpt{
            QStringLiteral("Read-only reference file could not be read: %1\nContinue without its contents.").arg(path),
            false};
    }
    const QString intro = QStringLiteral(
                              "Read-only reference file (never write this file; put suggestions only in the Ask Forth "
                              "reply):\nPath: %1")
                              .arg(path);
    if (contents.trimmed().isEmpty())
        return Excerpt{intro + QStringLiteral("\nThe file is empty."), false};
    const Clip shown = clipHead(window, kReferenceWindowCap, QStringLiteral("\n[truncated — caret excerpt continues]"));
    const QString span = lineCount > 0
                             ? QStringLiteral("Lines %1–%2 of %3, around the caret:").arg(startLine).arg(endLine).arg(lineCount)
                             : QStringLiteral("Around the caret:");
    return Excerpt{intro + QLatin1Char('\n') + span + QLatin1Char('\n') + shown.text, shown.clipped};
}

Excerpt cappedInstructions(const QString &text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return Excerpt{};
    const Clip shown = clipHead(trimmed, kInstructionCap, QStringLiteral("\n[truncated — instructions continue]"));
    return Excerpt{shown.text, shown.clipped};
}

TextWindow excerptAroundCaret(const QString &text, int caret, int selectionEnd, int radiusLines) {
    TextWindow out;
    if (text.isEmpty())
        return out;
    QVector<int> starts;
    starts << 0;
    for (int i = 0; i < text.size(); ++i) {
        if (text.at(i) == QLatin1Char('\n') && i + 1 <= text.size())
            starts << (i + 1);
    }
    out.lineCount = starts.size();
    const int at = qBound(0, caret, text.size());
    int line = out.lineCount - 1;
    for (int i = 0; i < out.lineCount; ++i) {
        const int next = (i + 1 < out.lineCount) ? starts.at(i + 1) : text.size() + 1;
        if (at < next) {
            line = i;
            break;
        }
    }
    int endLine = line;
    if (selectionEnd > at) {
        const int endCaret = qMin(text.size(), selectionEnd);
        for (int i = line; i < out.lineCount; ++i) {
            const int next = (i + 1 < out.lineCount) ? starts.at(i + 1) : text.size() + 1;
            endLine = i;
            if (endCaret <= next)
                break;
        }
    }
    if (endLine - line > 80)
        endLine = line;
    const int start = qMax(0, line - radiusLines);
    const int end = qMin(out.lineCount - 1, endLine + radiusLines);
    const int startUtf = starts.at(start);
    const int endUtf = (end + 1 < out.lineCount) ? starts.at(end + 1) : text.size();
    out.text = text.mid(startUtf, qMax(0, endUtf - startUtf));
    out.startLine = start + 1;
    out.endLine = end + 1;
    return out;
}

bool hasEarlierDraft(const QString &text) { return parse(text).archive.contains(kDraft); }

bool promotePreviousDraft(const QString &archive, const QString &live, QString *archiveOut, QString *liveOut) {
    const QStringList blocks = splitDrafts(archive);
    if (blocks.isEmpty() || archiveOut == nullptr || liveOut == nullptr)
        return false;
    const QString restored = uncommentDraft(blocks.last());
    QStringList earlier;
    for (int i = 0; i < blocks.size() - 1; ++i) {
        const QString block = trimNewlines(blocks.at(i));
        if (!block.isEmpty())
            earlier << block;
    }
    *archiveOut = combineArchive(earlier.join(QStringLiteral("\n\n")), archiveLive(live));
    *liveOut = restored;
    return true;
}

QString replacingBody(const QString &text, const QString &archive, const QString &live) {
    const QStringList lines = splitLines(normalize(text));
    QStringList header;
    bool sawCloser = false;
    for (const QString &line : lines) {
        header << line;
        if (line.trimmed() == QLatin1String("{")) {
            sawCloser = true;
            break;
        }
    }
    const QString liveBody = trimNewlines(live);
    const QString body = liveBody.isEmpty() ? QString() : liveBody + QLatin1Char('\n');
    if (!sawCloser)
        return renderPrefix(QString(), archive) + body;
    return renderPrefix(header.join(QLatin1Char('\n')) + QLatin1Char('\n'), archive) + body;
}

QString searchReference(const QString &query, const QString &path, const QString &contents, int maxHits,
                        int contextLines) {
    const QString needle = query.trimmed();
    if (needle.isEmpty())
        return QStringLiteral("Error: missing query");
    const QStringList lines = splitLines(normalize(contents));
    QVector<int> hits;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines.at(i).contains(needle, Qt::CaseInsensitive)) {
            hits << i;
            if (hits.size() == maxHits)
                break;
        }
    }
    if (hits.isEmpty())
        return QStringLiteral("Reference: no hits for “%1” in %2.").arg(needle, path);
    QStringList blocks;
    blocks << QStringLiteral("Reference search %1 — %2 hit(s) for “%3”:").arg(path).arg(hits.size()).arg(needle);
    QSet<int> covered;
    for (int hit : hits) {
        const int start = qMax(0, hit - contextLines);
        const int end = qMin(lines.size() - 1, hit + contextLines);
        QString chunk;
        for (int index = start; index <= end; ++index) {
            if (covered.contains(index))
                continue;
            covered.insert(index);
            QString raw = lines.at(index);
            if (raw.size() > 200)
                raw = raw.left(200) + QStringLiteral("…");
            const QChar mark = index == hit ? QLatin1Char('>') : QLatin1Char(' ');
            chunk += QStringLiteral("%1%2| %3\n").arg(mark).arg(index + 1, 5).arg(raw);
        }
        if (!chunk.isEmpty()) {
            while (chunk.endsWith(QLatin1Char('\n')))
                chunk.chop(1);
            blocks << chunk;
        }
    }
    if (hits.size() == maxHits)
        blocks << QStringLiteral("Stopped after %1 hits.").arg(maxHits);
    return blocks.join(QStringLiteral("\n\n"));
}

QString sessionMenuLabel(const QString &text, const QString &filename) {
    const Document doc = parse(text);
    for (const Entry &entry : doc.entries) {
        if (entry.note)
            continue;
        const QString line = oneLine(entry.text, 72);
        if (line.isEmpty())
            continue;
        return filename + QStringLiteral(" — ") + line;
    }
    return filename;
}

QString oneLine(const QString &text, int limit) {
    const QString flat = text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts).join(QLatin1Char(' '));
    if (flat.size() <= limit)
        return flat;
    return flat.left(limit) + QStringLiteral("…");
}

SkillSplit splitPrompt(const QString &prompt) {
    const QString trimmed = prompt.trimmed();
    const QStringList ids = {QStringLiteral("explain"), QStringLiteral("word"), QStringLiteral("review"),
                             QStringLiteral("port")};
    for (const QString &id : ids) {
        const QString slash = QLatin1Char('/') + id;
        if (trimmed.compare(slash, Qt::CaseInsensitive) == 0)
            return SkillSplit{id, QString()};
        if (trimmed.size() <= slash.size())
            continue;
        if (trimmed.left(slash.size()).compare(slash, Qt::CaseInsensitive) != 0)
            continue;
        const QChar next = trimmed.at(slash.size());
        if (next != QLatin1Char(' ') && next != QLatin1Char('\n') && next != QLatin1Char('\t'))
            continue;
        return SkillSplit{id, trimmed.mid(slash.size() + 1).trimmed()};
    }
    return SkillSplit{QString(), trimmed};
}

QString skillTitle(const QString &id) {
    if (id == QLatin1String("explain"))
        return QStringLiteral("Explain");
    if (id == QLatin1String("word"))
        return QStringLiteral("Word");
    if (id == QLatin1String("review"))
        return QStringLiteral("Review");
    if (id == QLatin1String("port"))
        return QStringLiteral("Port");
    return QStringLiteral("(none)");
}

QString skillBuiltin(const QString &id) {
    if (id == QLatin1String("explain"))
        return QStringLiteral(
            "Explain the Forth in the request. Do not write a new program.\n"
            "Name each word, give its stack effect ( before -- after ), and say what it does in a few lines.\n"
            "Copy a stack comment marked copy. If a comment is marked not inferred, say so.\n"
            "When Library context is present, use it. If a word is not in that context, say so.\n"
            "A short example belongs in a line comment, not as a new definition to INCLUDE.");
    if (id == QLatin1String("word"))
        return QStringLiteral(
            "Write one loadable Forth definition for the request.\n"
            "Prefer a single colon definition with a stack comment.\n"
            "Cells are 64-bit. Prefer CREATE / ALLOT for a buffer.\n"
            "Put the definition in one ```forth fence. Keep prose short and outside the fence.\n"
            "Match System/Reference and Sample when they were provided.");
    if (id == QLatin1String("review"))
        return QStringLiteral(
            "Review the reference file. Do not rewrite it and do not emit a replacement program.\n"
            "Comment on stack effects, undefined words, and control flow.\n"
            "Cite path:line when a line number is available.\n"
            "Put the notes in the Ask Forth reply as line comments.");
    if (id == QLatin1String("port"))
        return QStringLiteral(
            "Port the request to EditForth / 64Forth (ANS-style ITC, 64-bit cells).\n"
            "Prefer high-level Forth. Prefer CREATE / ALLOT unless the request asks for ALLOCATE.\n"
            "After boot the search order is FORTH FORTH.\n"
            "Name any word you could not map. Do not invent a word name to fill the gap.\n"
            "Return loadable Forth in a ```forth fence.");
    return QString();
}

QString defaultInstructions() {
    return QStringLiteral(
        "EditForth / 64Forth rules for Ask Forth:\n"
        "- Cells are 64-bit.\n"
        "- Prefer CREATE / ALLOT for buffers.\n"
        "- Do not use ALLOCATE unless the request asks for it.\n"
        "- After boot the search order is FORTH FORTH.\n"
        "- Put loadable Forth in a ```forth fence.\n"
        "- Never write the reference file. The reply belongs in the Ask Forth session.");
}

QString referenceContextBlock(const QString &path, const QString &contents, bool readable) {
    if (!readable)
        return QStringLiteral("Read-only reference file could not be read: %1\nContinue without its contents.")
            .arg(path);
    QString body = contents;
    QString note;
    if (body.size() > kContextCap) {
        body = body.left(kContextCap);
        note = QStringLiteral("\n[truncated — reference file continues beyond %1 characters]").arg(kContextCap);
    }
    return QStringLiteral(
               "Read-only reference file (never write this file; put suggestions only in the Ask Forth reply):\n"
               "Path: %1\n%2%3")
        .arg(path, body, note);
}

QString lastReference(const QVector<Entry> &entries) {
    for (int i = entries.size() - 1; i >= 0; --i) {
        if (!entries.at(i).note && !entries.at(i).reference.isEmpty())
            return entries.at(i).reference;
    }
    return QString();
}

} // namespace AskForthSession
