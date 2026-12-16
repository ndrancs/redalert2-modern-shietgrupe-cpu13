// SPDX-License-Identifier: GPL-3.0-or-later
// The flight core of the projectile trajectories (Phobos's Trajectory system at
// pin 6878a494): not a shape drawn between two points, but the per-frame state a
// bullet is actually moved by -- position, velocity, gravity, leading a moving
// target, arrival and ground checks -- plus the warhead hooks a trajectory needs.
// Pure C++ (no game headers), host-tested by tests/yr_trajectory_test.cpp.
//
// This is deliberately separate from yr_trajectory.hpp: that header is the
// presentation shape (a fraction-of-flight lerp with an arc), which is what the
// old model was; Phobos never moves a bullet along such a curve. The names and
// formulas below follow the pinned Phobos sources:
//   src/Ext/Bullet/Trajectories/PhobosTrajectory.{h,cpp}
//   src/Ext/Bullet/Trajectories/StraightTrajectory.cpp
//   src/Ext/Bullet/Trajectories/ParabolaTrajectory.cpp
//   src/Ext/Bullet/Trajectories/BombardTrajectory.cpp
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

#include "yr_warhead.hpp"

namespace yr_ext {

// ---- 3D vector ---------------------------------------------------------------------
// Game coordinates are leptons: X/Y on the map plane, Z up.
struct Vec3 {
    double x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}

    Vec3 operator+(Vec3 const &rhs) const { return Vec3{x + rhs.x, y + rhs.y, z + rhs.z}; }
    Vec3 operator-(Vec3 const &rhs) const { return Vec3{x - rhs.x, y - rhs.y, z - rhs.z}; }
    Vec3 operator-() const { return Vec3{-x, -y, -z}; }
    Vec3 operator*(double scale) const { return Vec3{x * scale, y * scale, z * scale}; }
    Vec3 operator/(double scale) const { return Vec3{x / scale, y / scale, z / scale}; }
    Vec3 &operator+=(Vec3 const &rhs) { x += rhs.x; y += rhs.y; z += rhs.z; return *this; }
    Vec3 &operator-=(Vec3 const &rhs) { x -= rhs.x; y -= rhs.y; z -= rhs.z; return *this; }
    Vec3 &operator*=(double scale) { x *= scale; y *= scale; z *= scale; return *this; }

    double dot(Vec3 const &rhs) const { return x * rhs.x + y * rhs.y + z * rhs.z; }
    Vec3 cross(Vec3 const &rhs) const
    {
        return Vec3{y * rhs.z - z * rhs.y, z * rhs.x - x * rhs.z, x * rhs.y - y * rhs.x};
    }
    double magnitude_squared() const { return dot(*this); }
    double magnitude() const { return std::sqrt(magnitude_squared()); }
    double horizontal_magnitude() const { return std::sqrt(x * x + y * y); }
    bool is_zero(double epsilon = 1e-10) const { return magnitude_squared() <= epsilon * epsilon; }
};

inline Vec3 operator*(double scale, Vec3 const &value) { return value * scale; }

// The same direction with the given length (0 when there is no direction).
inline Vec3 with_speed(Vec3 const &direction, double speed)
{
    double length = direction.magnitude();
    return length > 1e-10 ? direction * (speed / length) : Vec3{};
}

inline double clamp_value(double value, double low, double high)
{
    return value < low ? low : (value > high ? high : value);
}

// ---- leading a moving target -------------------------------------------------------
// Phobos records the target's position in Unlimbo (LastTargetCoord), then, one frame
// later, the target's real position, and solves |(target + targetVelocity*t) - source|
// = projectileSpeed*t (StraightTrajectory.cpp PrepareForOpenFire, BombardTrajectory.cpp
// CalculateBulletLeadTime). The quadratic form is the same computation without the
// integer truncation and the +1/+2 frame fudge of the original.
struct Intercept {
    bool valid = false;
    double time = 0;    // frames until the projectile meets the target
    Vec3 aim;           // target position at that time
};

