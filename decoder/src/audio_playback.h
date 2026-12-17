#ifndef PSP_AUDIO_PLAYBACK_H
#define PSP_AUDIO_PLAYBACK_H
#include <pspaudio.h>
#include <libavutil/samplefmt.h>
#if BILI_EXTENDED_FEATURES
#include "audio_speed.h"
#endif

/* The decoder owns FFmpeg objects. Only immutable PCM crosses to the output
 * thread; neither thread touches ME state or the video decoder's buffers. */
#define AUDIO_SAMPLES 2048
#define AUDIO_BLOCKS 64
#define AUDIO_PREFILL 48
static struct {
    int16_t pcm[AUDIO_BLOCKS][AUDIO_SAMPLES * 2] __attribute__((aligned(64)));
    /* SRC returns when PCM is queued, not when its memory is reusable.
     * These buffers belong exclusively to the output thread. Four periods
     * exceed the observed one-period hardware queue and protect DMA reads
     * from producer reuse of a just-consumed software-ring slot. */
    int16_t dma_pcm[4][AUDIO_SAMPLES * 2] __attribute__((aligned(64)));
    unsigned valid[AUDIO_BLOCKS];
    AVFormatContext *format;
    VideoSourceIO input_io;
    AVCodecContext *codec;
    AVFrame *frame;
    AVPacket *packet;
    int stream, rate, channels, reserved;
    SceUID space, ready, go, decoder_thread, output_thread;
    volatile int stop, eof, input_eof, error;
    volatile unsigned produced, consumed;
    unsigned fill;
    uint64_t epoch_us;
    int64_t first_pts_us;
    uint64_t decode_us, convert_us, source_samples, submitted_samples;
    uint64_t first_output_us, first_return_us, last_output_us;
    unsigned underruns, max_wait_us, max_decode_us, blocks;
    unsigned adaptive_packets;
    unsigned max_output_gap_us, max_clock_drift_us, min_buffer_blocks;
    volatile unsigned clock_sequence;
    unsigned clock_played_samples;
    uint64_t clock_anchor_us;
    int rest_samples;
#if BILI_EXTENDED_FEATURES
    AudioSpeed speed;
    unsigned pcm_offset;
    uint64_t submitted_media_milli;
    uint64_t block_media_milli[4];
    uint64_t clock_played_media_samples;
    int clock_speed_pct;
#endif
} audio;
/* Output waits this long after prefill so video can reach its first frame.
 * The audio-only player shortens it. */
static int64_t audio_start_delay_us = 1000000;

static int audio_wait(SceUID sem)
{
    while (!audio.stop && !quit_requested) {
        SceUInt timeout = 100000;
        int ret = sceKernelWaitSema(sem, 1, &timeout);
        if (ret >= 0) return 0;
        if ((unsigned)ret != 0x800201a8u) return ret;
    }
    return -1;
}

static int audio_publish(void)
{
    unsigned slot = audio.produced % AUDIO_BLOCKS;
    audio.valid[slot] = audio.fill;
    ++audio.produced;
    audio.fill = 0;
    sceKernelSignalSema(audio.ready, 1);
    return 0;
}

