// SPDX-License-Identifier: GPL-3.0-or-later
// The performance overlay's arithmetic (PLAN1 U5): a bounded rolling buffer of per-frame
// milliseconds with its percentile, and the resident set in MB from the real page size.
// Pure C++ (no SDL) so it is unit-tested on a host, like touch.cpp and command_rail.cpp.
#pragma once

#include <string.h>

namespace perf_stats {

constexpr int kSamples = 240;

// A fixed ring of samples: no heap, the oldest value overwritten first.
struct SampleRing {
    float values[kSamples];
    int count = 0, at = 0;
    void add(float v)
    {
        values[at] = v;
        at = (at + 1) % kSamples;
        if (count < kSamples) ++count;
    }
    // The nearest-rank percentile (0-1) of the samples kept; 0 when empty.
    double percentile(double fraction) const
    {
        if (count <= 0) return 0;
        float sorted[kSamples];
        memcpy(sorted, values, sizeof(float) * count);
        for (int i = 1; i < count; ++i) {   // insertion sort: 240 values, no heap
            float v = sorted[i];
            int j = i - 1;
            while (j >= 0 && sorted[j] > v) { sorted[j + 1] = sorted[j]; --j; }
            sorted[j + 1] = v;
        }
        int index = (int)(count * fraction);
        if (index >= count) index = count - 1;
        return sorted[index];
    }
    // The mean of the slowest `fraction` of the samples (at least one): the
    // honest basis for a "1% low"; 0 when empty.
    double slowest_mean(double fraction) const
    {
        if (count <= 0) return 0;
        int keep = (int)(count * fraction);
        if ((double)keep < count * fraction) ++keep;   // ceil
        if (keep < 1) keep = 1;
        if (keep > count) keep = count;
        // Keep only the slowest `keep` frame times. Sorting all 240 samples here
        // ran on every draw while the FPS overlay was visible; for a 1% low that
        // did roughly 28,000 comparisons per frame to average three values.
        float slowest[kSamples];
        int kept = 0;
        for (int i = 0; i < count; ++i) {
            float v = values[i];
            int at = 0;
            while (at < kept && slowest[at] >= v) ++at;
            if (at >= keep) continue;
            int end = kept < keep ? kept++ : keep - 1;
            for (int j = end; j > at; --j) slowest[j] = slowest[j - 1];
            slowest[at] = v;
        }
        double sum = 0;
        for (int i = 0; i < kept; ++i) sum += slowest[i];
        return kept > 0 ? sum / kept : 0;
    }
    // The low FPS of the slowest `fraction` of the frame times (ms kept): the
    // mean of the slowest frames, not a percentile relabeled as a low.
    double low_fps(double fraction) const
    {
        double mean = slowest_mean(fraction);
        return mean > 0 ? 1000.0 / mean : 0;
    }
    // The FPS average (the arithmetic mean of the frame times).
    double average_fps() const
    {
        if (count <= 0) return 0;
        double sum = 0;
        for (int i = 0; i < count; ++i) sum += values[i];
        double mean = sum / count;
        return mean > 0 ? 1000.0 / mean : 0;
    }
    double worst_frame_ms() const
    {
        if (count <= 0) return 0;
        float worst = values[0];
        for (int i = 1; i < count; ++i) if (values[i] > worst) worst = values[i];
        return worst;
    }
};

// Resident MB from /proc/self/statm's resident pages and the system page size: 4 KB and
// the 16 KB page Android devices agree (the old code assumed 4 KB).
inline long rss_mb(long resident_pages, long page_bytes)
{
    if (resident_pages <= 0 || page_bytes <= 0) return 0;
    return resident_pages * page_bytes / (1024 * 1024);
}

}  // namespace perf_stats
