// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.ra2native.RA2;

import java.io.BufferedReader;
import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.InputStreamReader;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.zip.CRC32;

/**
 * Pure-Java reader for unencrypted Westwood TS/RA2/YR MIX archives and WAV audio
 * (PCM 0x0001 and Microsoft IMA-ADPCM 0x0011).
 *
 * Zero Android imports so it is directly host-testable in CI.
 * Used as the automatic Mod Shell menu soundtrack player when a mod ships .wma
 * (unsupported by Android MediaPlayer) or no loose menu music file in Resources/.
 */
final class MixWaveDecoder {

    static final int FORMAT_PCM = 0x0001;
    static final int FORMAT_IMA_ADPCM = 0x0011;

    static final class MixEntry {
        final File mixFile;
        final long dataOffset;
        final int size;
        final String trackName;

        MixEntry(File mixFile, long dataOffset, int size, String trackName) {
            this.mixFile = mixFile;
            this.dataOffset = dataOffset;
            this.size = size;
            this.trackName = trackName;
        }
    }

    static final class WavInfo {
        final int formatTag;
        final int channels;
        final int sampleRate;
        final int blockAlign;
        final int bitsPerSample;
        final long pcmOffset;
        final int dataSize;

        WavInfo(int formatTag, int channels, int sampleRate, int blockAlign,
                int bitsPerSample, long pcmOffset, int dataSize) {
            this.formatTag = formatTag;
            this.channels = channels;
            this.sampleRate = sampleRate;
            this.blockAlign = blockAlign;
            this.bitsPerSample = bitsPerSample;
            this.pcmOffset = pcmOffset;
            this.dataSize = dataSize;
        }
    }

    // Official Microsoft IMA-ADPCM step & index tables.
    private static final int[] STEP_TABLE = {
            7, 8, 9, 10, 11, 12, 13, 14, 16, 17,
            19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
            50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
            130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
            337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
            876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
            2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
            5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
            15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
    };

    private static final int[] INDEX_TABLE = {
            -1, -1, -1, -1, 2, 4, 6, 8,
            -1, -1, -1, -1, 2, 4, 6, 8
    };

    private MixWaveDecoder() {
    }

    /** Exact Westwood TS/RA2/YR MIX filename hash (CRC32 of padded uppercase ASCII). */
    static int mixIdTs(String filename) {
        if (filename == null || filename.isEmpty()) return 0;
        String upper = filename.toUpperCase(Locale.ROOT);
        byte[] raw = upper.getBytes(StandardCharsets.US_ASCII);
        int l = raw.length;
        int a = l >> 2;
        byte[] padded;
        if ((l & 3) != 0) {
            int padLen = 4 - (l & 3);
            padded = new byte[l + padLen];
            System.arraycopy(raw, 0, padded, 0, l);
            int idx = a << 2;
            padded[l] = (byte) (l - idx);
            byte rep = padded[idx];
            for (int i = 1; i < padLen; ++i) {
                padded[l + i] = rep;
            }
        } else {
            padded = raw;
        }
        CRC32 crc = new CRC32();
        crc.update(padded);
        return (int) (crc.getValue() & 0xFFFFFFFFL);
    }

    /** Classic C&C1/RA1 rotating MIX filename hash (used by older 6-byte MIX archives). */
    static int mixIdOld(String filename) {
        if (filename == null || filename.isEmpty()) return 0;
        String upper = filename.toUpperCase(Locale.ROOT);
        byte[] s = upper.getBytes(StandardCharsets.US_ASCII);
        int id = 0;
        for (int i = 0; i < s.length; i += 4) {
            int a = 0;
            for (int j = 0; j < 4 && i + j < s.length; ++j) {
                a |= (s[i + j] & 0xFF) << (j * 8);
            }
            id = Integer.rotateLeft(id, 1) + a;
        }
        return id;
    }

    private static final class MixIndex {
        final long bodyOffset;
        final int[] ids;
        final long[] offsets;
        final int[] sizes;

        MixIndex(long bodyOffset, int[] ids, long[] offsets, int[] sizes) {
            this.bodyOffset = bodyOffset;
            this.ids = ids;
            this.offsets = offsets;
            this.sizes = sizes;
        }
    }