inline Intercept solve_intercept(Vec3 source, Vec3 target, Vec3 target_velocity_per_frame, double projectile_speed)
{
    Intercept result;
    if (!(projectile_speed > 0.0)) return result;

    Vec3 offset = target - source;
    const double a = target_velocity_per_frame.magnitude_squared() - projectile_speed * projectile_speed;
    const double b = 2.0 * offset.dot(target_velocity_per_frame);
    const double c = offset.magnitude_squared();

    double time = -1.0;
    if (std::abs(a) < 1e-12) {
        if (std::abs(b) < 1e-12) return result;   // already at the same speed: no intercept
        time = -c / b;
    } else {
        const double discriminant = b * b - 4.0 * a * c;
        if (discriminant < 0.0) return result;
        const double root = std::sqrt(discriminant);
        const double first = (-b - root) / (2.0 * a);
        const double second = (-b + root) / (2.0 * a);
        if (first > 0.0 && second > 0.0) time = std::min(first, second);
        else if (first > 0.0) time = first;
        else if (second > 0.0) time = second;
    }
    if (!(time > 0.0) || !std::isfinite(time)) return result;

    result.valid = true;
    result.time = time;
    result.aim = target + target_velocity_per_frame * time;
    return result;
}

// The frame count Phobos fires at: truncation plus the +1/+2 closing fudge.
inline int intercept_frames(double time)
{
    return time > 0.0 ? static_cast<int>(time) + 1 : 0;
}

// ---- parabola launch solutions -----------------------------------------------------
// The six Trajectory.Parabola.OpenFireMode values (ParabolaTrajectory.h).
enum class FireMode { Speed, Height, Angle, SpeedAndHeight, HeightAndAngle, SpeedAndAngle };

struct BallisticShot {
    FireMode mode = FireMode::Speed;
    double speed = 100.0;          // Trajectory.Speed
    double throw_height = 600.0;   // Trajectory.Parabola.ThrowHeight
    double launch_angle_deg = 30.0; // Trajectory.Parabola.LaunchAngle
    double gravity = 6.0;          // BulletTypeExt::GetAdjustedGravity equivalent
};

struct LaunchSolution {
    bool valid = false;
    Vec3 velocity;
    double meet_time = 0;
};

// sqrt(g*x^2 / (2*cos^2(theta)*(x*tan(theta) - z))), the analytic fixed-angle solve
// (ParabolaTrajectory.cpp SolveFixedAngleVelocity).
inline double solve_fixed_angle_speed(double horizontal_distance, double vertical_offset, double radian, double gravity)
{
    constexpr double epsilon = 1e-6;
    if (gravity <= epsilon) return -1.0;
    const double cos_theta = std::cos(radian);
    if (std::abs(cos_theta) < epsilon) return -1.0;
    const double trajectory_term = horizontal_distance * std::tan(radian) - vertical_offset;
    if (trajectory_term <= epsilon) return -1.0;
    const double speed_squared =
        (gravity * horizontal_distance * horizontal_distance) / (2.0 * cos_theta * cos_theta * trajectory_term);
    if (speed_squared <= 0.0 || !std::isfinite(speed_squared)) return -1.0;
    return std::sqrt(speed_squared);
}