static int audio_convert(const AVFrame *frame)
{
    if (frame->sample_rate != audio.rate || frame->ch_layout.nb_channels != audio.channels)
        return AVERROR(EINVAL);
    const int64_t pts_us = frame->best_effort_timestamp == AV_NOPTS_VALUE ? AV_NOPTS_VALUE :
        av_rescale_q(frame->best_effort_timestamp,
                     audio.format->streams[audio.stream]->time_base, AV_TIME_BASE_Q);
    int skip = 0;
    if (pts_us != AV_NOPTS_VALUE && playback_start_ms > 0) {
        const int64_t delta = playback_start_ms * 1000 + source_origin_us(audio.format) - pts_us;
        if (delta > 0) {
            int64_t samples = (delta * audio.rate + 999999) / 1000000;
            if (samples >= frame->nb_samples) return 0;
            skip = (int)samples;
        }
    }
    if (audio.first_pts_us == AV_NOPTS_VALUE)
        audio.first_pts_us = (pts_us == AV_NOPTS_VALUE ? 0 : pts_us) + (int64_t)skip * 1000000 / audio.rate;
    for (int i = skip; i < frame->nb_samples; ) {
        if (!audio.fill && audio_wait(audio.space) < 0) return -1;
        unsigned count = AUDIO_SAMPLES - audio.fill;
        if (count > (unsigned)(frame->nb_samples - i)) count = frame->nb_samples - i;
        int16_t *dst = audio.pcm[audio.produced % AUDIO_BLOCKS] + audio.fill * 2;
        uint64_t start = sceKernelGetSystemTimeWide();
        unsigned j = 0;
        if (frame->format == AV_SAMPLE_FMT_FLTP && audio.channels == 2) {
            const float *src_l = (const float *)frame->extended_data[0] + i;
            const float *src_r = (const float *)frame->extended_data[1] + i;
            if ((((uintptr_t)src_l | (uintptr_t)src_r) & 15u) == 0 && count >= 4) {
                static const float vfpu_max4[4] __attribute__((aligned(16))) = {
                    32767.0f / 32768.0f, 32767.0f / 32768.0f,
                    32767.0f / 32768.0f, 32767.0f / 32768.0f
                };
                static const float vfpu_min4[4] __attribute__((aligned(16))) = {
                    -1.0f, -1.0f, -1.0f, -1.0f
                };
                int32_t out_l[4] __attribute__((aligned(16)));
                int32_t out_r[4] __attribute__((aligned(16)));
                __asm__ volatile(
                    "lv.q C200, 0(%0)\n\t"
                    "lv.q C210, 0(%1)\n\t"
                    :: "r"(vfpu_max4), "r"(vfpu_min4));
                uint32_t *d32 = (uint32_t *)dst;
                for (; j + 4 <= count; j += 4) {
                    __asm__ volatile(
                        "lv.q    C000, 0(%[sl])\n\t"
                        "lv.q    C010, 0(%[sr])\n\t"
                        "vmin.q  C000, C000, C200\n\t"
                        "vmin.q  C010, C010, C200\n\t"
                        "vmax.q  C000, C000, C210\n\t"
                        "vmax.q  C010, C010, C210\n\t"
                        "vf2in.q C000, C000, 15\n\t"
                        "vf2in.q C010, C010, 15\n\t"
                        "sv.q    C000, 0(%[ol])\n\t"
                        "sv.q    C010, 0(%[or])\n\t"
                        :
                        : [sl] "r"(src_l + j), [sr] "r"(src_r + j),
                          [ol] "r"(out_l), [or] "r"(out_r)
                        : "memory");
                    d32[j + 0] = ((uint32_t)out_l[0] & 0xffffu) | ((uint32_t)out_r[0] << 16);
                    d32[j + 1] = ((uint32_t)out_l[1] & 0xffffu) | ((uint32_t)out_r[1] << 16);
                    d32[j + 2] = ((uint32_t)out_l[2] & 0xffffu) | ((uint32_t)out_r[2] << 16);
                    d32[j + 3] = ((uint32_t)out_l[3] & 0xffffu) | ((uint32_t)out_r[3] << 16);
                }
            }
        }
        for (; j < count; ++j) {
            for (unsigned ch = 0; ch < 2; ++ch) {
                const unsigned source_ch = audio.channels == 1 ? 0 : ch;
                int sample;
                if (frame->format == AV_SAMPLE_FMT_FLTP) {
                    float value = ((const float *)frame->extended_data[source_ch])[i + j] * 32768.0f;
                    sample = value >= 32767.0f ? 32767 : value <= -32768.0f ? -32768 : (int)value;
                } else if (frame->format == AV_SAMPLE_FMT_S32P) {
                    sample = ((const int32_t *)frame->extended_data[source_ch])[i + j] >> 16;
                } else if (frame->format == AV_SAMPLE_FMT_S16P) {
                    sample = ((const int16_t *)frame->extended_data[source_ch])[i + j];
                } else return AVERROR(ENOSYS);
                dst[j * 2 + ch] = sample;
            }
        }
        audio.convert_us += sceKernelGetSystemTimeWide() - start;
        audio.fill += count;
        audio.source_samples += count;
        i += count;
        if (audio.fill == AUDIO_SAMPLES) audio_publish();
    }
    return 0;
}

static int audio_receive(void)
{
    for (;;) {
        uint64_t start = sceKernelGetSystemTimeWide();
        int ret = avcodec_receive_frame(audio.codec, audio.frame);
        unsigned elapsed = sceKernelGetSystemTimeWide() - start;
        audio.decode_us += elapsed;
        if (elapsed > audio.max_decode_us) audio.max_decode_us = elapsed;
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) return 0;
        if (ret < 0) return ret;
        ret = audio_convert(audio.frame);
        av_frame_unref(audio.frame);
        if (ret < 0) return ret;
    }
}

#if PSP_ME_PIPELINE
#include "me_frame_pipeline.h"
extern int ff_psp_aac_me_ready(AVCodecContext *avctx);

static int audio_push_me_pcm(const int16_t *pcm, int nb_samples)
{
    for (int i = 0; i < nb_samples; ) {
        if (!audio.fill && audio_wait(audio.space) < 0) return -1;
        unsigned count = AUDIO_SAMPLES - audio.fill;
        if (count > (unsigned)(nb_samples - i)) count = (unsigned)(nb_samples - i);
        int16_t *dst = audio.pcm[audio.produced % AUDIO_BLOCKS] + audio.fill * 2;
        memcpy(dst, pcm + i * 2, count * 2 * sizeof(int16_t));
        audio.fill += count;
        audio.source_samples += count;
        i += (int)count;
        if (audio.fill == AUDIO_SAMPLES) audio_publish();
    }
    return 0;
}
#endif

