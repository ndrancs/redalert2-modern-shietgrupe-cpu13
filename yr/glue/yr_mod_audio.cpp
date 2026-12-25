// SPDX-License-Identifier: GPL-3.0-or-later
// Generic Ares-style multi-bag (expand*.mix / ares.mix + stock audio.idx/bag)
// and loose/MIX .wav audio sample lookup & streaming.
// Pure C storage (no C++ STL headers) because yr_units_objs defines WIN32
// under NDK libc++.
#include "always.h"
#include "audbag.h"
#include "audsrc.h"
#include "ccfile.h"
#include "mixfile.h"
#include "yr_mod_audio_helpers.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" int ra2port_mod_active();

struct YrModAudioBagDesc {
    char mix_filename[260];
    int idx_start;
    int idx_size;
    int bag_start;
    int bag_size;
};

extern int Yr_Mod_Mix_Enum_Audio_Bags(YrModAudioBagDesc *out, int max_count);

namespace {

struct ExtraBagState {
    AudioIDXEntry *samples;
    int count;
    CCFileClass *bag_file;
    bool is_mod_bag;
    char source[64];
};

struct LooseWavEntry {
    char name[64];
    char wav_file[72];
    AudioFormat format;
    int size;
    bool format_loaded;
};

ExtraBagState g_bags[yr_mod_audio::kMaxExtraBags];
int g_bag_count = 0;

LooseWavEntry g_wavs[yr_mod_audio::kMaxLooseWavs];
int g_wav_count = 0;

int g_hits_mod_bag = 0;
int g_hits_primary = 0;
int g_hits_stock_bag = 0;
int g_hits_wav = 0;
int g_missing_count = 0;

static int __cdecl compare_idx_entry(void const *a, void const *b)
{
    return _strcmpi(static_cast<char const *>(a), static_cast<char const *>(b));
}

static const char *strip_sample_prefix(const char *name)
{
    if (!name) return "";
    while (*name == '$' || *name == '#') ++name;
    return name;
}

static int find_in_entries(AudioIDXEntry *samples, int count, const char *name)
{
    if (!samples || count <= 0 || !name || !*name) return -1;
    void *found = bsearch(name, samples, static_cast<size_t>(count),
                          sizeof(AudioIDXEntry), compare_idx_entry);
    if (!found) return -1;
    return static_cast<int>(
        static_cast<size_t>(static_cast<const char *>(found) -
                            reinterpret_cast<const char *>(samples)) /
        sizeof(AudioIDXEntry));
}

static int find_or_register_wav(const char *clean_name, const char *wav_name)
{
    for (int i = 0; i < g_wav_count; ++i) {
        if (yr_mod_audio::equals_icase(g_wavs[i].name, clean_name)) {
            return i;
        }
    }
    if (g_wav_count >= yr_mod_audio::kMaxLooseWavs) {
        return -1;
    }
    int slot = g_wav_count++;
    memset(&g_wavs[slot], 0, sizeof(g_wavs[slot]));
    strncpy(g_wavs[slot].name, clean_name, sizeof(g_wavs[slot].name) - 1);
    strncpy(g_wavs[slot].wav_file, wav_name, sizeof(g_wavs[slot].wav_file) - 1);
    AudioFormatInit(&g_wavs[slot].format);
    g_wavs[slot].format.Flags = mAUDIO_FORMAT_PCM;
    g_wavs[slot].format.Compression = AUDIO_COMPRESS_NONE;
    g_wavs[slot].format.Rate = 22050;
    g_wavs[slot].format.Channels = 1;
    g_wavs[slot].format.SampleWidth = 2;
    AudioFormatUpdate(&g_wavs[slot].format);
    g_wavs[slot].size = 0;
    g_wavs[slot].format_loaded = false;
    return slot;
}

static bool read_idx_entries(CCFileClass &idx_file, AudioIDXEntry **out_samples, int *out_count)
{
    if (!out_samples || !out_count) return false;
    *out_samples = NULL;
    *out_count = 0;

    struct {
        unsigned Magic;
        unsigned Version;
        int Count;
    } header;
    memset(&header, 0, sizeof(header));
    if (idx_file.Read(&header, 12) != 12) {
        return false;
    }
    if (header.Count <= 0 || header.Count >= yr_mod_audio::kExtraBagStride) {
        return false;
    }

    AudioIDXEntry *samples = new AudioIDXEntry[header.Count];
    if (!samples) {
        return false;
    }
    memset(samples, 0, static_cast<size_t>(header.Count) * sizeof(AudioIDXEntry));

    bool read_ok = true;
    if (header.Version == 1) {
        for (int i = 0; i < header.Count; ++i) {
            if (idx_file.Read(&samples[i], 0x20) != 0x20) {
                read_ok = false;
                break;
            }
            samples[i].ChunkSize = 0;
        }
    } else {
        int expect = header.Count * static_cast<int>(sizeof(AudioIDXEntry));
        if (idx_file.Read(samples, expect) != expect) {
            read_ok = false;
        }
    }
    if (!read_ok) {
        delete [] samples;
        return false;
    }

    qsort(samples, static_cast<size_t>(header.Count), sizeof(AudioIDXEntry), compare_idx_entry);
    *out_samples = samples;
    *out_count = header.Count;
    return true;
}

static bool load_bag_from_ccfile(const char *idx_name, const char *bag_name,
                                 const char *label, bool is_mod_bag,
                                 ExtraBagState *out)
{
    if (!out || !idx_name || !*idx_name || !bag_name || !*bag_name) {
        return false;
    }
    bool in_mix = MixFileClass::Offset(idx_name) && MixFileClass::Offset(bag_name);
    if (!in_mix) {
        if (!RawFileClass(idx_name).Is_Available() || !RawFileClass(bag_name).Is_Available()) {
            return false;
        }
    }

    CCFileClass idx_file(idx_name);
    if (!idx_file.Is_Available(0) || !idx_file.Open(FileClass::READ)) {
        return false;
    }
    AudioIDXEntry *samples = NULL;
    int count = 0;
    bool ok = read_idx_entries(idx_file, &samples, &count);
    idx_file.Close();
    if (!ok) {
        return false;
    }

    CCFileClass *bf = new CCFileClass(bag_name);
    if (!bf || !bf->Is_Available(0) || !bf->Open(FileClass::READ)) {
        delete bf;
        delete [] samples;
        return false;
    }

    out->samples = samples;
    out->count = count;
    out->bag_file = bf;
    out->is_mod_bag = is_mod_bag;
    strncpy(out->source, label ? label : idx_name, sizeof(out->source) - 1);
    out->source[sizeof(out->source) - 1] = '\0';
    return true;
}

static bool load_bag_from_desc(const YrModAudioBagDesc &desc, ExtraBagState *out)
{
    if (!out || !desc.mix_filename[0] || desc.idx_size < 12 || desc.bag_size <= 0) {
        return false;
    }

    CCFileClass idx_file(desc.mix_filename);
    if (!idx_file.Is_Available(0) || !idx_file.Open(FileClass::READ)) {
        return false;
    }
    idx_file.Bias(0);
    idx_file.Bias(desc.idx_start, desc.idx_size);
    idx_file.Seek(0, SEEK_SET);

    AudioIDXEntry *samples = NULL;
    int count = 0;
    bool ok = read_idx_entries(idx_file, &samples, &count);
    idx_file.Close();
    if (!ok) {
        return false;
    }

    CCFileClass *bf = new CCFileClass(desc.mix_filename);
    if (!bf || !bf->Is_Available(0) || !bf->Open(FileClass::READ)) {
        delete bf;
        delete [] samples;
        return false;
    }
    bf->Bias(0);
    bf->Bias(desc.bag_start, desc.bag_size);
    bf->Seek(0, SEEK_SET);

    out->samples = samples;
    out->count = count;
    out->bag_file = bf;
    out->is_mod_bag = yr_mod_audio::is_mod_expansion_mix_name(desc.mix_filename);
    const char *base = yr_mod_audio::path_basename(desc.mix_filename);
    strncpy(out->source, base, sizeof(out->source) - 1);
    out->source[sizeof(out->source) - 1] = '\0';
    return true;
}

}  // namespace

