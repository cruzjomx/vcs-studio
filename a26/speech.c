/*
 * speech.c - SpeakJet allophone table, game-word dictionary and fallback
 * letter-to-sound rules.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "speech.h"

const spj_allophone spj_table[] = {
    { 0, "P0", "pause 0 ms" }, { 1, "P1", "pause 100 ms" }, { 2, "P2", "pause 200 ms" },
    { 3, "P3", "pause 700 ms" }, { 4, "P4", "pause 30 ms" }, { 5, "P5", "pause 60 ms" },
    { 6, "P6", "pause 90 ms" }, { 7, "FAST", "next phoneme fast" }, { 8, "SLOW", "next phoneme slow" },
    { 14, "STRESS", "next phoneme stressed" }, { 15, "RELAX", "next phoneme relaxed" },
    { 31, "RESET", "reset" },
    { 128, "IY", "see" }, { 129, "IH", "sit" }, { 130, "EY", "gate" }, { 131, "EH", "met" },
    { 132, "AY", "hat" }, { 133, "AX", "cotton" }, { 134, "UX", "up" }, { 135, "OH", "hot" },
    { 136, "AW", "father" }, { 137, "OW", "over" }, { 138, "UH", "book" }, { 139, "UW", "food" },
    { 140, "MM", "milk" }, { 141, "NE", "nip" }, { 142, "NO", "no" }, { 143, "NGE", "think" },
    { 144, "NGO", "song" }, { 145, "LE", "lake" }, { 146, "LO", "clock" }, { 147, "WW", "wool" },
    { 148, "RR", "ray" }, { 149, "IYRR", "clear" }, { 150, "EYRR", "hair" }, { 151, "AXRR", "bird" },
    { 152, "AWRR", "part" }, { 153, "OWRR", "corn" }, { 154, "EYIY", "ate" }, { 155, "OHIY", "fight" },
    { 156, "OWIY", "boy" }, { 157, "OHIH", "five" }, { 158, "IYEH", "yes" }, { 159, "EHLL", "spell" },
    { 160, "IYUW", "cute" }, { 161, "AXUW", "brown" }, { 162, "IHWW", "two" }, { 163, "AYWW", "our" },
    { 164, "OWWW", "go" }, { 165, "JH", "jet" }, { 166, "VV", "vest" }, { 167, "ZZ", "zoo" },
    { 168, "ZH", "azure" }, { 169, "DH", "that" }, { 170, "BE", "bear" }, { 171, "BO", "bone" },
    { 172, "EB", "cab" }, { 173, "OB", "sub" }, { 174, "DE", "deep" }, { 175, "DO", "dog" },
    { 176, "ED", "could" }, { 177, "OD", "bud" }, { 178, "GE", "get" }, { 179, "GO", "got" },
    { 180, "EG", "peg" }, { 181, "OG", "dog" }, { 182, "CH", "church" }, { 183, "HE", "help" },
    { 184, "HO", "hot" }, { 185, "WH", "white" }, { 186, "FF", "food" }, { 187, "SE", "see" },
    { 188, "SO", "so" }, { 189, "SH", "ship" }, { 190, "TH", "thin" }, { 191, "TT", "part" },
    { 192, "TU", "to" }, { 193, "TS", "parts" }, { 194, "KE", "key" }, { 195, "KO", "comb" },
    { 196, "EK", "speak" }, { 197, "OK", "book" }, { 198, "PE", "people" }, { 199, "PO", "paw" },
};
const int spj_count = (int)(sizeof spj_table / sizeof spj_table[0]);

/* word -> allophone names */
static const struct { const char *word, *ph; } dict[] = {
    { "a", "AX" }, { "again", "AX GE EH NE" }, { "alert", "AX LE AXRR TT" },
    { "atari", "AX TT AW RR IY" }, { "attack", "AX TT AY EK" }, { "avoid", "AX VV OWIY ED" },
    { "bonus", "BO OW NO AX SO" }, { "boss", "BO AW SO" }, { "button", "BO UX TT AX NO" },
    { "clear", "KE LE IYRR" }, { "congratulations", "KO AX NO GO RR AY CH AX LE EY SH AX NO ZZ" },
    { "danger", "DE EYIY NE JH AXRR" }, { "destroyed", "DE IH SE TT RR OWIY ED" },
    { "eight", "EYIY TT" }, { "energy", "EH NE AXRR JH IY" }, { "excellent", "EH EK SE EH LE AX NE TT" },
    { "extra", "EH EK SE TT RR AX" }, { "fire", "FF OHIY AXRR" }, { "five", "FF OHIH VV" },
    { "four", "FF OWRR" }, { "game", "GE EYIY MM" }, { "go", "GO OWWW" }, { "good", "GO UH ED" },
    { "great", "GE RR EYIY TT" }, { "hello", "HE EH LO OWWW" }, { "high", "HO OHIH" },
    { "hive", "HO OHIH VV" }, { "hurry", "HO AXRR IY" }, { "jump", "JH UX MM PE" },
    { "level", "LE EH VV EHLL" }, { "life", "LE OHIY FF" }, { "lives", "LE OHIH VV ZZ" },
    { "lose", "LE UW ZZ" }, { "mission", "MM IH SH AX NO" }, { "new", "NE IYUW" },
    { "nine", "NO OHIH NE" }, { "no", "NO OWWW" }, { "one", "WW UX NE" }, { "over", "OW VV AXRR" },
    { "pause", "PO AW ZZ" }, { "perfect", "PE AXRR FF EH EK TT" }, { "player", "PE LE EYIY AXRR" },
    { "power", "PO AYWW AXRR" }, { "press", "PE RR EH SE" }, { "ready", "RR EH DE IY" },
    { "record", "RR EH KO AXRR ED" }, { "score", "SE KO OWRR" }, { "seven", "SE EH VV AX NE" },
    { "six", "SE IH EK SE" }, { "stage", "SE TT EYIY JH" }, { "start", "SE TT AWRR TT" },
    { "studio", "SE TU UW DE IY OWWW" }, { "ten", "TT EH NE" }, { "the", "DH AX" },
    { "three", "TH RR IY" }, { "time", "TT OHIH MM" }, { "to", "TU UW" }, { "two", "TU IHWW" },
    { "up", "UX PE" }, { "vcs", "VV IY SE IY EH SE" }, { "victory", "VV IH EK TT AXRR IY" },
    { "vox", "VV AW EK SE" }, { "warning", "WW OWRR NO IH NGO" }, { "wave", "WW EYIY VV" },
    { "welcome", "WW EH LE KO UX MM" }, { "win", "WW IH NE" }, { "winner", "WW IH NE AXRR" },
    { "yes", "IYEH SE" }, { "you", "IYUW" }, { "zero", "ZZ IYRR OWWW" },
};

