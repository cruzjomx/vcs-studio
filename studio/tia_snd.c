/*
 * tia_snd.c - TIA sound for the editors (effect and song preview) and the
 * audio output of the built-in player.
 *
 * The preview synthesizer follows the TIA channel structure: a 5-bit
 * frequency divider (AUDF) clocked at ~31.4 kHz feeds the waveform
 * generator selected by AUDC (pure tones, 4/5/9-bit polynomial noise);
 * the output bit is scaled by AUDV. It is close enough to judge pitch and
 * texture while editing; the emulator (emu/hw.c) is used for the game.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdlib.h>
#include <string.h>
#include "studio.h"
#include "a26emu.h"

#define TIA_RATE 31400

typedef struct {
    uint8_t c, f, v;
    int div, phase, out;
    uint32_t p4, p5, p9;
} channel;

static SDL_AudioDeviceID dev;
static int out_rate = 44100;
static channel ch[2];
static uint8_t seq[1024][6];         /* register frames to play, 60 Hz */
static int seq_len, seq_pos, tick_frac, emu_mode;
static uint8_t *pcm;
static size_t pcm_len, pcm_pos;
static int pcm_rate;
static double pcm_acc;
static double frame_acc;

static int bit_poly(uint32_t *s, int bits, int tap)
{
    int b = ((*s >> (bits - 1)) ^ (*s >> (tap - 1))) & 1;
    *s = ((*s << 1) | (uint32_t)b) & ((1u << bits) - 1);
    return b;
}

/* one clock of the waveform generator, after the AUDF divider */
static void clock_wave(channel *k)
{
    switch (k->c & 15) {
    case 0: case 11: k->out = 1; break;
    case 1: k->out = bit_poly(&k->p4, 4, 3); break;
    case 2: if (++k->phase >= 15) { k->phase = 0; k->out = bit_poly(&k->p4, 4, 3); } break;
    case 3: if (bit_poly(&k->p5, 5, 3)) k->out = bit_poly(&k->p4, 4, 3); break;
    case 4: case 5: k->out ^= 1; break;
    case 6: case 10: if (++k->phase >= 31) k->phase = 0; k->out = k->phase < 18; break;
    case 7: case 9: k->out = bit_poly(&k->p5, 5, 3); break;
    case 8: k->out = bit_poly(&k->p9, 9, 5); break;
    case 12: case 13: if (++k->phase >= 3) { k->phase = 0; k->out ^= 1; } break;
    case 14: if (++k->phase >= 93) k->phase = 0; k->out = k->phase < 54; break;
    case 15: if (++k->phase >= 3) { k->phase = 0; if (bit_poly(&k->p5, 5, 3)) k->out ^= 1; } break;
    }
}

static int16_t tia_sample(void)
{
    int s = 0;
    for (int i = 0; i < 2; i++) {
        channel *k = &ch[i];
        if (++k->div > k->f) { k->div = 0; clock_wave(k); }
        s += k->out ? k->v : 0;
    }
    return (int16_t)(s * 900);
}

static void audio_cb(void *user, Uint8 *stream, int len)
{
    int16_t *out = (int16_t *)stream;
    int n = len / 2;
    (void)user;
    if (emu_mode) {
        /* the emulator produces 31440 Hz mono: resample by stepping */
        static int16_t buf[4096];
        static int have, pos;
        static double acc;
        for (int i = 0; i < n; i++) {
            if (pos >= have) { have = a26emu_audio(buf, 4096); pos = 0; if (!have) { out[i] = 0; continue; } }
            out[i] = buf[pos];
            acc += (double)A26EMU_AUDIO_RATE / out_rate;
            while (acc >= 1.0 && pos < have) { pos++; acc -= 1.0; }
        }
        return;
    }
    if (pcm) {
        /* 4-bit sample preview, as the CDFJ sample mode plays it */
        for (int i = 0; i < n; i++) {
            size_t k = pcm_pos >> 1;
            if (k >= pcm_len) { out[i] = 0; continue; }
            int v = pcm_pos & 1 ? pcm[k] & 15 : pcm[k] >> 4;
            out[i] = (int16_t)((v - 8) * 1800);
            pcm_acc += (double)pcm_rate / out_rate;
            while (pcm_acc >= 1.0) { pcm_pos++; pcm_acc -= 1.0; }
        }
        return;
    }
    for (int i = 0; i < n; i++) {
        frame_acc += 60.0 / out_rate;
        if (frame_acc >= 1.0) {
            frame_acc -= 1.0;
            if (seq_pos < seq_len) {
                ch[0].c = seq[seq_pos][0]; ch[0].f = seq[seq_pos][1]; ch[0].v = seq[seq_pos][2];
                ch[1].c = seq[seq_pos][3]; ch[1].f = seq[seq_pos][4]; ch[1].v = seq[seq_pos][5];
                seq_pos++;
            } else {
                ch[0].v = ch[1].v = 0;
            }
        }
        /* TIA samples at 31.4 kHz, output at out_rate: hold and step */
        tick_frac += TIA_RATE;
        static int16_t last;
        while (tick_frac >= out_rate) { tick_frac -= out_rate; last = tia_sample(); }
        out[i] = last;
    }
}

