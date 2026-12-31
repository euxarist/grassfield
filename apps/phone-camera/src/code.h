#pragma once

// The QR code of an address, made by qrencode as Wi-Fi's Share Network… has it (Omarchy's omarchy-network-qr), drawn by Grassfield.Ui's QrCode.

#include <QString>
#include <QStringList>

namespace grassfield::phonecamera {

// What `qrencode -t ASCII` prints, two characters for a module, as rows of "0" and "1" (dark), its quiet zone with it. Empty when it is no code.
QStringList codeRows(const QByteArray &printed);

// The code of `text`, which reaches qrencode through its standard input. Empty when qrencode is not there or did not answer.
QStringList codeOf(const QByteArray &text);

} // namespace grassfield::phonecamera