int speech_code(const char *name)
{
    for (int i = 0; i < spj_count; i++)
        if (!strcmp(spj_table[i].name, name)) return spj_table[i].code;
    return -1;
}

const char *speech_name(uint8_t code)
{
    for (int i = 0; i < spj_count; i++)
        if (spj_table[i].code == code) return spj_table[i].name;
    return NULL;
}

static int emit_names(const char *ph, uint8_t *out, int n, int max)
{
    char buf[256], *tok;
    snprintf(buf, sizeof buf, "%s", ph);
    for (tok = strtok(buf, " "); tok && n < max; tok = strtok(NULL, " ")) {
        int c = speech_code(tok);
        if (c >= 0) out[n++] = (uint8_t)c;
    }
    return n;
}

/* Rough rules for words outside the dictionary: digraphs first, then
 * single letters. Good enough to get a draft to edit by ear. */
static int rules(const char *w, uint8_t *out, int n, int max)
{
    static const struct { const char *g, *ph; } r[] = {
        { "tion", "SH AX NO" }, { "ight", "OHIY TT" }, { "ee", "IY" }, { "ea", "IY" },
        { "oo", "UW" }, { "ou", "AYWW" }, { "ow", "OWWW" }, { "ai", "EYIY" }, { "ay", "EYIY" },
        { "oy", "OWIY" }, { "oi", "OWIY" }, { "ar", "AWRR" }, { "er", "AXRR" }, { "ir", "AXRR" },
        { "ur", "AXRR" }, { "or", "OWRR" }, { "ch", "CH" }, { "sh", "SH" }, { "th", "TH" },
        { "ph", "FF" }, { "ck", "EK" }, { "ng", "NGO" }, { "qu", "KE WW" }, { "wh", "WH" },
        { "ll", "LE" }, { "ss", "SE" }, { "a", "AY" }, { "b", "BE" }, { "c", "KE" }, { "d", "DE" },
        { "e", "EH" }, { "f", "FF" }, { "g", "GE" }, { "h", "HE" }, { "i", "IH" }, { "j", "JH" },
        { "k", "KE" }, { "l", "LE" }, { "m", "MM" }, { "n", "NE" }, { "o", "OH" }, { "p", "PE" },
        { "r", "RR" }, { "s", "SE" }, { "t", "TT" }, { "u", "UX" }, { "v", "VV" }, { "w", "WW" },
        { "x", "EK SE" }, { "y", "IY" }, { "z", "ZZ" },
    };
    size_t len = strlen(w);
    for (size_t i = 0; i < len && n < max;) {
        size_t k, best = 0;
        int hit = -1;
        if (i == len - 1 && w[i] == 'e' && len > 2) break;   /* silent final e */
        for (k = 0; k < sizeof r / sizeof r[0]; k++) {
            size_t gl = strlen(r[k].g);
            if (gl > best && !strncmp(w + i, r[k].g, gl)) { best = gl; hit = (int)k; }
        }
        if (hit < 0) { i++; continue; }
        n = emit_names(r[hit].ph, out, n, max);
        i += best;
    }
    return n;
}

int speech_from_text(const char *text, uint8_t *out, int max)
{
    int n = 0;
    char word[64];
    while (*text && n < max) {
        int k = 0;
        while (*text && !isalpha((unsigned char)*text)) {
            if (strchr(",.;!?", *text) && n < max) out[n++] = *text == ',' ? 1 : 2;
            text++;
        }
        while (isalpha((unsigned char)*text) && k < 63) word[k++] = (char)tolower((unsigned char)*text++);
        word[k] = 0;
        if (!k) break;
        size_t i;
        for (i = 0; i < sizeof dict / sizeof dict[0]; i++)
            if (!strcmp(dict[i].word, word)) break;
        n = i < sizeof dict / sizeof dict[0] ? emit_names(dict[i].ph, out, n, max) : rules(word, out, n, max);
        if (n < max) out[n++] = 4;    /* short gap between words */
    }
    return n;
}