    private static MixIndex readMixIndex(File mixFile) {
        if (mixFile == null || !mixFile.isFile() || mixFile.length() < 6) return null;
        try (RandomAccessFile raf = new RandomAccessFile(mixFile, "r")) {
            long fileLen = raf.length();
            byte[] h4 = new byte[4];
            if (raf.read(h4) != 4) return null;
            int firstU16 = (h4[0] & 0xFF) | ((h4[1] & 0xFF) << 8);
            int count;
            long bodyOff;
            if (firstU16 == 0) {
                if (fileLen < 10) return null;
                int flags = (h4[0] & 0xFF) | ((h4[1] & 0xFF) << 8)
                        | ((h4[2] & 0xFF) << 16) | ((h4[3] & 0xFF) << 24);
                if ((flags & 0x00020000) != 0) return null; // Encrypted MIX
                byte[] h6 = new byte[6];
                if (raf.read(h6) != 6) return null;
                count = (h6[0] & 0xFF) | ((h6[1] & 0xFF) << 8);
                bodyOff = 10L + count * 12L;
            } else {
                count = firstU16;
                if (raf.skipBytes(2) != 2) return null;
                bodyOff = 6L + count * 12L;
            }
            if (count <= 0 || count > 100000 || bodyOff > fileLen) return null;
            byte[] table = new byte[count * 12];
            raf.readFully(table);
            ByteBuffer bb = ByteBuffer.wrap(table).order(ByteOrder.LITTLE_ENDIAN);
            int[] ids = new int[count];
            long[] offs = new long[count];
            int[] sizes = new int[count];
            for (int i = 0; i < count; ++i) {
                ids[i] = bb.getInt();
                offs[i] = bb.getInt() & 0xFFFFFFFFL;
                sizes[i] = bb.getInt();
            }
            return new MixIndex(bodyOff, ids, offs, sizes);
        } catch (Throwable ignored) {
            return null;
        }
    }

    static MixEntry findInMix(File mixFile, String entryName) {
        MixIndex idx = readMixIndex(mixFile);
        if (idx == null) return null;
        int wantTs = mixIdTs(entryName);
        int wantOld = mixIdOld(entryName);
        long fileLen = mixFile.length();
        for (int i = 0; i < idx.ids.length; ++i) {
            if (idx.ids[i] == wantTs || idx.ids[i] == wantOld) {
                long off = idx.bodyOffset + idx.offsets[i];
                int sz = idx.sizes[i];
                if (sz > 0 && off >= 0 && off + sz <= fileLen) {
                    return new MixEntry(mixFile, off, sz, entryName);
                }
            }
        }
        return null;
    }

    static MixEntry findFirstWavInMix(File mixFile) {
        MixIndex idx = readMixIndex(mixFile);
        if (idx == null) return null;
        long fileLen = mixFile.length();
        try (RandomAccessFile raf = new RandomAccessFile(mixFile, "r")) {
            for (int i = 0; i < idx.ids.length; ++i) {
                long off = idx.bodyOffset + idx.offsets[i];
                int sz = idx.sizes[i];
                if (sz < 1024 || off < 0 || off + sz > fileLen) continue;
                WavInfo info = parseWavHeader(raf, off, sz);
                if (info != null && (info.formatTag == FORMAT_PCM || info.formatTag == FORMAT_IMA_ADPCM)) {
                    return new MixEntry(mixFile, off, sz, mixFile.getName() + "#" + Integer.toHexString(idx.ids[i]));
                }
            }
        } catch (Throwable ignored) {
        }
        return null;
    }

    private static byte[] readEntryBytes(MixEntry entry, int maxBytes) {
        if (entry == null || entry.size <= 0 || entry.size > maxBytes) return null;
        try (RandomAccessFile raf = new RandomAccessFile(entry.mixFile, "r")) {
            raf.seek(entry.dataOffset);
            byte[] buf = new byte[entry.size];
            raf.readFully(buf);
            return buf;
        } catch (Throwable ignored) {
            return null;
        }
    }

