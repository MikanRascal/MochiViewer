// #703 The login card's last-screen backdrop (ssnewuiloginblur.h has the image rules): a saved account's screen_last,
// prepared once per picture in a background thread (small, blurred in float, dithered) into
// the cache folder, so the card shows it with no per-frame blur and no banding.
#pragma once

#include <string>

namespace SSNewUILoginBackdrop
{
// The prepared picture for `screenLast` when it is ready; otherwise "" and its
// preparation starts (once per picture and change of the file).
std::string prepared(const std::string& screenLast);
// A preparation finished since the last call (the card's fields read the paths again).
bool poll();
}
