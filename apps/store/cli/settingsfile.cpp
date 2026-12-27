#include "settingsfile.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace grassfield::land {

namespace {

// Reads a text that QJsonDocument accepted: only the places are looked for.
struct Scan {
    const QByteArray &text;
    qsizetype at = 0;

    void space()
    {
        while (at < text.size() && (text.at(at) == ' ' || text.at(at) == '\n' || text.at(at) == '\r' || text.at(at) == '\t'))
            ++at;
    }
    QString string()
    {
        const qsizetype from = at++;
        while (at < text.size() && text.at(at) != '"')
            at += text.at(at) == '\\' ? 2 : 1;
        ++at;
        return QJsonDocument::fromJson('[' + text.mid(from, at - from) + ']').array().at(0).toString();
    }
    void value()
    {
        space();
        if (text.at(at) == '"') {
            string();
            return;
        }
        if (text.at(at) != '{' && text.at(at) != '[') {
            while (at < text.size() && !QByteArray(",]} \n\r\t").contains(text.at(at)))
                ++at;
            return;
        }
        int depth = 0;
        do {
            const char c = text.at(at);
            if (c == '"') {
                string();
                continue;
            }
            depth += c == '{' || c == '[' ? 1 : c == '}' || c == ']' ? -1 : 0;
            ++at;
        } while (depth > 0 && at < text.size());
    }
};

QByteArray nested(const QStringList &path, qsizetype from, bool value)
{
    if (from == path.size())
        return value ? "true" : "false";
    const QByteArray pad(2 * (from + 1), ' ');
    return "{\n" + pad + '"' + path.at(from).toUtf8() + "\": " + nested(path, from + 1, value) + '\n' + QByteArray(2 * from, ' ') + '}';
}

} // namespace

std::optional<QByteArray> withSwitch(const QByteArray &text, const QStringList &path, bool value)
{
    if (text.trimmed().isEmpty())
        return QByteArray("{\n  \"version\": 1,\n") + nested(path, 0, value).mid(2) + '\n';
    const QJsonDocument doc = QJsonDocument::fromJson(text);
    if (!doc.isObject() || doc.object().value(QStringLiteral("version")).toInt(-1) != 1)
        return std::nullopt;
    Scan scan{text};
    scan.space();
    for (qsizetype depth = 0; depth < path.size(); ++depth) {
        ++scan.at; // "{"
        qsizetype end = scan.at; // after the last member
        bool found = false, any = false;
        while (true) {
            scan.space();
            if (scan.at >= text.size() || text.at(scan.at) == '}')
                break;
            if (text.at(scan.at) == ',') {
                ++scan.at;
                continue;
            }
            const QString key = scan.string();
            scan.space();
            ++scan.at; // ":"
            scan.space();
            const qsizetype from = scan.at;
            if (key == path.at(depth)) {
                found = true;
                if (depth + 1 < path.size() && text.at(from) == '{')
                    break; // the next key is looked for in it
                scan.value();
                return text.left(from) + nested(path, depth + 1, value) + text.mid(scan.at);
            }
            scan.value();
            end = scan.at;
            any = true;
        }
        if (found)
            continue;
        const QByteArray member = '\n' + QByteArray(2 * (depth + 1), ' ') + '"' + path.at(depth).toUtf8() + "\": " + nested(path, depth + 1, value);
        return any ? text.left(end) + ',' + member + text.mid(end) : text.left(end) + member + '\n' + QByteArray(2 * depth, ' ') + '}' + text.mid(scan.at + 1);
    }
    return std::nullopt;
}

} // namespace grassfield::land