    private static void collectThemeStems(String iniText, List<String> priorityOut, List<String> normalOut) {
        if (iniText == null || iniText.isEmpty()) return;
        Map<String, String> soundBySec = new LinkedHashMap<>();
        Map<String, String> normalBySec = new LinkedHashMap<>();
        String cur = "";
        try (BufferedReader br = new BufferedReader(new InputStreamReader(
                new ByteArrayInputStream(iniText.getBytes(StandardCharsets.ISO_8859_1)), StandardCharsets.ISO_8859_1))) {
            String raw;
            while ((raw = br.readLine()) != null) {
                int semi = raw.indexOf(';');
                String line = (semi >= 0 ? raw.substring(0, semi) : raw).trim();
                if (line.isEmpty()) continue;
                if (line.startsWith("[") && line.endsWith("]") && line.length() >= 2) {
                    cur = line.substring(1, line.length() - 1).trim();
                } else if (!cur.isEmpty()) {
                    int eq = line.indexOf('=');
                    if (eq <= 0) continue;
                    String k = line.substring(0, eq).trim().toLowerCase(Locale.ROOT);
                    String v = line.substring(eq + 1).trim();
                    if (k.equals("sound") && !v.isEmpty() && !v.equalsIgnoreCase("nothing")) {
                        soundBySec.put(cur.toLowerCase(Locale.ROOT), v);
                    } else if (k.equals("normal")) {
                        normalBySec.put(cur.toLowerCase(Locale.ROOT), v);
                    }
                }
            }
        } catch (Throwable ignored) {
            return;
        }
        String[] preferredSecs = {"intro", "roteload", "ra2options", "optionx", "loading", "score", "mainmenu"};
        for (String p : preferredSecs) {
            String snd = soundBySec.get(p);
            if (snd != null && !snd.isEmpty()) priorityOut.add(snd);
        }
        for (Map.Entry<String, String> e : soundBySec.entrySet()) {
            String norm = normalBySec.get(e.getKey());
            if (norm == null || norm.equalsIgnoreCase("yes") || norm.equalsIgnoreCase("true") || norm.equals("1")) {
                normalOut.add(e.getValue());
            }
        }
    }

    private static String readSmallFile(File f) {
        if (f == null || !f.isFile() || f.length() <= 0 || f.length() > 512 * 1024) return null;
        try (FileInputStream in = new FileInputStream(f)) {
            byte[] buf = new byte[(int) f.length()];
            int n = 0;
            while (n < buf.length) {
                int r = in.read(buf, n, buf.length - n);
                if (r <= 0) break;
                n += r;
            }
            return new String(buf, 0, n, StandardCharsets.ISO_8859_1);
        } catch (Throwable ignored) {
            return null;
        }
    }