void Yr_Mod_Audio_Shutdown()
{
    for (int i = 0; i < g_bag_count; ++i) {
        if (g_bags[i].samples) {
            delete [] g_bags[i].samples;
            g_bags[i].samples = NULL;
        }
        if (g_bags[i].bag_file) {
            delete g_bags[i].bag_file;
            g_bags[i].bag_file = NULL;
        }
        g_bags[i].count = 0;
        g_bags[i].is_mod_bag = false;
        g_bags[i].source[0] = '\0';
    }
    g_bag_count = 0;
    g_wav_count = 0;
    g_hits_mod_bag = 0;
    g_hits_primary = 0;
    g_hits_stock_bag = 0;
    g_hits_wav = 0;
    g_missing_count = 0;
}

void Yr_Mod_Audio_Init(AudioIDXData *primary)
{
    Yr_Mod_Audio_Shutdown();
    if (!ra2port_mod_active()) return;

    ExtraBagState loaded[yr_mod_audio::kMaxExtraBags];
    memset(loaded, 0, sizeof(loaded));
    int loaded_count = 0;

    // 1. Ares numbered audio bags (AUDIO99..00, AUDIOMD99..00) and AUDIOMD.IDX/BAG.
    static const char *const kPrefixes[] = {"AUDIO", "AUDIOMD"};
    for (size_t p = 0; p < sizeof(kPrefixes) / sizeof(kPrefixes[0]); ++p) {
        for (int num = 99; num >= 0 && loaded_count < yr_mod_audio::kMaxExtraBags; --num) {
            char idx_name[32];
            char bag_name[32];
            if (!yr_mod_audio::format_numbered_bag_names(kPrefixes[p], num,
                                                         idx_name, sizeof(idx_name),
                                                         bag_name, sizeof(bag_name))) {
                continue;
            }
            if (load_bag_from_ccfile(idx_name, bag_name, idx_name, true, &loaded[loaded_count])) {
                ++loaded_count;
            }
        }
    }
    if (loaded_count < yr_mod_audio::kMaxExtraBags) {
        char idx_name[32];
        char bag_name[32];
        if (yr_mod_audio::format_numbered_bag_names("AUDIOMD", -1,
                                                    idx_name, sizeof(idx_name),
                                                    bag_name, sizeof(bag_name))) {
            if (load_bag_from_ccfile(idx_name, bag_name, idx_name, true, &loaded[loaded_count])) {
                ++loaded_count;
            }
        }
    }

    // 2. Enumerate literal AUDIO.IDX + AUDIO.BAG inside every mounted MIX.
    YrModAudioBagDesc descs[yr_mod_audio::kMaxExtraBags];
    memset(descs, 0, sizeof(descs));
    int found = Yr_Mod_Mix_Enum_Audio_Bags(descs, yr_mod_audio::kMaxExtraBags);
    for (int i = 0; i < found && loaded_count < yr_mod_audio::kMaxExtraBags; ++i) {
        if (load_bag_from_desc(descs[i], &loaded[loaded_count])) {
            ++loaded_count;
        }
    }

    // Stable partition: mod expansion bags first, stock fallback bags after.
    for (int pass = 0; pass < 2; ++pass) {
        bool want_mod = (pass == 0);
        for (int i = 0; i < loaded_count; ++i) {
            if (loaded[i].is_mod_bag == want_mod) {
                g_bags[g_bag_count++] = loaded[i];
                fprintf(stderr, "mod: audio bag %d: %s (%d samples, %s)\n",
                        g_bag_count - 1, loaded[i].source, loaded[i].count,
                        want_mod ? "mod" : "stock");
            }
        }
    }

    fprintf(stderr, "mod: audio init: primary=%d samples, bags=%d\n",
            primary ? primary->SampleCount : 0, g_bag_count);
}