static int audio_decode_thread(SceSize size, void *arg)
{
    (void)size; (void)arg;
    int ret = 0;
#if PSP_ME_PIPELINE
    static int16_t me_aac_pcm[1024 * 2] __attribute__((aligned(64)));
    int me_aac_ok = 1;
    int me_aac_ready = 0;
    unsigned me_aac_frames = 0;
#endif
    while (!audio.stop && !quit_requested) {
        ret = av_read_frame(audio.format, audio.packet);
        if (ret < 0) break;
        if (audio.packet->stream_index == audio.stream) {
#if PSP_ME_PIPELINE
            if (me_aac_ok && audio.first_pts_us != AV_NOPTS_VALUE) {
                if (!me_aac_ready)
                    me_aac_ready = ff_psp_aac_me_ready(audio.codec);
            }
            if (me_aac_ok && me_aac_ready) {
                int n = mefp_aac_decode(audio.codec, audio.packet->data,
                                        audio.packet->size, me_aac_pcm);
                if (n > 0) {
                    ++me_aac_frames;
                    ret = audio_push_me_pcm(me_aac_pcm, n);
                    av_packet_unref(audio.packet);
                    if (ret < 0) break;
                    continue;
                }
                if (n == 0 && me_aac_frames > 0) {
                    /* ME AAC was disabled during playback shutdown; stop cleanly
                     * instead of touching the kseg0-patched AACContext on SC. */
                    av_packet_unref(audio.packet);
                    break;
                }
                if (n < 0) {
                    me_aac_ok = 0;
                    if (n == -99) { ret = -99; av_packet_unref(audio.packet); break; }
                }
            }
#endif
            uint64_t start = sceKernelGetSystemTimeWide();
            ret = avcodec_send_packet(audio.codec, audio.packet);
            unsigned elapsed = sceKernelGetSystemTimeWide() - start;
            audio.decode_us += elapsed;
            if (elapsed > audio.max_decode_us) audio.max_decode_us = elapsed;
            if (ret >= 0) ret = audio_receive();
        }
        av_packet_unref(audio.packet);
        if (ret < 0) break;
    }
    if (ret == AVERROR_EOF && !audio.stop && !quit_requested) {
        audio.input_eof = 1;
#if PSP_ME_PIPELINE
        if (me_aac_frames > 0) {
            ret = 0;
        } else
#endif
        {
            ret = avcodec_send_packet(audio.codec, NULL);
            if (ret >= 0) ret = audio_receive();
        }
        if (ret >= 0 && audio.fill) {
            unsigned slot = audio.produced % AUDIO_BLOCKS;
            memset(audio.pcm[slot] + audio.fill * 2, 0,
                   (AUDIO_SAMPLES - audio.fill) * 2 * sizeof(int16_t));
            audio_publish();
        }
    }
    if (ret < 0 && !audio.stop && !quit_requested) audio.error = ret;
    audio.eof = 1;
    sceKernelSignalSema(audio.ready, 1);
    return 0;
}

