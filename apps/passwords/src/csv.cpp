#include "csv.h"

#include <QSet>
#include <QStringDecoder>
#include <QUrl>

namespace passwords {

namespace {
constexpr int kMaxShown = 200;

// The rows of the text (RFC 4180), or the reason it cannot be read.
QString parse(const QString &text, QList<QStringList> *rows)
{
    QStringList row;
    QString field;
    bool quoted = false, wasQuoted = false;
    const auto endField = [&] {
        row.append(field);
        wipe(field);
        wasQuoted = false;
    };
    const auto endRow = [&] {
        endField();
        if (row.size() > 1 || !row.constFirst().isEmpty())
            rows->append(row);
        row.clear();
    };
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c.isNull())
            return QStringLiteral("text");
        if (quoted) {
            if (c != QLatin1Char('"'))
                field.append(c);
            else if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('"'))
                field.append(text.at(++i));
            else
                quoted = false;
        } else if (c == QLatin1Char('"') && field.isEmpty() && !wasQuoted) {
            quoted = wasQuoted = true;
        } else if (c == QLatin1Char(',')) {
            endField();
        } else if (c == QLatin1Char('\n')) {
            endRow();
        } else if (c != QLatin1Char('\r') || (i + 1 < text.size() && text.at(i + 1) != QLatin1Char('\n'))) {
            field.append(c);
        }
        // (the first row holds the names of the columns)
        if (field.size() > kMaxField || row.size() >= kMaxFields || rows->size() > kMaxRows + 1)
            return QStringLiteral("big");
    }
    if (quoted)
        return QStringLiteral("text");
    if (!field.isEmpty() || !row.isEmpty())
        endRow();
    return rows->size() > kMaxRows + 1 ? QStringLiteral("big") : QString();
}

// What the plan says of a line that is not kept: on one line, bounded, in the order it is written.
QString shown(const QString &text)
{
    return text.left(kMaxShown).removeIf(&turnsText).simplified();
}

int column(const QStringList &header, const QStringList &names)
{
    for (int i = 0; i < header.size(); ++i) {
        if (names.contains(header.at(i).trimmed().toLower()))
            return i;
    }
    return -1;
}

void wipeRows(QList<QStringList> &rows)
{
    for (QStringList &row : rows) {
        for (QString &field : row)
            wipe(field);
    }
    rows.clear();
}

QString quotedField(const QString &text)
{
    QString out = text;
    return QLatin1Char('"') + out.replace(QLatin1Char('"'), QLatin1String("\"\"")) + QLatin1Char('"');
}
} // namespace

CsvLogins readCsv(const QByteArray &bytes)
{
    CsvLogins out;
    if (bytes.size() > kMaxFile) {
        out.error = QStringLiteral("big");
        return out;
    }
    QStringDecoder decoder(QStringDecoder::Utf8);
    QString text = decoder(bytes);
    QList<QStringList> rows;
    out.error = decoder.hasError() ? QStringLiteral("text") : parse(text, &rows);
    wipe(text);
    const QStringList header = rows.isEmpty() ? QStringList() : rows.constFirst();
    const int site = column(header, {QStringLiteral("url"), QStringLiteral("login_uri"), QStringLiteral("website"), QStringLiteral("origin")});
    const int user = column(header, {QStringLiteral("username"), QStringLiteral("login_username"), QStringLiteral("login"), QStringLiteral("user")});
    const int password = column(header, {QStringLiteral("password"), QStringLiteral("login_password")});
    if (out.error.isEmpty() && (site < 0 || password < 0))
        out.error = QStringLiteral("columns");
    if (!out.error.isEmpty()) {
        wipeRows(rows);
        return out;
    }
    // Bitwarden's cards and notes have a type of their own; its logins may have several addresses, with commas between.
    const bool bitwarden = header.at(site).trimmed().toLower() == QLatin1String("login_uri");
    const int type = bitwarden ? column(header, {QStringLiteral("type")}) : -1, title = bitwarden ? column(header, {QStringLiteral("name")}) : -1;
    QSet<QPair<QString, QString>> seen;
    // Each address takes a while to read: all those of the file are counted, the ones that make no login too.
    int addresses = 0;
    for (int i = 1; i < rows.size(); ++i) {
        const QStringList &row = rows.at(i);
        const QString address = row.value(site), name = row.value(user), secret = row.value(password);
        const auto skip = [&](const QString &where, const char *why) {
            out.skipped.append({shown(where), shown(name), QLatin1String(why)});
        };
        if (type >= 0 && row.value(type) != QLatin1String("login")) {
            skip(address.isEmpty() ? row.value(title) : address, "site");
            continue;
        }
        const QStringList each = bitwarden ? address.split(QLatin1Char(',')) : QStringList{address};
        if (each.size() > kMaxAddresses) {
            skip(address, "many");
            continue;
        }
        addresses += int(each.size());
        QStringList sites;
        for (const QString &one : each) {
            const QString origin = siteOf(one);
            Entry entry;
            if (entryOf({{}, loginAttributes(origin, name), {}, 0, false}, &entry) && !sites.contains(origin))
                sites.append(origin);
        }
        if (sites.isEmpty()) {
            skip(address.isEmpty() ? row.value(title) : address, "site");
        } else if (!keepableUser(name)) {
            skip(address, "user");
        } else if (secret.isEmpty() || !keepable(secret, kMaxPassword)) {
            skip(address, "password");
        } else {
            for (const QString &one : std::as_const(sites)) {
                if (seen.contains({one, name})) {
                    skip(one, "twice");
                    continue;
                }
                seen.insert({one, name});
                out.logins.append({one, name, secret});
            }
        }
        if (addresses > 2 * kMaxRows || out.logins.size() + out.skipped.size() > 2 * kMaxRows) {
            wipe(out.logins);
            out.skipped.clear();
            out.error = QStringLiteral("big");
            break;
        }
    }
    wipeRows(rows);
    return out;
}

QByteArray writeCsv(const QList<Login> &logins)
{
    QByteArray out("name,url,username,password\n");
    for (const Login &login : logins) {
        QString line = quotedField(QUrl(login.site).host()) + QLatin1Char(',') + quotedField(login.site) + QLatin1Char(',') + quotedField(login.user)
            + QLatin1Char(',') + quotedField(login.password) + QLatin1Char('\n');
        out += line.toUtf8();
        wipe(line);
    }
    return out;
}

void wipe(QList<Login> &logins)
{
    for (Login &login : logins)
        wipe(login.password);
    logins.clear();
}

} // namespace passwords