int Yr_Mod_Audio_Find_Sample(AudioIDXData *primary, const char *name)
{
    if (!ra2port_mod_active() || !name || !*name) return -1;
    const char *clean = strip_sample_prefix(name);
    if (!*clean) return -1;

    // 1. Mod expansion bags (expand*.mix / ares.mix).
    for (int b = 0; b < g_bag_count; ++b) {
        if (!g_bags[b].is_mod_bag) continue;
        int entry = find_in_entries(g_bags[b].samples, g_bags[b].count, clean);
        if (entry >= 0) {
            ++g_hits_mod_bag;
            return yr_mod_audio::encode_extra_bag_index(b, entry);
        }
    }

    // 2. MIX-resident .wav files (overrides stock bag entries).
    char wav_name[72];
    bool have_wav_name = yr_mod_audio::format_wav_filename(clean, wav_name, sizeof(wav_name));
    if (have_wav_name && MixFileClass::Offset(wav_name)) {
        int slot = find_or_register_wav(clean, wav_name);
        if (slot >= 0) {
            ++g_hits_wav;
            return yr_mod_audio::encode_loose_wav_index(slot);
        }
    }

    // 3. Primary AudioIDX bag.
    if (primary && primary->Samples && primary->SampleCount > 0) {
        int entry = find_in_entries(primary->Samples, primary->SampleCount, clean);
        if (entry >= 0) {
            ++g_hits_primary;
            return entry;
        }
    }

    // 4. Stock fallback bags.
    for (int b = 0; b < g_bag_count; ++b) {
        if (g_bags[b].is_mod_bag) continue;
        int entry = find_in_entries(g_bags[b].samples, g_bags[b].count, clean);
        if (entry >= 0) {
            ++g_hits_stock_bag;
            return yr_mod_audio::encode_extra_bag_index(b, entry);
        }
    }

    // 5. Loose disk .wav files.
    if (have_wav_name && RawFileClass(wav_name).Is_Available()) {
        int slot = find_or_register_wav(clean, wav_name);
        if (slot >= 0) {
            ++g_hits_wav;
            return yr_mod_audio::encode_loose_wav_index(slot);
        }
    }

    ++g_missing_count;
    if (g_missing_count <= 15) {
        fprintf(stderr, "mod: audio missing sample '%s'\n", name);
    }
    return -1;
}

