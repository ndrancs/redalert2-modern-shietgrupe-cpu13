// SPDX-License-Identifier: GPL-3.0-or-later
// The per-bullet half of the projectile trajectories (Phobos's Trajectory system
// at pin 6878a494): the parsed per-BulletType data and the live per-bullet state,
// as pure C++ so it is host-tested by tests/yr_trajectory_test.cpp without the
// engine. The host side table in port/src/yr_ext_host.cpp owns the instances,
// keyed by the BulletClass pointer; this header owns their behaviour.
//
// The first cut is Phobos's StraightTrajectory only, and only its core flight:
// launch along source->target at Trajectory.Speed, one optional target-lead
// correction on the first update, a remaining-distance fuse and detonation on
// arrival. It follows:
//   src/Ext/Bullet/Trajectories/StraightTrajectory.cpp
//     OnUnlimbo / PrepareForOpenFire (launch, :140-180, :258-427)
//     BulletPrepareCheck / PrepareForOpenFire (lead, :492-512)
//     BulletDetonatePreCheck (remaining distance, arrival distance, :514-541)
//     OnAIVelocity (the gravity the engine applies is added back, :243-246)
// What is deliberately NOT here is listed in docs/TRAJECTORY-INTEGRATION.md.
#pragma once

#include <string>

#include "yr_ext.hpp"
#include "yr_trajectory_core.hpp"

namespace yr_ext {

// One BulletType's trajectory data ([120MM] Trajectory=...).
struct TrajectoryType {
    bool enabled = false;            // Trajectory=Straight was read
    double speed = 100.0;             // Trajectory.Speed (clamped like Phobos)
    double detonation_distance = 102.0; // Trajectory.Straight.DetonationDistance
    bool lead = false;               // Trajectory.Straight.LeadTimeCalculate
    bool pass_through = false;        // Trajectory.Straight.PassThrough
};

// Reads one type's data from its INI section. Any other Trajectory value
// (Bombard, Parabola, unknown) leaves it disabled: the vanilla path runs.
inline TrajectoryType read_trajectory_type(IniSource const &ini, std::string const &section)
{
    TrajectoryType type;
    std::string kind = ini.read(section, "Trajectory");
    if (!same_name(kind, "Straight")) return type;

    type.enabled = true;
    type.speed = parse_double(ini.read(section, "Trajectory.Speed"), 100.0);
    if (!(type.speed > 0.001)) type.speed = 0.001;   // Phobos clamps to >= 0.001
    type.detonation_distance = parse_double(ini.read(section, "Trajectory.Straight.DetonationDistance"), 102.0);
    type.lead = parse_bool(ini.read(section, "Trajectory.Straight.LeadTimeCalculate"), false);
    type.pass_through = parse_bool(ini.read(section, "Trajectory.Straight.PassThrough"), false);
    return type;
}

// One live bullet's guidance state.
struct TrajectoryState {
    TrajectoryType type;
    Vec3 target;          // the aim point the fuse counts against (TargetCoords)
    Vec3 last_target;     // the target's coordinate when the bullet was created
    double remaining_distance = 0;
    bool lead_pending = false;   // the first update still has to solve the lead
};

// Unlimbo: aims the launch velocity along source->target at the type's speed and
// arms the distance fuse (RemainingDistance = distance + speed, as Phobos does).
// With leading on, the first update re-aims at the moving target's meet point.
inline void trajectory_launch(TrajectoryState &state, Vec3 source, Vec3 target, bool can_lead, Vec3 &velocity)
{
    state.target = target;
    state.last_target = target;
    state.lead_pending = state.type.lead && can_lead;
    state.remaining_distance = (target - source).magnitude() + state.type.speed;
    velocity = with_speed(target - source, state.type.speed);
}

// One update, before the engine moves the bullet: solves the pending lead, adds
// this frame's gravity back (so the engine's ballistic move nets a straight
// line), counts the fuse down and decides the detonation. position is the
// bullet's current Location; current_target the target's current coordinate.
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
    if (state.lead_pending) {
        // The target moved one frame since Unlimbo: its per-frame velocity is
        // the difference, and the intercept is solved from the bullet's position.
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
    state.target = target;
    state.last_target = target;
    state.remaining_distance = (target - position).magnitude() + type.speed;
    state.lead_pending = false;
    return state;
}

}  // namespace yr_ext
