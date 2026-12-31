#include "vault.h"

#include "runmode.h"
#include "vaulttext.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#undef signals
#include <libsecret/secret.h>

namespace grassfield::agenda::vault {

namespace {

const SecretSchema *schema()
{
    static const SecretSchema s = {"org.grassfield.Agenda", SECRET_SCHEMA_NONE, {{"account", SECRET_SCHEMA_ATTRIBUTE_STRING}, {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING}},
                                   0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    return &s;
}

// The tests' Vault (ADR-0019 plumbing, honoured in a dev session only): a file, so that no test touches a real one. "locked" in it: it is
// closed to who may not ask.
QString testFile()
{
    return apps::runmode::devValue("AGENDA_VAULT");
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

// The error's words may name the item: only its code is worth a line.
bool failed(const char *what, GError *error)
{
    if (!error)
        return false;
    std::fprintf(stderr, "grassfield-agenda: the Vault did not %s (%s %d)\n", what, g_quark_to_string(error->domain), error->code);
    g_error_free(error);
    return true;
}

} // namespace

Found read(const QString &account, bool mayAsk, QString *secret)
{
    if (!testFile().isEmpty()) {
        const QJsonObject o = readTestFile();
        if (o.contains(QLatin1String("locked")) && !mayAsk)
            return Found::Locked;
        *secret = o.value(account).toString();
        return secret->isEmpty() ? Found::No : Found::Yes;
    }
    GError *error = nullptr;
    const int flags = SECRET_SEARCH_LOAD_SECRETS | (mayAsk ? SECRET_SEARCH_UNLOCK : SECRET_SEARCH_NONE);
    GList *items = secret_password_search_sync(schema(), SecretSearchFlags(flags), nullptr, &error, "account", account.toUtf8().constData(), nullptr);
    if (failed("answer", error))
        return Found::Locked;
    Found found = items ? Found::Locked : Found::No;
    for (GList *i = items; i && found != Found::Yes; i = i->next) {
        SecretValue *value = secret_retrievable_retrieve_secret_sync(SECRET_RETRIEVABLE(i->data), nullptr, nullptr);
        if (!value)
            continue; // locked
        gsize length = 0;
        const gchar *data = secret_value_get(value, &length);
        *secret = QString::fromUtf8(apps::fromVault(QByteArray(data, qsizetype(length))));
        secret_value_unref(value);
        found = Found::Yes;
    }
    g_list_free_full(items, g_object_unref);
    return found;
}

bool write(const QString &account, const QString &name, const QString &secret)
{
    if (!testFile().isEmpty()) {
        QJsonObject o = readTestFile();
        o.insert(account, secret);
        return writeTestFile(o);
    }
    GError *error = nullptr;
    QByteArray given = secret.toUtf8(), bytes = apps::toVault(given);
    const bool ok = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, QStringLiteral("Grassfield Agenda: %1").arg(name).toUtf8().constData(),
                                               bytes.constData(), nullptr, &error, "account", account.toUtf8().constData(), nullptr);
    given.fill('\0');
    bytes.fill('\0');
    return !failed("save the account", error) && ok;
}

bool remove(const QString &account)
{
    if (!testFile().isEmpty()) {
        QJsonObject o = readTestFile();
        o.remove(account);
        return writeTestFile(o);
    }
    // Clearing leaves what is locked where it is: the person is asked to unlock it first.
    QString secret;
    const Found found = read(account, true, &secret);
    secret.fill(QChar(0));
    if (found != Found::Yes)
        return found == Found::No;
    GError *error = nullptr;
    const bool ok = secret_password_clear_sync(schema(), nullptr, &error, "account", account.toUtf8().constData(), nullptr);
    return !failed("remove the account", error) && ok;
}

} // namespace grassfield::agenda::vault
