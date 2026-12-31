#include "vault.h"

#include "shown.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>
#include <cstdio>
#include <memory>

#undef signals
#include <libsecret/secret.h>
#include <unistd.h>

namespace grassfield::passkeys::vault {

namespace {

const SecretSchema *schema()
{
    static const SecretSchema s = {"org.grassfield.Passkey",
                                   SECRET_SCHEMA_NONE,
                                   {{"rpId", SECRET_SCHEMA_ATTRIBUTE_STRING},
                                    {"credential", SECRET_SCHEMA_ATTRIBUTE_STRING},
                                    {"user", SECRET_SCHEMA_ATTRIBUTE_STRING},
                                    {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING}},
                                   0,
                                   nullptr,
                                   nullptr,
                                   nullptr,
                                   nullptr,
                                   nullptr,
                                   nullptr,
                                   nullptr};
    return &s;
}

using Attributes = std::unique_ptr<GHashTable, decltype(&g_hash_table_unref)>;

Attributes attributes(const std::string &site, const std::optional<Bytes> &credential, const std::optional<Bytes> &user)
{
    Attributes table(g_hash_table_new_full(g_str_hash, g_str_equal, nullptr, g_free), g_hash_table_unref);
    const auto put = [&](const char *name, const char *value) { g_hash_table_insert(table.get(), const_cast<char *>(name), g_strdup(value)); };
    if (!site.empty())
        put("rpId", site.c_str());
    if (credential)
        put("credential", encoded(*credential).constData());
    if (user)
        put("user", encoded(*user).constData());
    return table;
}

// The error's words may name the item: only its code is worth a line.
bool failed(const char *what, GError *error)
{
    if (!error)
        return false;
    std::fprintf(stderr, "grassfield-passkeys: the Vault did not %s (%s %d)\n", what, g_quark_to_string(error->domain), error->code);
    g_error_free(error);
    return true;
}

void wipe(QByteArray &text)
{
    OPENSSL_cleanse(text.data(), std::size_t(text.size()));
}

// A passkey of before 1.0.0-rc22, in the form of now. Nobody waits for it: it is read in both.
void writeAgain(SecretItem *item, const QByteArray &secret)
{
    const auto passkey = unpack(secret, true);
    if (!passkey)
        return;
    QByteArray text = pack(*passkey);
    SecretValue *value = secret_value_new(text.constData(), text.size(), "text/plain");
    wipe(text);
    secret_item_set_secret(
        item, value, nullptr,
        [](GObject *source, GAsyncResult *result, gpointer) {
            GError *error = nullptr;
            secret_item_set_secret_finish(SECRET_ITEM(source), result, &error);
            failed("keep the passkey", error);
        },
        nullptr);
    secret_value_unref(value);
}

struct Search {
    bool withKey = false;
    std::function<void(Found)> done;
};

void searched(GObject *, GAsyncResult *result, gpointer data)
{
    const std::unique_ptr<Search> search(static_cast<Search *>(data));
    GError *error = nullptr;
    GList *items = secret_service_search_finish(nullptr, result, &error);
    Found found;
    found.answered = !failed("answer", error);
    for (GList *i = items; i; i = i->next) {
        SecretValue *value = secret_item_get_secret(SECRET_ITEM(i->data));
        if (!value) {
            found.locked = true;
            continue;
        }
        gsize length = 0;
        const gchar *text = secret_value_get(value, &length);
        // Read where it is, never copied whole.
        const QByteArray secret = QByteArray::fromRawData(text, qsizetype(length));
        if (auto item = unpack(secret, search->withKey)) {
            if (secret.contains('\n'))
                writeAgain(SECRET_ITEM(i->data), secret);
            found.items.push_back(std::move(*item));
        }
        secret_value_unref(value);
    }
    g_list_free_full(items, g_object_unref);
    std::stable_sort(found.items.begin(), found.items.end(), [](const Item &a, const Item &b) { return a.account.created > b.account.created; });
    search->done(std::move(found));
}

void search(const Attributes &wanted, bool mayAsk, bool withKey, std::function<void(Found)> done)
{
    const int flags = SECRET_SEARCH_ALL | SECRET_SEARCH_LOAD_SECRETS | (mayAsk ? SECRET_SEARCH_UNLOCK : SECRET_SEARCH_NONE);
    secret_service_search(nullptr, schema(), wanted.get(), SecretSearchFlags(flags), nullptr, searched, new Search{withKey, std::move(done)});
}

using Answer = std::function<void(bool)>;

} // namespace

QByteArray encoded(const Bytes &bytes)
{
    // Read where they are.
    return QByteArray::fromRawData(reinterpret_cast<const char *>(bytes.data()), qsizetype(bytes.size())).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

std::optional<Bytes> decoded(const QByteArray &text)
{
    auto result = QByteArray::fromBase64Encoding(text, QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals | QByteArray::AbortOnBase64DecodingErrors);
    if (!result)
        return std::nullopt;
    Bytes bytes(result.decoded.cbegin(), result.decoded.cend());
    wipe(result.decoded);
    return bytes; // moved: not const
}

QByteArray pack(const Item &item)
{
    const Account &a = item.account;
    const QByteArray names = QJsonDocument(QJsonObject{{QStringLiteral("site"), QString::fromStdString(item.site)},
                                                       {QStringLiteral("credential"), QString::fromLatin1(encoded(a.credential))},
                                                       {QStringLiteral("user"), QString::fromLatin1(encoded(a.user))},
                                                       {QStringLiteral("name"), QString::fromStdString(a.name)},
                                                       {QStringLiteral("displayName"), QString::fromStdString(a.displayName)},
                                                       {QStringLiteral("title"), QString::fromStdString(a.title)},
                                                       {QStringLiteral("created"), qint64(a.created)}})
                                 .toJson(QJsonDocument::Compact);
    QByteArray key = encoded(item.key.get());
    // One line, of signs that no Vault reads as anything else: one without a password is a text file, where a line break ends the secret (and the file is refused
    // whole at the next login) and "\\" starts an escape.
    const QByteArray said = names.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    QByteArray text;
    text.reserve(key.size() + 1 + said.size()); // it never grows, which would leave a copy behind
    text += key;
    text += '.';
    text += said;
    wipe(key);
    return text;
}

std::optional<Item> unpack(const QByteArray &secret, bool withKey)
{
    // Another program of the person can write here: what does not read as ours is no passkey.
    const qsizetype end = secret.indexOf('.'), line = secret.indexOf('\n');
    if (secret.size() > 16 * 1024 || (end <= 0 && line <= 0))
        return std::nullopt;
    // (two lines, the second in JSON, before 1.0.0-rc22)
    const bool before = line > 0 && (end < 0 || line < end);
    const auto names = before ? QByteArray::FromBase64Result{secret.sliced(line + 1), QByteArray::Base64DecodingStatus::Ok}
                              : QByteArray::fromBase64Encoding(secret.sliced(end + 1), QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals | QByteArray::AbortOnBase64DecodingErrors);
    if (!names)
        return std::nullopt;
    const QJsonObject o = QJsonDocument::fromJson(names.decoded).object();
    const auto text = [&](const char *name) { return o.value(QLatin1String(name)).toString().toStdString(); };
    const auto credential = decoded(o.value(QLatin1String("credential")).toString().toLatin1());
    const auto user = decoded(o.value(QLatin1String("user")).toString().toLatin1());
    Item item;
    item.site = text("site");
    if (item.site.empty() || !credential || credential->size() != kCredentialSize || !user || user->empty() || user->size() > 64)
        return std::nullopt;
    item.account = Account{*credential, *user, text("name"), text("displayName"), text("title"), std::uint64_t(std::max<qint64>(0, o.value(QLatin1String("created")).toInteger()))};
    if (withKey) {
        auto key = decoded(QByteArray::fromRawData(secret.constData(), before ? line : end));
        if (!key)
            return std::nullopt;
        item.key = SecretBytes(std::move(*key));
    }
    return item;
}

int mend(const QString &folder)
{
    int mended = 0;
    const QFileInfoList files = QDir(folder).entryInfoList({QStringLiteral("*.keyring")}, QDir::Files | QDir::NoSymLinks | QDir::Readable | QDir::Writable);
    for (const QFileInfo &info : files) {
        QFile file(info.filePath());
        if (info.size() > 16 * 1024 * 1024 || !file.open(QIODevice::ReadOnly) || file.peek(9) != "[keyring]")
            continue;
        QByteArray text = file.readAll(), whole;
        whole.reserve(text.size() * 2); // it never grows, which would leave a copy behind
        const QByteArrayView name("\nsecret=");
        qsizetype from = 0;
        int here = 0;
        for (qsizetype at = text.indexOf(name); at >= 0; at = text.indexOf(name, at + 1)) {
            const qsizetype key = at + name.size(), names = text.indexOf('\n', key) + 1, end = names > 0 ? text.indexOf('\n', names) : -1;
            // Another program's secret may be there: only what reads as a passkey, with its key, is one.
            const auto item = end > 0 && text.at(names) == '{' ? unpack(QByteArray::fromRawData(text.constData() + key, end - key), true) : std::nullopt;
            if (!item)
                continue;
            QByteArray line = pack(*item);
            whole += QByteArrayView(text).sliced(from, key - from);
            whole += line;
            wipe(line);
            from = end;
            ++here;
        }
        whole += QByteArrayView(text).sliced(from);
        wipe(text);
        QSaveFile out(info.filePath()); // it keeps the mode of the file
        // On the disk first: what is left between the last look at the file and the change of name is short, and a secret saved then would be lost.
        if (here > 0 && out.open(QIODevice::WriteOnly) && out.write(whole) == whole.size() && out.flush() && ::fsync(out.handle()) == 0) {
            const QFileInfo now(info.filePath());
            if (now.lastModified() == info.lastModified() && now.size() == info.size() && out.commit())
                mended += here;
        }
        wipe(whole);
    }
    return mended;
}

void exists(const std::string &site, const std::optional<Bytes> &credential, const std::optional<Bytes> &user, std::function<void(bool)> done)
{
    // Without SECRET_SEARCH_LOAD_SECRETS nothing of the items is read but that they are there.
    secret_service_search(
        nullptr, schema(), attributes(site, credential, user).get(), SECRET_SEARCH_NONE, nullptr,
        [](GObject *, GAsyncResult *result, gpointer data) {
            const std::unique_ptr<Answer> answer(static_cast<Answer *>(data));
            GError *error = nullptr;
            GList *items = secret_service_search_finish(nullptr, result, &error);
            failed("answer", error);
            const bool found = items != nullptr;
            g_list_free_full(items, g_object_unref);
            (*answer)(found);
        },
        new Answer(std::move(done)));
}

void list(const std::string &site, bool mayAsk, std::function<void(Found)> done)
{
    search(attributes(site, std::nullopt, std::nullopt), mayAsk, false, [site, done = std::move(done)](Found found) {
        // What the secret says, not what an attribute does.
        std::erase_if(found.items, [&](const Item &item) { return !site.empty() && item.site != site; });
        done(std::move(found));
    });
}

void read(const Bytes &credential, std::function<void(std::optional<Item>)> done)
{
    search(attributes({}, credential, std::nullopt), true, true, [credential, done = std::move(done)](Found found) {
        for (Item &item : found.items)
            if (item.account.credential == credential) {
                done(std::move(item));
                return;
            }
        done(std::nullopt);
    });
}

void write(const Item &item, std::function<void(bool)> done)
{
    const Account &a = item.account;
    const QString who = accountLine(a);
    const QString site = QString::fromStdString(item.site);
    const QByteArray label = (who.isEmpty() ? site : QStringLiteral("%1 (%2)").arg(site, who)).toUtf8();
    QByteArray secret = pack(item);
    secret_password_storev(
        schema(), attributes(item.site, a.credential, a.user).get(), SECRET_COLLECTION_DEFAULT, label.constData(), secret.constData(), nullptr,
        [](GObject *, GAsyncResult *result, gpointer data) {
            const std::unique_ptr<Answer> answer(static_cast<Answer *>(data));
            GError *error = nullptr;
            const bool stored = secret_password_store_finish(result, &error);
            (*answer)(!failed("keep the passkey", error) && stored);
        },
        new Answer(std::move(done)));
    wipe(secret); // libsecret has a copy of its own, in memory that is locked and wiped
}

void remove(const Bytes &credential, std::function<void(bool)> done)
{
    secret_password_clearv(
        schema(), attributes({}, credential, std::nullopt).get(), nullptr,
        [](GObject *, GAsyncResult *result, gpointer data) {
            const std::unique_ptr<Answer> answer(static_cast<Answer *>(data));
            GError *error = nullptr;
            const bool removed = secret_password_clear_finish(result, &error);
            (*answer)(!failed("remove the passkey", error) && removed);
        },
        new Answer(std::move(done)));
}

void watch(std::function<void()> gone)
{
    using Gone = std::function<void()>;
    g_bus_watch_name(
        G_BUS_TYPE_SESSION, "org.freedesktop.secrets", G_BUS_NAME_WATCHER_FLAGS_NONE, nullptr,
        [](GDBusConnection *, const gchar *, gpointer data) { (*static_cast<Gone *>(data))(); }, new Gone(std::move(gone)),
        [](gpointer data) { delete static_cast<Gone *>(data); });
}

} // namespace grassfield::passkeys::vault