// The launch velocity of one shot, without leading (CalculateBulletVelocityRightNow):
// the +g/2 at the end offsets the gravity the engine applies on the first update.
inline LaunchSolution solve_launch(Vec3 source, Vec3 target, BallisticShot const &shot)
{
    LaunchSolution result;
    const double gravity = shot.gravity;
    Vec3 offset = target - source;
    const double distance = offset.magnitude();
    const double horizontal = offset.horizontal_magnitude();
    if (distance <= 1e-10 || gravity <= 1e-10) return result;

    const double pi = 3.14159265358979323846;
    double radian = shot.launch_angle_deg * pi / 180.0;
    double vx = 0, vy = 0, vz = 0;
    double meet_time = 0;

    switch (shot.mode) {
    case FireMode::Speed: {
        const double mult = horizontal > 1e-10 ? shot.speed / horizontal : 1.0;
        vx = offset.x * mult;
        vy = offset.y * mult;
        vz = offset.z * mult + (gravity * horizontal) / (2.0 * shot.speed);
        meet_time = horizontal > 1e-10 ? horizontal / shot.speed : 0;
        break;
    }
    case FireMode::Height: {
        const double source_height = source.z;
        const double target_height = target.z;
        const double max_height = offset.z > 0 ? shot.throw_height + target_height : shot.throw_height + source_height;
        if (max_height < source_height || max_height < target_height) return result;
        vz = std::sqrt(2 * gravity * (max_height - source_height));
        meet_time = std::sqrt(2 * (max_height - source_height) / gravity) +
                    std::sqrt(2 * (max_height - target_height) / gravity);
        if (meet_time <= 1e-10) return result;
        vx = offset.x / meet_time;
        vy = offset.y / meet_time;
        break;
    }
    case FireMode::Angle: {
        const double speed = solve_fixed_angle_speed(horizontal, offset.z, radian, gravity);
        if (speed < 0.0) return result;
        vz = speed * std::sin(radian);
        const double mult = horizontal > 1e-10 ? speed * std::cos(radian) / horizontal : 1.0;
        vx = offset.x * mult;
        vy = offset.y * mult;
        meet_time = horizontal > 1e-10 ? horizontal / (speed * std::cos(radian)) : 0;
        break;
    }
    case FireMode::SpeedAndHeight: {
        const double source_height = source.z;
        const double target_height = target.z;
        const double max_height = offset.z > 0 ? shot.throw_height + target_height : shot.throw_height + source_height;
        if (max_height < source_height) return result;
        vz = std::sqrt(2 * gravity * (max_height - source_height));
        const double mult = horizontal > 1e-10 ? shot.speed / horizontal : 1.0;
        vx = offset.x * mult;
        vy = offset.y * mult;
        meet_time = horizontal > 1e-10 ? horizontal / shot.speed : 0;
        break;
    }
    case FireMode::HeightAndAngle: {
        const double source_height = source.z;
        const double target_height = target.z;
        const double max_height = offset.z > 0 ? shot.throw_height + target_height : shot.throw_height + source_height;
        if (max_height < source_height) return result;
        vz = std::sqrt(2 * gravity * (max_height - source_height));
        if (radian >= pi / 2 || radian <= 1e-10) radian = pi / 6;
        const double mult = horizontal > 1e-10 ? (vz / std::tan(radian)) / horizontal : 1.0;
        vx = offset.x * mult;
        vy = offset.y * mult;
        meet_time = horizontal > 1e-10 ? horizontal * mult / vz : 0;
        break;
    }
    case FireMode::SpeedAndAngle: {
        const double mult = horizontal > 1e-10 ? shot.speed / horizontal : 1.0;
        vx = offset.x * mult;
        vy = offset.y * mult;
        if (radian >= pi / 2 || radian <= -pi / 2) radian = pi / 6;
        vz = shot.speed * std::tan(radian);
        meet_time = horizontal > 1e-10 ? horizontal / shot.speed : 0;
        break;
    }
    }

    // Record whether the first update's gravity has to be offset (line 698).
    result.valid = true;
    result.velocity = Vec3{vx, vy, vz + gravity / 2};
    result.meet_time = meet_time;
    return result;
}

// The highest point a launch reaches above start_z (v^2 / 2g), the meaning of
// ThrowHeight: how far above the source/target the shell climbs.
inline double peak_height(Vec3 velocity, double gravity, double start_z)
{
    if (velocity.z <= 0.0 || gravity <= 0.0) return start_z;
    return start_z + velocity.z * velocity.z / (2.0 * gravity);
}

// ---- per-frame flight --------------------------------------------------------------
struct FlightLimits {
    double detonation_distance = 102.0;  // Trajectory.*.DetonationDistance default (Leptons)
    bool subject_to_ground = false;
    bool has_ground = false;
    double ground_z = 0.0;
    double ceiling_z = std::numeric_limits<double>::infinity();
};

struct StepResult {
    bool arrived = false;
    bool hit_ground = false;
    bool clamped_ceiling = false;
    double distance_to_target = 0.0;
};

