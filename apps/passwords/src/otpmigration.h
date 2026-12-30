// The code that Google Authenticator shows to move its accounts elsewhere (ADR-0121): one address, otpauth-migration://offline?data=…, with several keys in it.
// Its form is known from what the app writes, not from a document of its maker: whatever is not understood is refused, and nothing is guessed.
#pragma once

#include "csv.h"

namespace passwords {

constexpr int kMaxMigration = 100; // accounts; the app puts ten in one code

struct Migration
{
    // The accounts, each with its code alone, as a file of passwords has them (csv.h). An error: "text".
    CsvLogins found;
    // The app shows several codes for many accounts: this one, from 1, and how many there are.
    int part = 1;
    int parts = 1;
};

bool isMigration(const QString &text);
Migration readMigration(const QString &text);

} // namespace passwords
