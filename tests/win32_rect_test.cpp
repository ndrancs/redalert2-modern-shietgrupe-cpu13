// SPDX-License-Identifier: GPL-3.0-or-later
#include "ra2port/win32_port.hpp"

#include <cassert>

int main()
{
    RECT rect = {10, 20, 110, 70};
    assert(ra2port::offset_rect(&rect, -3, 8));
    assert(rect.left == 7 && rect.top == 28 && rect.right == 107 && rect.bottom == 78);
    assert(!ra2port::offset_rect(nullptr, 1, 1));
    return 0;
}
