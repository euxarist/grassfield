#pragma once

// What a phone may send and for how long (docs/specs/phone-camera.md, "Limits"): every bound of grassfield-phone-camera is here.

#include <QtGlobal>

namespace grassfield::phonecamera::limits {

// The code on the screen: how long it waits for a phone.
inline constexpr qint64 kInviteMs = 5 * 60 * 1000;
// A phone that says nothing: as a camera (it was locked, or went away), and with documents (its own scanner is in front of the page).
inline constexpr qint64 kSilentCameraMs = 2 * 60 * 1000;
inline constexpr qint64 kSilentDocumentsMs = 10 * 60 * 1000;
// Whatever happens, one start of the program ends.
inline constexpr qint64 kLongestMs = 12 * 60 * 60 * 1000;
// Without a picture for this time the apps get a black one, and the shell is told.
inline constexpr qint64 kPausedMs = 2500;

// A request's head, and the time for it; a request's body, and the time for it.
inline constexpr qsizetype kHead = 8 * 1024;
inline constexpr int kHeaders = 64;
inline constexpr int kHeadMs = 10 * 1000;
inline constexpr int kIdleMs = 60 * 1000;
inline constexpr int kFrameMs = 10 * 1000;
inline constexpr int kPageMs = 2 * 60 * 1000;

// The connections, together and of one address: a browser opens six at most to one server. The greeting is TLS's.
inline constexpr int kConnections = 32;
inline constexpr int kOfOneAddress = 8;
inline constexpr int kGreetingMs = 5 * 1000;
// The bodies that are being received, together.
inline constexpr qint64 kReceiving = 48 * 1024 * 1024;

// A picture of the camera.
inline constexpr qint64 kFrameBytes = 1536 * 1024;
inline constexpr int kFrameSide = 1920;
// A page of a document: a photo, already made smaller by the page, or a PDF made by the phone.
inline constexpr qint64 kPictureBytes = 12 * 1024 * 1024;
inline constexpr int kPictureSide = 4096;
inline constexpr qint64 kPdfBytes = 40 * 1024 * 1024;
inline constexpr int kPages = 50;
inline constexpr qint64 kPagesBytes = 150 * 1024 * 1024;
// The scans of a JPEG: a camera's has one, a progressive one about ten. And the processor's time for reading it.
inline constexpr int kScans = 32;
inline constexpr int kReadingSeconds = 10;

// What one start of the program writes in Downloads, and what it leaves free there.
inline constexpr qint64 kWrittenBytes = 2LL * 1024 * 1024 * 1024;
inline constexpr int kWrittenFiles = 500;
inline constexpr qint64 kFreeBytes = 256 * 1024 * 1024;

// The picture the apps get.
inline constexpr int kWidth = 1280;
inline constexpr int kHeight = 720;
inline constexpr int kFps = 30;

} // namespace grassfield::phonecamera::limits
