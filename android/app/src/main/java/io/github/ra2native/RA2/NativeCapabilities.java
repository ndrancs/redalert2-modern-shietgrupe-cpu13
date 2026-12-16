// SPDX-License-Identifier: GPL-3.0-or-later
// What the packaged native engine really contains (PLANTOMODS M0.1). The values
// come from the generated BuildConfig fields, derived in android/app/build.gradle
// from the same extension property that passes RA2_YR_EXTENSION to CMake - one
// input, so the launcher cannot advertise a layer the native library lacks.
// platform/sdl/capabilities.hpp is the native side of the same facts.
package io.github.ra2native.RA2;

final class NativeCapabilities {
    /** The native Phobos layer is linked (true for every YR build). */
    static final boolean PHOBOS = BuildConfig.RA2_PHOBOS;
    /** The Ares extension is linked (only an APK built with the extension tree). */
    static final boolean ARES = BuildConfig.RA2_ARES;
    /** "vanilla", "phobos" or "ares_phobos". */
    static final String MODE = BuildConfig.RA2_BUILD_MODE;

    private NativeCapabilities() {}
}
