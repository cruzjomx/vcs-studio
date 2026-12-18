/*
 * a26_sound.c - TIA sound: effect player on channel 1, two-voice music on
 * channel 0 (melody) and channel 1 (bass, only while no effect plays).
 *
 * Space Hive (v5.2) moved its music from the CDFJ digital mode back to the
 * TIA oscillators: the digital mode hums whenever the 6507 stops copying
 * samples while the ARM works. The runtime follows the same rule: music and
 * effects are TIA registers written once per frame in VBLANK.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "a26.h"
#include "a26_internal.h"

static const a26_sfx_frame *sfx;
static const a26_song *song;
static const uint8_t *seq[2];
static uint8_t timer[2], note[2], env_pos[2];
static uint8_t reg[6];
static uint8_t manual[2], manual_reg[2][3];

__attribute__((weak)) const a26_sfx_frame *const a26_sfx[] = { 0 };
__attribute__((weak)) const a26_song *const a26_songs[] = { 0 };
__attribute__((weak)) const uint8_t a26_notes[][2] = { { 0, 0 } };

void sfx_play_data(const a26_sfx_frame *s) { sfx = s; }
void sfx_play(int id) { sfx_play_data(a26_sfx[id]); }
int sfx_busy(void) { return sfx != 0; }

void music_play_data(const a26_song *s)
{
    song = s;
    seq[0] = s ? s->melody : 0;
    seq[1] = s ? s->bass : 0;
    timer[0] = timer[1] = 0;
}

void music_play(int id) { music_play_data(a26_songs[id]); }
void music_stop(void) { music_play_data(0); }

void audio_set(int ch, uint8_t c, uint8_t f, uint8_t v)
{
    ch &= 1;
    manual[ch] = 1;
    manual_reg[ch][0] = c; manual_reg[ch][1] = f; manual_reg[ch][2] = v;
}

/* Advances voice v of the song; returns the volume to use (0 = silent). */
static uint8_t voice_step(int v)
{
    const uint8_t *p = seq[v];
    uint8_t vol, e;
    if (!p) return 0;
    if (!timer[v]) {
        if (p[0] == 0xFF) p = v ? song->bass : song->melody;
        if (p[0] == 0xFE) { seq[v] = 0; return 0; }
        note[v] = p[0];
        timer[v] = p[1];
        seq[v] = p + 2;
        env_pos[v] = 0;
    }
    timer[v]--;
    if (!note[v]) return 0;
    vol = song->volume;
    if (song->envelope) {
        e = song->envelope[env_pos[v]];
        if (e == 0xFF) e = env_pos[v] ? song->envelope[env_pos[v] - 1] : 15;
        else env_pos[v]++;
        vol = (uint8_t)((vol * e) >> 4);
    }
    return vol;
}

void a26_sound_frame(void)
{
    uint8_t v;
    reg[2] = reg[5] = 0;
    if (song) {
        v = voice_step(0);
        reg[0] = a26_notes[note[0]][0]; reg[1] = a26_notes[note[0]][1]; reg[2] = v;
        v = voice_step(1);
        reg[3] = a26_notes[note[1]][0]; reg[4] = a26_notes[note[1]][1]; reg[5] = v;
    }
    if (sfx) {
        if (sfx->c == 0xFF) sfx = 0;
        else { reg[3] = sfx->c; reg[4] = sfx->f; reg[5] = sfx->v; sfx++; }
    }
    /* digital speech owns channel 0: AUDC0 0 outputs the volume register,
     * which the kernel feeds from AMPLITUDE */
    if (a26_voice_frame(reg[2])) reg[0] = reg[1] = 0;
    for (int ch = 0; ch < 2; ch++)
        if (manual[ch]) {
            reg[ch * 3] = manual_reg[ch][0];
            reg[ch * 3 + 1] = manual_reg[ch][1];
            reg[ch * 3 + 2] = manual_reg[ch][2];
            manual[ch] = 0;
        }
}

void a26_sound_out(uint8_t *audc0)
{
    /* comm order: AUDC0 AUDF0 AUDV0 AUDC1 AUDF1 AUDV1 */
    for (int i = 0; i < 6; i++) audc0[i] = reg[i];
}
