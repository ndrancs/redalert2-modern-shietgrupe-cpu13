// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include <cstring>

#include "../yr/glue/yr_mod_audio_helpers.hpp"

int main()
{
    // Extra bag index encoding/decoding
    assert(!yr_mod_audio::is_extra_bag_index(-1));
    assert(!yr_mod_audio::is_extra_bag_index(0));
    assert(!yr_mod_audio::is_extra_bag_index(0xFFFFF));
    int enc0 = yr_mod_audio::encode_extra_bag_index(0, 42);
    assert(enc0 == 0x10002A);
    assert(yr_mod_audio::is_extra_bag_index(enc0));
    assert(!yr_mod_audio::is_loose_wav_index(enc0));
    assert(yr_mod_audio::decode_extra_bag_slot(enc0) == 0);
    assert(yr_mod_audio::decode_extra_bag_entry(enc0) == 42);

    int enc31 = yr_mod_audio::encode_extra_bag_index(31, 65535);
    assert(enc31 == 0x2FFFFF);
    assert(yr_mod_audio::decode_extra_bag_slot(enc31) == 31);
    assert(yr_mod_audio::decode_extra_bag_entry(enc31) == 65535);
    assert(yr_mod_audio::encode_extra_bag_index(32, 0) == -1);
    assert(yr_mod_audio::encode_extra_bag_index(-1, 0) == -1);
    assert(yr_mod_audio::encode_extra_bag_index(0, 65536) == -1);

    // Loose/MIX wav encoding/decoding
    int w0 = yr_mod_audio::encode_loose_wav_index(0);
    assert(w0 == 0x300000);
    assert(yr_mod_audio::is_loose_wav_index(w0));
    assert(!yr_mod_audio::is_extra_bag_index(w0));
    assert(yr_mod_audio::decode_loose_wav_slot(w0) == 0);
    int wmax = yr_mod_audio::encode_loose_wav_index(yr_mod_audio::kMaxLooseWavs - 1);
    assert(yr_mod_audio::decode_loose_wav_slot(wmax) == yr_mod_audio::kMaxLooseWavs - 1);
    assert(yr_mod_audio::encode_loose_wav_index(yr_mod_audio::kMaxLooseWavs) == -1);
    assert(yr_mod_audio::decode_loose_wav_slot(0x3FFFFF) == -1);

    // Numbered bag names
    char idx_buf[32];
    char bag_buf[32];
    assert(yr_mod_audio::format_numbered_bag_names("AUDIO", 1, idx_buf, sizeof(idx_buf), bag_buf, sizeof(bag_buf)));
    assert(std::strcmp(idx_buf, "AUDIO01.IDX") == 0);
    assert(std::strcmp(bag_buf, "AUDIO01.BAG") == 0);
    assert(yr_mod_audio::format_numbered_bag_names("AUDIOMD", 99, idx_buf, sizeof(idx_buf), bag_buf, sizeof(bag_buf)));
    assert(std::strcmp(idx_buf, "AUDIOMD99.IDX") == 0);
    assert(std::strcmp(bag_buf, "AUDIOMD99.BAG") == 0);
    assert(yr_mod_audio::format_numbered_bag_names("AUDIOMD", -1, idx_buf, sizeof(idx_buf), bag_buf, sizeof(bag_buf)));
    assert(std::strcmp(idx_buf, "AUDIOMD.IDX") == 0);
    assert(std::strcmp(bag_buf, "AUDIOMD.BAG") == 0);
    assert(!yr_mod_audio::format_numbered_bag_names("AUDIO", 100, idx_buf, sizeof(idx_buf), bag_buf, sizeof(bag_buf)));

    // WAV filename formatting
    char out[32];
    assert(yr_mod_audio::format_wav_filename("uplace", out, sizeof(out)));
    assert(std::strcmp(out, "uplace.wav") == 0);
    assert(yr_mod_audio::format_wav_filename("$#myunit1", out, sizeof(out)));
    assert(std::strcmp(out, "myunit1.wav") == 0);
    assert(yr_mod_audio::format_wav_filename("FOO.WAV", out, sizeof(out)));
    assert(std::strcmp(out, "FOO.WAV") == 0);
    assert(yr_mod_audio::format_wav_filename("#bar.Wav", out, sizeof(out)));
    assert(std::strcmp(out, "bar.Wav") == 0);
    assert(!yr_mod_audio::format_wav_filename("$#", out, sizeof(out)));
    assert(!yr_mod_audio::format_wav_filename("", out, sizeof(out)));
    assert(!yr_mod_audio::format_wav_filename("toolong", out, 6));

    // Expansion mix basename detection
    assert(yr_mod_audio::is_mod_expansion_mix_name("expandmo95.mix"));
    assert(yr_mod_audio::is_mod_expansion_mix_name("E:\\Mods\\EXPANDMD01.MIX"));
    assert(yr_mod_audio::is_mod_expansion_mix_name("/storage/mod/ares.mix"));
    assert(yr_mod_audio::is_mod_expansion_mix_name("ARES.MIX"));
    assert(!yr_mod_audio::is_mod_expansion_mix_name("AUDIOMD.MIX"));
    assert(!yr_mod_audio::is_mod_expansion_mix_name("LANGMD.MIX"));
    assert(!yr_mod_audio::is_mod_expansion_mix_name("RA2MD.MIX"));
    assert(!yr_mod_audio::is_mod_expansion_mix_name(""));

    std::puts("yr_mod_audio_helpers_test: all checks passed");
    return 0;
}
