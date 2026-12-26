/*
 * codeedit.c - the source editor of VCS Studio.
 *
 * A plain text editor tuned for game code: C syntax colors with the runtime
 * API and the project's asset ids highlighted, completion of those names
 * (Tab or Enter), the prototype of the selected function in the status
 * line, build errors marked on their lines, undo, selection and clipboard.
 *
 * Keys: arrows, Home/End, PgUp/PgDn, Ctrl+Home/End, Shift to select,
 * Ctrl+A/C/X/V/Z/S, Tab indents (or completes), Esc closes the completion.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "studio.h"

#define MAX_UNDO 64
#define MAX_NAMES 512

static char *buf;                 /* the text, always NUL terminated */
static size_t len, cap;
static size_t cur, anchor;        /* cursor and selection anchor (== cur: none) */
static int top_line, dirty, focused, open_ok;
static char file[512];
static char *undo[MAX_UNDO];
static size_t undo_cur[MAX_UNDO];
static int nundo;
static int err_lines[32], nerr;

/* completion names: API functions/macros and asset ids */
typedef struct { char name[48]; char proto[160]; } api_name;
static api_name names[MAX_NAMES];
static int nnames, comp_sel, comp_n, comp_idx[8], comp_open;
static char status_proto[200];

static const char *keywords[] = {
    "auto", "break", "case", "char", "const", "continue", "default", "do", "double", "else", "enum",
    "extern", "float", "for", "goto", "if", "inline", "int", "long", "register", "return", "short",
    "signed", "sizeof", "static", "struct", "switch", "typedef", "union", "unsigned", "void",
    "volatile", "while", "uint8_t", "uint16_t", "uint32_t", "int8_t", "int16_t", "int32_t", "fx", NULL };

/* ---- buffer ---------------------------------------------------------------- */
static void reserve(size_t n)
{
    if (n + 1 <= cap) return;
    cap = (n + 1) * 2;
    buf = realloc(buf, cap);
}

static void push_undo(void)
{
    if (nundo == MAX_UNDO) { free(undo[0]); memmove(undo, undo + 1, sizeof undo[0] * (MAX_UNDO - 1)); memmove(undo_cur, undo_cur + 1, sizeof undo_cur[0] * (MAX_UNDO - 1)); nundo--; }
    undo[nundo] = strdup(buf ? buf : "");
    undo_cur[nundo++] = cur;
}

static void insert(const char *s, size_t n)
{
    reserve(len + n);
    memmove(buf + cur + n, buf + cur, len - cur + 1);
    memcpy(buf + cur, s, n);
    len += n;
    cur += n;
    anchor = cur;
    dirty = 1;
}

static void erase(size_t from, size_t to)
{
    if (to <= from) return;
    memmove(buf + from, buf + to, len - to + 1);
    len -= to - from;
    cur = anchor = from;
    dirty = 1;
}

static int has_sel(void) { return anchor != cur; }
static size_t sel_lo(void) { return anchor < cur ? anchor : cur; }
static size_t sel_hi(void) { return anchor < cur ? cur : anchor; }
static void delete_sel(void) { if (has_sel()) erase(sel_lo(), sel_hi()); }

static size_t line_start(size_t p) { while (p > 0 && buf[p - 1] != '\n') p--; return p; }
static size_t line_end(size_t p) { while (p < len && buf[p] != '\n') p++; return p; }

static int line_of(size_t p)
{
    int l = 0;
    for (size_t i = 0; i < p && i < len; i++) l += buf[i] == '\n';
    return l;
}

static size_t pos_of_line(int l)
{
    size_t p = 0;
    while (l > 0 && p < len) { if (buf[p++] == '\n') l--; }
    return p;
}

static int count_lines(void) { return line_of(len) + 1; }

/* ---- names ------------------------------------------------------------------ */
static void add_name(const char *n, const char *proto)
{
    if (nnames >= MAX_NAMES || strlen(n) < 2) return;
    for (int i = 0; i < nnames; i++) if (!strcmp(names[i].name, n)) return;
    snprintf(names[nnames].name, sizeof names[0].name, "%s", n);
    snprintf(names[nnames].proto, sizeof names[0].proto, "%s", proto);
    nnames++;
}

