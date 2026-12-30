// From a phone's JPEG to what a camera gives (apps/phone-camera/src/picture.cpp, ADR-0119).
#include "bounds.h"
#include "picture.h"

#include <gtest/gtest.h>

#include <QBuffer>
#include <QImageWriter>

#include <csignal>
#include <sys/time.h>

using namespace grassfield::phonecamera;

namespace {

QByteArray jpeg(const QSize &size, QColor color)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(color);
    QBuffer out;
    out.open(QIODevice::WriteOnly);
    image.save(&out, "jpeg", 95);
    return out.data();
}

// The point at x, y: its light, and the two colours it shares with its neighbour.
void near(const QByteArray &picture, int x, int y, int light, int blue, int red)
{
    const auto *at = reinterpret_cast<const uchar *>(picture.constData()) + (y * limits::kWidth + (x & ~1)) * 2;
    EXPECT_NEAR(at[(x & 1) * 2], light, 3) << x << "," << y;
    EXPECT_NEAR(at[1], blue, 3);
    EXPECT_NEAR(at[3], red, 3);
}

} // namespace

TEST(Picture, ItsColours)
{
    // BT.601, as webcams give theirs.
    near(cameraPicture(readPicture(jpeg({1280, 720}, Qt::white), 1920)), 640, 360, 235, 128, 128);
    near(cameraPicture(readPicture(jpeg({1280, 720}, Qt::red), 1920)), 641, 360, 82, 90, 240);
    near(cameraPicture(readPicture(jpeg({1280, 720}, Qt::blue), 1920)), 3, 719, 41, 240, 110);
    EXPECT_EQ(blackPicture().size(), cameraBytes());
    near(blackPicture(), 5, 5, 16, 128, 128);
}

TEST(Picture, WholeInItsFrame)
{
    // A phone held upright: black on both sides, nothing cut.
    const QByteArray upright = cameraPicture(readPicture(jpeg({720, 1280}, Qt::white), 1920));
    ASSERT_EQ(upright.size(), cameraBytes());
    near(upright, 10, 360, 16, 128, 128);
    near(upright, 640, 10, 235, 128, 128);
    near(upright, 1270, 360, 16, 128, 128);
    // A smaller one is made to fill it.
    near(cameraPicture(readPicture(jpeg({640, 360}, Qt::white), 1920)), 2, 2, 235, 128, 128);
}

TEST(Picture, WhatIsNotOne)
{
    const QByteArray good = jpeg({64, 48}, Qt::green);
    EXPECT_FALSE(readPicture(good, 64).isNull());
    EXPECT_TRUE(readPicture(good, 63).isNull());
    EXPECT_TRUE(readPicture({}, 64).isNull());
    EXPECT_TRUE(readPicture("\x89PNG\r\n\x1a\n", 64).isNull());
    EXPECT_TRUE(readPicture("\xff\xd8\xff", 64).isNull());
    // A size out of all proportion, said in the head of a small file: not decoded.
    QByteArray huge = good;
    const qsizetype size = huge.indexOf("\xff\xc0");
    ASSERT_GT(size, 0);
    huge.replace(size + 5, 4, "\xff\xff\xff\xff");
    EXPECT_TRUE(readPicture(huge, 1920).isNull());
    // Cut or spoiled anywhere: read or refused, never more.
    for (qsizetype i = 0; i < good.size(); i += 7) {
        readPicture(good.first(i), 64);
        QByteArray spoiled = good;
        spoiled[i] = char(spoiled.at(i) ^ 0x5a);
        readPicture(spoiled, 64);
    }
}

// A small file can hold thousands of scans, each of which goes over the whole picture again.
TEST(Picture, SoManyScans)
{
    QImage image(QSize(64, 48), QImage::Format_RGB32);
    image.fill(Qt::green);
    QBuffer out;
    QImageWriter writer(&out, "jpeg");
    writer.setProgressiveScanWrite(true);
    ASSERT_TRUE(writer.write(image));
    QByteArray scans = out.data();
    ASSERT_GT(scans.count("\xff\xda"), 1);
    EXPECT_FALSE(readPicture(scans, 64).isNull());
    // Its last scan, again and again.
    const QByteArray last = scans.mid(scans.lastIndexOf("\xff\xda")).chopped(2);
    while (scans.count("\xff\xda") < limits::kScans)
        scans.insert(scans.size() - 2, last);
    EXPECT_FALSE(readPicture(scans, 64).isNull());
    scans.insert(scans.size() - 2, last);
    EXPECT_TRUE(readPicture(scans, 64).isNull());
}

TEST(PictureDeathTest, TheProcessorsTimeIsBounded)
{
    EXPECT_EXIT(
        {
            const ProcessorBound bound(1);
            for (volatile unsigned n = 0;; n = n + 1) {}
        },
        testing::KilledBySignal(SIGPROF), "");
    {
        const ProcessorBound bound(1);
    }
    itimerval left{};
    ::getitimer(ITIMER_PROF, &left);
    EXPECT_EQ(left.it_value.tv_sec + left.it_value.tv_usec, 0);
}
