// What a site or a program wrote, made fit to be read in a window or a list: one line, bounded, with nothing invisible in it.
#pragma once

#include "passkey.h"

#include <QString>

namespace grassfield::passkeys {

inline constexpr qsizetype kLongestShown = 64;

// No control, no change of direction, no character without a form; runs of spaces are one; cut with an ellipsis.
QString shownText(const std::string &text, qsizetype longest = kLongestShown);
// How an account is written: the person's own name for it, else the site's ("ewa@example.org (Ewa)"). Empty when nobody named it.
QString accountLine(const Account &account);

} // namespace grassfield::passkeys
