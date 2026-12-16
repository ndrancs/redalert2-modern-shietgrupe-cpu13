// SPDX-License-Identifier: GPL-3.0-or-later
// The zoom steps a frame applies, in order (PLAN1 ZOOM-01). Every sample keeps its own
// midpoint anchor, so several samples with a moving midpoint compose exactly as applying
// each one in turn about its own anchor - never a factor product re-anchored to the newest.
// The frame takes them under a slew limit (take): a big jump (finger re-lands, an event
// gap) is spread over the next frames instead of snapping the camera; the remainder stays
// at the front with its anchor. A fast pinch makes more samples than a frame takes, so at
// most kKeep wait: the oldest are stale (the fingers have moved on) and are dropped, and a
// reversal drops the other direction's samples. Pure C++ (no game types), shared by
// ra2/glue/zoom_native.inc and yr/glue/yr_map_zoom.cpp, unit-tested by
// tests/zoom_steps_test.cpp.
#pragma once

#include <cmath>

namespace ra2port {

struct ZoomStep { double factor, ax, ay; };

class ZoomSteps {
public:
    static constexpr int kMax = 32;
    // How many samples may wait for a frame. A fast pinch makes dozens; applying
    // them all would make the zoom lag behind the fingers for many frames.
    static constexpr int kKeep = 4;
    void clear() { head_ = 0; count_ = 0; }
    int count() const { return count_; }
    bool empty() const { return count_ == 0; }
    ZoomStep const &at(int i) const { return steps_[(head_ + i) % kMax]; }
    ZoomStep const &front() const { return steps_[head_]; }
    void pop()
    {
        head_ = (head_ + 1) % kMax;
        --count_;
    }
    void set_front_factor(double factor) { steps_[head_].factor = factor; }
    // Queues one sample. A reversal (the fingers going the other way) drops what
    // waited for the old direction, and past kKeep the oldest samples go: what
    // remains is the newest motion, each with its own anchor.
    void add(double factor, double ax, double ay)
    {
        if (count_ > 0) {
            double last = steps_[(head_ + count_ - 1) % kMax].factor;
            if ((last > 1.0 && factor < 1.0) || (last < 1.0 && factor > 1.0)) clear();
        }
        while (count_ >= kKeep) pop();
        steps_[(head_ + count_) % kMax] = ZoomStep{factor, ax, ay};
        ++count_;
    }

private:
    ZoomStep steps_[kMax];
    int head_ = 0;
    int count_ = 0;
};

// Takes the queued samples under a slew limit: one frame applies at most max_step (e.g.
// 1.08) of zoom, each sample still applied about its own anchor in order, so a jump from a
// finger re-land or an event gap is spread over the next frames. apply(factor, ax, ay)
// applies one sample and returns whether the zoom moved; a sample cut by the limit keeps
// the rest at the front with its anchor, and one that cannot move the camera (already at a
// zoom limit) is dropped.
template <typename Apply>
void take_limited(ZoomSteps &steps, double max_step, Apply apply)
{
    double taken = 1.0;
    while (!steps.empty()) {
        ZoomStep step = steps.front();
        // Every applied piece is at most max_step - not only the frame's net: after a
        // small zoom-out a step of 1.08 / 0.95 was 13.7%, felt as a jump.
        bool split = false;
        if (step.factor > max_step) {
            step.factor = max_step;
            split = true;
        } else if (step.factor < 1.0 / max_step) {
            step.factor = 1.0 / max_step;
            split = true;
        }
        if (!apply(step.factor, step.ax, step.ay)) {
            steps.pop();
            continue;
        }
        if (split) {
            steps.set_front_factor(steps.front().factor / step.factor);
            break;
        }
        steps.pop();
        taken *= step.factor;
        if (taken >= max_step || taken <= 1.0 / max_step) break;
    }
}

// A continuous zoom target (the pinch's motion): every sample moves a target zoom, which is
// the product of the factors since the last reversal, and the zoom shown follows it with an
// exponential approach in *elapsed time* - the same curve at 30, 60 or 120 Hz, never a step
// per frame. A reversal drops the pending motion at once: the target is set back to the
// zoom shown before the new factor, so the zoom answers the fingers instead of finishing
// the old direction first. Never overshoots (an exponential approach cannot pass its
// target), and its lag is bounded by the time constant, not by a queue length.
//
// The anchor (ax, ay) is the latest sample's finger middle, in game pixels across the
// tactical rectangle. Where the zoom is applied about that anchor, the world point under
// it stays put whatever the frame rate.
class ZoomTarget {
public:
    // 50 ms: 63% of a step in one time constant, ~95% in three (150 ms) - responsive,
    // but smooth, and identical at any frame rate.
    static constexpr double kTimeConstant = 0.050;
    // A remainder under this fraction of the zoom is taken as arrived (never a forever
    // pending fraction the game's integer view cannot show).
    static constexpr double kDone = 1e-3;

    void reset(double zoom = 1.0)
    {
        current_ = target_ = zoom;
        pending_ = false;
    }
    // The zoom shown changed by other means (a game start, a render-scale change): the
    // target follows when nothing is pending.
    void set_current(double zoom)
    {
        current_ = zoom;
        if (!pending_) target_ = zoom;
    }
    // One pinch sample: factor (the span ratio, > 0), about anchor (ax, ay).
    void add(double factor, double ax, double ay)
    {
        if (!(factor > 0.0) || !std::isfinite(factor)) return;
        if (pending_ && ((target_ > current_ && factor < 1.0) || (target_ < current_ && factor > 1.0)))
            target_ = current_;   // a reversal: the other direction's pending motion is dropped
        target_ *= factor;
        ax_ = ax;
        ay_ = ay;
        pending_ = true;
    }
    // Keeps the target in the zoom range (the game's bounds, which depend on the render scale).
    void clamp(double lo, double hi)
    {
        if (current_ < lo) current_ = lo;
        if (current_ > hi) current_ = hi;
        if (target_ < lo) target_ = lo;
        if (target_ > hi) target_ = hi;
        if (target_ == current_) pending_ = false;
    }
    // Advances by dt seconds; returns the factor to apply now (1: nothing to do).
    double step(double dt)
    {
        if (!pending_ || dt <= 0.0) return 1.0;
        double alpha = 1.0 - std::exp(-dt / kTimeConstant);
        double next = current_ + (target_ - current_) * alpha;
        if (std::fabs(next - target_) <= kDone * std::fabs(target_)) {
            next = target_;
            pending_ = false;
        }
        double factor = next / current_;
        current_ = next;
        return factor;
    }
    bool pending() const { return pending_; }
    double current() const { return current_; }
    double target() const { return target_; }
    double ax() const { return ax_; }
    double ay() const { return ay_; }

private:
    double current_ = 1.0, target_ = 1.0;
    double ax_ = 0.0, ay_ = 0.0;
    bool pending_ = false;
};

}  // namespace ra2port
