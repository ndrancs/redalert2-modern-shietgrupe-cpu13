// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_radsite.hpp (multi-type radiation fields).
// CI compiles it with g++.
#include "../yr/glue/yr_radsite.hpp"
#include "../yr/glue/yr_radsite_save.hpp"

#include <cstdio>
#include <vector>

namespace {

int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

using namespace yr_ext;

}  // namespace

int main()
{
    // Reach: spread cells * 256 + 128, as SetSpread does.
    CHECK(rad_spread_leptons(2) == 640);
    CHECK(rad_spread_leptons(0) == 128);

    // Falloff matches the original's (range - distance) / range * level.
    CHECK(rad_falloff(2, 0, 100) == 100);
    CHECK(rad_falloff(2, 320, 100) == 50);
    CHECK(rad_falloff(2, 640, 100) == 0);
    CHECK(rad_falloff(2, 641, 100) == 0);   // outside the range
    CHECK(rad_falloff(2, -5, 100) == 100);  // clamped by the range check only

    // Radiate truncates once, after the falloff.
    CHECK(rad_step(RadPhase::Radiate, 2, 320, 100, 10, 3) == 50);

    // Deactivate/Decrease divide by LevelSteps and multiply by the step count
    // *before* truncating: the falloff alone would give 19, the real value is
    // (int)(19.9 / 2 * 3) = 29.
    CHECK(rad_falloff(2, 576, 199) == 19);
    CHECK(rad_step(RadPhase::Deactivate, 2, 576, 199, 2, 3) == 29);
    CHECK(rad_step(RadPhase::Decrease, 2, 576, 199, 2, 3) == 29);
    CHECK(rad_step(RadPhase::Deactivate, 2, 576, 199, 0, 3) == 0);  // no division by zero

    // Applying a step: Radiate clamps at LevelMax, Deactivate subtracts and
    // floors at 0, Decrease assigns (it is not a subtraction).
    CHECK(rad_apply(RadPhase::Radiate, 10, 5, 12) == 12);
    CHECK(rad_apply(RadPhase::Radiate, 10, 5, 40) == 15);
    CHECK(rad_apply(RadPhase::Deactivate, 10, 5, 40) == 5);
    CHECK(rad_apply(RadPhase::Deactivate, 3, 5, 40) == 0);
    CHECK(rad_apply(RadPhase::Deactivate, 10, -5, 40) == 10);  // negative step never heals
    CHECK(rad_apply(RadPhase::Decrease, 10, 3, 40) == 3);
    CHECK(rad_apply(RadPhase::Decrease, 10, -3, 40) == 0);

    // Distribution: one type, two sites, capped at LevelMax with a damage
    // factor. The first site gets the whole cap, the second only the remainder.
    std::vector<RadTypeLimit> limits = {{10, 1.5}, {10, 1.0}};
    auto hits = rad_distribute({{0, 8}, {0, 6}}, limits);
    CHECK(hits.size() == 2);
    CHECK(hits[0].type == 0 && hits[0].damage == 12);  // min(8, 10) * 1.5
    CHECK(hits[1].type == 0 && hits[1].damage == 3);   // min(6, 2) * 1.5

    // Two types interleaved: grouped by first appearance, highest level first
    // inside a type, and each type capped independently.
    std::vector<RadTypeLimit> even = {{10, 1.0}, {10, 1.0}};
    hits = rad_distribute({{1, 5}, {0, 7}, {1, 9}}, even);
    CHECK(hits.size() == 3);
    CHECK(hits[0].type == 1 && hits[0].damage == 9);
    CHECK(hits[1].type == 1 && hits[1].damage == 1);  // remainder 1
    CHECK(hits[2].type == 0 && hits[2].damage == 7);

    // A type with LevelMax 0 still yields one (zero) hit, then stops: Phobos's
    // `level >= remain` break fires at once.
    hits = rad_distribute({{0, 5}, {0, 4}}, {{0, 0}, {0, 0}});
    CHECK(hits.size() == 1);
    CHECK(hits[0].damage == 0);

    // A factor of 0 gives zero damage but keeps the cap accounting.
    hits = rad_distribute({{0, 5}}, {{10, 0.0}});
    CHECK(hits.size() == 1);
    CHECK(hits[0].damage == 0);

    // A type index past the limit table reads as an all-zero limit.
    hits = rad_distribute({{7, 5}}, limits);
    CHECK(hits.size() == 1);
    CHECK(hits[0].damage == 0);

    // Non-positive contributions are dropped before grouping, as Phobos does.
    hits = rad_distribute({{0, 0}, {0, -3}, {1, 4}}, even);
    CHECK(hits.size() == 1);
    CHECK(hits[0].type == 1 && hits[0].damage == 4);

    // Per-site cell entries, as the host keeps them: Radiate adds (a new entry
    // is capped too), Deactivate subtracts, Decrease assigns, and an entry that
    // reaches 0 goes.
    std::vector<RadSiteLevel> levels;
    CHECK(rad_update_levels(levels, 7, 0, RadPhase::Radiate, 50, 10));
    CHECK(levels.size() == 1 && levels[0].site == 7 && levels[0].level == 10);
    CHECK(rad_update_levels(levels, 8, 1, RadPhase::Radiate, 9, 10));
    CHECK(levels.size() == 2 && levels[1].type == 1 && levels[1].level == 9);
    CHECK(rad_update_levels(levels, 7, 0, RadPhase::Radiate, 5, 10));
    CHECK(levels[0].level == 10);   // 10 + 5 capped at 10
    CHECK(rad_update_levels(levels, 7, 0, RadPhase::Deactivate, 4, 10));
    CHECK(levels[0].level == 6);
    CHECK(rad_update_levels(levels, 7, 0, RadPhase::Decrease, 3, 10));
    CHECK(levels[0].level == 3);    // assigned, not subtracted
    std::vector<RadContribution> from_levels = rad_contributions(levels);
    CHECK(from_levels.size() == 2 && from_levels[0].type == 0 && from_levels[0].level == 3);
    // Site 7's entry goes; site 8's stays.
    CHECK(rad_update_levels(levels, 7, 0, RadPhase::Deactivate, 99, 10));
    CHECK(levels.size() == 1 && levels[0].site == 8);
    // An update for a site that has no entry is a no-op (Deactivate/Decrease).
    CHECK(rad_update_levels(levels, 9, 0, RadPhase::Deactivate, 4, 10));
    CHECK(levels.size() == 1 && levels[0].level == 9);

    // RadSite persistence: the type name and per-cell levels round-trip, keyed
    // by stable ids and coordinates; a damaged stream is refused.
    SavedRadSites saved;
    saved.sites.push_back(SavedRadSite{7, "Hot", {SavedRadCell{3, 4, 12}, SavedRadCell{5, 6, 8}}});
    saved.sites.push_back(SavedRadSite{9, "Radiation", {}});
    std::vector<std::uint8_t> rad_stream;
    CHECK(encode_radsites(saved, rad_stream) == SaveError::none);
    SavedRadSites back;
    CHECK(decode_radsites(rad_stream, back) == SaveError::none);
    CHECK(back.sites.size() == 2 && back.sites[0].id == 7 && back.sites[0].type == "Hot");
    CHECK(back.sites[0].cells.size() == 2 && back.sites[0].cells[1].x == 5 && back.sites[0].cells[1].level == 8);
    CHECK(back.sites[1].id == 9 && back.sites[1].cells.empty());
    std::vector<std::uint8_t> corrupt = rad_stream;
    corrupt[corrupt.size() - 1] ^= 0xFF;
    CHECK(decode_radsites(corrupt, back) == SaveError::checksum);

    if (failures) {
        std::fprintf(stderr, "radsite: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("radsite: all checks passed\n");
    return 0;
}
