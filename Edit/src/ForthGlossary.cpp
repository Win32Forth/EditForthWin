#include "ForthGlossary.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>

namespace ForthGlossary {
namespace {

const QStringList kFiles = {
    QStringLiteral("Forth-2012-core.txt"),    QStringLiteral("Forth-2012-block.txt"),
    QStringLiteral("Forth-2012-double.txt"),  QStringLiteral("Forth-2012-exception.txt"),
    QStringLiteral("Forth-2012-facility.txt"), QStringLiteral("Forth-2012-file.txt"),
    QStringLiteral("Forth-2012-float.txt"),   QStringLiteral("Forth-2012-locals.txt"),
    QStringLiteral("Forth-2012-memory.txt"),  QStringLiteral("Forth-2012-search.txt"),
    QStringLiteral("Forth-2012-string.txt"),  QStringLiteral("Forth-2012-tools.txt"),
    QStringLiteral("Forth-2012-xchar.txt"),
};

QString normalized(QString line) {
    line.replace(QChar(0x00A0), QLatin1Char(' '));
    return line.trimmed();
}

bool isSectionId(const QString &line) {
    if (line.size() < 5)
        return false;
    for (const QChar ch : line) {
        if (ch != QLatin1Char('.') && !ch.isDigit())
            return false;
    }
    const QStringList parts = line.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    if (parts.size() < 3 || line.startsWith(QLatin1Char('.')) || line.endsWith(QLatin1Char('.')))
        return false;
    for (const QString &part : parts) {
        for (const QChar ch : part) {
            if (!ch.isDigit())
                return false;
        }
    }
    return true;
}

bool isWordset(const QString &line) {
    if (line.isEmpty() || !line.front().isUpper())
        return false;
    for (const QChar ch : line) {
        const ushort v = ch.unicode();
        if (!((v >= 65 && v <= 90) || v == 32 || v == 45))
            return false;
    }
    return true;
}

QString referenceDirectory() {
    QStringList candidates;
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    candidates << documents + QStringLiteral("/EditForthWin/System/Reference");
    const QString app = QCoreApplication::applicationDirPath();
    candidates << QDir(app).filePath(QStringLiteral("Resources/System/Reference"));
    candidates << QDir(app).filePath(QStringLiteral("../../../Forth/Resources/System/Reference"));
    candidates << QDir(app).filePath(QStringLiteral("../../../../Forth/Resources/System/Reference"));
    candidates << QDir(app).filePath(QStringLiteral("Forth/Resources/System/Reference"));
    for (const QString &dir : candidates) {
        if (QFileInfo::exists(QDir(dir).filePath(QStringLiteral("Forth-2012-word-urls.json"))))
            return QDir(dir).absolutePath();
    }
    return QString();
}

QSet<QString> wordNames(const QString &dir) {
    QFile file(QDir(dir).filePath(QStringLiteral("Forth-2012-word-urls.json")));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject obj = QJsonDocument::fromJson(file.readAll()).object();
    QSet<QString> names;
    for (auto it = obj.begin(); it != obj.end(); ++it)
        names.insert(it.key());
    return names;
}

struct Body {
    QString stack;
    QString summary;
};

const QSet<QString> kStop = {QStringLiteral("Testing"), QStringLiteral("See"), QStringLiteral("Rationale"),
                             QStringLiteral("Implementation")};
const QSet<QString> kLabels = {QStringLiteral("Interpretation"), QStringLiteral("Compilation"),
                               QStringLiteral("Run-time"), QStringLiteral("Execution")};

Body parseBody(const QStringList &lines) {
    QStringList stacks;
    QStringList stackBuf;
    QString label;
    QStringList summary;
    bool summarizing = false;
    const auto flush = [&] {
        QStringList bits;
        for (const QString &line : stackBuf) {
            const QString text = normalized(line);
            if (!text.isEmpty())
                bits << text;
        }
        stackBuf.clear();
        const QString text = bits.join(QLatin1Char(' '));
        if (!text.contains(QStringLiteral("--")))
            return;
        stacks << (label.isEmpty() ? text : label + QStringLiteral(": ") + text);
    };
    for (const QString &line : lines) {
        const QString trimmed = normalized(line);
        if (trimmed.isEmpty()) {
            if (!stackBuf.isEmpty())
                flush();
            summarizing = false;
            continue;
        }
        if (kStop.contains(trimmed) || trimmed.startsWith(QStringLiteral("See "))) {
            flush();
            break;
        }
        if (kLabels.contains(trimmed)) {
            flush();
            label = trimmed;
            summarizing = false;
            continue;
        }
        if (trimmed == QLatin1String("or") || trimmed.startsWith(QLatin1Char('(')) ||
            (trimmed.contains(QStringLiteral("--")) && trimmed.contains(QLatin1Char('(')))) {
            stackBuf << trimmed;
            summarizing = false;
            continue;
        }
        if (!stackBuf.isEmpty())
            flush();
        if (summary.isEmpty() || summarizing) {
            summarizing = true;
            summary << trimmed;
            if (summary.join(QLatin1Char(' ')).size() > 420)
                break;
        }
    }
    flush();
    QString prose = summary.join(QLatin1Char(' '));
    if (prose.size() > 420)
        prose = prose.left(420).trimmed() + QStringLiteral("…");
    QStringList kept;
    for (int i = 0; i < stacks.size() && i < 3; ++i)
        kept << stacks.at(i);
    return Body{kept.join(QLatin1Char('\n')), prose};
}

void parseFile(const QString &text, const QSet<QString> &names, QHash<QString, Entry> *entries) {
    const QStringList raw = text.split(QLatin1Char('\n'));
    int index = 0;
    while (index < raw.size()) {
        const QString line = normalized(raw.at(index));
        if (!isSectionId(line)) {
            ++index;
            continue;
        }
        int cursor = index + 1;
        while (cursor < raw.size() && normalized(raw.at(cursor)).isEmpty())
            ++cursor;
        if (cursor >= raw.size())
            break;
        const QString word = normalized(raw.at(cursor));
        if (!names.contains(word) || word.contains(QLatin1Char(' '))) {
            ++index;
            continue;
        }
        ++cursor;
        while (cursor < raw.size() && normalized(raw.at(cursor)).isEmpty())
            ++cursor;
        if (cursor < raw.size() && !isWordset(normalized(raw.at(cursor)))) {
            ++cursor;
            while (cursor < raw.size() && normalized(raw.at(cursor)).isEmpty())
                ++cursor;
        }
        QString wordset;
        if (cursor < raw.size() && isWordset(normalized(raw.at(cursor)))) {
            wordset = normalized(raw.at(cursor));
            ++cursor;
        }
        QStringList body;
        while (cursor < raw.size()) {
            const QString next = normalized(raw.at(cursor));
            if (isSectionId(next))
                break;
            body << raw.at(cursor);
            ++cursor;
        }
        const Body parsed = parseBody(body);
        Entry entry;
        entry.word = word;
        entry.wordset = wordset;
        entry.stack = parsed.stack;
        entry.summary = parsed.summary;
        const QString key = word.toUpper();
        if (entries->contains(key)) {
            if (entry.summary.size() > entries->value(key).summary.size())
                entries->insert(key, entry);
        } else {
            entries->insert(key, entry);
        }
        index = cursor;
    }
}

const QHash<QString, Entry> &map() {
    static const QHash<QString, Entry> built = [] {
        QHash<QString, Entry> entries;
        const QString dir = referenceDirectory();
        if (dir.isEmpty())
            return entries;
        const QSet<QString> names = wordNames(dir);
        if (names.isEmpty())
            return entries;
        for (const QString &fileName : kFiles) {
            QFile file(QDir(dir).filePath(fileName));
            if (!file.open(QIODevice::ReadOnly))
                continue;
            parseFile(QString::fromUtf8(file.readAll()), names, &entries);
        }
        return entries;
    }();
    return built;
}

} // namespace

QString Entry::tip() const {
    QStringList lines;
    if (wordset.isEmpty())
        lines << word;
    else
        lines << word + QStringLiteral("  ") + wordset;
    if (!stack.isEmpty())
        lines << stack;
    if (!summary.isEmpty())
        lines << summary;
    return lines.join(QLatin1Char('\n'));
}

const Entry *entry(const QString &word) {
    const QString key = word.toUpper();
    if (key.isEmpty())
        return nullptr;
    const auto it = map().constFind(key);
    if (it == map().constEnd())
        return nullptr;
    return &it.value();
}

QStringList selfCheckFailures() {
    QStringList fails;
    const QHash<QString, Entry> &loaded = map();
    if (loaded.size() < 350)
        fails << QStringLiteral("glossary has %1 entries").arg(loaded.size());
    const auto need = [&](const QString &word, const QString &stack, const QString &summary) {
        const Entry *found = entry(word);
        if (found == nullptr) {
            fails << QStringLiteral("missing %1").arg(word);
            return;
        }
        if (!found->stack.contains(stack))
            fails << QStringLiteral("%1 stack [%2]").arg(word, found->stack);
        if (!summary.isEmpty() && !found->summary.contains(summary, Qt::CaseInsensitive))
            fails << QStringLiteral("%1 summary [%2]").arg(word, found->summary);
    };
    need(QStringLiteral("DUP"), QStringLiteral("x -- x x"), QStringLiteral("Duplicate"));
    need(QStringLiteral("*"), QStringLiteral("n1"), QStringLiteral("Multiply"));
    need(QStringLiteral(":"), QStringLiteral("--"), QString());
    need(QStringLiteral("ELSE"), QStringLiteral("C: orig1 -- orig2"), QStringLiteral("undefined"));
    need(QStringLiteral("FSIN"), QStringLiteral("F: r1 -- r2"), QStringLiteral("sine"));
    need(QStringLiteral("OPEN-FILE"), QStringLiteral("c-addr u fam -- fileid ior"), QStringLiteral("Open the file"));
    need(QStringLiteral("AT-XY"), QStringLiteral("u1 u2 --"), QStringLiteral("column"));
    return fails;
}

} // namespace ForthGlossary
