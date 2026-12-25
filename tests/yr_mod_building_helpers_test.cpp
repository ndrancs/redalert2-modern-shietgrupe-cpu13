// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include <cstring>

#include "../yr/glue/yr_mod_building_helpers.hpp"

int main()
{
    using namespace yr_mod_building;

    // is_custom_foundation_token
    assert(is_custom_foundation_token("Custom"));
    assert(is_custom_foundation_token("  custom \t"));
    assert(is_custom_foundation_token("CUSTOM"));
    assert(!is_custom_foundation_token("2x2"));
    assert(!is_custom_foundation_token(""));
    assert(!is_custom_foundation_token(nullptr));

    // clamp_foundation_dim
    assert(clamp_foundation_dim(-5) == 1);
    assert(clamp_foundation_dim(0) == 1);
    assert(clamp_foundation_dim(4) == 4);
    assert(clamp_foundation_dim(100) == 32);

    // parse_cell_pair
    int x = 0, y = 0;
    assert(parse_cell_pair("0,0", x, y) && x == 0 && y == 0);
    assert(parse_cell_pair(" -1 , 4 ", x, y) && x == -1 && y == 4);
    assert(parse_cell_pair("2,3", x, y) && x == 2 && y == 3);
    assert(!parse_cell_pair("", x, y));
    assert(!parse_cell_pair("1", x, y));
    assert(!parse_cell_pair("1,", x, y));
    assert(!parse_cell_pair("1,2,3", x, y));
    assert(!parse_cell_pair("abc,1", x, y));
    assert(!parse_cell_pair(nullptr, x, y));

    // generate_default_rect_cells (2x4 like Foehn Barracks FABARR)
    int occ_x[16], occ_y[16];
    int n = generate_default_rect_cells(2, 4, occ_x, occ_y, 16);
    assert(n == 8);
    assert(occ_x[0] == 0 && occ_y[0] == 0);
    assert(occ_x[1] == 1 && occ_y[1] == 0);
    assert(occ_x[7] == 1 && occ_y[7] == 3);

    // generate_perimeter_outline for 2x4 rect should produce 16 perimeter cells
    int out_x[32], out_y[32];
    int on = generate_perimeter_outline(occ_x, occ_y, n, out_x, out_y, 32);
    assert(on == 16);
    assert(contains_cell(out_x, out_y, on, -1, -1));
    assert(contains_cell(out_x, out_y, on, 2, 4));
    assert(!contains_cell(out_x, out_y, on, 0, 0));
    assert(!contains_cell(out_x, out_y, on, 1, 3));

    // substitute_theater_token
    char buf[64];
    assert(substitute_theater_token("foo~~~.pal", "TEM", buf, sizeof(buf)));
    assert(std::strcmp(buf, "fooTEM.pal") == 0);
    assert(substitute_theater_token("  unit~~~.pal ", "SNO", buf, sizeof(buf)));
    assert(std::strcmp(buf, "unitSNO.pal") == 0);
    assert(substitute_theater_token("custom.pal", "URB", buf, sizeof(buf)));
    assert(std::strcmp(buf, "custom.pal") == 0);
    assert(!substitute_theater_token("none", "TEM", buf, sizeof(buf)));
    assert(!substitute_theater_token("", "TEM", buf, sizeof(buf)));
    assert(!substitute_theater_token(nullptr, "TEM", buf, sizeof(buf)));

    std::puts("yr_mod_building_helpers_test: all checks passed");
    return 0;
}
