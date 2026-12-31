#pragma once

// Reading what another program sent over D-Bus. QtDBus hands a container (a{sv}, a{sa{sv}}, a structure) over as a QDBusArgument that
// is read on demand, and qdbus_cast reads it as the type the READER names, without a look at what the SENDER put there: libdbus then
// walks a value of another type, which is a segmentation fault (an a{ss} or an a(si) read as a{sv}: stability audit ST-B02, seen on the
// menu bridge). So nothing that came over the bus is cast in this program but through here: the signature first.

#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QMap>
#include <QMetaType>
#include <QString>
#include <QVariant>
#include <QVariantMap>

#include <optional>

namespace gf::connect::wire {

    // `value` as a T: when it is one already, or when it is an argument off the wire whose signature is exactly `signature`. nullopt
    // for anything else.
    template <typename T> std::optional<T> castOf(const QVariant& value, const char* signature) {
        if (value.metaType() == QMetaType::fromType<QDBusArgument>()) {
            const auto argument = value.value<QDBusArgument>();
            if (argument.currentSignature() != QLatin1String(signature))
                return std::nullopt;
            return qdbus_cast<T>(argument);
        }
        if (value.metaType() == QMetaType::fromType<T>())
            return value.value<T>();
        return std::nullopt;
    }

    // An a{sv} (the properties of an object, the options of a call); empty for anything else.
    inline QVariantMap mapOf(const QVariant& value) { return castOf<QVariantMap>(value, "a{sv}").value_or(QVariantMap()); }

    // An a{sa{sv}} (the interfaces of an object and their properties, of ObjectManager); empty for anything else.
    inline QMap<QString, QVariantMap> interfacesOf(const QVariant& value) { return castOf<QMap<QString, QVariantMap>>(value, "a{sa{sv}}").value_or(QMap<QString, QVariantMap>()); }

} // namespace gf::connect::wire
