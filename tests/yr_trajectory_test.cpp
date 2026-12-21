// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for the projectile trajectory models:
//   yr/glue/yr_trajectory.hpp      -- the presentation shape (fraction of flight)
//   yr/glue/yr_trajectory_core.hpp -- the Phobos flight core (per-frame state,
//                                    leading, launch solutions, arrival, warhead hooks)
// CI compiles it with g++.
#include "../yr/glue/yr_trajectory.hpp"
#include "../yr/glue/yr_trajectory_core.hpp"
#include "../yr/glue/yr_trajectory_engine.hpp"

#include <cmath>
#include <cstdio>
#include <map>
#include <string>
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

#define CHECK_NEAR(actual, expected, tolerance)                                           \
    do {                                                                                 \
        double actual_ = (actual), expected_ = (expected), tolerance_ = (tolerance);      \
        if (!(std::fabs(actual_ - expected_) <= tolerance_)) {                            \
            std::fprintf(stderr, "FAIL %s:%d: %s = %.15f, expected %.15f (+/- %g)\n",      \
                         __FILE__, __LINE__, #actual, actual_, expected_, tolerance_);    \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

using namespace yr_ext;

double peak_of(Trajectory const &trajectory)
{
    double best = 0, best_at = 0;
    for (int i = 0; i <= 1000; ++i) {
        double t = i / 1000.0;
        double z = trajectory_at(trajectory, t, 0, 0, 100, 0).z;
        if (z > best) { best = z; best_at = t; }
    }
    return best_at;
}

// ---- the presentation shape (unchanged behaviour) ---------------------------------
void test_shape()
{
    Trajectory straight;
    straight.kind = Trajectory::Kind::Straight;
    Point3 middle = trajectory_at(straight, 0.5, 10, 20, 110, 220);
    CHECK(middle.x == 60 && middle.y == 120 && middle.z == 0);

    Trajectory parabola;
    parabola.kind = Trajectory::Kind::Parabola;
    parabola.height = 50;
    CHECK(trajectory_at(parabola, 0, 0, 0, 100, 0).z == 0);
    CHECK(trajectory_at(parabola, 1, 0, 0, 100, 0).z == 0);
    CHECK(std::fabs(trajectory_at(parabola, 0.5, 0, 0, 100, 0).z - 50) < 1e-9);
    CHECK(std::fabs(peak_of(parabola) - 0.5) < 0.01);

    Trajectory bombard;
    bombard.kind = Trajectory::Kind::Bombard;
    bombard.height = 50;
    CHECK(std::fabs(trajectory_at(bombard, 0, 0, 0, 100, 0).z) < 1e-9);
    CHECK(std::fabs(trajectory_at(bombard, 1, 0, 0, 100, 0).z) < 1e-9);
    // Its peak comes later than the parabola's (the shell climbs first).
    CHECK(peak_of(bombard) > peak_of(parabola) + 0.05);

    // t outside [0, 1] is clamped: the ends are the ends.
    CHECK(trajectory_at(parabola, -3, 0, 0, 100, 0).x == 0);
    CHECK(trajectory_at(parabola, 7, 0, 0, 100, 0).x == 100);
}

// ---- vector math ------------------------------------------------------------------
void test_vec3()
{
    CHECK((Vec3{3, 4, 0}.magnitude() == 5.0));
    CHECK((Vec3{1, 2, 2}.magnitude_squared() == 9.0));
    CHECK((Vec3{1, 2, 3}.dot(Vec3{4, 5, 6}) == 32.0));
    Vec3 cross = Vec3{1, 0, 0}.cross(Vec3{0, 1, 0});
    CHECK(cross.x == 0 && cross.y == 0 && cross.z == 1);
    CHECK((Vec3{1, 2, 3} + Vec3{4, 5, 6}).x == 5);
    CHECK((Vec3{4, 5, 6} - Vec3{1, 2, 3}).z == 3);
    CHECK((Vec3{1, 2, 3} * 2).y == 4);
    CHECK(with_speed(Vec3{0, 3, 4}, 10).magnitude() == 10);
    CHECK(with_speed(Vec3{}, 10).is_zero());
}

// ---- leading a moving target ------------------------------------------------------
void test_intercept()
{
    // A stationary target: the time is distance / speed exactly.
    Intercept still = solve_intercept(Vec3{0, 0, 0}, Vec3{100, 0, 0}, Vec3{}, 50);
    CHECK(still.valid);
    CHECK_NEAR(still.time, 2.0, 1e-12);
    CHECK_NEAR(still.aim.x, 100.0, 1e-12);

    // The target runs away along the line: 100 + 10t = 50t -> t = 2.5.
    Intercept along = solve_intercept(Vec3{0, 0, 0}, Vec3{100, 0, 0}, Vec3{10, 0, 0}, 50);
    CHECK(along.valid);
    CHECK_NEAR(along.time, 2.5, 1e-9);
    CHECK_NEAR(along.aim.x, 125.0, 1e-9);

    // A perpendicular crossing: |(100, 10t)| = 50t -> t = sqrt(10000 / 2400).
    Intercept crossing = solve_intercept(Vec3{0, 0, 0}, Vec3{100, 0, 0}, Vec3{0, 10, 0}, 50);
    CHECK(crossing.valid);
    CHECK_NEAR(crossing.time, std::sqrt(10000.0 / 2400.0), 1e-12);
    CHECK_NEAR(crossing.aim.y, 10.0 * crossing.time, 1e-12);
    // The solution is self-consistent: the aim point is exactly speed*t away.
    CHECK_NEAR((crossing.aim - Vec3{0, 0, 0}).magnitude(), 50 * crossing.time, 1e-9);
    // ... and it is where the target will be.
    CHECK_NEAR(crossing.aim.x, 100.0, 1e-12);

    // A target faster than the projectile and running away: no positive time.
    CHECK(!solve_intercept(Vec3{0, 0, 0}, Vec3{100, 0, 0}, Vec3{100, 0, 0}, 50).valid);
    // Zero speed can never catch anything.
    CHECK(!solve_intercept(Vec3{0, 0, 0}, Vec3{100, 0, 0}, Vec3{}, 0).valid);
    // The frame count is the truncation plus one (Phobos's +1 closing fudge).
    CHECK(intercept_frames(2.5) == 3);
    CHECK(intercept_frames(2.0) == 3);
    CHECK(intercept_frames(-1.0) == 0);
}

// ---- parabola launch solutions ----------------------------------------------------
void test_launch()
{
    Vec3 source{0, 0, 0};
    Vec3 target{100, 0, 0};
    BallisticShot shot;
    shot.gravity = 10;
    shot.speed = 50;
    shot.throw_height = 100;
    shot.launch_angle_deg = 45;

    // Speed mode: horizontal 50, vertical g*h/(2*speed) + g/2 = 10 + 5.
    shot.mode = FireMode::Speed;
    LaunchSolution speed = solve_launch(source, target, shot);
    CHECK(speed.valid);
    CHECK_NEAR(speed.velocity.x, 50.0, 1e-12);
    CHECK_NEAR(speed.velocity.y, 0.0, 1e-12);
    CHECK_NEAR(speed.velocity.z, 15.0, 1e-12);
    CHECK_NEAR(speed.meet_time, 2.0, 1e-12);

    // Height mode: peak exactly ThrowHeight above the source; the meet time is
    // the climb plus the fall: 2*sqrt(2H/g) for a level target.
    shot.mode = FireMode::Height;
    LaunchSolution height = solve_launch(source, target, shot);
    CHECK(height.valid);
    CHECK_NEAR(height.velocity.z, std::sqrt(2000.0) + 5.0, 1e-9);
    CHECK_NEAR(height.meet_time, 2.0 * std::sqrt(20.0), 1e-9);
    CHECK_NEAR(height.velocity.x, 100.0 / (2.0 * std::sqrt(20.0)), 1e-9);
    // (sqrt(2000) + g/2)^2 / 2g = 101.25 + sqrt(2000)/2: the +g/2 first-frame
    // offset lifts the real peak slightly above the nominal ThrowHeight.
    CHECK_NEAR(peak_height(height.velocity, 10, 0), 101.25 + std::sqrt(2000.0) / 2.0, 1e-9);

    // Angle mode: the analytic fixed-angle solve sqrt(g*h^2 / (2cos^2*theta*(h*tan-z))).
    CHECK_NEAR(solve_fixed_angle_speed(100, 0, 3.14159265358979323846 / 4, 10), std::sqrt(1000.0), 1e-9);
    CHECK(solve_fixed_angle_speed(100, 0, 3.14159265358979323846 / 4, 0) == -1.0);
    shot.mode = FireMode::Angle;
    LaunchSolution angle = solve_launch(source, target, shot);
    CHECK(angle.valid);
    CHECK_NEAR(angle.velocity.x, std::sqrt(1000.0) * std::cos(3.14159265358979323846 / 4), 1e-9);
    CHECK_NEAR(angle.velocity.z, std::sqrt(1000.0) * std::sin(3.14159265358979323846 / 4) + 5.0, 1e-9);

    // SpeedAndHeight: the fixed horizontal speed with the height's vertical speed.
    shot.mode = FireMode::SpeedAndHeight;
    LaunchSolution speed_height = solve_launch(source, target, shot);
    CHECK(speed_height.valid);
    CHECK_NEAR(speed_height.velocity.x, 50.0, 1e-12);
    CHECK_NEAR(speed_height.velocity.z, std::sqrt(2000.0) + 5.0, 1e-9);

    // HeightAndAngle: the angle only redistributes the horizontal speed.
    shot.mode = FireMode::HeightAndAngle;
    LaunchSolution height_angle = solve_launch(source, target, shot);
    CHECK(height_angle.valid);
    CHECK_NEAR(height_angle.velocity.z, std::sqrt(2000.0) + 5.0, 1e-9);
    CHECK_NEAR(height_angle.velocity.x, std::sqrt(2000.0), 1e-9);

    // SpeedAndAngle: tan(45) * speed vertical.
    shot.mode = FireMode::SpeedAndAngle;
    LaunchSolution speed_angle = solve_launch(source, target, shot);
    CHECK(speed_angle.valid);
    CHECK_NEAR(speed_angle.velocity.x, 50.0, 1e-12);
    CHECK_NEAR(speed_angle.velocity.z, 55.0, 1e-12);

    // No distance / no gravity: no shot.
    CHECK(!solve_launch(source, source, shot).valid);
    shot.gravity = 0;
    CHECK(!solve_launch(source, target, shot).valid);
    // A negative throw height can put the arc below the source: no shot.
    shot.gravity = 10;
    shot.mode = FireMode::Height;
    shot.throw_height = -100;
    CHECK(!solve_launch(source, target, shot).valid);
}

// ---- per-frame flight -------------------------------------------------------------
void test_advance()
{
    Vec3 position{0, 0, 0};
    Vec3 velocity{10, 0, 5};
    Vec3 target{25, 0, 0};
    FlightLimits limits;
    limits.detonation_distance = 1;

    StepResult step = advance(position, velocity, target, 1, true, limits);
    CHECK(position.x == 10 && position.z == 5);
    CHECK(velocity.z == 4);
    CHECK_NEAR(step.distance_to_target, std::sqrt(250.0), 1e-12);
    CHECK(!step.arrived);

    step = advance(position, velocity, target, 1, true, limits);
    CHECK(position.x == 20 && position.z == 9);
    CHECK(velocity.z == 3);
    CHECK_NEAR(step.distance_to_target, std::sqrt(106.0), 1e-12);

    // Close enough: the detonation distance decides (13 leptons away).
    limits.detonation_distance = 14;
    step = advance(position, velocity, target, 1, true, limits);
    CHECK(step.arrived);

    // The ground clamp: a position below the floor is put on it.
    Vec3 low{0, 0, 1};
    Vec3 falling{0, 0, -5};
    FlightLimits ground;
    ground.has_ground = true;
    ground.ground_z = 0;
    ground.detonation_distance = 1;
    step = advance(low, falling, Vec3{1000, 0, 0}, 0, false, ground);
    CHECK(low.z == 0);
    CHECK(step.hit_ground);
    CHECK(!step.arrived);
    // A ground-subject shell detonates on the floor.
    ground.subject_to_ground = true;
    step = advance(low, falling, Vec3{1000, 0, 0}, 0, false, ground);
    CHECK(step.arrived);

    // The ceiling clamp.
    Vec3 high{0, 0, 95};
    Vec3 rising{0, 0, 10};
    FlightLimits ceiling;
    ceiling.ceiling_z = 100;
    step = advance(high, rising, Vec3{0, 0, 1000}, 0, false, ceiling);
    CHECK(high.z == 100);
    CHECK(step.clamped_ceiling);
}

void test_peak_height()
{
    CHECK_NEAR(peak_height(Vec3{0, 0, std::sqrt(2000.0)}, 10, 0), 100.0, 1e-9);
    CHECK_NEAR(peak_height(Vec3{0, 0, std::sqrt(2000.0)}, 10, 50), 150.0, 1e-9);
    CHECK(peak_height(Vec3{0, 0, -1}, 10, 50) == 50.0);
    CHECK(peak_height(Vec3{0, 0, 10}, 0, 50) == 50.0);
}

// ---- bombard ---------------------------------------------------------------------
void test_bombard()
{
    Vec3 middle = bombard_middle(Vec3{0, 0, 0}, Vec3{100, 0, 0}, 1.0, 500);
    CHECK(middle.x == 100 && middle.y == 0 && middle.z == 500);
    middle = bombard_middle(Vec3{0, 0, 0}, Vec3{100, 200, 0}, 0.5, 500);
    CHECK(middle.x == 50 && middle.y == 100 && middle.z == 500);

    Vec3 fall = bombard_fall_velocity(Vec3{100, 0, 500}, Vec3{100, 0, 0}, 40);
    CHECK_NEAR(fall.x, 0, 1e-12);
    CHECK_NEAR(fall.y, 0, 1e-12);
    CHECK_NEAR(fall.z, -40, 1e-12);
    CHECK_NEAR(fall.magnitude(), 40, 1e-12);
}

// ---- early detonation -------------------------------------------------------------
void test_early_detonation()
{
    CHECK(detonation_angle_reached(Vec3{0, 0, -1}, 0));
    CHECK(!detonation_angle_reached(Vec3{0, 0, 1}, 0));
    CHECK(!detonation_angle_reached(Vec3{10, 0, 10}, 45)); // exactly tan(45): not shallower
    CHECK(detonation_angle_reached(Vec3{10, 0, 5}, 45));
    CHECK(!detonation_angle_reached(Vec3{10, 0, 5}, -90)); // the default: no angle check
    CHECK(detonation_angle_reached(Vec3{0, 0, 5}, 45));    // no horizontal motion
    CHECK(detonation_angle_reached(Vec3{0, 0, -5}, 0));

    CHECK(detonation_height_reached(Vec3{0, 0, 50}, Vec3{0, 0, 0}, Vec3{0, 0, -1}, 100));
    CHECK(!detonation_height_reached(Vec3{0, 0, 50}, Vec3{0, 0, 0}, Vec3{0, 0, 1}, 100));
    CHECK(!detonation_height_reached(Vec3{0, 0, 150}, Vec3{0, 0, 0}, Vec3{0, 0, -1}, 100));
    CHECK(!detonation_height_reached(Vec3{0, 0, 50}, Vec3{0, 0, 0}, Vec3{0, 0, -1}, -1));
}

// ---- warhead hooks ---------------------------------------------------------------
void test_warhead_hooks()
{
    // Edge attenuation interpolates from the first cell to the weapon's range.
    CHECK_NEAR(edge_damage_multiplier(0, 1000, 0.5), 1.0, 1e-12);
    CHECK_NEAR(edge_damage_multiplier(100, 1000, 0.5), 1.0, 1e-12);
    CHECK_NEAR(edge_damage_multiplier(256, 1000, 0.5), 1.0, 1e-12);
    CHECK_NEAR(edge_damage_multiplier(628, 1000, 0.5), 0.75, 1e-12);
    CHECK_NEAR(edge_damage_multiplier(1000, 1000, 0.5), 0.5, 1e-12);
    CHECK_NEAR(edge_damage_multiplier(1001, 1000, 0.5), 0.5, 1e-12);
    // A range not beyond one cell: no division by zero, the edge value applies.
    CHECK_NEAR(edge_damage_multiplier(100, 200, 0.25), 1.0, 1e-12);
    CHECK_NEAR(edge_damage_multiplier(250, 200, 0.25), 0.25, 1e-12);

    // Count attenuation keeps at least one point (with its sign), or nothing.
    CHECK(count_attenuate(100, 0.5) == 50);
    CHECK(count_attenuate(1, 0.5) == 1);
    CHECK(count_attenuate(-1, 0.5) == -1);
    CHECK(count_attenuate(0, 0.5) == 0);
    CHECK(count_attenuate(100, 0.0) == 0);
    CHECK(count_attenuate(100, 1.0) == 100);

    // The warhead profile is the Versus table plus the flags it implies.
    WarheadProfile profile;
    profile.versus.values = {0.0, 0.5, 2.0};
    CHECK(profile.multiplier(0) == 0.0);
    CHECK(!profile.flags(0).force_fire);
    CHECK(profile.multiplier(1) == 0.5);
    CHECK(profile.flags(1).force_fire && profile.flags(1).retaliate && profile.flags(1).passive_acquire);
    CHECK(profile.multiplier(5) == 1.0); // missing: neutral
    CHECK(profile.flags(5).passive_acquire);
}

// ---- the per-bullet engine layer --------------------------------------------------
// An INI section as the host reads it: "Section.Key" -> value.
struct MapIni : IniSource {
    std::map<std::string, std::string> values;
    std::string read(std::string const &section, std::string const &key) const override
    {
        auto found = values.find(section + "." + key);
        return found == values.end() ? std::string() : found->second;
    }
    std::vector<std::string> entries(std::string const &) const override { return {}; }
};

void test_trajectory_type()
{
    MapIni ini;
    CHECK(!read_trajectory_type(ini, "120MM").enabled);   // no Trajectory= at all

    ini.values["120MM.Trajectory"] = "Meteor";            // unknown / unsupported trajectory stays disabled
    CHECK(!read_trajectory_type(ini, "120MM").enabled);

    ini.values["120MM.Trajectory"] = "Bombard";           // now supported
    TrajectoryType bomb = read_trajectory_type(ini, "120MM");
    CHECK(bomb.enabled && bomb.kind == TrajectoryKind::Bombard);

    ini.values["120MM.Trajectory"] = "Parabola";          // now supported
    TrajectoryType para = read_trajectory_type(ini, "120MM");
    CHECK(para.enabled && para.kind == TrajectoryKind::Parabola);

    ini.values["120MM.Trajectory"] = "straight";          // case-insensitive, as Phobos
    TrajectoryType plain = read_trajectory_type(ini, "120MM");
    CHECK(plain.enabled);
    CHECK_NEAR(plain.speed, 100.0, 1e-12);
    CHECK_NEAR(plain.detonation_distance, 102.0, 1e-12);
    CHECK(!plain.lead);
    CHECK(!plain.pass_through);

    ini.values["120MM.Trajectory.Speed"] = "0";           // clamped to >= 0.001
    CHECK_NEAR(read_trajectory_type(ini, "120MM").speed, 0.001, 1e-12);
    ini.values["120MM.Trajectory.Speed"] = "250";
    ini.values["120MM.Trajectory.Straight.DetonationDistance"] = "40";
    ini.values["120MM.Trajectory.Straight.LeadTimeCalculate"] = "yes";
    ini.values["120MM.Trajectory.Straight.PassThrough"] = "true";
    TrajectoryType read = read_trajectory_type(ini, "120MM");
    CHECK_NEAR(read.speed, 250.0, 1e-12);
    CHECK_NEAR(read.detonation_distance, 40.0, 1e-12);
    CHECK(read.lead);
    CHECK(read.pass_through);
}

void test_trajectory_launch()
{
    TrajectoryState state;
    state.type.enabled = true;
    state.type.speed = 50;
    Vec3 velocity;
    trajectory_launch(state, Vec3{0, 0, 0}, Vec3{100, 0, 0}, false, velocity);
    CHECK_NEAR(velocity.x, 50.0, 1e-12);
    CHECK_NEAR(velocity.y, 0.0, 1e-12);
    CHECK_NEAR(velocity.z, 0.0, 1e-12);
    CHECK_NEAR(state.remaining_distance, 150.0, 1e-12);   // distance + speed
    CHECK(!state.lead_pending);

    // The direction is the full 3D source->target, normalized to the speed.
    trajectory_launch(state, Vec3{0, 0, 0}, Vec3{0, 0, 100}, false, velocity);
    CHECK_NEAR(velocity.z, 50.0, 1e-12);
    CHECK_NEAR(velocity.magnitude(), 50.0, 1e-12);

    // Leading needs a moving (foot) target to estimate from; a static one does not.
    state.type.lead = true;
    trajectory_launch(state, Vec3{0, 0, 0}, Vec3{100, 0, 0}, true, velocity);
    CHECK(state.lead_pending);
    trajectory_launch(state, Vec3{0, 0, 0}, Vec3{100, 0, 0}, false, velocity);
    CHECK(!state.lead_pending);
}

void test_trajectory_update()
{
    TrajectoryState state;
    state.type.enabled = true;
    state.type.speed = 50;
    Vec3 velocity;
    trajectory_launch(state, Vec3{0, 0, 0}, Vec3{1000, 0, 0}, false, velocity);

    // Gravity is added back for the engine's own subtraction: the move nets the
    // same straight line every frame (and the committed velocity is the base one).
    TrajectoryStep step = trajectory_update(state, Vec3{0, 0, 0}, Vec3{1000, 0, 0}, velocity, 6);
    CHECK(!step.detonate);
    CHECK(!step.reaimed);
    CHECK_NEAR(step.velocity.z, 6.0, 1e-12);
    CHECK_NEAR(state.remaining_distance, 1000.0, 1e-12);
    step = trajectory_update(state, Vec3{50, 0, 0}, Vec3{1000, 0, 0}, Vec3{50, 0, 0}, 6);
    CHECK_NEAR(step.velocity.z, 6.0, 1e-12);   // never accumulates

    // Arrival by distance, before the remaining distance runs out.
    TrajectoryState near;
    near.type.enabled = true;
    near.type.speed = 50;
    near.type.detonation_distance = 50;
    trajectory_launch(near, Vec3{0, 0, 0}, Vec3{100, 0, 0}, false, velocity);
    CHECK(!trajectory_update(near, Vec3{0, 0, 0}, Vec3{100, 0, 0}, velocity, 0).detonate);
    CHECK(!trajectory_update(near, Vec3{50, 0, 0}, Vec3{100, 0, 0}, velocity, 0).detonate); // exactly 50
    CHECK(trajectory_update(near, Vec3{60, 0, 0}, Vec3{100, 0, 0}, velocity, 0).detonate);  // 40 < 50

    // The remaining-distance fuse detonates even when the target is never reached
    // (pass-through skips the distance check).
    TrajectoryState fuse;
    fuse.type.enabled = true;
    fuse.type.speed = 100;
    fuse.type.detonation_distance = 0;
    fuse.type.pass_through = true;
    trajectory_launch(fuse, Vec3{0, 0, 0}, Vec3{10, 0, 0}, false, velocity);
    CHECK(!trajectory_update(fuse, Vec3{0, 0, 0}, Vec3{10, 0, 0}, velocity, 0).detonate); // remaining 10
    CHECK(trajectory_update(fuse, Vec3{100, 0, 0}, Vec3{10, 0, 0}, velocity, 0).detonate); // remaining -90

    // The one-shot lead: the target moved 10 leptons in the frame since Unlimbo,
    // so the meet point is 137.5 (110 + 10t = 50t at t = 2.75), not the current 110.
    TrajectoryState lead;
    lead.type.enabled = true;
    lead.type.speed = 50;
    lead.type.lead = true;
    trajectory_launch(lead, Vec3{0, 0, 0}, Vec3{100, 0, 0}, true, velocity);
    TrajectoryStep aimed = trajectory_update(lead, Vec3{0, 0, 0}, Vec3{110, 0, 0}, velocity, 0);
    CHECK(aimed.reaimed);
    CHECK_NEAR(aimed.aim.x, 137.5, 1e-9);
    CHECK_NEAR(aimed.velocity.x, 50.0, 1e-9);
    CHECK_NEAR(aimed.velocity.magnitude(), 50.0, 1e-9);
    CHECK_NEAR(lead.target.x, 137.5, 1e-9);
    // Later frames do not re-aim at the moving target again.
    CHECK(!trajectory_update(lead, Vec3{50, 0, 0}, Vec3{120, 0, 0}, aimed.velocity, 0).reaimed);

    // A restore after a save load restarts the fuse from the saved fields and
    // never re-aims.
    TrajectoryType type;
    type.enabled = true;
    type.speed = 50;
    TrajectoryState restored = trajectory_restore(type, Vec3{10, 0, 0}, Vec3{1000, 0, 0});
    CHECK_NEAR(restored.remaining_distance, 990.0 + 50.0, 1e-9);
    CHECK(!restored.lead_pending);
    Vec3 restored_velocity{50, 0, 0};
    CHECK(!trajectory_update(restored, Vec3{10, 0, 0}, Vec3{1000, 0, 0}, restored_velocity, 0).reaimed);
}

}  // namespace

int main()
{
    test_shape();
    test_vec3();
    test_intercept();
    test_launch();
    test_advance();
    test_peak_height();
    test_bombard();
    test_early_detonation();
    test_warhead_hooks();
    test_trajectory_type();
    test_trajectory_launch();
    test_trajectory_update();

    if (failures) {
        std::fprintf(stderr, "trajectory: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("trajectory: all checks passed\n");
    return 0;
}
