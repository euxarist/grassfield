#pragma once

#include <QRegularExpression>
#include <QString>
#include <QStringList>

namespace preview {

// Text and codes read in a picture (ADR-0045 OC-2, docs/specs/preview.md P13; the QR code of a one-time code: ADR-0125). One recognition runs one allowlisted
// tool, found at use time, with fixed arguments, never through a shell; the image reaches it on its standard input as a grey PGM that the app decoded itself (EXIF
// orientation applied, at most kRecognitionMaxSide per side), never as a path: the tool never parses the file, and the boxes it answers are in the pixels that
// Preview shows.
constexpr int kRecognitionMaxSide = 4096;                 // px per side of the picture handed to the tools (P5: 8192 kept
                                                          // tesseract on a 64 MP page for seconds; 4096 still reads body text)
constexpr int kRecognitionTimeoutMs = 60000;              // a tool still running then is killed
constexpr qint64 kRecognitionOutputMax = 4 * 1024 * 1024; // bytes of standard output; more is a failure
struct Recognition {
    QString program;       // empty: the request is refused
    QStringList arguments;
    bool image = false;    // the tool reads the image on its standard input
};
// "languages": `tesseract --list-langs`. "text": tesseract's TSV word boxes (Omarchy's omarchy-capture-text options --oem 1
// and --dpi 300, a whole page's segmentation --psm 3) in `languages`, tesseract's -l value: one to four language names
// ([A-Za-z0-9_], at most 32 characters each) joined by '+'. "qr": zbarimg with QR codes only (omarchy-capture-qr's -q
// -Sdisable -Sqrcode.enable: the other symbologies false-positive on screen content), each code as "QR-Code:<data>". It is asked for the text on its
// output and nothing else (--nodbus), and told the form of what it is given (pgm:), which it then reads as it comes. Anything else is refused.
// The tools' options follow Omarchy 4.0.6 (basecamp/omarchy@237f1b4, MIT, Copyright (c) David Heinemeier Hansson; pinned in
// docs/upstream/omarchy.lock): omarchy-capture-text's tesseract `--oem 1 --dpi 300`, omarchy-capture-qr's zbarimg
// `-q -Sdisable -Sqrcode.enable` reading standard input (QR only: other symbologies false-positive on screen content).
inline Recognition recognitionCommand(const QString &tool, const QString &languages)
{
    Recognition out;
    if (tool == QLatin1String("languages")) {
        out.program = QStringLiteral("tesseract");
        out.arguments = {QStringLiteral("--list-langs")};
    } else if (tool == QLatin1String("text")) {
        static const QRegularExpression names(QStringLiteral("^[A-Za-z0-9_]{1,32}(\\+[A-Za-z0-9_]{1,32}){0,3}$"));
        if (!names.match(languages).hasMatch())
            return {};
        out.program = QStringLiteral("tesseract");
        // `stdin stdout`: the image on the standard input, the answer on the standard output; `tsv` is tesseract's own
        // configuration file that writes the word boxes.
        out.arguments = {QStringLiteral("stdin"), QStringLiteral("stdout"), QStringLiteral("--oem"), QStringLiteral("1"),
                         QStringLiteral("--psm"), QStringLiteral("3"), QStringLiteral("--dpi"), QStringLiteral("300"),
                         QStringLiteral("-l"), languages, QStringLiteral("tsv")};
        out.image = true;
    } else if (tool == QLatin1String("qr")) {
        out.program = QStringLiteral("zbarimg");
        out.arguments = {QStringLiteral("-q"), QStringLiteral("--nodbus"), QStringLiteral("-Sdisable"), QStringLiteral("-Sqrcode.enable"), QStringLiteral("pgm:-")};
        out.image = true;
    }
    return out;
}

} // namespace preview