    /** Resolves a playable menu soundtrack WAV entry from unencrypted mod MIX files. */
    static MixEntry resolveModMixMusic(File modDir, String dtaMusicKey) {
        if (modDir == null || !modDir.isDirectory()) return null;
        File[] top = modDir.listFiles();
        if (top == null) return null;

        List<File> themeMixes = new ArrayList<>();
        List<File> expandMixes = new ArrayList<>();
        List<File> otherMixes = new ArrayList<>();
        for (File f : top) {
            if (!f.isFile() || f.length() < 16) continue;
            String low = f.getName().toLowerCase(Locale.ROOT);
            if (!low.endsWith(".mix")) continue;
            if (low.startsWith("theme")) themeMixes.add(f);
            else if (low.startsWith("expand")) expandMixes.add(f);
            else otherMixes.add(f);
        }
        Comparator<File> desc = (a, b) -> b.getName().compareToIgnoreCase(a.getName());
        themeMixes.sort(desc);
        expandMixes.sort(desc);
        otherMixes.sort(desc);

        List<File> allMixes = new ArrayList<>();
        allMixes.addAll(themeMixes);
        allMixes.addAll(expandMixes);
        allMixes.addAll(otherMixes);
        if (allMixes.isEmpty()) return null;

        Set<String> stems = new LinkedHashSet<>();
        if (dtaMusicKey != null && !dtaMusicKey.isEmpty()) {
            String base = dtaMusicKey.replace('\\', '/');
            int slash = base.lastIndexOf('/');
            if (slash >= 0) base = base.substring(slash + 1);
            int dot = base.lastIndexOf('.');
            if (dot > 0) base = base.substring(0, dot);
            if (!base.isEmpty()) stems.add(base);
        }

        List<String> themePriority = new ArrayList<>();
        List<String> themeNormal = new ArrayList<>();
        String[] looseThemeInis = {
                "Resources/thememo.ini",
                "Resources/thememd.ini",
                "Resources/Config/thememd_new.ini",
                "Resources/Config/thememd.ini",
                "Resources/Config/thememo.ini"
        };
        for (String rel : looseThemeInis) {
            File f = ModShellConfig.findPathICase(modDir, rel);
            if (f != null && f.isFile()) {
                collectThemeStems(readSmallFile(f), themePriority, themeNormal);
            }
        }
        // Also pull thememd.ini / thememo.ini from unencrypted expand*.mix archives.
        for (File mix : expandMixes) {
            for (String iniName : new String[]{"thememd.ini", "thememo.ini"}) {
                MixEntry e = findInMix(mix, iniName);
                if (e != null) {
                    byte[] raw = readEntryBytes(e, 512 * 1024);
                    if (raw != null) {
                        collectThemeStems(new String(raw, StandardCharsets.ISO_8859_1), themePriority, themeNormal);
                    }
                }
            }
        }
        stems.addAll(themePriority);
        stems.add("OptionX");
        stems.add("option");
        stems.add("ScoreX");
        stems.addAll(themeNormal);

        for (String stem : stems) {
            String wavName = stem.toLowerCase(Locale.ROOT).endsWith(".wav") ? stem : (stem + ".wav");
            for (File mix : allMixes) {
                MixEntry hit = findInMix(mix, wavName);
                if (hit != null && hit.size >= 4096) {
                    try (RandomAccessFile raf = new RandomAccessFile(mix, "r")) {
                        WavInfo info = parseWavHeader(raf, hit.dataOffset, hit.size);
                        if (info != null && (info.formatTag == FORMAT_PCM || info.formatTag == FORMAT_IMA_ADPCM)) {
                            return hit;
                        }
                    } catch (Throwable ignored) {
                    }
                }
            }
        }

        // Fallback: first valid WAV inside any theme*.mix archive.
        for (File mix : themeMixes) {
            MixEntry first = findFirstWavInMix(mix);
            if (first != null) return first;
        }
        // Secondary fallback: sibling base Game/ folder if theme*.mix is not inside the mod folder.
        File parent = modDir.getParentFile();
        if (parent != null) {
            File gameDir = new File(parent, "Game");
            if (gameDir.isDirectory() && !gameDir.equals(modDir)) {
                File[] gTop = gameDir.listFiles();
                if (gTop != null) {
                    List<File> gTheme = new ArrayList<>();
                    for (File f : gTop) {
                        if (f.isFile() && f.length() >= 16 && f.getName().toLowerCase(Locale.ROOT).startsWith("theme")
                                && f.getName().toLowerCase(Locale.ROOT).endsWith(".mix")) {
                            gTheme.add(f);
                        }
                    }
                    gTheme.sort(desc);
                    for (File mix : gTheme) {
                        MixEntry first = findFirstWavInMix(mix);
                        if (first != null) return first;
                    }
                }
            }
        }
        return null;
    }

    /** Walks RIFF/WAVE chunks inside a MIX entry safely without reading audio payload. */
    static WavInfo parseWavHeader(RandomAccessFile raf, long entryOffset, int entrySize) {
        if (raf == null || entrySize < 44) return null;
        try {
            byte[] riff = new byte[12];
            raf.seek(entryOffset);
            raf.readFully(riff);
            if (riff[0] != 'R' || riff[1] != 'I' || riff[2] != 'F' || riff[3] != 'F'
                    || riff[8] != 'W' || riff[9] != 'A' || riff[10] != 'V' || riff[11] != 'E') {
                return null;
            }
            long pos = entryOffset + 12;
            long end = entryOffset + entrySize;
            int formatTag = -1, channels = 0, sampleRate = 0, blockAlign = 0, bits = 0;
            long pcmOffset = -1;
            int dataSize = 0;
            byte[] chHdr = new byte[8];
            while (pos + 8 <= end) {
                raf.seek(pos);
                raf.readFully(chHdr);
                String id = new String(chHdr, 0, 4, StandardCharsets.US_ASCII);
                long chunkSize = (chHdr[4] & 0xFFL) | ((chHdr[5] & 0xFFL) << 8)
                        | ((chHdr[6] & 0xFFL) << 16) | ((chHdr[7] & 0xFFL) << 24);
                long bodyPos = pos + 8;
                if (chunkSize < 0 || bodyPos + chunkSize > end + 1) break;
                if (id.equals("fmt ") && chunkSize >= 16) {
                    byte[] fmt = new byte[16];
                    raf.readFully(fmt);
                    ByteBuffer bb = ByteBuffer.wrap(fmt).order(ByteOrder.LITTLE_ENDIAN);
                    formatTag = bb.getShort() & 0xFFFF;
                    channels = bb.getShort() & 0xFFFF;
                    sampleRate = bb.getInt();
                    bb.getInt(); // byteRate
                    blockAlign = bb.getShort() & 0xFFFF;
                    bits = bb.getShort() & 0xFFFF;
                } else if (id.equals("data")) {
                    pcmOffset = bodyPos;
                    dataSize = (int) Math.min(chunkSize, end - bodyPos);
                    break;
                }
                pos = bodyPos + chunkSize + (chunkSize & 1L);
            }
            if (formatTag <= 0 || channels <= 0 || channels > 2 || sampleRate <= 0 || pcmOffset < 0 || dataSize <= 0) {
                return null;
            }
            if (formatTag == FORMAT_PCM && blockAlign <= 0) {
                blockAlign = channels * Math.max(1, bits / 8);
            }
            if (formatTag == FORMAT_IMA_ADPCM && blockAlign < channels * 4) {
                return null;
            }
            return new WavInfo(formatTag, channels, sampleRate, blockAlign, bits, pcmOffset, dataSize);
        } catch (Throwable ignored) {
            return null;
        }
    }