static int audio_output_thread(SceSize size, void *arg)
{
    (void)size; (void)arg;
    if (audio_wait(audio.go) < 0) return 0;
    while (!audio.stop && !quit_requested && (uint64_t)playback_now_us() < audio.epoch_us)
        sceKernelDelayThread(1000);
    while (!audio.stop && !quit_requested) {
#if BILI_EXTENDED_FEATURES
        const int speed = playback_current_speed_pct();
        const int use_stretch = speed != 100 || !audio_speed_empty(&audio.speed) || audio.pcm_offset != 0;
        int16_t *dma = NULL;
        uint64_t block_media_milli = 0;
        int fast_slot_consumed = 0;
        if (!use_stretch) {
            if (audio.eof && audio.consumed == audio.produced) break;
            uint64_t before = sceKernelGetSystemTimeWide();
            int empty = audio.consumed == audio.produced;
            if (audio_wait(audio.ready) < 0) break;
            if (audio.consumed == audio.produced) continue;
            unsigned waited = sceKernelGetSystemTimeWide() - before;
            if (empty && !audio.eof && waited > 1000) {
                ++audio.underruns;
                if (waited > audio.max_wait_us) audio.max_wait_us = waited;
            }
            while (playback_is_paused() && !audio.stop && !quit_requested)
                sceKernelDelayThread(10000);
            if (audio.stop || quit_requested) break;
            unsigned slot = audio.consumed % AUDIO_BLOCKS;
            unsigned buffered = audio.produced - audio.consumed;
            if (!audio.eof && buffered < audio.min_buffer_blocks) audio.min_buffer_blocks = buffered;
            dma = audio.pcm[slot];
            block_media_milli = (uint64_t)audio.valid[slot] * 1000u;
            fast_slot_consumed = 1;
        } else {
            while (playback_is_paused() && !audio.stop && !quit_requested)
                sceKernelDelayThread(10000);
            if (audio.stop || quit_requested) break;
            audio_speed_set(&audio.speed, speed);
            dma = audio.dma_pcm[audio.blocks & 3u];
            unsigned filled = 0;
            while (filled < AUDIO_SAMPLES && !audio.stop && !quit_requested) {
                uint64_t milli = 0;
                unsigned got = audio_speed_read(&audio.speed, dma + filled * 2,
                                                AUDIO_SAMPLES - filled, &milli);
                filled += got;
                block_media_milli += milli;
                if (filled >= AUDIO_SAMPLES) break;

                if (audio.pcm_offset == 0) {
                    if (audio.eof && audio.consumed == audio.produced) {
                        audio_speed_flush(&audio.speed);
                        got = audio_speed_read(&audio.speed, dma + filled * 2,
                                               AUDIO_SAMPLES - filled, &milli);
                        filled += got;
                        block_media_milli += milli;
                        break;
                    }
                    uint64_t before = sceKernelGetSystemTimeWide();
                    int empty = audio.consumed == audio.produced;
                    if (audio_wait(audio.ready) < 0) break;
                    if (audio.consumed == audio.produced) continue;
                    unsigned waited = sceKernelGetSystemTimeWide() - before;
                    if (empty && !audio.eof && waited > 1000) {
                        ++audio.underruns;
                        if (waited > audio.max_wait_us) audio.max_wait_us = waited;
                    }
                    while (playback_is_paused() && !audio.stop && !quit_requested)
                        sceKernelDelayThread(10000);
                    if (audio.stop || quit_requested) break;
                    unsigned buffered = audio.produced - audio.consumed;
                    if (!audio.eof && buffered < audio.min_buffer_blocks) audio.min_buffer_blocks = buffered;
                }
                unsigned slot = audio.consumed % AUDIO_BLOCKS;
                unsigned slot_valid = audio.valid[slot];
                unsigned avail = slot_valid > audio.pcm_offset ? slot_valid - audio.pcm_offset : 0;
                unsigned fed = avail > 0
                    ? audio_speed_write(&audio.speed, audio.pcm[slot] + audio.pcm_offset * 2, avail)
                    : 0;
                audio.pcm_offset += fed;
                if (audio.pcm_offset >= slot_valid) {
                    audio.pcm_offset = 0;
                    ++audio.consumed;
                    sceKernelSignalSema(audio.space, 1);
                } else if (fed == 0 && audio_speed_available(&audio.speed) == 0) {
                    audio_speed_flush(&audio.speed);
                }
            }
            if (audio.stop || quit_requested || filled == 0) break;
            if (filled < AUDIO_SAMPLES)
                memset(dma + filled * 2, 0, (AUDIO_SAMPLES - filled) * 2 * sizeof(int16_t));
        }
        uint64_t before = sceKernelGetSystemTimeWide();
        if (!audio.first_output_us) audio.first_output_us = before;
        sceKernelDcacheWritebackRange(dma, sizeof(audio.pcm[0]));
        int ret = sceAudioSRCOutputBlocking(PSP_AUDIO_VOLUME_MAX, dma);
        if (ret < 0) { audio.error = ret; break; }
        uint64_t returned = sceKernelGetSystemTimeWide();
        if (!audio.first_return_us) audio.first_return_us = returned;
        if (audio.last_output_us && returned - audio.last_output_us > audio.max_output_gap_us)
            audio.max_output_gap_us = returned - audio.last_output_us;
        uint64_t expected = audio.first_return_us +
            (uint64_t)audio.blocks * AUDIO_SAMPLES * 1000000 / audio.rate;
        if (returned > expected && returned - expected > audio.max_clock_drift_us)
            audio.max_clock_drift_us = returned - expected;
        audio.last_output_us = returned;
        audio.submitted_samples += AUDIO_SAMPLES;
        int rest = sceAudioOutput2GetRestSample();
        audio.rest_samples = rest;
        unsigned dma_idx = audio.blocks & 3u;
        audio.block_media_milli[dma_idx] = block_media_milli;
        audio.submitted_media_milli += block_media_milli;
        uint64_t m0 = audio.block_media_milli[dma_idx];
        uint64_t m1 = audio.blocks > 0 ? audio.block_media_milli[(dma_idx + 3u) & 3u] : m0;
        uint64_t rest_milli = m0;
        if (rest >= 0 && rest <= 2 * AUDIO_SAMPLES) {
            if (rest <= AUDIO_SAMPLES)
                rest_milli = (m0 * (uint64_t)rest) / AUDIO_SAMPLES;
            else
                rest_milli = m0 + (m1 * (uint64_t)(rest - AUDIO_SAMPLES)) / AUDIO_SAMPLES;
        }
        uint64_t played_media_milli = audio.submitted_media_milli >= rest_milli
            ? audio.submitted_media_milli - rest_milli : 0;
        uint64_t played_media = played_media_milli / 1000u;
        if (played_media < audio.clock_played_media_samples)
            played_media = audio.clock_played_media_samples;
        /* Get the clock before publishing: this call can wait on controls_lock. */
        uint64_t anchor = playback_now_us();
        ++audio.clock_sequence;
        __asm__ volatile("" ::: "memory");
        audio.clock_played_samples = (unsigned)played_media;
        audio.clock_played_media_samples = played_media;
        audio.clock_speed_pct = speed;
        audio.clock_anchor_us = anchor;
        __asm__ volatile("" ::: "memory");
        ++audio.clock_sequence;
        ++audio.blocks;
        if (fast_slot_consumed) {
            ++audio.consumed;
            sceKernelSignalSema(audio.space, 1);
        }
#else
        if (audio.eof && audio.consumed == audio.produced) break;
        uint64_t before = sceKernelGetSystemTimeWide();
        int empty = audio.consumed == audio.produced;
        if (audio_wait(audio.ready) < 0) break;
        if (audio.consumed == audio.produced) continue;
        unsigned waited = sceKernelGetSystemTimeWide() - before;
        if (empty && !audio.eof && waited > 1000) {
            ++audio.underruns;
            if (waited > audio.max_wait_us) audio.max_wait_us = waited;
        }
        while (playback_is_paused() && !audio.stop && !quit_requested)
            sceKernelDelayThread(10000);
        if (audio.stop || quit_requested) break;
        unsigned slot = audio.consumed % AUDIO_BLOCKS;
        unsigned buffered = audio.produced - audio.consumed;
        if (!audio.eof && buffered < audio.min_buffer_blocks) audio.min_buffer_blocks = buffered;
        before = sceKernelGetSystemTimeWide();
        if (!audio.first_output_us) audio.first_output_us = before;
        int16_t *dma = audio.pcm[slot];
        sceKernelDcacheWritebackRange(dma, sizeof(audio.pcm[0]));
        int ret = sceAudioSRCOutputBlocking(PSP_AUDIO_VOLUME_MAX, dma);
        if (ret < 0) { audio.error = ret; break; }
        uint64_t returned = sceKernelGetSystemTimeWide();
        if (!audio.first_return_us) audio.first_return_us = returned;
        if (audio.last_output_us && returned - audio.last_output_us > audio.max_output_gap_us)
            audio.max_output_gap_us = returned - audio.last_output_us;
        uint64_t expected = audio.first_return_us +
            (uint64_t)audio.blocks * AUDIO_SAMPLES * 1000000 / audio.rate;
        if (returned > expected && returned - expected > audio.max_clock_drift_us)
            audio.max_clock_drift_us = returned - expected;
        audio.last_output_us = returned;
        audio.submitted_samples += AUDIO_SAMPLES;
        int rest = sceAudioOutput2GetRestSample();
        audio.rest_samples = rest;
        unsigned played = audio.submitted_samples - AUDIO_SAMPLES;
        if (rest >= 0 && rest <= 2 * AUDIO_SAMPLES &&
            audio.submitted_samples >= (unsigned)rest)
            played = audio.submitted_samples - rest;
        /* Get the clock before publishing: this call can wait on controls_lock. */
        uint64_t anchor = playback_now_us();
        ++audio.clock_sequence;
        __asm__ volatile("" ::: "memory");
        audio.clock_played_samples = played;
        audio.clock_anchor_us = anchor;
        __asm__ volatile("" ::: "memory");
        ++audio.clock_sequence;
        ++audio.blocks;
        ++audio.consumed;
        sceKernelSignalSema(audio.space, 1);
#endif
    }
    /* SRC can retain the last two blocks after the blocking call returns. */
    if (!audio.stop && !quit_requested)
        sceKernelDelayThread(2 * AUDIO_SAMPLES * 1000000u / audio.rate);
    return 0;
}

