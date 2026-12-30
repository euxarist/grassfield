// The format of KeePass, version 4 (KDBX 4.0 and 4.1), read and written (docs/specs/passwords.md section "The file"; ADR-0120): the header, the key
// made from the file's password, the authenticated blocks, the compression and the XML. What the XML means is in kdbxentries.h.
// The file comes from other programs and other places: its header is read within bounds, nothing past the header is looked at before its code is
// checked, and everything that is read is kept, so that it is written back.
#pragma once

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>

#include <memory>
#include <vector>

namespace passwords::kdbx {

// Past these a file is refused.
constexpr qint64 kMaxFile = 64 * 1024 * 1024;
constexpr qint64 kMaxInner = 128 * 1024 * 1024; // unpacked, attachments included
constexpr qint64 kMaxXml = 64 * 1024 * 1024;
constexpr int kMaxNodes = 2 * 1000 * 1000;
constexpr int kMaxDepth = 64;
constexpr quint64 kMaxMemory = 512ull * 1024 * 1024; // of the key's function, bytes
constexpr quint64 kMaxWork = 32ull * 1024 * 1024 * 1024; // its memory times its passes
constexpr quint64 kMaxRounds = 100ull * 1000 * 1000; // of the older one (AES)
constexpr quint32 kMaxLanes = 64;

enum class Error {
    None,
    NotKdbx, // another kind of file
    Older, // KDBX 3 and before
    Unsupported, // a cipher or a function that is not here, or a later version
    TooHeavy, // its key asks for more memory or time than the bounds
    TooBig,
    Password, // the password, or a key file that this app does not have
    Damaged,
};

// One element of the XML. `text` is as it was read (an element that has others inside has none). A protected value is in clear in `secret`.
struct Node
{
    QString name;
    QList<QPair<QString, QString>> attributes;
    QString text;
    bool isProtected = false;
    QByteArray secret;
    std::vector<std::unique_ptr<Node>> children;

    Node() = default;
    explicit Node(const QString &name, const QString &text = QString())
        : name(name)
        , text(text)
    {
    }
    ~Node();
    Node(const Node &) = delete;
    Node &operator=(const Node &) = delete;

    std::unique_ptr<Node> clone() const;
    Node *child(QLatin1StringView name) const; // the first one, or nullptr
    QString value(QLatin1StringView name) const; // the text of the child, or ""
    Node *add(std::unique_ptr<Node> node, int at = -1);
    Node *add(const QString &name, const QString &text = QString()) { return add(std::make_unique<Node>(name, text)); }
    // The child's text; the child is added when it is not there.
    void set(QLatin1StringView name, const QString &text);
};
bool same(const Node &a, const Node &b);

// The function that makes the key from the password.
struct Kdf
{
    enum Kind { Argon2d, Argon2id, Aes };
    Kind kind = Argon2id;
    QByteArray salt;
    quint64 memory = 64ull * 1024 * 1024; // bytes
    quint64 passes = 10; // or the rounds of Aes
    quint32 lanes = 2;
    quint32 version = 0x13;
    QByteArray secret, data; // two more inputs of Argon2 that the format has a place for
};

// An attachment, or what the header of the XML holds in its place: the flags and the bytes.
struct Binary
{
    quint8 flags = 0;
    QByteArray data;
};

class File
{
public:
    // Slow (the key's function): not on the thread of the window. nullptr with an error. `keys`: a file that is open, for a copy of it. Its key serves
    // when the copy has the same function and the same salt; a function that asks for more than the file's own is refused before it is computed.
    static std::unique_ptr<File> read(const QByteArray &bytes, const QByteArray &password, Error *error, const File *keys = nullptr);
    // A new one, with a group that has no entry. `now`: the date it has; 0, this moment.
    static std::unique_ptr<File> make(const QByteArray &password, const QString &name, const Kdf &kdf = {}, qint64 now = 0);
    ~File();

    // The whole file with a new key, or nothing when it could not be made. What was made is read again and compared before it is given.
    QByteArray write() const;

    // Something in it is not known here: it can be read, and is not to be written.
    bool readOnly() const { return m_readOnly; }

    std::unique_ptr<Node> root; // <KeePassFile>
    std::vector<Binary> binaries; // the attachments, in their order: the entries name them by their number

private:
    File() = default;
    bool parse(const QByteArray &bytes, Error *error);

    quint32 m_version = 0x00040000;
    QByteArray m_cipher;
    bool m_gzip = true;
    QByteArray m_kdf; // its parameters as they were read
    QList<QPair<quint8, QByteArray>> m_others; // the fields of the header that are kept as they are
    QByteArray m_key; // made by the function
    bool m_readOnly = false;
};

// The parameters of the function, as the header holds them; false: not known, or past a bound (`error` says which).
bool readKdf(const QByteArray &bytes, Kdf *kdf, Error *error);
QByteArray writeKdf(const Kdf &kdf);
// The key of the file's password; empty when it could not be made.
QByteArray makeKey(const Kdf &kdf, const QByteArray &password);

// The dates of the format: seconds since the year 1, in base64; the text of an older file is read too. In seconds since 1970; 0 when it is none.
qint64 readDate(const QString &text);
QString writeDate(qint64 seconds);

} // namespace passwords::kdbx
