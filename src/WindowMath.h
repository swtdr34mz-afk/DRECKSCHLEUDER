/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DROHNE) */
/* The window's size, worked out without JUCE (so the tests can check it): the first time at most the panel's own size
 * and about 70 % of the screen (a host's frame comes round it); after that as it was left (in the project, else the
 * size last used anywhere), but never larger than the screen. */
#pragma once
#include <algorithm>

namespace winmath
{
struct Scale { double start, most; };

/* panelW/H: the panel's size; screenW/H: the screen's usable area; kept: the project's size (keptSet: there is one);
 * last: the size last used in any project (<= 0: none yet) */
inline Scale start(double panelW, double panelH, double screenW, double screenH, bool keptSet, double kept, double last)
{
    const double first = std::min({1.0, 0.7 * screenW / panelW, 0.7 * screenH / panelH});
    const double most = std::max(0.4, std::min((screenW - 40.0) / panelW, (screenH - 90.0) / panelH));
    double s = keptSet ? kept : (last > 0.0 ? last : first);
    return {std::clamp(s, 0.35, most), most};
}
} // namespace winmath
