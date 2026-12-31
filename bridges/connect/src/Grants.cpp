#include "Grants.h"

#include "EngineConfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

namespace gf::connect {

    namespace {
        constexpr qint64 kMaxBytes = 64 * 1024;
    }

    // A file that is not ours grants nothing.
    Grants::Grants(const QString& configHome) : m_path(configHome + QStringLiteral("/grassfield/connect.json")) {
        QFile file(m_path);
        if (!file.open(QIODevice::ReadOnly) || file.size() > kMaxBytes)
            return;
        const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
        if (root.value(QStringLiteral("version")).toInt() != 1)
            return;
        const QJsonObject granted = root.value(QStringLiteral("granted")).toObject();
        for (auto it = granted.begin(); it != granted.end(); ++it) {
            QStringList list;
            for (const QJsonValue& value : it.value().toArray()) {
                const Permission* known = permission(value.toString());
                if (known && known->kept && !list.contains(known->id))
                    list.append(known->id);
            }
            if (isDeviceId(it.key()) && it.value().isArray())
                m_now.granted.insert(it.key(), list);
        }
        for (const QJsonValue& value : root.value(QStringLiteral("unconfirmed")).toArray()) {
            if (isDeviceId(value.toString()) && !m_now.unconfirmed.contains(value.toString()) && m_now.unconfirmed.size() < kMaxPhones)
                m_now.unconfirmed.append(value.toString());
        }
        static const QRegularExpression address(QRegularExpression::anchoredPattern(QStringLiteral("([0-9A-F]{2}:){5}[0-9A-F]{2}")));
        for (const auto& [key, list] : {std::pair(QStringLiteral("withoutCalls"), &m_now.withoutCalls), std::pair(QStringLiteral("alerts"), &m_now.alerts), std::pair(QStringLiteral("texts"), &m_now.texts)}) {
            for (const QJsonValue& value : root.value(key).toArray()) {
                if (address.match(value.toString()).hasMatch() && !list->contains(value.toString()) && list->size() < kMaxPhones)
                    list->append(value.toString());
            }
        }
    }

    bool Grants::set(const QString& device, const QString& permission, bool on) {
        Said         next = m_now;
        QStringList& list = next.granted[device];
        list.removeAll(permission);
        if (on)
            list.append(permission);
        return save(next);
    }

    static void put(QStringList& phones, const QString& address, bool in) {
        phones.removeAll(address);
        if (in)
            phones.append(address);
        if (phones.size() > Grants::kMaxPhones)
            phones.removeFirst();
    }

    bool Grants::setCalls(const QString& address, bool on) {
        Said next = m_now;
        put(next.withoutCalls, address, !on);
        return save(next);
    }

    bool Grants::setAlerts(const QString& address, bool on) {
        Said next = m_now;
        put(next.alerts, address, on);
        return save(next);
    }

    bool Grants::setTexts(const QString& address, bool on) {
        Said next = m_now;
        put(next.texts, address, on);
        return save(next);
    }

    bool Grants::forget(const QString& device) {
        Said next = m_now;
        next.granted.remove(device);
        next.unconfirmed.removeAll(device);
        return save(next);
    }

    bool Grants::begin(const QString& device) {
        Said next = m_now;
        next.granted.remove(device);
        next.unconfirmed.removeAll(device);
        QStringList& list = next.granted[device];
        for (const Permission& p : permissions()) {
            if (p.kept && p.atPairing)
                list.append(p.id);
        }
        return save(next);
    }

    bool Grants::expect(const QString& device) {
        Said next = m_now;
        next.granted.remove(device);
        put(next.unconfirmed, device, true);
        return save(next);
    }

    bool Grants::waitOnlyFor(const QStringList& paired) {
        Said next = m_now;
        return next.unconfirmed.removeIf([&paired](const QString& device) { return !paired.contains(device); }) == 0 || save(next);
    }

    bool Grants::adopt(const QString& device, const PluginStates& recorded) {
        if (m_now.granted.contains(device) || unconfirmed(device))
            return true;
        Said         next = m_now;
        QStringList& list = next.granted[device];
        for (const Permission& p : permissions()) {
            // What is off at pairing is never on because of the engine's own file: it opens nearly everything by itself.
            if (p.kept && p.atPairing && std::all_of(p.plugins.cbegin(), p.plugins.cend(), [&recorded](const QString& plugin) { return recorded.value(plugin, true); }))
                list.append(p.id);
        }
        return save(next);
    }

    bool Grants::save(const Said& next) {
        if (next == m_now)
            return true;
        QJsonObject devices;
        for (auto it = next.granted.cbegin(); it != next.granted.cend(); ++it)
            devices.insert(it.key(), QJsonArray::fromStringList(it.value()));
        QDir().mkpath(QFileInfo(m_path).path());
        QSaveFile file(m_path);
        if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner))
            return false;
        const QByteArray text = QJsonDocument(QJsonObject{{QStringLiteral("version"), 1},
                                                          {QStringLiteral("granted"), devices},
                                                          {QStringLiteral("unconfirmed"), QJsonArray::fromStringList(next.unconfirmed)},
                                                          {QStringLiteral("withoutCalls"), QJsonArray::fromStringList(next.withoutCalls)},
                                                          {QStringLiteral("alerts"), QJsonArray::fromStringList(next.alerts)},
                                                          {QStringLiteral("texts"), QJsonArray::fromStringList(next.texts)}})
                                    .toJson();
        // All of it, or the file as it was: a disk that takes only a part of a text larger than Qt's buffer (16 KiB) makes write()
        // return the part and record no error, and commit() then puts the cut file in place of the whole one (stability audit
        // 2026-12-30, ST-F10, seen with Qt 6.12.1): every phone's permissions gone at the next start.
        if (file.write(text) != text.size()) {
            file.cancelWriting();
            return false;
        }
        if (!file.commit())
            return false;
        m_now = next;
        return true;
    }

} // namespace gf::connect
