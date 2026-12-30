// The pages of a phone and their files in Downloads (apps/phone-camera/src/documents.cpp, ADR-0119).
#include "bounds.h"
#include "documents.h"
#include "picture.h"

#include <gtest/gtest.h>

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QTemporaryDir>

using namespace grassfield::phonecamera;

namespace {

const QDateTime kNow(QDate(2026, 12, 30), QTime(9, 5, 7));

QByteArray photo(int width, int height, Qt::GlobalColor color = Qt::darkGreen)
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(color);
    QBuffer out;
    out.open(QIODevice::WriteOnly);
    image.save(&out, "jpeg");
    return out.data();
}

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

TEST(Names, OfOurs)
{
    EXPECT_EQ(fileBeginning("Scan"), "Scan");
    EXPECT_EQ(fileBeginning("  Document  numérisé "), "Document numérisé");
    EXPECT_EQ(fileBeginning("../../etc/passwd"), "etcpasswd");
    EXPECT_EQ(fileBeginning("-rf\n"), "rf");
    EXPECT_EQ(fileBeginning("/"), "Scan");
    EXPECT_EQ(fileBeginning(""), "Scan");
    EXPECT_EQ(fileBeginning(QString(200, 'a')).size(), 40);
}

TEST(Files, NeverOverAnother)
{
    QTemporaryDir folder;
    EXPECT_EQ(writeNew(folder.path(), "Scan", ".pdf", "one"), "Scan.pdf");
    EXPECT_EQ(writeNew(folder.path(), "Scan", ".pdf", "two"), "Scan (2).pdf");
    // A link by our name, even to nowhere, is somebody's.
    ASSERT_TRUE(QFile::link("/nowhere/at/all", folder.filePath("Scan (3).pdf")));
    EXPECT_EQ(writeNew(folder.path(), "Scan", ".pdf", "three"), "Scan (4).pdf");
    EXPECT_EQ(read(folder.filePath("Scan.pdf")), "one");
    EXPECT_EQ(read(folder.filePath("Scan (2).pdf")), "two");
    EXPECT_EQ(read(folder.filePath("Scan (4).pdf")), "three");
    EXPECT_EQ(writeNew(folder.filePath("none"), "Scan", ".pdf", "x"), "");
}

TEST(Pages, WhatIsNotOne)
{
    QTemporaryDir folder;
    Documents documents(folder.path(), "Scan");
    EXPECT_EQ(documents.add("", false), Documents::Taken::NotRead);
    EXPECT_EQ(documents.add("<svg/>", false), Documents::Taken::NotRead);
    EXPECT_EQ(documents.add(photo(40, 30).first(80), false), Documents::Taken::NotRead);
    EXPECT_EQ(documents.add("GIF89a", false), Documents::Taken::NotRead);
    EXPECT_EQ(documents.add("#!/bin/sh", true), Documents::Taken::NotRead);
    EXPECT_EQ(documents.add(photo(40, 30), true), Documents::Taken::NotRead);
    EXPECT_EQ(documents.pages(), 0);
    EXPECT_TRUE(documents.finish(false, kNow).isEmpty());
    EXPECT_TRUE(QDir(folder.path()).isEmpty());
}

TEST(Pages, AsOnePdf)
{
    QTemporaryDir folder;
    Documents documents(folder.path(), "Scan");
    ASSERT_EQ(documents.add(photo(600, 800), false), Documents::Taken::Yes);
    ASSERT_EQ(documents.add(photo(800, 600), false), Documents::Taken::Yes);
    ASSERT_EQ(documents.add("%PDF-1.7 of the phone", true), Documents::Taken::Yes);
    EXPECT_EQ(documents.pages(), 3);
    const QStringList files = documents.finish(false, kNow);
    ASSERT_EQ(files, QStringList({folder.filePath("Scan 2026-12-30 09.05.07.pdf"), folder.filePath("Scan 2026-12-30 09.05.07 (2).pdf")}));
    EXPECT_EQ(documents.pages(), 0);
    const QByteArray pdf = read(files.first());
    EXPECT_TRUE(pdf.startsWith("%PDF-"));
    EXPECT_TRUE(pdf.contains("/Count 2"));
    EXPECT_EQ(read(files.last()), "%PDF-1.7 of the phone");
}

TEST(Pages, AsPictures)
{
    QTemporaryDir folder;
    Documents documents(folder.path(), "Scan");
    documents.add(photo(60, 80), false);
    documents.add(photo(80, 60), false);
    EXPECT_EQ(documents.finish(true, kNow), QStringList({folder.filePath("Scan 2026-12-30 09.05.07 01.jpg"), folder.filePath("Scan 2026-12-30 09.05.07 02.jpg")}));
    documents.add(photo(60, 80), false);
    EXPECT_EQ(documents.finish(true, kNow), QStringList({folder.filePath("Scan 2026-12-30 09.05.07.jpg")}));
    EXPECT_EQ(readPicture(read(folder.filePath("Scan 2026-12-30 09.05.07 02.jpg")), 100).size(), QSize(80, 60));
}

// Where a photo was taken is written in it (EXIF): it does not reach the file.
TEST(Pages, WithoutWhatIsWrittenInThePhoto)
{
    QByteArray exif = photo(60, 80);
    const QByteArray note = "Exif GPS 48.8566";
    QByteArray segment("\xff\xe1", 2);
    segment += char((note.size() + 2) >> 8);
    segment += char((note.size() + 2) & 0xff);
    exif.insert(2, segment + note);
    ASSERT_TRUE(exif.contains("GPS"));
    QTemporaryDir folder;
    Documents documents(folder.path(), "Scan");
    ASSERT_EQ(documents.add(exif, false), Documents::Taken::Yes);
    EXPECT_FALSE(read(documents.finish(true, kNow).value(0)).contains("GPS"));
}

TEST(Pages, Bounds)
{
    QTemporaryDir folder;
    Documents documents(folder.path(), "Scan");
    EXPECT_EQ(documents.add(photo(limits::kPictureSide + 1, 10), false), Documents::Taken::NotRead);
    const QByteArray big = "%PDF-" + QByteArray(limits::kPdfBytes - 5, 'x');
    for (int i = 0; i < limits::kPagesBytes / limits::kPdfBytes; ++i)
        EXPECT_EQ(documents.add(big, true), Documents::Taken::Yes);
    EXPECT_EQ(documents.add(big, true), Documents::Taken::Full);
    documents.clear();
    for (int i = 0; i < limits::kPages; ++i)
        ASSERT_EQ(documents.add("%PDF-", true), Documents::Taken::Yes);
    EXPECT_EQ(documents.add("%PDF-", true), Documents::Taken::Full);
}

// The disk is full, the folder went away: the pages are still there for another time.
TEST(Pages, StayWhenTheyCannotBeWritten)
{
    Documents documents("/proc/nothing", "Scan");
    documents.add(photo(60, 80), false);
    EXPECT_TRUE(documents.finish(false, kNow).isEmpty());
    EXPECT_EQ(documents.pages(), 1);
}
