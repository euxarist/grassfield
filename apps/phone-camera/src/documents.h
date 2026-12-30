#pragma once

// The pages a phone sends, and the files they become in Downloads (docs/specs/phone-camera.md, "Documents"). They wait in memory: nothing is
// written before the person asks for the document, and only there, under a name of ours, never over a file.

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QStringList>

#include <functional>

namespace grassfield::phonecamera {

// `name` as the beginning of a file's name: one line, no slash, no leading dot, 40 characters at most; "Scan" when nothing is left.
QString fileBeginning(const QString &name);

// The pages that are pictures as one PDF: a page of paper for each (A4, or Letter where that is the paper), standing or lying as the picture
// does. Empty when it could not be made.
QByteArray pdfOf(const QList<QByteArray> &pictures, bool letter);

// `bytes` in a new file of `folder`: `name` + `suffix`, or with " (2)", " (3)"… when it is taken. Its name; "" when it could not be written, or
// would leave less than limits::kFreeBytes on the disk.
QString writeNew(const QString &folder, const QString &name, const QString &suffix, const QByteArray &bytes);

class Documents {
public:
    Documents(const QString &folder, const QString &beginning) : m_folder(folder), m_beginning(fileBeginning(beginning)) {}

    enum class Taken { Yes, NotRead, Full };
    // A page: a photo, kept as a JPEG made here from what was read (what else was in it, the place it was taken, goes), or a PDF of the phone's.
    Taken add(const QByteArray &bytes, bool pdf);
    int pages() const { return int(m_pages.size()); }
    void clear();

    // Writes the pages and forgets them: the pictures as one PDF, or each as a file; a PDF of the phone's as it is. The names of the files in the
    // folder, in their order. The pages that could not be written stay.
    QStringList finish(bool asPictures, const QDateTime &now);

private:
    struct Page {
        QByteArray bytes;
        bool pdf;
    };
    QString m_folder;
    QString m_beginning;
    QList<Page> m_pages;
    qint64 m_bytes = 0;
    // Since the program began (limits::kWrittenBytes, kWrittenFiles).
    qint64 m_writtenBytes = 0;
    int m_writtenFiles = 0;
};

} // namespace grassfield::phonecamera