/* Copy the probe results of the video context when it demuxes the same
 * container. Returns 1 when adopted, 0 when the layouts differ. */
static int audio_adopt_probe(const AVFormatContext *probed)
{
    if (!probed || probed->nb_streams != audio.format->nb_streams) return 0;
    const int index = av_find_best_stream((AVFormatContext *)probed, AVMEDIA_TYPE_AUDIO,
                                          -1, -1, NULL, 0);
    if (index < 0) return 0;
    const AVStream *from = probed->streams[index];
    AVStream *to = audio.format->streams[index];
    if (to->codecpar->codec_type != AVMEDIA_TYPE_AUDIO ||
        to->codecpar->codec_id != from->codecpar->codec_id) return 0;
    int ret = avcodec_parameters_copy(to->codecpar, from->codecpar);
    if (ret < 0) return ret;
    audio.format->start_time = probed->start_time;
    audio.stream = index;
    return 1;
}

static int audio_start_workers(const char *run_path)
{
    int ret;
    (void)run_path;
    audio.space = sceKernelCreateSema("pcm_space", 0, AUDIO_BLOCKS - 4, AUDIO_BLOCKS - 4, NULL);
    audio.ready = sceKernelCreateSema("pcm_ready", 0, 0, AUDIO_BLOCKS + 1, NULL);
    audio.go = sceKernelCreateSema("pcm_start", 0, 0, 1, NULL);
    if (audio.space < 0 || audio.ready < 0 || audio.go < 0) return -101;
    audio.decoder_thread = sceKernelCreateThread("aac_decode", audio_decode_thread,
                           0x18, 128 * 1024, PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU, NULL);
    audio.output_thread = sceKernelCreateThread("pcm_output", audio_output_thread,
                           0x10,
#if BILI_EXTENDED_FEATURES
                           32 * 1024,
#else
                           16 * 1024,
#endif
                           PSP_THREAD_ATTR_USER, NULL);
    if (audio.decoder_thread < 0 || audio.output_thread < 0) return -102;
    source_memory("audio_workers_created");
    ret = sceKernelStartThread(audio.decoder_thread, 0, NULL);
    if (ret < 0) return ret;
    ret = sceKernelStartThread(audio.output_thread, 0, NULL);
    if (ret < 0) return ret;
    while (audio.produced < AUDIO_PREFILL && !audio.eof && !audio.error && !audio.stop && !quit_requested)
        sceKernelDelayThreadCB(10000);
    source_memory("audio_prefill");
    if (audio.error) return audio.error;
    if (audio.stop || quit_requested || !audio.produced) return -103;
    audio.epoch_us = playback_now_us() + audio_start_delay_us;
    pacer_startup_ready = 1;
    return sceKernelSignalSema(audio.go, 1);
}

