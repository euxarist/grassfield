#include "vault.h"

#include "runmode.h"
#include "vaulttext.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#undef signals
#include <libsecret/secret.h>

namespace grassfield::backup::vault {

namespace {

const SecretSchema *schema()
{
    static const SecretSchema s = {"org.grassfield.Backup", SECRET_SCHEMA_NONE, {{"destination", SECRET_SCHEMA_ATTRIBUTE_STRING}, {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING}},
                                   0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    return &s;
}

// The tests' Vault (ADR-0019 plumbing, honoured in a dev session only): a file, so that no test touches a real one.
QString testFile()
{
    return apps::runmode::devValue("BACKUP_VAULT");
}

QJsonObject readTestFile()
{
    QFile f(testFile());
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

bool writeTestFile(const QJsonObject &o)
{
    QSaveFile f(testFile());
    return f.open(QIODevice::WriteOnly) && f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) && f.write(QJsonDocument(o).toJson()) > 0 && f.commit();
}

QByteArray pack(const Secret &s)
{
    QJsonObject o{{QStringLiteral("key"), s.key}};
    if (!s.accessKey.isEmpty()) {
        o.insert(QStringLiteral("accessKey"), s.accessKey);
        o.insert(QStringLiteral("secretKey"), s.secretKey);
    }
    if (!s.password.isEmpty())
        o.insert(QStringLiteral("password"), s.password);
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

bool unpack(const QByteArray &json, Secret *s)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    s->key = o.value(QLatin1String("key")).toString();
    s->accessKey = o.value(QLatin1String("accessKey")).toString();
    s->secretKey = o.value(QLatin1String("secretKey")).toString();
    s->password = o.value(QLatin1String("password")).toString();
    return !s->key.isEmpty();
}

// The error's words may name the item: only its code is worth a line.
void report(const char *what, GError *error)
{
    if (error) {
        std::fprintf(stderr, "grassfield-backup: the Vault did not %s (%s %d)\n", what, g_quark_to_string(error->domain), error->code);
        g_error_free(error);
    }
}

} // namespace

bool read(const QString &destination, bool mayAsk, Secret *secret)
{
    if (!testFile().isEmpty())
        return unpack(readTestFile().value(destination).toString().toUtf8(), secret);
    GError *error = nullptr;
    const int flags = SECRET_SEARCH_LOAD_SECRETS | (mayAsk ? SECRET_SEARCH_UNLOCK : SECRET_SEARCH_NONE);
    GList *items = secret_password_search_sync(schema(), SecretSearchFlags(flags), nullptr, &error, "destination", destination.toUtf8().constData(), nullptr);
    report("answer", error);
    bool ok = false;
    for (GList *i = items; i && !ok; i = i->next) {
        SecretValue *value = secret_retrievable_retrieve_secret_sync(SECRET_RETRIEVABLE(i->data), nullptr, nullptr);
        if (!value)
            continue; // locked
        gsize length = 0;
        const gchar *data = secret_value_get(value, &length);
        ok = unpack(apps::fromVault(QByteArray(data, qsizetype(length))), secret);
        secret_value_unref(value);
    }
    g_list_free_full(items, g_object_unref);
    return ok;
}

bool write(const QString &destination, const QString &name, const Secret &secret)
{
    if (!testFile().isEmpty()) {
        QJsonObject o = readTestFile();
        o.insert(destination, QString::fromUtf8(pack(secret)));
        return writeTestFile(o);
    }
    GError *error = nullptr;
    // (in JSON a quote or a "\\" of a password is escaped)
    QByteArray given = pack(secret), packed = apps::toVault(given);
    const bool ok = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, QStringLiteral("Grassfield Backups: %1").arg(name).toUtf8().constData(),
                                               packed.constData(), nullptr, &error, "destination", destination.toUtf8().constData(), nullptr);
    given.fill('\0');
    packed.fill('\0');
    report("save the key", error);
    return ok && !error;
}

void remove(const QString &destination)
{
    if (!testFile().isEmpty()) {
        QJsonObject o = readTestFile();
        o.remove(destination);
        writeTestFile(o);
        return;
    }
    GError *error = nullptr;
    secret_password_clear_sync(schema(), nullptr, &error, "destination", destination.toUtf8().constData(), nullptr);
    report("remove the key", error);
}

} // namespace grassfield::backup::vault
