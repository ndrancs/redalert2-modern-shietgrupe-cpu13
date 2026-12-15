// SPDX-License-Identifier: GPL-3.0-or-later
// The zoom steps a frame applies, in order (PLAN1 ZOOM-01). Every sample keeps its own
// midpoint anchor, so several samples with a moving midpoint compose exactly as applying
// each one in turn about its own anchor - never a factor product re-anchored to the newest.
// The frame takes them under a slew limit (take): a big jump (finger re-lands, an event
// gap) is spread over the next frames instead of snapping the camera; the remainder stays
// at the front with its anchor. Pure C++ (no game types), shared by
// ra2/glue/zoom_native.inc and yr/glue/yr_map_zoom.cpp, unit-tested by
// tests/zoom_steps_test.cpp.
#pragma once

namespace ra2port {

struct ZoomStep { double factor, ax, ay; };

class ZoomSteps {
public:
    static constexpr int kMax = 32;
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
    // Queues one sample. A pathological burst (more than kMax before a frame) merges into
    // the last step: bounded loss, still one frame's worth of zoom.
    void add(double factor, double ax, double ay)
    {
        if (count_ < kMax) {
            steps_[(head_ + count_) % kMax] = ZoomStep{factor, ax, ay};
            ++count_;
            return;
        }
        ZoomStep &last = steps_[(head_ + kMax - 1) % kMax];
        last.factor *= factor;
        last.ax = ax;
        last.ay = ay;
    }

private:
    ZoomStep steps_[kMax];
    int head_ = 0;
    int count_ = 0;
};

}  // namespace ra2port
