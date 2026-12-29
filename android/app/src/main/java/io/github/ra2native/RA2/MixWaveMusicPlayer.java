// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.ra2native.RA2;

import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.util.Log;

import java.io.RandomAccessFile;

/**
 * Lightweight background AudioTrack streamer for WAV/IMA-ADPCM soundtracks stored
 * inside unencrypted mod .mix archives (fallback when a mod ships .wma menu music).
 */
final class MixWaveMusicPlayer {

    private final MixWaveDecoder.MixEntry entry;
    private volatile boolean stopped;
    private volatile boolean paused;
    private volatile float volume = 0.55f;
    private Thread worker;
    private AudioTrack track;

    MixWaveMusicPlayer(MixWaveDecoder.MixEntry entry) {
        this.entry = entry;
    }

    synchronized void start() {
        if (stopped || entry == null) return;
        paused = false;
        if (worker != null && worker.isAlive()) {
            try {
                if (track != null) track.play();
            } catch (Throwable ignored) {
            }
            return;
        }
        worker = new Thread(this::streamLoop, "MixWaveMusic");
        worker.setDaemon(true);
        worker.start();
    }

    synchronized void pause() {
        paused = true;
        try {
            if (track != null && track.getPlayState() == AudioTrack.PLAYSTATE_PLAYING) {
                track.pause();
            }
        } catch (Throwable ignored) {
        }
    }

    void setVolume(float vol) {
        volume = Math.max(0f, Math.min(1f, vol));
        try {
            AudioTrack t = track;
            if (t != null) t.setVolume(volume);
        } catch (Throwable ignored) {
        }
    }

    synchronized void release() {
        stopped = true;
        paused = false;
        Thread t = worker;
        worker = null;
        if (t != null) t.interrupt();
        AudioTrack at = track;
        track = null;
        if (at != null) {
            try {
                at.stop();
            } catch (Throwable ignored) {
            }
            try {
                at.release();
            } catch (Throwable ignored) {
            }
        }
    }

    private void streamLoop() {
        RandomAccessFile raf = null;
        AudioTrack at = null;
        try {
            raf = new RandomAccessFile(entry.mixFile, "r");
            MixWaveDecoder.WavInfo info = MixWaveDecoder.parseWavHeader(raf, entry.dataOffset, entry.size);
            if (info == null) return;

            int chCfg = info.channels == 2 ? AudioFormat.CHANNEL_OUT_STEREO : AudioFormat.CHANNEL_OUT_MONO;
            int minBuf = AudioTrack.getMinBufferSize(info.sampleRate, chCfg, AudioFormat.ENCODING_PCM_16BIT);
            if (minBuf <= 0) minBuf = 16384;
            at = new AudioTrack.Builder()
                    .setAudioAttributes(new AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_GAME)
                            .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                            .build())
                    .setAudioFormat(new AudioFormat.Builder()
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .setSampleRate(info.sampleRate)
                            .setChannelMask(chCfg)
                            .build())
                    .setBufferSizeInBytes(Math.max(minBuf * 2, 32768))
                    .setTransferMode(AudioTrack.MODE_STREAM)
                    .build();
            synchronized (this) {
                if (stopped) {
                    at.release();
                    return;
                }
                track = at;
            }
            at.setVolume(volume);
            if (!paused) at.play();

            long dataEnd = info.pcmOffset + info.dataSize;
            int readSize = (info.formatTag == MixWaveDecoder.FORMAT_IMA_ADPCM)
                    ? info.blockAlign : Math.max(4096, info.blockAlign * 1024);
            byte[] inBuf = new byte[readSize];
            short[] pcmBuf = (info.formatTag == MixWaveDecoder.FORMAT_IMA_ADPCM)
                    ? new short[MixWaveDecoder.maxImaAdpcmSamples(info.blockAlign, info.channels) + 16]
                    : new short[readSize / 2];

            raf.seek(info.pcmOffset);
            while (!stopped) {
                if (paused) {
                    Thread.sleep(60);
                    continue;
                }
                long pos = raf.getFilePointer();
                long rem = dataEnd - pos;
                if (rem <= 0) {
                    raf.seek(info.pcmOffset);
                    continue;
                }
                int want = (int) Math.min(readSize, rem);
                if (info.formatTag == MixWaveDecoder.FORMAT_IMA_ADPCM && want < info.blockAlign) {
                    raf.seek(info.pcmOffset);
                    continue;
                }
                raf.readFully(inBuf, 0, want);
                int samples;
                if (info.formatTag == MixWaveDecoder.FORMAT_IMA_ADPCM) {
                    samples = MixWaveDecoder.decodeImaAdpcmBlock(inBuf, want, info.channels, pcmBuf);
                } else {
                    samples = want / 2;
                    for (int i = 0; i < samples; ++i) {
                        pcmBuf[i] = (short) ((inBuf[i * 2] & 0xFF) | ((inBuf[i * 2 + 1] & 0xFF) << 8));
                    }
                }
                if (samples > 0 && !stopped && !paused) {
                    at.write(pcmBuf, 0, samples);
                }
            }
        } catch (Throwable t) {
            // Best-effort soundtrack streaming; never crash the shell.
            Log.w("MixWaveMusic", "menu music playback failed for " + entry.trackName + ": " + t.getMessage());
        } finally {
            if (raf != null) {
                try {
                    raf.close();
                } catch (Throwable ignored) {
                }
            }
            if (at != null) {
                synchronized (this) {
                    if (track == at) track = null;
                }
                try {
                    at.stop();
                } catch (Throwable ignored) {
                }
                try {
                    at.release();
                } catch (Throwable ignored) {
                }
            }
        }
    }
}