int Yr_Mod_Audio_Open_Sample(AudioIDXData *primary, int index)
{
    if (!primary) return 0;
    primary->ClearCurrentSample();

    if (yr_mod_audio::is_extra_bag_index(index)) {
        int b = yr_mod_audio::decode_extra_bag_slot(index);
        int e = yr_mod_audio::decode_extra_bag_entry(index);
        if (b < 0 || b >= g_bag_count || e < 0 || e >= g_bags[b].count || !g_bags[b].bag_file) {
            return 0;
        }
        AudioIDXEntry *entry = &g_bags[b].samples[e];
        if (entry->Size <= 0) return 0;
        if (g_bags[b].bag_file->Seek(entry->Offset, SEEK_SET) != entry->Offset) {
            return 0;
        }
        primary->CurrentSampleFile = g_bags[b].bag_file;
        primary->CurrentSampleSize = entry->Size;
        return 1;
    }

    if (yr_mod_audio::is_loose_wav_index(index)) {
        int slot = yr_mod_audio::decode_loose_wav_slot(index);
        if (slot < 0 || slot >= g_wav_count) return 0;
        CCFileClass *wf = new CCFileClass(g_wavs[slot].wav_file);
        if (!wf || !wf->Is_Available(0) || !wf->Open(FileClass::READ)) {
            delete wf;
            return 0;
        }
        AudioFormat fmt;
        AudioFormatInit(&fmt);
        int sz = 0;
        if (!AudioFormatReadWaveFile(wf, &fmt, &sz) || sz <= 0) {
            delete wf;
            return 0;
        }
        g_wavs[slot].format = fmt;
        g_wavs[slot].size = sz;
        g_wavs[slot].format_loaded = true;
        primary->ExternalFile = wf;
        primary->CurrentSampleFile = wf;
        primary->CurrentSampleSize = sz;
        return 1;
    }

    return 0;
}