    /**
     * Decodes one Microsoft IMA-ADPCM (format 0x0011) block into interleaved 16-bit PCM samples.
     * Returns the number of short samples written to pcmOut.
     */
    static int decodeImaAdpcmBlock(byte[] block, int blockLen, int channels, short[] pcmOut) {
        if (block == null || pcmOut == null || (channels != 1 && channels != 2)) return 0;
        int headerBytes = channels * 4;
        if (blockLen < headerBytes) return 0;

        int[] pred = new int[channels];
        int[] stepIdx = new int[channels];
        int out = 0;
        for (int ch = 0; ch < channels; ++ch) {
            int off = ch * 4;
            int p = (short) ((block[off] & 0xFF) | ((block[off + 1] & 0xFF) << 8));
            int idx = block[off + 2] & 0xFF;
            if (idx > 88) idx = 88;
            pred[ch] = p;
            stepIdx[ch] = idx;
            if (out < pcmOut.length) pcmOut[out++] = (short) p;
        }

        int pos = headerBytes;
        int chunkStride = channels * 4;
        while (pos + chunkStride <= blockLen) {
            // Microsoft stereo IMA-ADPCM stores 4 bytes (8 nibbles) per channel alternating.
            int[][] samples = new int[channels][8];
            for (int ch = 0; ch < channels; ++ch) {
                int p = pred[ch];
                int idx = stepIdx[ch];
                for (int b = 0; b < 4; ++b) {
                    int val = block[pos + ch * 4 + b] & 0xFF;
                    int[] nibbles = {val & 0x0F, (val >> 4) & 0x0F};
                    for (int n = 0; n < 2; ++n) {
                        int nibble = nibbles[n];
                        int step = STEP_TABLE[idx];
                        int diff = step >> 3;
                        if ((nibble & 4) != 0) diff += step;
                        if ((nibble & 2) != 0) diff += step >> 1;
                        if ((nibble & 1) != 0) diff += step >> 2;
                        if ((nibble & 8) != 0) p -= diff;
                        else p += diff;
                        if (p > 32767) p = 32767;
                        else if (p < -32768) p = -32768;
                        idx += INDEX_TABLE[nibble];
                        if (idx < 0) idx = 0;
                        else if (idx > 88) idx = 88;
                        samples[ch][b * 2 + n] = p;
                    }
                }
                pred[ch] = p;
                stepIdx[ch] = idx;
            }
            for (int s = 0; s < 8 && out + channels <= pcmOut.length; ++s) {
                for (int ch = 0; ch < channels; ++ch) {
                    pcmOut[out++] = (short) samples[ch][s];
                }
            }
            pos += chunkStride;
        }
        return out;
    }

    /** Convenience helper: computes max PCM short count produced by one IMA-ADPCM block. */
    static int maxImaAdpcmSamples(int blockAlign, int channels) {
        int dataBytes = Math.max(0, blockAlign - channels * 4);
        return (1 + dataBytes * 2 / Math.max(1, channels)) * channels;
    }

    static byte[] readRawBytes(byte[] src, int len) {
        return Arrays.copyOf(src, len);
    }
}