/* Function prototypes, macros and enum constants of a header. */
static void scan_header(const char *path)
{
    char *t = file_read(path, NULL), *line, *save = NULL;
    if (!t) return;
    for (line = strtok_r(t, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        char *p = line + strspn(line, " \t");
        if (!strncmp(p, "#define ", 8)) {
            char n[64];
            if (sscanf(p + 8, "%63[A-Za-z0-9_]", n) == 1 && strncmp(n, "A26_H", 5) && strncmp(n, "ASSETS_H", 8)) add_name(n, p);
            continue;
        }
        if (!strncmp(p, "enum", 4) || isupper((unsigned char)*p)) {
            /* enum { SPR_SHIP, SPR_BEE, ... } and continuation lines */
            for (char *q = p; *q; ) {
                if (isupper((unsigned char)*q)) {
                    char n[64];
                    int k = 0;
                    while ((isalnum((unsigned char)*q) || *q == '_') && k < 63) n[k++] = *q++;
                    n[k] = 0;
                    if (strchr(n, '_')) add_name(n, "constant");
                } else q++;
            }
            continue;
        }
        char *paren = strchr(p, '(');
        if (paren && strchr(p, ';') && *p != '*' && *p != '/') {
            char *e = paren;
            while (e > p && (isalnum((unsigned char)e[-1]) || e[-1] == '_')) e--;
            char n[64];
            snprintf(n, sizeof n, "%.*s", (int)(paren - e), e);
            if (n[0] && strncmp(n, "on_", 3)) add_name(n, p);
            else if (n[0]) add_name(n, p);
        }
    }
    free(t);
}

static void load_names(void)
{
    char path[1400];
    nnames = 0;
    snprintf(path, sizeof path, project_classic(&project) ? "%s/classic/classic.h" : "%s/arm/a26.h", sdk_root());
    scan_header(path);
    snprintf(path, sizeof path, "%s/build/assets.h", project_dir);
    scan_header(path);
}

static const api_name *find_name(const char *s, size_t n)
{
    for (int i = 0; i < nnames; i++)
        if (strlen(names[i].name) == n && !strncmp(names[i].name, s, n)) return &names[i];
    return NULL;
}

/* ---- file -------------------------------------------------------------------- */
int code_open(const char *rel, int line)
{
    char path[1600];
    size_t n;
    snprintf(path, sizeof path, "%s/%s", project_dir, rel);
    char *t = file_read(path, &n);
    if (!t) { set_status("cannot open %s", rel); return -1; }
    free(buf);
    buf = t;
    len = n;
    cap = n + 1;
    snprintf(file, sizeof file, "%s", rel);
    cur = anchor = line > 0 ? pos_of_line(line - 1) : 0;
    top_line = line > 5 ? line - 6 : 0;
    dirty = 0;
    for (int i = 0; i < nundo; i++) free(undo[i]);
    nundo = 0;
    comp_open = 0;
    open_ok = 1;
    load_names();
    return 0;
}

int code_is_open(void) { return open_ok; }
const char *code_file(void) { return file; }
int code_dirty(void) { return open_ok && dirty; }

int code_save(void)
{
    char path[1600];
    if (!open_ok) return 0;
    snprintf(path, sizeof path, "%s/%s", project_dir, file);
    if (file_write(path, buf, len)) { set_status("cannot write %s", file); return -1; }
    dirty = 0;
    set_status("saved %s", file);
    return 0;
}

void code_close(void) { open_ok = 0; focused = 0; }

/* Lines of `file` that the last build reported (file:line: error). */
void code_set_errors(const char *log)
{
    nerr = 0;
    for (const char *p = log; p && *p && nerr < 32; ) {
        char f[256];
        int l;
        if (sscanf(p, "%255[^:]:%d:", f, &l) == 2 && strstr(f, file) && file[0]) err_lines[nerr++] = l;
        p = strchr(p, '\n');
        if (p) p++;
    }
}

/* ---- completion --------------------------------------------------------------- */
static size_t word_start(size_t p)
{
    while (p > 0 && (isalnum((unsigned char)buf[p - 1]) || buf[p - 1] == '_')) p--;
    return p;
}

static void update_completion(void)
{
    size_t ws = word_start(cur), n = cur - ws;
    comp_n = 0;
    comp_open = 0;
    if (n < 2 || isdigit((unsigned char)buf[ws])) return;
    for (int i = 0; i < nnames && comp_n < 8; i++)
        if (!strncmp(names[i].name, buf + ws, n) && strlen(names[i].name) > n) comp_idx[comp_n++] = i;
    comp_open = comp_n > 0;
    comp_sel = 0;
}

static void accept_completion(void)
{
    size_t ws = word_start(cur);
    const char *n = names[comp_idx[comp_sel]].name;
    push_undo();
    erase(ws, cur);
    insert(n, strlen(n));
    comp_open = 0;
}

/* ---- keys ---------------------------------------------------------------------- */
static void move_to(size_t p, int shift)
{
    cur = p > len ? len : p;
    if (!shift) anchor = cur;
}

static void vertical(int dl, int shift)
{
    size_t ls = line_start(cur), col = cur - ls;
    int l = line_of(cur) + dl;
    if (l < 0) l = 0;
    size_t ns = pos_of_line(l), ne = line_end(ns);
    move_to(ns + (col < ne - ns ? col : ne - ns), shift);
}

int code_key(SDL_Event *e)
{
    if (!open_ok || !focused) return 0;
    if (e->type == SDL_TEXTINPUT) {
        push_undo();
        delete_sel();
        if (!strcmp(e->text.text, "}")) {
            /* closing a block on a line of its own: one level back */
            size_t ls = line_start(cur), k = ls;
            while (k < cur && buf[k] == ' ') k++;
            if (k == cur && cur - ls >= 4) { cur -= 4; erase(cur, cur + 4); }
        }
        insert(e->text.text, strlen(e->text.text));
        update_completion();
        return 1;
    }
    if (e->type != SDL_KEYDOWN) return e->type == SDL_KEYUP;
    SDL_Keycode k = e->key.keysym.sym;
    int ctrl = (e->key.keysym.mod & KMOD_CTRL) != 0, shift = (e->key.keysym.mod & KMOD_SHIFT) != 0;
    if (comp_open) {
        if (k == SDLK_DOWN) { comp_sel = (comp_sel + 1) % comp_n; return 1; }
        if (k == SDLK_UP) { comp_sel = (comp_sel + comp_n - 1) % comp_n; return 1; }
        if (k == SDLK_TAB || k == SDLK_RETURN) { accept_completion(); return 1; }
        if (k == SDLK_ESCAPE) { comp_open = 0; return 1; }
    }
    switch (k) {
    case SDLK_LEFT: move_to(cur ? cur - 1 : 0, shift); break;
    case SDLK_RIGHT: move_to(cur + 1, shift); break;
    case SDLK_UP: vertical(-1, shift); break;
    case SDLK_DOWN: vertical(1, shift); break;
    case SDLK_PAGEUP: vertical(-30, shift); break;
    case SDLK_PAGEDOWN: vertical(30, shift); break;
    case SDLK_HOME: move_to(ctrl ? 0 : line_start(cur), shift); break;
    case SDLK_END: move_to(ctrl ? len : line_end(cur), shift); break;
    case SDLK_BACKSPACE:
        push_undo();
        if (has_sel()) delete_sel(); else if (cur) erase(cur - 1, cur);
        update_completion();
        break;
    case SDLK_DELETE:
        push_undo();
        if (has_sel()) delete_sel(); else if (cur < len) erase(cur, cur + 1);
        break;
    case SDLK_RETURN: case SDLK_KP_ENTER: {
        /* keep the indentation, one level more after '{' */
        size_t ls = line_start(cur), ind = 0;
        char pre[128];
        while (ls + ind < cur && (buf[ls + ind] == ' ' || buf[ls + ind] == '\t') && ind < 100) ind++;
        int open_brace = cur > 0 && buf[cur - 1] == '{';
        pre[0] = '\n';
        memcpy(pre + 1, buf + ls, ind);
        if (open_brace) { memcpy(pre + 1 + ind, "    ", 4); ind += 4; }
        push_undo();
        delete_sel();
        insert(pre, ind + 1);
        break;
    }
    case SDLK_TAB: push_undo(); delete_sel(); insert("    ", 4); break;
    case SDLK_ESCAPE: comp_open = 0; break;
    default:
        if (!ctrl) return 1;
        if (k == SDLK_a) { anchor = 0; cur = len; }
        else if (k == SDLK_s) code_save();
        else if (k == SDLK_z && nundo) {
            nundo--;
            free(buf);
            buf = undo[nundo];
            len = strlen(buf);
            cap = len + 1;
            cur = anchor = undo_cur[nundo] > len ? len : undo_cur[nundo];
            dirty = 1;
        } else if ((k == SDLK_c || k == SDLK_x) && has_sel()) {
            char *t = strndup(buf + sel_lo(), sel_hi() - sel_lo());
            SDL_SetClipboardText(t);
            free(t);
            if (k == SDLK_x) { push_undo(); delete_sel(); }
        } else if (k == SDLK_v && SDL_HasClipboardText()) {
            char *t = SDL_GetClipboardText();
            push_undo();
            delete_sel();
            insert(t, strlen(t));
            SDL_free(t);
        }
        return 1;
    }
    if (k != SDLK_BACKSPACE) comp_open = comp_open && (k == SDLK_LEFT || k == SDLK_RIGHT) ? 0 : comp_open;
    return 1;
}

/* ---- drawing --------------------------------------------------------------------- */
static mu_Color col_text, col_kw, col_api, col_num, col_str, col_com, col_pre;

static void draw_run(int x, int y, const char *s, int n, mu_Color c)
{
    char tmp[512];
    if (n <= 0) return;
    if (n > 511) n = 511;
    memcpy(tmp, s, (size_t)n);
    tmp[n] = 0;
    mu_draw_text(ui, (mu_Font)1, tmp, n, mu_vec2(x, y), c);
}

static int is_kw(const char *s, int n)
{
    for (int i = 0; keywords[i]; i++) if ((int)strlen(keywords[i]) == n && !strncmp(keywords[i], s, (size_t)n)) return 1;
    return 0;
}

/* Draws one line with colors; *in_comment carries block comments over. */
static void draw_line(int x, int y, int cw, size_t ls, size_t le, int *in_comment)
{
    size_t i = ls;
    int col = 0;
    const char *b = buf;
    if (!*in_comment) {
        size_t p = ls + strspn(b + ls, " \t");
        if (p < le && b[p] == '#') { draw_run(x, y, b + ls, (int)(le - ls), col_pre); return; }
    }
    while (i < le) {
        size_t j = i + 1;
        mu_Color c = col_text;
        if (*in_comment) {
            while (j < le && !(b[j - 1] == '*' && b[j] == '/')) j++;
            if (j < le) { j++; *in_comment = 0; }
            c = col_com;
        } else if (b[i] == '/' && i + 1 < le && b[i + 1] == '/') {
            j = le;
            c = col_com;
        } else if (b[i] == '/' && i + 1 < le && b[i + 1] == '*') {
            *in_comment = 1;
            j = i + 2;
            while (j < le && !(b[j - 1] == '*' && b[j] == '/')) j++;
            if (j < le) { j++; *in_comment = 0; }
            c = col_com;
        } else if (b[i] == '"' || b[i] == '\'') {
            while (j < le && b[j] != b[i]) j += b[j] == '\\' ? 2 : 1;
            if (j < le) j++;
            c = col_str;
        } else if (isdigit((unsigned char)b[i])) {
            while (j < le && (isalnum((unsigned char)b[j]) || b[j] == '.')) j++;
            c = col_num;
        } else if (isalpha((unsigned char)b[i]) || b[i] == '_') {
            while (j < le && (isalnum((unsigned char)b[j]) || b[j] == '_')) j++;
            if (is_kw(b + i, (int)(j - i))) c = col_kw;
            else if (find_name(b + i, j - i)) c = col_api;
        } else {
            while (j < le && !isalnum((unsigned char)b[j]) && !strchr("_\"'/#", b[j]) && !isspace((unsigned char)b[j])) j++;
        }
        if (j > le) j = le;
        /* tabs: 4 columns */
        for (size_t k = i; k < j; k++) {
            if (b[k] == '\t') { col = (col / 4 + 1) * 4; continue; }
            size_t r = k;
            while (r < j && b[r] != '\t') r++;
            draw_run(x + col * cw, y, b + k, (int)(r - k), c);
            col += (int)(r - k);
            k = r - 1;
        }
        i = j;
    }
}

static int col_of(size_t p)
{
    int c = 0;
    for (size_t i = line_start(p); i < p; i++) c = buf[i] == '\t' ? (c / 4 + 1) * 4 : c + 1;
    return c;
}

static size_t pos_at(int line, int col)
{
    size_t p = pos_of_line(line), e = line_end(p);
    int c = 0;
    while (p < e && c < col) { c = buf[p] == '\t' ? (c / 4 + 1) * 4 : c + 1; p++; }
    return p;
}

void code_panel(int *close)
{
    char title[600];
    if (!open_ok) return;
    col_text = mu_color(220, 220, 220, 255);
    col_kw = mu_color(120, 170, 255, 255);
    col_api = mu_color(255, 200, 90, 255);
    col_num = mu_color(170, 230, 140, 255);
    col_str = mu_color(230, 150, 120, 255);
    col_com = mu_color(120, 130, 140, 255);
    col_pre = mu_color(200, 140, 220, 255);
    snprintf(title, sizeof title, "%s%s", file, dirty ? " *" : "");
    if (!mu_begin_window_ex(ui, "Editor", mu_rect(290, 10, 980, 780), MU_OPT_NOCLOSE)) return;
    mu_layout_row(ui, 5, (int[]){ -340, 70, 90, 80, 90 }, 0);
    mu_label(ui, title);
    if (mu_button(ui, "Save")) code_save();
    if (mu_button(ui, "Revert")) { char f[512]; snprintf(f, sizeof f, "%s", file); code_open(f, line_of(cur) + 1); }
    if (mu_button(ui, "Undo") && nundo) { SDL_Event ev = { 0 }; ev.type = SDL_KEYDOWN; ev.key.keysym.sym = SDLK_z; ev.key.keysym.mod = KMOD_CTRL; int f = focused; focused = 1; code_key(&ev); focused = f; }
    if (mu_button(ui, "Close")) *close = 1;

    int ch = ui->text_height((mu_Font)1) + 2, cw = ui->text_width((mu_Font)1, "M", 1);
    mu_layout_row(ui, 1, (int[]){ -1 }, -22);
    mu_Rect r = mu_layout_next(ui);
    mu_Id id = mu_get_id(ui, &buf, sizeof buf);
    mu_update_control(ui, id, r, MU_OPT_HOLDFOCUS);
    if (ui->mouse_pressed) focused = ui->focus == id || ui->hover == id;
    mu_draw_rect(ui, r, mu_color(24, 26, 30, 255));
    int visible = r.h / ch, gutter = 5 * cw, nl = count_lines();

    /* mouse: click, drag, wheel */
    if (ui->hover == id && ui->scroll_delta.y) {
        top_line += ui->scroll_delta.y > 0 ? 3 : -3;
        ui->scroll_delta.y = 0;
    }
    if (ui->focus == id && (ui->mouse_down & MU_MOUSE_LEFT)) {
        int ml = top_line + (ui->mouse_pos.y - r.y) / ch, mc = (ui->mouse_pos.x - r.x - gutter + cw / 2) / cw;
        if (ml >= nl) ml = nl - 1;
        if (ml < 0) ml = 0;
        move_to(pos_at(ml, mc < 0 ? 0 : mc), !(ui->mouse_pressed & MU_MOUSE_LEFT));
        comp_open = 0;
    }
    /* keep the cursor visible when it moves; the wheel looks around freely */
    static size_t seen_cur = (size_t)-1;
    static char seen_file[sizeof file];
    int cl = line_of(cur);
    if (cur != seen_cur || strcmp(seen_file, file)) {
        if (cl < top_line) top_line = cl;
        if (cl >= top_line + visible) top_line = cl - visible + 1;
        seen_cur = cur;
        snprintf(seen_file, sizeof seen_file, "%s", file);
    }
    if (top_line > nl - 1) top_line = nl - 1;
    if (top_line < 0) top_line = 0;

    /* block comment state at the first visible line */
    int in_comment = 0;
    size_t p = 0;
    for (int l = 0; l < top_line && p < len; l++) {
        size_t e = line_end(p);
        for (size_t i = p; i + 1 < e; i++) {
            if (!in_comment && buf[i] == '/' && buf[i + 1] == '/') break;
            if (!in_comment && buf[i] == '/' && buf[i + 1] == '*') { in_comment = 1; i++; }
            else if (in_comment && buf[i] == '*' && buf[i + 1] == '/') { in_comment = 0; i++; }
        }
        p = e + 1;
    }
    mu_push_clip_rect(ui, r);
    size_t lo = sel_lo(), hi = sel_hi();
    for (int l = top_line; l < top_line + visible && l < nl; l++) {
        size_t ls = pos_of_line(l), le = line_end(ls);
        int y = r.y + (l - top_line) * ch;
        for (int k = 0; k < nerr; k++)
            if (err_lines[k] == l + 1) mu_draw_rect(ui, mu_rect(r.x, y, r.w, ch), mu_color(90, 30, 30, 255));
        if (has_sel() && hi > ls && lo <= le) {
            int c0 = lo > ls ? col_of(lo) : 0, c1 = hi < le ? col_of(hi) : col_of(le) + 1;
            mu_draw_rect(ui, mu_rect(r.x + gutter + c0 * cw, y, (c1 - c0) * cw, ch), mu_color(50, 80, 130, 255));
        }
        char num[16];
        snprintf(num, sizeof num, "%4d", l + 1);
        draw_run(r.x, y + 1, num, 4, mu_color(90, 95, 105, 255));
        draw_line(r.x + gutter, y + 1, cw, ls, le, &in_comment);
        if (l == cl && focused && (SDL_GetTicks() / 500) % 2 == 0)
            mu_draw_rect(ui, mu_rect(r.x + gutter + col_of(cur) * cw, y, 2, ch), mu_color(255, 255, 255, 255));
    }
    /* completion popup */
    if (comp_open && focused) {
        int x = r.x + gutter + col_of(cur) * cw, y = r.y + (cl - top_line + 1) * ch, w = 0;
        for (int i = 0; i < comp_n; i++) {
            int tw = (int)strlen(names[comp_idx[i]].name) * cw + 16;
            if (tw > w) w = tw;
        }
        mu_draw_rect(ui, mu_rect(x, y, w, comp_n * ch + 4), mu_color(50, 54, 64, 255));
        for (int i = 0; i < comp_n; i++) {
            if (i == comp_sel) mu_draw_rect(ui, mu_rect(x, y + 2 + i * ch, w, ch), mu_color(40, 90, 150, 255));
            draw_run(x + 8, y + 3 + i * ch, names[comp_idx[i]].name, (int)strlen(names[comp_idx[i]].name), col_api);
        }
        snprintf(status_proto, sizeof status_proto, "%s", names[comp_idx[comp_sel]].proto);
    } else {
        /* prototype of the name under the cursor */
        size_t ws = word_start(cur), we = cur;
        while (we < len && (isalnum((unsigned char)buf[we]) || buf[we] == '_')) we++;
        const api_name *n = find_name(buf + ws, we - ws);
        snprintf(status_proto, sizeof status_proto, "%s", n ? n->proto : "");
    }
    mu_pop_clip_rect(ui);
    mu_layout_row(ui, 2, (int[]){ 120, -1 }, 0);
    char pos[48];
    snprintf(pos, sizeof pos, "line %d, col %d", cl + 1, col_of(cur) + 1);
    mu_label(ui, pos);
    mu_label(ui, status_proto);
    mu_end_window(ui);
}

int code_focused(void) { return open_ok && focused; }