/* probed: the already-probed video context when audio shares its source,
 * otherwise NULL. */
static int audio_open(const char *source, const PspVideoSource *stream,
                      const AVFormatContext *probed, const char *run_path)
{
    memset(&audio, 0, sizeof(audio));
    audio.space = audio.ready = audio.go = -1;
    audio.decoder_thread = audio.output_thread = -1;
    audio.first_pts_us = AV_NOPTS_VALUE;
    audio.min_buffer_blocks = AUDIO_BLOCKS;
    int ret = source_open(&audio.format, source, stream, &audio.input_io);
    if (ret < 0) return ret;
    source_memory("audio_source");
    /* Probing sets start_time, which aligns seek and resume targets with the
     * video context, and decodes a frame to resolve implicit HE-AAC SBR/PS:
     * the MP4 header then reports only the core rate and channel count.
     * For a muxed input the video context has already probed this
     * container; reuse it, since probing here opens an unused H.264 decoder
     * (stream discard does not prevent that) while video reference frames
     * are live. A separate audio-only input is probed directly. */
    const int adopted = audio_adopt_probe(probed);
    if (adopted < 0) return adopted;
    if (!adopted) {
        ret = avformat_find_stream_info(audio.format, NULL);
        if (ret < 0) return ret;
        audio.stream = av_find_best_stream(audio.format, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    }
    source_memory("audio_probe");
    if (audio.stream < 0) return audio.stream;
    WLOG_I(WLC_PLAYER, "AUDIO origin_us=%lld probe=%s", (long long)source_origin_us(audio.format),
           adopted ? "shared" : "own");
    ret = source_start_at(audio.format, audio.stream, playback_start_ms);
    if (ret < 0) return ret;
    for (unsigned i = 0; i < audio.format->nb_streams; ++i)
        if ((int)i != audio.stream) audio.format->streams[i]->discard = AVDISCARD_ALL;
    const AVCodec *decoder = avcodec_find_decoder_by_name("aac");
    if (!decoder) return AVERROR_DECODER_NOT_FOUND;
    audio.codec = avcodec_alloc_context3(decoder);
    if (!audio.codec) return AVERROR(ENOMEM);
    ret = avcodec_parameters_to_context(audio.codec, audio.format->streams[audio.stream]->codecpar);
    if (ret < 0) return ret;
    audio.codec->pkt_timebase = audio.format->streams[audio.stream]->time_base;
    audio.codec->thread_count = 1;
    ret = avcodec_open2(audio.codec, decoder, NULL);
    if (ret < 0) return ret;
    source_memory("audio_codec");
    audio.rate = audio.codec->sample_rate;
    audio.channels = audio.codec->ch_layout.nb_channels;
    WLOG_I(WLC_PLAYER, "AUDIO codec=%s rate=%d channels=%d output_channels=2",
           decoder->name, audio.rate, audio.channels);
    if (audio.channels != 1 && audio.channels != 2) return AVERROR(EINVAL);
#if BILI_EXTENDED_FEATURES
    audio_speed_init(&audio.speed, audio.rate);
    audio.clock_speed_pct = 100;
#endif
    audio.frame = av_frame_alloc();
    audio.packet = av_packet_alloc();
    if (!audio.frame || !audio.packet) return AVERROR(ENOMEM);
    for (int tries = 0; tries < 20; ++tries) {
        ret = sceAudioSRCChReserve(AUDIO_SAMPLES, audio.rate, 2);
        if (ret >= 0 || ((unsigned)ret != 0x80260002u && (unsigned)ret != 0x80268002u))
            break;
        sceKernelDelayThread(100000);
    }
    if (ret < 0) return ret;
    audio.reserved = 1;
    return audio_start_workers(run_path);
}

static void audio_close(int drain)
{
    if (drain && audio.output_thread >= 0 && !audio.error && !quit_requested) {
        unsigned active_wait = 0;
        while (!quit_requested) {
            SceUInt timeout = 100000;
            if (sceKernelWaitThreadEndCB(audio.output_thread, &timeout) >= 0) break;
            if (!playback_is_paused()) active_wait += 100000;
            if (active_wait >= 10000000) { audio.error = -104; break; }
            // Native presentation has joined before final audio draining.
            if (presenter) present_video(NULL, PSP_VIDEO_PIXEL_FORMAT_YUV420P);
        }
    }
    audio.stop = 1;
    if (!drain && !playback_seeking) {
        if (video_io_source && video_io_source->cancel)
            video_io_source->cancel(video_io_source->opaque);
        if (audio_io_source && audio_io_source != video_io_source && audio_io_source->cancel)
            audio_io_source->cancel(audio_io_source->opaque);
    }
    if (!drain && playback_seeking) {
        if (video_io_source && video_io_source->interrupt_reads)
            video_io_source->interrupt_reads(video_io_source->opaque, 1);
        if (audio_io_source && audio_io_source != video_io_source && audio_io_source->interrupt_reads)
            audio_io_source->interrupt_reads(audio_io_source->opaque, 1);
    }
    SceUID threads[] = {audio.decoder_thread, audio.output_thread};
    for (unsigned i = 0; i < 2; ++i) if (threads[i] >= 0) {
        sceKernelWaitThreadEndCB(threads[i], NULL);
        sceKernelDeleteThread(threads[i]);
    }
    audio.decoder_thread = audio.output_thread = -1;
    if (audio.reserved) {
        /* A stopped sample may still own two DMA periods in the SRC hardware.
         * Let those finish before release. The release can still report busy
         * while the last period drains, so retry before the next playback. */
        sceKernelDelayThread(2*AUDIO_SAMPLES*1000000u/audio.rate);
        int released=-1;
        for (int tries = 0; tries < 20; ++tries) {
            released=sceAudioSRCChRelease();
            if (released >= 0) break;
            sceKernelDelayThread(100000);
        }
        if(released<0)audio.error=released;
        else audio.reserved = 0;
    }
    SceUID sems[] = {audio.space, audio.ready, audio.go};
    for (unsigned i = 0; i < 3; ++i) if (sems[i] >= 0) sceKernelDeleteSema(sems[i]);
    audio.space = audio.ready = audio.go = -1;
    av_packet_free(&audio.packet);
    av_frame_free(&audio.frame);
    avcodec_free_context(&audio.codec);
    source_close(&audio.format,&audio.input_io);
}

static int64_t audio_clock_us(void)
{
#if BILI_EXTENDED_FEATURES
    unsigned seq;
    uint64_t samples;
    uint64_t anchor;
    int speed;
    do {
        seq = audio.clock_sequence;
        __asm__ volatile("" ::: "memory");
        samples = audio.clock_played_media_samples;
        anchor = audio.clock_anchor_us;
        speed = audio.clock_speed_pct;
        __asm__ volatile("" ::: "memory");
    } while ((seq & 1) || seq != audio.clock_sequence);
    if (speed < 50) speed = playback_current_speed_pct();
    int64_t now = playback_now_us();
    if (!anchor) return audio.first_pts_us + (now - (int64_t)audio.epoch_us) * speed / 100;
    int64_t elapsed = now - (int64_t)anchor;
    if (elapsed < 0) elapsed = 0;
    /* Bound interpolation while more PCM may arrive. After the last submitted
     * block, continue from the same anchor so a longer video can reach EOF. */
    int64_t block_us = (int64_t)AUDIO_SAMPLES * 1000000 / audio.rate;
    if (!(audio.eof && audio.consumed == audio.produced && audio_speed_empty(&audio.speed)) &&
        elapsed > block_us)
        elapsed = block_us;
    return audio.first_pts_us + (int64_t)(samples * 1000000ULL / (uint64_t)audio.rate) +
           elapsed * speed / 100;
#else
    unsigned seq, samples;
    uint64_t anchor;
    do {
        seq = audio.clock_sequence;
        __asm__ volatile("" ::: "memory");
        samples = audio.clock_played_samples;
        anchor = audio.clock_anchor_us;
        __asm__ volatile("" ::: "memory");
    } while ((seq & 1) || seq != audio.clock_sequence);
    int64_t now = playback_now_us();
    if (!anchor) return audio.first_pts_us + now - (int64_t)audio.epoch_us;
    int64_t elapsed = now - (int64_t)anchor;
    if (elapsed < 0) elapsed = 0;
    /* Bound interpolation while more PCM may arrive. After the last submitted
     * block, continue from the same anchor so a longer video can reach EOF. */
    int64_t block_us = (int64_t)AUDIO_SAMPLES * 1000000 / audio.rate;
    if (!(audio.eof && audio.consumed == audio.produced) && elapsed > block_us)
        elapsed = block_us;
    return audio.first_pts_us + (int64_t)samples * 1000000 / audio.rate + elapsed;
#endif
}
static int audio_playback_failed(void)
{
    return audio.stop || audio.error;
}
static uint64_t audio_video_deadline(int64_t pts, AVRational timebase)
{
    int64_t delta = av_rescale_q(pts, timebase, AV_TIME_BASE_Q) - audio_clock_us();
    int64_t deadline = sceKernelGetSystemTimeWide() + delta;
    return deadline > 0 ? deadline : 0;
}

static void audio_report(FILE *out)
{
    fprintf(out, "  \"audio_adaptive\": %d,\n  \"audio_adaptive_packets\": %u,\n",
            PSP_AUDIO_ADAPTIVE, audio.adaptive_packets);
    fprintf(out, "  \"audio_video_lead_us\": %u,\n", PSP_AUDIO_VIDEO_LEAD_US);
    fprintf(out, "  \"audio_eof\": %d,\n  \"audio_produced_blocks\": %u,\n"
            "  \"audio_consumed_blocks\": %u,\n", audio.input_eof, audio.produced, audio.consumed);
    fprintf(out, "  \"audio_rest_samples\": %d,\n", audio.rest_samples);
    fprintf(out, "  \"audio_dma_staging_blocks\": 4,\n");
    fprintf(out, "  \"audio_first_pts_us\": %lld,\n  \"audio_epoch_us\": %llu,\n",
            (long long)audio.first_pts_us, (unsigned long long)audio.epoch_us);
    fprintf(out, "  \"presented\": %u,\n  \"dropped\": %u,\n", pacer_presented, pacer_dropped);
    fprintf(out, "  \"present_max_late_us\": %lld,\n  \"present_mean_late_us\": %lld,\n",
            (long long)pacer_max_late_us,
            (long long)(pacer_presented ? pacer_total_late_us / pacer_presented : 0));
    fprintf(out, "  \"audio_rate\": %d,\n  \"audio_source_channels\": %d,\n"
                 "  \"audio_error\": %d,\n", audio.rate, audio.channels, audio.error);
    fprintf(out, "  \"audio_source_samples\": %llu,\n  \"audio_submitted_samples\": %llu,\n",
            (unsigned long long)audio.source_samples, (unsigned long long)audio.submitted_samples);
    fprintf(out, "  \"audio_underruns\": %u,\n  \"audio_max_wait_us\": %u,\n", audio.underruns, audio.max_wait_us);
    fprintf(out, "  \"audio_decode_us\": %llu,\n  \"audio_convert_us\": %llu,\n",
            (unsigned long long)audio.decode_us, (unsigned long long)audio.convert_us);
    fprintf(out, "  \"audio_max_decode_us\": %u,\n  \"audio_blocks\": %u,\n", audio.max_decode_us, audio.blocks);
    fprintf(out, "  \"audio_max_output_gap_us\": %u,\n  \"audio_max_clock_drift_us\": %u,\n"
            "  \"audio_min_buffer_blocks\": %u,\n", audio.max_output_gap_us,
            audio.max_clock_drift_us, audio.min_buffer_blocks);
    fprintf(out, "  \"audio_first_output_us\": %llu,\n  \"audio_last_output_us\": %llu,\n",
            (unsigned long long)audio.first_output_us, (unsigned long long)audio.last_output_us);
}
#endif