// One engine update: the position moves by the velocity, the velocity takes this
// frame's gravity (Ballistic_Move, bullet.cpp:314-316), then the position is
// clamped to the ground/ceiling and the arrival is decided from the distance to
// the target (Phobos's DetonationDistance check).
inline StepResult advance(Vec3 &position, Vec3 &velocity, Vec3 const &target, double gravity, bool ballistic,
                          FlightLimits const &limits)
{
    StepResult result;
    position += velocity;
    if (ballistic) velocity.z -= gravity;

    if (limits.has_ground && position.z < limits.ground_z) {
        position.z = limits.ground_z;
        result.hit_ground = true;
    }
    if (position.z > limits.ceiling_z) {
        position.z = limits.ceiling_z;
        result.clamped_ceiling = true;
    }

    result.distance_to_target = (target - position).magnitude();
    result.arrived = result.distance_to_target <= limits.detonation_distance ||
                     (limits.subject_to_ground && result.hit_ground);
    return result;
}

// ---- bombard ---------------------------------------------------------------------
// The launch point of a Bombard shell: FallPercent of the way from the source to
// the target, at Height above the map (BombardTrajectory.cpp CalculateMiddleCoords).
inline Vec3 bombard_middle(Vec3 source, Vec3 target, double fall_percent, double height)
{
    return Vec3{source.x + (target.x - source.x) * fall_percent,
                source.y + (target.y - source.y) * fall_percent,
                height};
}

// The falling leg's velocity: from the middle point to the target at FallSpeed.
inline Vec3 bombard_fall_velocity(Vec3 middle, Vec3 target, double fall_speed)
{
    return with_speed(target - middle, fall_speed);
}

// ---- early detonation checks -------------------------------------------------------
// Trajectory.Parabola.DetonationAngle: 0 detonates once the shell starts falling,
// any angle below 90 once the velocity's climb is shallower than tan(angle); -90
// (the default) never detonates this way (ParabolaTrajectory.cpp BulletDetonatePreCheck).
inline bool detonation_angle_reached(Vec3 velocity, double angle_deg)
{
    const double pi = 3.14159265358979323846;
    if (std::abs(angle_deg) < 1e-10) return velocity.z < 1e-10;
    if (std::abs(angle_deg) < 90.0) {
        const double horizontal = velocity.horizontal_magnitude();
        if (horizontal > 1e-10)
            return (velocity.z / horizontal) < std::tan(angle_deg * pi / 180.0);
        return angle_deg > 1e-10 || velocity.z < 1e-10;
    }
    return false;
}

// Trajectory.Parabola.DetonationHeight: a negative value disables the check.
inline bool detonation_height_reached(Vec3 position, Vec3 source, Vec3 velocity, double height)
{
    return height >= 0.0 && velocity.z < 1e-10 && (position.z - source.z) < height;
}

// ---- warhead hooks ---------------------------------------------------------------
// The trajectory's warhead queries: the Versus value of an armor index and the
// three targeting flags derived from it (yr_warhead.hpp is the single authority).
struct WarheadProfile {
    VersusTable versus;

    double multiplier(int armor) const { return versus.at(armor); }
    VersusFlags flags(int armor) const { return versus_flags(versus.at(armor)); }
};

// Trajectory.Straight.EdgeAttenuation / CountAttenuation (StraightTrajectory.cpp
// GetExtraDamageMultiplier and CalculateNewDamage). first_cell is the engine's
// LeptonsPerCell (256); a range not beyond it would divide by zero in Phobos, so
// the edge value is used there instead.
inline double edge_damage_multiplier(double distance, double range, double edge_attenuation,
                                     double first_cell = 256.0)
{
    if (range <= first_cell) return distance > range ? edge_attenuation : 1.0;
    if (distance > range) return edge_attenuation;
    if (distance > first_cell)
        return 1.0 + (edge_attenuation - 1.0) * ((distance - first_cell) / (range - first_cell));
    return 1.0;
}

// The repeated-damage attenuation: a non-zero ratio keeps at least one point of
// damage (its sign) while a zero ratio silences the damage completely.
inline int count_attenuate(int damage, double ratio)
{
    if (ratio == 1.0) return damage;
    if (ratio != 0.0) {
        if (damage != 0) {
            int scaled = static_cast<int>(damage * ratio);
            if (scaled != 0) return scaled;
            return damage > 0 ? 1 : -1;
        }
        return 0;
    }
    return 0;
}

}  // namespace yr_ext