void snd_init(void)
{
    SDL_AudioSpec want, got;
    memset(&want, 0, sizeof want);
    want.freq = 44100;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    want.callback = audio_cb;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
    if (!dev) return;
    out_rate = got.freq;
    ch[0].p4 = ch[1].p4 = 0xF;
    ch[0].p5 = ch[1].p5 = 0x1F;
    ch[0].p9 = ch[1].p9 = 0x1FF;
    SDL_PauseAudioDevice(dev, 0);
}

void snd_play_sfx(const uint8_t (*f)[3], int n)
{
    if (!dev) return;
    snd_stop();
    SDL_LockAudioDevice(dev);
    seq_len = n < 1024 ? n : 1024;
    for (int i = 0; i < seq_len; i++) {
        seq[i][0] = seq[i][1] = seq[i][2] = 0;
        seq[i][3] = f[i][0]; seq[i][4] = f[i][1]; seq[i][5] = f[i][2];
    }
    seq_pos = 0;
    SDL_UnlockAudioDevice(dev);
}

int song_flatten(const asset *s, event *mel, int *nmel, event *bass, int *nbass, int max)
{
    *nmel = *nbass = 0;
    for (int o = 0; o < s->norder; o++) {
        char nm[12];
        int tr = 0;
        size_t k = strcspn(s->order[o], "+-");
        snprintf(nm, sizeof nm, "%.*s", (int)k, s->order[o]);
        if (s->order[o][k]) tr = atoi(s->order[o] + k);
        for (int p = 0; p < s->npat; p++) {
            if (strcmp(s->pat[p].name, nm)) continue;
            const pattern *pt = &s->pat[p];
            for (int v = 0; v < 2; v++) {
                const event *src = v ? pt->bass : pt->mel;
                event *dst = v ? bass : mel;
                int n = v ? pt->nbass : pt->nmel, *cnt = v ? nbass : nmel;
                for (int i = 0; i < n && *cnt < max; i++) {
                    event e = src[i];
                    if (e.note && tr) {
                        int nn = e.note + tr;
                        e.note = (uint8_t)(nn < 1 ? 1 : nn > 127 ? 127 : nn);
                    }
                    dst[(*cnt)++] = e;
                }
            }
        }
    }
    return 0;
}

/* Renders the song into register frames: same rules as sdk/arm/a26_sound.c */
void snd_play_song(const asset *s)
{
    uint8_t notes[128][2];
    static event mel[1024], bass[1024];
    int nmel, nbass;
    if (!dev) return;
    void tia_tuning(int pal, uint8_t n[128][2]);
    tia_tuning(!strcmp(project.standard, "PAL"), notes);
    song_flatten(s, mel, &nmel, bass, &nbass, 1024);
    snd_stop();
    SDL_LockAudioDevice(dev);
    memset(seq, 0, sizeof seq);
    for (int v = 0; v < 2; v++) {
        const event *ev = v ? bass : mel;
        int n = v ? nbass : nmel, t = 0;
        for (int pass = 0; pass < 4 && n; pass++)
            for (int i = 0; i < n && t < 1024; i++)
                for (int k = 0; k < ev[i].frames && t < 1024; k++, t++) {
                    int vol = ev[i].note ? s->volume : 0;
                    if (s->nenv && vol) vol = vol * s->env[k < s->nenv ? k : s->nenv - 1] >> 4;
                    seq[t][v * 3] = notes[ev[i].note][0];
                    seq[t][v * 3 + 1] = notes[ev[i].note][1];
                    seq[t][v * 3 + 2] = (uint8_t)vol;
                }
    }
    seq_len = 1024;
    seq_pos = 0;
    SDL_UnlockAudioDevice(dev);
}

void snd_play_pcm(const uint8_t *data, size_t n, int rate)
{
    if (!dev) return;
    SDL_LockAudioDevice(dev);
    free(pcm);
    pcm = malloc(n);
    memcpy(pcm, data, n);
    pcm_len = n;
    pcm_pos = 0;
    pcm_rate = rate;
    pcm_acc = 0;
    SDL_UnlockAudioDevice(dev);
}

void snd_stop(void)
{
    if (!dev) return;
    SDL_LockAudioDevice(dev);
    free(pcm);
    pcm = NULL;
    seq_len = seq_pos = 0;
    SDL_UnlockAudioDevice(dev);
}

void snd_emulator(int on)
{
    if (!dev) return;
    SDL_LockAudioDevice(dev);
    emu_mode = on;
    SDL_UnlockAudioDevice(dev);
}