AudioFormat *Yr_Mod_Audio_Get_Sample_Info(int index, AudioFormat *format)
{
    if (!format) return format;

    if (yr_mod_audio::is_extra_bag_index(index)) {
        int b = yr_mod_audio::decode_extra_bag_slot(index);
        int e = yr_mod_audio::decode_extra_bag_entry(index);
        if (b >= 0 && b < g_bag_count && e >= 0 && e < g_bags[b].count) {
            AudioIDXEntry *entry = &g_bags[b].samples[e];
            format->Flags = mAUDIO_FORMAT_PCM;
            format->Rate = entry->SampleRate;
            format->Channels = (entry->Flags & 1) ? 2 : 1;
            format->BlockSize = entry->ChunkSize;
            if (entry->Flags & 8) {
                format->Compression = AUDIO_COMPRESS_IMA_ADPCM;
                format->SampleWidth = 2;
            } else {
                format->Compression = AUDIO_COMPRESS_NONE;
                format->SampleWidth = (entry->Flags & 4) ? 2 : 1;
            }
            return format;
        }
    }

    if (yr_mod_audio::is_loose_wav_index(index)) {
        int slot = yr_mod_audio::decode_loose_wav_slot(index);
        if (slot >= 0 && slot < g_wav_count) {
            *format = g_wavs[slot].format;
            return format;
        }
    }

    AudioFormatInit(format);
    format->Flags = mAUDIO_FORMAT_PCM;
    format->Compression = AUDIO_COMPRESS_NONE;
    format->Rate = 22050;
    format->Channels = 1;
    format->SampleWidth = 2;
    AudioFormatUpdate(format);
    return format;
}

const char *Yr_Mod_Audio_Get_Sample_Name(int index)
{
    if (yr_mod_audio::is_extra_bag_index(index)) {
        int b = yr_mod_audio::decode_extra_bag_slot(index);
        int e = yr_mod_audio::decode_extra_bag_entry(index);
        if (b >= 0 && b < g_bag_count && e >= 0 && e < g_bags[b].count) {
            return g_bags[b].samples[e].Name;
        }
    }
    if (yr_mod_audio::is_loose_wav_index(index)) {
        int slot = yr_mod_audio::decode_loose_wav_slot(index);
        if (slot >= 0 && slot < g_wav_count) {
            return g_wavs[slot].name;
        }
    }
    return "Invalid";
}

int Yr_Mod_Audio_Get_Sample_Size(int index)
{
    if (yr_mod_audio::is_extra_bag_index(index)) {
        int b = yr_mod_audio::decode_extra_bag_slot(index);
        int e = yr_mod_audio::decode_extra_bag_entry(index);
        if (b >= 0 && b < g_bag_count && e >= 0 && e < g_bags[b].count) {
            return g_bags[b].samples[e].Size;
        }
    }
    if (yr_mod_audio::is_loose_wav_index(index)) {
        int slot = yr_mod_audio::decode_loose_wav_slot(index);
        if (slot >= 0 && slot < g_wav_count) {
            return g_wavs[slot].size;
        }
    }
    return 0;
}

void Yr_Mod_Audio_Log_Summary()
{
    if (!ra2port_mod_active()) return;
    fprintf(stderr,
            "mod: audio summary: mod_bag=%d primary=%d stock_bag=%d wav=%d (unique=%d) missing=%d\n",
            g_hits_mod_bag, g_hits_primary, g_hits_stock_bag, g_hits_wav, g_wav_count, g_missing_count);
}
