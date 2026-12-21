// SPDX-License-Identifier: GPL-3.0-or-later
// The per-bullet half of the projectile trajectories (Phobos's Trajectory system
// at pin 6878a494): the parsed per-BulletType data and the live per-bullet state,
// as pure C++ so it is host-tested by tests/yr_trajectory_test.cpp without the
// engine. The host side table in port/src/yr_ext_host.cpp owns the instances,
// keyed by the BulletClass pointer; this header owns their behaviour.
//
// Supports Straight, Parabola (all six OpenFireMode solvers, DetonationAngle,
// DetonationHeight) and Bombard (two-leg climb to middle point then fall at
// FallSpeed), all sharing the same six bullet engine seams.
#pragma once

#include <string>

#include "yr_ext.hpp"
#include "yr_trajectory_core.hpp"

namespace yr_ext {

enum class TrajectoryKind { None, Straight, Parabola, Bombard };

// One BulletType's trajectory data ([120MM] Trajectory=...).
struct TrajectoryType {
    bool enabled = false;
    TrajectoryKind kind = TrajectoryKind::None;
    double speed = 100.0;                 // Trajectory.Speed (clamped >= 0.001)
    double detonation_distance = 102.0;   // Trajectory.*.DetonationDistance
    bool lead = false;                    // Trajectory.*.LeadTimeCalculate
    bool pass_through = false;            // Trajectory.Straight.PassThrough
    // Parabola fields
    FireMode fire_mode = FireMode::Speed; // Trajectory.Parabola.OpenFireMode
    double throw_height = 600.0;          // Trajectory.Parabola.ThrowHeight
    double launch_angle_deg = 30.0;       // Trajectory.Parabola.LaunchAngle
    double detonation_angle_deg = -90.0;  // Trajectory.Parabola.DetonationAngle (-90 = disabled)
    double detonation_height = -1.0;      // Trajectory.Parabola.DetonationHeight (<0 = disabled)
    // Bombard fields
    double bombard_height = 2000.0;       // Trajectory.Bombard.Height
    double fall_percent = 0.5;            // Trajectory.Bombard.FallPercent (0..1)
    double fall_speed = 100.0;            // Trajectory.Bombard.FallSpeed
};

inline FireMode parse_fire_mode(std::string const &text)
{
    if (same_name(text, "Height")) return FireMode::Height;
    if (same_name(text, "Angle")) return FireMode::Angle;
    if (same_name(text, "SpeedAndHeight")) return FireMode::SpeedAndHeight;
    if (same_name(text, "HeightAndAngle")) return FireMode::HeightAndAngle;
    if (same_name(text, "SpeedAndAngle")) return FireMode::SpeedAndAngle;
    return FireMode::Speed;
}

// Reads one type's data from its INI section. Unknown Trajectory values leave
// it disabled so the vanilla path runs.
inline TrajectoryType read_trajectory_type(IniSource const &ini, std::string const &section)
{
    TrajectoryType type;
    std::string kind = ini.read(section, "Trajectory");
    if (same_name(kind, "Straight")) {
        type.kind = TrajectoryKind::Straight;
    } else if (same_name(kind, "Parabola")) {
        type.kind = TrajectoryKind::Parabola;
    } else if (same_name(kind, "Bombard")) {
        type.kind = TrajectoryKind::Bombard;
    } else {
        return type;
    }

    type.enabled = true;
    type.speed = parse_double(ini.read(section, "Trajectory.Speed"), 100.0);
    if (!(type.speed > 0.001)) type.speed = 0.001;

    if (type.kind == TrajectoryKind::Straight) {
        type.detonation_distance = parse_double(ini.read(section, "Trajectory.Straight.DetonationDistance"), 102.0);
        type.lead = parse_bool(ini.read(section, "Trajectory.Straight.LeadTimeCalculate"), false);
        type.pass_through = parse_bool(ini.read(section, "Trajectory.Straight.PassThrough"), false);
    } else if (type.kind == TrajectoryKind::Parabola) {
        type.fire_mode = parse_fire_mode(ini.read(section, "Trajectory.Parabola.OpenFireMode"));
        type.throw_height = parse_double(ini.read(section, "Trajectory.Parabola.ThrowHeight"), 600.0);
        type.launch_angle_deg = parse_double(ini.read(section, "Trajectory.Parabola.LaunchAngle"), 30.0);
        type.detonation_angle_deg = parse_double(ini.read(section, "Trajectory.Parabola.DetonationAngle"), -90.0);
        type.detonation_height = parse_double(ini.read(section, "Trajectory.Parabola.DetonationHeight"), -1.0);
        type.detonation_distance = parse_double(ini.read(section, "Trajectory.Parabola.DetonationDistance"), 102.0);
        type.lead = parse_bool(ini.read(section, "Trajectory.Parabola.LeadTimeCalculate"), false);
    } else if (type.kind == TrajectoryKind::Bombard) {
        type.bombard_height = parse_double(ini.read(section, "Trajectory.Bombard.Height"), 2000.0);
        type.fall_percent = clamp_value(parse_double(ini.read(section, "Trajectory.Bombard.FallPercent"), 0.5), 0.0, 1.0);
        type.fall_speed = parse_double(ini.read(section, "Trajectory.Bombard.FallSpeed"), type.speed);
        if (!(type.fall_speed > 0.001)) type.fall_speed = type.speed;
        type.detonation_distance = parse_double(ini.read(section, "Trajectory.Bombard.DetonationDistance"), 102.0);
        type.lead = parse_bool(ini.read(section, "Trajectory.Bombard.LeadTimeCalculate"), false);
    }
    return type;
}

// One live bullet's guidance state.
struct TrajectoryState {
    TrajectoryType type;
    Vec3 source;
    Vec3 target;          // the aim point the fuse counts against (TargetCoords)
    Vec3 last_target;     // the target's coordinate when the bullet was created
    Vec3 middle;          // Bombard's apex waypoint
    double remaining_distance = 0;
    bool lead_pending = false;   // the first update still has to solve the lead
    bool falling = false;        // Bombard: false = climbing to middle, true = falling to target
};

// Unlimbo: computes the initial velocity and arms the fuse for Straight,
// Parabola (using the engine's gravity), or Bombard (climbing leg to middle).
inline void trajectory_launch(TrajectoryState &state, Vec3 source, Vec3 target, bool can_lead, Vec3 &velocity,
                              double gravity = 6.0)
{
    state.source = source;
    state.target = target;
    state.last_target = target;
    state.lead_pending = state.type.lead && can_lead;
    state.falling = false;

    if (state.type.kind == TrajectoryKind::Parabola) {
        BallisticShot shot;
        shot.mode = state.type.fire_mode;
        shot.speed = state.type.speed;
        shot.throw_height = state.type.throw_height;
        shot.launch_angle_deg = state.type.launch_angle_deg;
        shot.gravity = gravity > 1e-6 ? gravity : 6.0;
        LaunchSolution sol = solve_launch(source, target, shot);
        if (sol.valid) {
            velocity = sol.velocity;
            state.remaining_distance = (sol.meet_time > 0.0 ? sol.meet_time + 4.0 : 200.0) * state.type.speed;
        } else {
            velocity = with_speed(target - source, state.type.speed);
            state.remaining_distance = (target - source).magnitude() + state.type.speed;
        }
    } else if (state.type.kind == TrajectoryKind::Bombard) {
        state.middle = bombard_middle(source, target, state.type.fall_percent, source.z + state.type.bombard_height);
        velocity = with_speed(state.middle - source, state.type.speed);
        state.remaining_distance = (state.middle - source).magnitude() + state.type.speed;
    } else {
        state.remaining_distance = (target - source).magnitude() + state.type.speed;
        velocity = with_speed(target - source, state.type.speed);
    }
}

// One update, before the engine moves the bullet.
struct TrajectoryStep {
    bool detonate = false;
    bool reaimed = false;      // aim and velocity are the lead's new values
    Vec3 aim;
    Vec3 velocity;             // the velocity to use for this frame's move
};

inline TrajectoryStep trajectory_update(TrajectoryState &state, Vec3 position, Vec3 current_target,
                                        Vec3 velocity, double gravity)
{
    TrajectoryStep step;
    if (state.type.kind == TrajectoryKind::Parabola) {
        if (state.lead_pending) {
            Vec3 target_velocity = current_target - state.last_target;
            Intercept intercept = solve_intercept(position, current_target, target_velocity, state.type.speed);
            Vec3 aim = intercept.valid ? intercept.aim : current_target;
            state.target = aim;
            BallisticShot shot;
            shot.mode = state.type.fire_mode;
            shot.speed = state.type.speed;
            shot.throw_height = state.type.throw_height;
            shot.launch_angle_deg = state.type.launch_angle_deg;
            shot.gravity = gravity > 1e-6 ? gravity : 6.0;
            LaunchSolution sol = solve_launch(position, aim, shot);
            if (sol.valid) velocity = sol.velocity;
            step.reaimed = true;
            step.aim = aim;
            state.lead_pending = false;
        }
        // Parabola lets engine gravity act naturally (do NOT add gravity back).
        step.velocity = velocity;
        if (detonation_angle_reached(velocity, state.type.detonation_angle_deg) ||
            detonation_height_reached(position, state.source, velocity, state.type.detonation_height) ||
            (state.target - position).magnitude() < state.type.detonation_distance) {
            step.detonate = true;
        }
        return step;
    }

    if (state.type.kind == TrajectoryKind::Bombard) {
        if (state.lead_pending) {
            Vec3 target_velocity = current_target - state.last_target;
            Intercept intercept = solve_intercept(position, current_target, target_velocity, state.type.fall_speed);
            Vec3 aim = intercept.valid ? intercept.aim : current_target;
            state.target = aim;
            state.middle = bombard_middle(state.source, aim, state.type.fall_percent,
                                          state.source.z + state.type.bombard_height);
            if (!state.falling) {
                velocity = with_speed(state.middle - position, state.type.speed);
                state.remaining_distance = (state.middle - position).magnitude() + state.type.speed;
            }
            step.reaimed = true;
            step.aim = aim;
            state.lead_pending = false;
        }
        if (!state.falling) {
            state.remaining_distance -= state.type.speed;
            if (state.remaining_distance <= 0.0 || (state.middle - position).magnitude() <= state.type.speed) {
                state.falling = true;
                velocity = bombard_fall_velocity(position, state.target, state.type.fall_speed);
                state.remaining_distance = (state.target - position).magnitude() + state.type.fall_speed;
            }
            velocity.z += gravity;
            step.velocity = velocity;
            return step;
        }
        velocity.z += gravity;
        step.velocity = velocity;
        state.remaining_distance -= state.type.fall_speed;
        step.detonate = state.remaining_distance < 0.0 ||
                        (state.target - position).magnitude() < state.type.detonation_distance;
        return step;
    }

    // Straight trajectory
    if (state.lead_pending) {
        Vec3 target_velocity = current_target - state.last_target;
        Intercept intercept = solve_intercept(position, current_target, target_velocity, state.type.speed);
        Vec3 aim = intercept.valid ? intercept.aim : current_target;
        state.target = aim;
        velocity = with_speed(aim - position, state.type.speed);
        step.reaimed = true;
        step.aim = aim;
        state.lead_pending = false;
    }

    velocity.z += gravity;   // the engine subtracts exactly this in Ballistic_Move
    step.velocity = velocity;

    state.remaining_distance -= state.type.speed;
    step.detonate = state.remaining_distance < 0;
    if (!step.detonate && !state.type.pass_through &&
        (state.target - position).magnitude() < state.type.detonation_distance)
        step.detonate = true;
    return step;
}

// After a save load: the engine rebuilt the bullet in place from its saved
// fields; the guidance restarts deterministically from them (no trajectory
// state is serialized). The velocity is the saved one, never re-aimed.
inline TrajectoryState trajectory_restore(TrajectoryType const &type, Vec3 position, Vec3 target)
{
    TrajectoryState state;
    state.type = type;
    state.source = position;
    state.target = target;
    state.last_target = target;
    state.falling = (type.kind == TrajectoryKind::Bombard);
    state.remaining_distance = (target - position).magnitude() + type.speed;
    state.lead_pending = false;
    return state;
}

}  // namespace yr_ext
