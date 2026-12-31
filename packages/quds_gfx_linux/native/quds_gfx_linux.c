#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#include "quds_gfx_linux.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define QGFX_KEY_Q_SIZE    64
#define QGFX_TEXT_Q_SIZE   64
#define QGFX_GLYPH_CACHE_N 4096

typedef struct QGfxGlyph {
    uint64_t key;
    bool     used;
    int16_t  adv;
    int16_t  left;
    int16_t  top;
    uint16_t w;
    uint16_t h;
    uint8_t *alpha;
} QGfxGlyph;

typedef struct QGfxLinux {
    int width;
    int height;
    uint32_t *pixels;
    bool running;
    bool headless;

    int clip_x0, clip_y0, clip_x1, clip_y1;

    int  mouse_x, mouse_y;
    bool mouse_down, prev_mouse_down;
    bool mouse_clicked, mouse_dbl_clicked;
    int64_t last_click_ms;
    int     last_click_x, last_click_y;
    bool mouse_rdown, prev_mouse_rdown, mouse_rclicked;
    int  wheel_delta;
    bool had_input_event;

    int64_t key_q[QGFX_KEY_Q_SIZE];
    int     key_head, key_tail;

    char    text_q[QGFX_TEXT_Q_SIZE][8];
    int     text_head, text_tail;

    bool    mod_ctrl, mod_shift;
    bool    keys_down[1024];

    char   *clip_buf;
    size_t  clip_len;

    char font_name[128];
    char mono_font_name[128];

    Display *dpy;
    Window   win;
    GC       gc;
    XImage  *ximg;
    Atom     wm_delete;
    Atom     atom_clipboard;
    Atom     atom_utf8;
    Atom     atom_targets;
    Atom     atom_prop;
    Atom     atom_net_wm_name;

    FT_Library ft_lib;
    FT_Face    ft_reg;
    FT_Face    ft_bold;
    FT_Face    ft_ar_reg;
    FT_Face    ft_ar_bold;
    FT_Face    ft_mono;
    FT_Face    ft_mono_bold;
    QGfxGlyph  glyph_cache[QGFX_GLYPH_CACHE_N];
} QGfxLinux;

static QGfxLinux g_gfx;

/* =========================================================================
 * UTF-8 Decoder + Arabic Contextual Shaper + BiDi Visual Engine
 * ========================================================================= */
typedef struct ArForm {
    uint16_t cp, iso, fin, ini, med;
} ArForm;

static const ArForm g_ar_forms[] = {
    { 0x0621, 0xFE80, 0xFE80, 0x0000, 0x0000 },
    { 0x0622, 0xFE81, 0xFE82, 0x0000, 0x0000 },
    { 0x0623, 0xFE83, 0xFE84, 0x0000, 0x0000 },
    { 0x0624, 0xFE85, 0xFE86, 0x0000, 0x0000 },
    { 0x0625, 0xFE87, 0xFE88, 0x0000, 0x0000 },
    { 0x0626, 0xFE89, 0xFE8A, 0xFE8B, 0xFE8C },
    { 0x0627, 0xFE8D, 0xFE8E, 0x0000, 0x0000 },
    { 0x0628, 0xFE8F, 0xFE90, 0xFE91, 0xFE92 },
    { 0x0629, 0xFE93, 0xFE94, 0x0000, 0x0000 },
    { 0x062A, 0xFE95, 0xFE96, 0xFE97, 0xFE98 },
    { 0x062B, 0xFE99, 0xFE9A, 0xFE9B, 0xFE9C },
    { 0x062C, 0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0 },
    { 0x062D, 0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4 },
    { 0x062E, 0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8 },
    { 0x062F, 0xFEA9, 0xFEAA, 0x0000, 0x0000 },
    { 0x0630, 0xFEAB, 0xFEAC, 0x0000, 0x0000 },
    { 0x0631, 0xFEAD, 0xFEAE, 0x0000, 0x0000 },
    { 0x0632, 0xFEAF, 0xFEB0, 0x0000, 0x0000 },
    { 0x0633, 0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4 },
    { 0x0634, 0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8 },
    { 0x0635, 0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC },
    { 0x0636, 0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0 },
    { 0x0637, 0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4 },
    { 0x0638, 0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8 },
    { 0x0639, 0xFEC9, 0xFECA, 0xFECB, 0xFECC },
    { 0x063A, 0xFECD, 0xFECE, 0xFECF, 0xFED0 },
    { 0x0640, 0x0640, 0x0640, 0x0640, 0x0640 },
    { 0x0641, 0xFED1, 0xFED2, 0xFED3, 0xFED4 },
    { 0x0642, 0xFED5, 0xFED6, 0xFED7, 0xFED8 },
    { 0x0643, 0xFED9, 0xFEDA, 0xFEDB, 0xFEDC },
    { 0x0644, 0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0 },
    { 0x0645, 0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4 },
    { 0x0646, 0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8 },
    { 0x0647, 0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC },
    { 0x0648, 0xFEED, 0xFEEE, 0x0000, 0x0000 },
    { 0x0649, 0xFEEF, 0xFEF0, 0x0000, 0x0000 },
    { 0x064A, 0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4 },
};

static const ArForm *find_ar_form(uint32_t cp) {
    for (size_t i = 0; i < sizeof(g_ar_forms) / sizeof(g_ar_forms[0]); i++) {
        if (g_ar_forms[i].cp == cp) return &g_ar_forms[i];
    }
    return NULL;
}

static bool is_ar_diacritic(uint32_t cp) {
    return (cp >= 0x064B && cp <= 0x065F) || cp == 0x0670;
}

static bool is_rtl_cp(uint32_t cp) {
    return (cp >= 0x0600 && cp <= 0x06FF) || (cp >= 0xFE70 && cp <= 0xFEFF);
}

static bool is_ltr_strong(uint32_t cp) {
    return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9');
}

static bool is_ltr_inner_punct(uint32_t cp) {
    return cp == '.' || cp == '-' || cp == '_' || cp == '/' || cp == '\\' ||
           cp == ':' || cp == '%' || cp == '+' || cp == '#';
}

static uint32_t mirror_bracket(uint32_t cp) {
    if (cp == '(') return ')';
    if (cp == ')') return '(';
    if (cp == '[') return ']';
    if (cp == ']') return '[';
    if (cp == '{') return '}';
    if (cp == '}') return '{';
    return cp;
}

static int decode_utf8(const char *s, size_t len, uint32_t *out, int max_out) {
    int n = 0;
    size_t i = 0;
    while (i < len && n < max_out) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp = 0;
        if (c < 0x80) {
            cp = c; i += 1;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < len) {
            cp = ((uint32_t)(c & 0x1F) << 6) | (uint32_t)(s[i + 1] & 0x3F);
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < len) {
            cp = ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(s[i + 1] & 0x3F) << 6) | (uint32_t)(s[i + 2] & 0x3F);
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < len) {
            cp = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(s[i + 1] & 0x3F) << 12) |
                 ((uint32_t)(s[i + 2] & 0x3F) << 6) | (uint32_t)(s[i + 3] & 0x3F);
            i += 4;
        } else {
            cp = '?'; i += 1;
        }
        out[n++] = cp;
    }
    return n;
}

static int shape_and_bidi(const char *utf8, size_t len, uint32_t *vis, int max_vis) {
    uint32_t raw[1024];
    uint32_t shaped[1024];
    int rn = decode_utf8(utf8, len, raw, 1024);
    if (rn <= 0) return 0;

    bool has_rtl = false;
    for (int i = 0; i < rn; i++) {
        if (is_rtl_cp(raw[i])) { has_rtl = true; break; }
    }
    if (!has_rtl) {
        int c = rn < max_vis ? rn : max_vis;
        memcpy(vis, raw, (size_t)c * sizeof(uint32_t));
        return c;
    }

    int sn = 0;
    for (int i = 0; i < rn && sn < 1024; i++) {
        uint32_t cp = raw[i];
        const ArForm *f = find_ar_form(cp);
        if (!f) {
            shaped[sn++] = cp;
            continue;
        }
        int pi = i - 1;
        while (pi >= 0 && is_ar_diacritic(raw[pi])) pi--;
        const ArForm *pf = (pi >= 0) ? find_ar_form(raw[pi]) : NULL;
        bool conn_prev = (pf && pf->ini != 0);

        int ni = i + 1;
        while (ni < rn && is_ar_diacritic(raw[ni])) ni++;
        if (cp == 0x0644 && ni < rn) {
            uint32_t nc = raw[ni];
            uint32_t lig = 0;
            if (nc == 0x0622) lig = conn_prev ? 0xFEF6 : 0xFEF5;
            else if (nc == 0x0623) lig = conn_prev ? 0xFEF8 : 0xFEF7;
            else if (nc == 0x0625) lig = conn_prev ? 0xFEFA : 0xFEF9;
            else if (nc == 0x0627) lig = conn_prev ? 0xFEFC : 0xFEFB;
            if (lig != 0) {
                shaped[sn++] = lig;
                i = ni;
                continue;
            }
        }
        const ArForm *nf = (ni < rn) ? find_ar_form(raw[ni]) : NULL;
        bool conn_next = (nf != NULL && f->ini != 0);

        if (conn_prev && conn_next && f->med) shaped[sn++] = f->med;
        else if (conn_prev && f->fin) shaped[sn++] = f->fin;
        else if (conn_next && f->ini) shaped[sn++] = f->ini;
        else shaped[sn++] = f->iso;
    }

    int first_dir = 0;
    for (int i = 0; i < sn; i++) {
        if (is_rtl_cp(shaped[i])) { first_dir = 1; break; }
        if (is_ltr_strong(shaped[i])) { first_dir = -1; break; }
    }

    int vn = 0;
    if (first_dir == 1) {
        int i = sn - 1;
        while (i >= 0 && vn < max_vis) {
            if (is_ltr_strong(shaped[i])) {
                int end = i;
                while (i > 0 && (is_ltr_strong(shaped[i - 1]) ||
                       (is_ltr_inner_punct(shaped[i - 1]) && i >= 2 && is_ltr_strong(shaped[i - 2])))) {
                    i--;
                }
                for (int k = i; k <= end && vn < max_vis; k++) vis[vn++] = shaped[k];
                i--;
            } else {
                vis[vn++] = mirror_bracket(shaped[i]);
                i--;
            }
        }
    } else {
        int i = 0;
        while (i < sn && vn < max_vis) {
            if (is_rtl_cp(shaped[i])) {
                int start = i;
                while (i + 1 < sn && (is_rtl_cp(shaped[i + 1]) ||
                       (shaped[i + 1] == ' ' && i + 2 < sn && is_rtl_cp(shaped[i + 2])))) {
                    i++;
                }
                for (int k = i; k >= start && vn < max_vis; k--) vis[vn++] = shaped[k];
                i++;
            } else {
                vis[vn++] = shaped[i++];
            }
        }
    }
    return vn;
}

/* =========================================================================
 * Timing & Input Queue Helpers
 * ========================================================================= */
static int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

int64_t qgfx_time_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000LL + (int64_t)(ts.tv_nsec / 1000LL);
}

static void push_key(int64_t k) {
    int next = (g_gfx.key_tail + 1) % QGFX_KEY_Q_SIZE;
    if (next != g_gfx.key_head) {
        g_gfx.key_q[g_gfx.key_tail] = k;
        g_gfx.key_tail = next;
    }
    g_gfx.had_input_event = true;
}

static void push_text_utf8(const char *s, size_t n) {
    if (n == 0 || n >= 8) return;
    int next = (g_gfx.text_tail + 1) % QGFX_TEXT_Q_SIZE;
    if (next != g_gfx.text_head) {
        memcpy(g_gfx.text_q[g_gfx.text_tail], s, n);
        g_gfx.text_q[g_gfx.text_tail][n] = '\0';
        g_gfx.text_tail = next;
    }
    g_gfx.had_input_event = true;
}

/* =========================================================================
 * Anti-Aliased Compositing & Vector Primitives
 * ========================================================================= */
static inline uint32_t blend_pixel(uint32_t dst, uint32_t src, uint32_t a) {
    if (a == 0) return dst;
    if (a >= 255) return src & 0x00FFFFFFu;
    uint32_t ia = 255u - a;
    uint32_t r = (((src >> 16) & 0xFFu) * a + ((dst >> 16) & 0xFFu) * ia + 127u) / 255u;
    uint32_t g = (((src >>  8) & 0xFFu) * a + ((dst >>  8) & 0xFFu) * ia + 127u) / 255u;
    uint32_t b = (( src        & 0xFFu) * a + ( dst        & 0xFFu) * ia + 127u) / 255u;
    return (r << 16) | (g << 8) | b;
}

static inline void put_px_a(int x, int y, uint32_t rgb, int a) {
    if (x < g_gfx.clip_x0 || x >= g_gfx.clip_x1 || y < g_gfx.clip_y0 || y >= g_gfx.clip_y1) return;
    if (a <= 0) return;
    if (a >= 255) {
        g_gfx.pixels[y * g_gfx.width + x] = rgb & 0x00FFFFFFu;
    } else {
        uint32_t *dst = &g_gfx.pixels[y * g_gfx.width + x];
        *dst = blend_pixel(*dst, rgb, (uint32_t)a);
    }
}

static inline uint32_t lerp_rgb(uint32_t c0, uint32_t c1, float t) {
    if (t <= 0.0f) return c0;
    if (t >= 1.0f) return c1;
    uint32_t r0 = (c0 >> 16) & 0xFFu, g0 = (c0 >> 8) & 0xFFu, b0 = c0 & 0xFFu;
    uint32_t r1 = (c1 >> 16) & 0xFFu, g1 = (c1 >> 8) & 0xFFu, b1 = c1 & 0xFFu;
    uint32_t r = (uint32_t)(r0 + (r1 - (float)r0) * t + 0.5f);
    uint32_t g = (uint32_t)(g0 + (g1 - (float)g0) * t + 0.5f);
    uint32_t b = (uint32_t)(b0 + (b1 - (float)b0) * t + 0.5f);
    return (r << 16) | (g << 8) | b;
}

/* Signed distance to rounded rectangle centered at (0,0) with half-size (hx, hy) and radius r */
static inline float sdf_rrect(float px, float py, float hx, float hy, float r) {
    float qx = fabsf(px) - (hx - r);
    float qy = fabsf(py) - (hy - r);
    float ox = qx > 0.0f ? qx : 0.0f;
    float oy = qy > 0.0f ? qy : 0.0f;
    float inside = qx > qy ? qx : qy;
    if (inside > 0.0f) inside = 0.0f;
    return sqrtf(ox * ox + oy * oy) + inside - r;
}

void qgfx_clear(int64_t rgb) {
    if (!g_gfx.pixels) return;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    int total = g_gfx.width * g_gfx.height;
    for (int i = 0; i < total; i++) g_gfx.pixels[i] = c;
}

void qgfx_px(int64_t x, int64_t y, int64_t rgb) {
    put_px_a((int)x, (int)y, (uint32_t)rgb, 255);
}

void qgfx_rect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb) {
    qgfx_rect_a(x, y, w, h, rgb, 255);
}

void qgfx_rect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb, int64_t alpha) {
    if (!g_gfx.pixels || w <= 0 || h <= 0 || alpha <= 0) return;
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < g_gfx.clip_x0) x0 = g_gfx.clip_x0;
    if (y0 < g_gfx.clip_y0) y0 = g_gfx.clip_y0;
    if (x1 > g_gfx.clip_x1) x1 = g_gfx.clip_x1;
    if (y1 > g_gfx.clip_y1) y1 = g_gfx.clip_y1;
    if (x0 >= x1 || y0 >= y1) return;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    uint32_t a = (alpha > 255) ? 255u : (uint32_t)alpha;
    if (a == 255u) {
        for (int py = y0; py < y1; py++) {
            uint32_t *row = g_gfx.pixels + py * g_gfx.width;
            for (int px = x0; px < x1; px++) row[px] = c;
        }
    } else {
        for (int py = y0; py < y1; py++) {
            uint32_t *row = g_gfx.pixels + py * g_gfx.width;
            for (int px = x0; px < x1; px++) row[px] = blend_pixel(row[px], c, a);
        }
    }
}

void qgfx_rect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb) {
    if (w <= 0 || h <= 0) return;
    qgfx_rect(x, y, w, 1, rgb);
    qgfx_rect(x, y + h - 1, w, 1, rgb);
    qgfx_rect(x, y, 1, h, rgb);
    qgfx_rect(x + w - 1, y, 1, h, rgb);
}

void qgfx_grad_v(int64_t x, int64_t y, int64_t w, int64_t h, int64_t top_rgb, int64_t bot_rgb) {
    if (!g_gfx.pixels || w <= 0 || h <= 0) return;
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < g_gfx.clip_x0) x0 = g_gfx.clip_x0;
    if (y0 < g_gfx.clip_y0) y0 = g_gfx.clip_y0;
    if (x1 > g_gfx.clip_x1) x1 = g_gfx.clip_x1;
    if (y1 > g_gfx.clip_y1) y1 = g_gfx.clip_y1;
    float denom = (h > 1) ? (float)(h - 1) : 1.0f;
    for (int py = y0; py < y1; py++) {
        uint32_t c = lerp_rgb((uint32_t)top_rgb, (uint32_t)bot_rgb, (float)(py - (int)y) / denom);
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        for (int px = x0; px < x1; px++) row[px] = c;
    }
}

void qgfx_grad_h(int64_t x, int64_t y, int64_t w, int64_t h, int64_t left_rgb, int64_t right_rgb) {
    if (!g_gfx.pixels || w <= 0 || h <= 0) return;
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < g_gfx.clip_x0) x0 = g_gfx.clip_x0;
    if (y0 < g_gfx.clip_y0) y0 = g_gfx.clip_y0;
    if (x1 > g_gfx.clip_x1) x1 = g_gfx.clip_x1;
    if (y1 > g_gfx.clip_y1) y1 = g_gfx.clip_y1;
    float denom = (w > 1) ? (float)(w - 1) : 1.0f;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        for (int px = x0; px < x1; px++) {
            row[px] = lerp_rgb((uint32_t)left_rgb, (uint32_t)right_rgb, (float)(px - (int)x) / denom);
        }
    }
}

void qgfx_rrect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb, int64_t alpha) {
    if (!g_gfx.pixels || w <= 0 || h <= 0 || alpha <= 0) return;
    if (r <= 0) { qgfx_rect_a(x, y, w, h, rgb, alpha); return; }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    int cx0 = x0 < g_gfx.clip_x0 ? g_gfx.clip_x0 : x0;
    int cy0 = y0 < g_gfx.clip_y0 ? g_gfx.clip_y0 : y0;
    int cx1 = x1 > g_gfx.clip_x1 ? g_gfx.clip_x1 : x1;
    int cy1 = y1 > g_gfx.clip_y1 ? g_gfx.clip_y1 : y1;
    if (cx0 >= cx1 || cy0 >= cy1) return;

    float mid_x = (float)x + (float)w * 0.5f;
    float mid_y = (float)y + (float)h * 0.5f;
    float hx = (float)w * 0.5f;
    float hy = (float)h * 0.5f;
    float rf = (float)r;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    int max_a = alpha > 255 ? 255 : (int)alpha;
    int ir = (int)r + 1;

    for (int py = cy0; py < cy1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        bool in_mid_y = (py >= y0 + ir && py < y1 - ir);
        if (in_mid_y) {
            if (max_a == 255) {
                for (int px = cx0; px < cx1; px++) row[px] = c;
            } else {
                for (int px = cx0; px < cx1; px++) row[px] = blend_pixel(row[px], c, (uint32_t)max_a);
            }
            continue;
        }
        float fy = (float)py + 0.5f - mid_y;
        for (int px = cx0; px < cx1; px++) {
            if (px >= x0 + ir && px < x1 - ir) {
                row[px] = (max_a == 255) ? c : blend_pixel(row[px], c, (uint32_t)max_a);
                continue;
            }
            float fx = (float)px + 0.5f - mid_x;
            float d = sdf_rrect(fx, fy, hx, hy, rf);
            if (d <= -0.5f) {
                row[px] = (max_a == 255) ? c : blend_pixel(row[px], c, (uint32_t)max_a);
            } else if (d < 0.5f) {
                float cov = 0.5f - d;
                int a = (int)(cov * (float)max_a + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_rrect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb) {
    qgfx_rrect_a(x, y, w, h, r, rgb, 255);
}

void qgfx_rrect_grad_v(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t top_rgb, int64_t bot_rgb) {
    if (!g_gfx.pixels || w <= 0 || h <= 0) return;
    if (r <= 0) { qgfx_grad_v(x, y, w, h, top_rgb, bot_rgb); return; }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    int cx0 = x0 < g_gfx.clip_x0 ? g_gfx.clip_x0 : x0;
    int cy0 = y0 < g_gfx.clip_y0 ? g_gfx.clip_y0 : y0;
    int cx1 = x1 > g_gfx.clip_x1 ? g_gfx.clip_x1 : x1;
    int cy1 = y1 > g_gfx.clip_y1 ? g_gfx.clip_y1 : y1;
    if (cx0 >= cx1 || cy0 >= cy1) return;

    float mid_x = (float)x + (float)w * 0.5f;
    float mid_y = (float)y + (float)h * 0.5f;
    float hx = (float)w * 0.5f, hy = (float)h * 0.5f, rf = (float)r;
    float denom = (h > 1) ? (float)(h - 1) : 1.0f;
    int ir = (int)r + 1;

    for (int py = cy0; py < cy1; py++) {
        uint32_t c = lerp_rgb((uint32_t)top_rgb, (uint32_t)bot_rgb, (float)(py - y0) / denom);
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        if (py >= y0 + ir && py < y1 - ir) {
            for (int px = cx0; px < cx1; px++) row[px] = c;
            continue;
        }
        float fy = (float)py + 0.5f - mid_y;
        for (int px = cx0; px < cx1; px++) {
            if (px >= x0 + ir && px < x1 - ir) { row[px] = c; continue; }
            float fx = (float)px + 0.5f - mid_x;
            float d = sdf_rrect(fx, fy, hx, hy, rf);
            if (d <= -0.5f) row[px] = c;
            else if (d < 0.5f) {
                int a = (int)((0.5f - d) * 255.0f + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_rrect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb) {
    if (!g_gfx.pixels || w <= 1 || h <= 1) return;
    if (r <= 0) { qgfx_rect_outline(x, y, w, h, rgb); return; }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    int cx0 = x0 < g_gfx.clip_x0 ? g_gfx.clip_x0 : x0;
    int cy0 = y0 < g_gfx.clip_y0 ? g_gfx.clip_y0 : y0;
    int cx1 = x1 > g_gfx.clip_x1 ? g_gfx.clip_x1 : x1;
    int cy1 = y1 > g_gfx.clip_y1 ? g_gfx.clip_y1 : y1;
    if (cx0 >= cx1 || cy0 >= cy1) return;

    float mid_x = (float)x + (float)w * 0.5f;
    float mid_y = (float)y + (float)h * 0.5f;
    float hx = (float)w * 0.5f, hy = (float)h * 0.5f, rf = (float)r;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    int ir = (int)r + 2;

    for (int py = cy0; py < cy1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        if (py >= y0 + ir && py < y1 - ir) {
            if (x0 >= cx0 && x0 < cx1) row[x0] = c;
            if (x1 - 1 >= cx0 && x1 - 1 < cx1) row[x1 - 1] = c;
            continue;
        }
        float fy = (float)py + 0.5f - mid_y;
        for (int px = cx0; px < cx1; px++) {
            if (px >= x0 + ir && px < x1 - ir) {
                if (py == y0 || py == y1 - 1) row[px] = c;
                continue;
            }
            float fx = (float)px + 0.5f - mid_x;
            float d = sdf_rrect(fx, fy, hx, hy, rf);
            float band = 1.0f - fabsf(d + 0.5f);
            if (band > 0.0f) {
                int a = (int)(band * 255.0f + 0.5f);
                if (a > 255) a = 255;
                row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_shadow_rrect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t spread, int64_t alpha) {
    if (!g_gfx.pixels || w <= 0 || h <= 0 || spread <= 0 || alpha <= 0) return;
    int sp = (int)spread;
    int sy_off = 2;
    int x0 = (int)x - sp, y0 = (int)y - sp + sy_off;
    int x1 = (int)(x + w) + sp, y1 = (int)(y + h) + sp + sy_off;
    int cx0 = x0 < g_gfx.clip_x0 ? g_gfx.clip_x0 : x0;
    int cy0 = y0 < g_gfx.clip_y0 ? g_gfx.clip_y0 : y0;
    int cx1 = x1 > g_gfx.clip_x1 ? g_gfx.clip_x1 : x1;
    int cy1 = y1 > g_gfx.clip_y1 ? g_gfx.clip_y1 : y1;
    if (cx0 >= cx1 || cy0 >= cy1) return;

    float mid_x = (float)x + (float)w * 0.5f;
    float mid_y = (float)(y + sy_off) + (float)h * 0.5f;
    float hx = (float)w * 0.5f, hy = (float)h * 0.5f, rf = (float)r;
    float spf = (float)sp;
    float max_a = (float)(alpha > 255 ? 255 : alpha);

    for (int py = cy0; py < cy1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        float fy = (float)py + 0.5f - mid_y;
        for (int px = cx0; px < cx1; px++) {
            float fx = (float)px + 0.5f - mid_x;
            float d = sdf_rrect(fx, fy, hx, hy, rf);
            if (d >= spf) continue;
            if (d <= 0.0f) {
                row[px] = blend_pixel(row[px], 0x000000u, (uint32_t)max_a);
            } else {
                float t = 1.0f - (d / spf);
                float falloff = t * t;
                int a = (int)(falloff * max_a + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], 0x000000u, (uint32_t)a);
            }
        }
    }
}

void qgfx_line_a(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t rgb, int64_t thickness, int64_t alpha) {
    if (!g_gfx.pixels || alpha <= 0) return;
    if (thickness < 1) thickness = 1;
    float fx0 = (float)x0 + 0.5f, fy0 = (float)y0 + 0.5f;
    float fx1 = (float)x1 + 0.5f, fy1 = (float)y1 + 0.5f;
    float rad = (float)thickness * 0.5f;
    int pad = (int)rad + 2;

    int bx0 = (int)(x0 < x1 ? x0 : x1) - pad;
    int by0 = (int)(y0 < y1 ? y0 : y1) - pad;
    int bx1 = (int)(x0 > x1 ? x0 : x1) + pad + 1;
    int by1 = (int)(y0 > y1 ? y0 : y1) + pad + 1;
    if (bx0 < g_gfx.clip_x0) bx0 = g_gfx.clip_x0;
    if (by0 < g_gfx.clip_y0) by0 = g_gfx.clip_y0;
    if (bx1 > g_gfx.clip_x1) bx1 = g_gfx.clip_x1;
    if (by1 > g_gfx.clip_y1) by1 = g_gfx.clip_y1;
    if (bx0 >= bx1 || by0 >= by1) return;

    float dx = fx1 - fx0, dy = fy1 - fy0;
    float len2 = dx * dx + dy * dy;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    float max_a = (float)(alpha > 255 ? 255 : alpha);

    for (int py = by0; py < by1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        float qy = (float)py + 0.5f - fy0;
        for (int px = bx0; px < bx1; px++) {
            float qx = (float)px + 0.5f - fx0;
            float t = (len2 > 1e-6f) ? ((qx * dx + qy * dy) / len2) : 0.0f;
            if (t < 0.0f) t = 0.0f;
            else if (t > 1.0f) t = 1.0f;
            float ex = qx - dx * t;
            float ey = qy - dy * t;
            float dist = sqrtf(ex * ex + ey * ey) - rad;
            if (dist <= -0.5f) {
                row[px] = blend_pixel(row[px], c, (uint32_t)max_a);
            } else if (dist < 0.5f) {
                int a = (int)((0.5f - dist) * max_a + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_line(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t rgb, int64_t thickness) {
    qgfx_line_a(x0, y0, x1, y1, rgb, thickness, 255);
}

void qgfx_circle_a(int64_t cx, int64_t cy, int64_t r, int64_t rgb, int64_t alpha) {
    if (!g_gfx.pixels || r <= 0 || alpha <= 0) return;
    int ir = (int)r + 1;
    int bx0 = (int)cx - ir, by0 = (int)cy - ir;
    int bx1 = (int)cx + ir + 1, by1 = (int)cy + ir + 1;
    if (bx0 < g_gfx.clip_x0) bx0 = g_gfx.clip_x0;
    if (by0 < g_gfx.clip_y0) by0 = g_gfx.clip_y0;
    if (bx1 > g_gfx.clip_x1) bx1 = g_gfx.clip_x1;
    if (by1 > g_gfx.clip_y1) by1 = g_gfx.clip_y1;
    float rf = (float)r;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    float max_a = (float)(alpha > 255 ? 255 : alpha);

    for (int py = by0; py < by1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        float dy = (float)py + 0.5f - ((float)cy + 0.5f);
        for (int px = bx0; px < bx1; px++) {
            float dx = (float)px + 0.5f - ((float)cx + 0.5f);
            float d = sqrtf(dx * dx + dy * dy) - rf;
            if (d <= -0.5f) {
                row[px] = blend_pixel(row[px], c, (uint32_t)max_a);
            } else if (d < 0.5f) {
                int a = (int)((0.5f - d) * max_a + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_circle(int64_t cx, int64_t cy, int64_t r, int64_t rgb) {
    qgfx_circle_a(cx, cy, r, rgb, 255);
}

void qgfx_ring_a(int64_t cx, int64_t cy, int64_t r, int64_t thickness, int64_t rgb, int64_t alpha) {
    if (!g_gfx.pixels || r <= 0 || alpha <= 0) return;
    if (thickness < 1) thickness = 1;
    float half_t = (float)thickness * 0.5f;
    int ir = (int)r + (int)thickness + 2;
    int bx0 = (int)cx - ir, by0 = (int)cy - ir;
    int bx1 = (int)cx + ir + 1, by1 = (int)cy + ir + 1;
    if (bx0 < g_gfx.clip_x0) bx0 = g_gfx.clip_x0;
    if (by0 < g_gfx.clip_y0) by0 = g_gfx.clip_y0;
    if (bx1 > g_gfx.clip_x1) bx1 = g_gfx.clip_x1;
    if (by1 > g_gfx.clip_y1) by1 = g_gfx.clip_y1;
    float rf = (float)r;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    float max_a = (float)(alpha > 255 ? 255 : alpha);

    for (int py = by0; py < by1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        float dy = (float)py + 0.5f - ((float)cy + 0.5f);
        for (int px = bx0; px < bx1; px++) {
            float dx = (float)px + 0.5f - ((float)cx + 0.5f);
            float d = fabsf(sqrtf(dx * dx + dy * dy) - rf) - half_t;
            if (d <= -0.5f) {
                row[px] = blend_pixel(row[px], c, (uint32_t)max_a);
            } else if (d < 0.5f) {
                int a = (int)((0.5f - d) * max_a + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_area_column(int64_t x, int64_t y_top, int64_t y_bot, int64_t rgb, int64_t top_alpha, int64_t bot_alpha) {
    if (!g_gfx.pixels || x < g_gfx.clip_x0 || x >= g_gfx.clip_x1) return;
    if (y_bot <= y_top) return;
    int y0 = (int)y_top < g_gfx.clip_y0 ? g_gfx.clip_y0 : (int)y_top;
    int y1 = (int)y_bot > g_gfx.clip_y1 ? g_gfx.clip_y1 : (int)y_bot;
    float span = (float)(y_bot - y_top);
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    for (int py = y0; py < y1; py++) {
        float t = (float)(py - (int)y_top) / span;
        int a = (int)((float)top_alpha + ((float)bot_alpha - (float)top_alpha) * t + 0.5f);
        if (a > 0) {
            if (a > 255) a = 255;
            uint32_t *dst = &g_gfx.pixels[py * g_gfx.width + (int)x];
            *dst = blend_pixel(*dst, c, (uint32_t)a);
        }
    }
}

void qgfx_clip_set(int64_t x, int64_t y, int64_t w, int64_t h) {
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_gfx.width) x1 = g_gfx.width;
    if (y1 > g_gfx.height) y1 = g_gfx.height;
    g_gfx.clip_x0 = x0; g_gfx.clip_y0 = y0;
    g_gfx.clip_x1 = x1; g_gfx.clip_y1 = y1;
}

void qgfx_clip_reset(void) {
    g_gfx.clip_x0 = 0; g_gfx.clip_y0 = 0;
    g_gfx.clip_x1 = g_gfx.width; g_gfx.clip_y1 = g_gfx.height;
}

/* =========================================================================
 * FreeType2 + Fontconfig Host Typography Engine (Exact Pixel Sizes + Arabic)
 * ========================================================================= */
static bool fc_find_font(const char *query, char *path_out, size_t path_cap, char *fam_out, size_t fam_cap) {
    FcPattern *pat = FcNameParse((const FcChar8 *)query);
    if (!pat) return false;
    FcConfigSubstitute(NULL, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);
    FcResult res;
    FcPattern *match = FcFontMatch(NULL, pat, &res);
    bool ok = false;
    if (match) {
        FcChar8 *file = NULL;
        FcChar8 *fam = NULL;
        if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file) {
            snprintf(path_out, path_cap, "%s", (const char *)file);
            ok = true;
            if (fam_out && fam_cap > 0) {
                if (FcPatternGetString(match, FC_FAMILY, 0, &fam) == FcResultMatch && fam)
                    snprintf(fam_out, fam_cap, "%s", (const char *)fam);
                else
                    snprintf(fam_out, fam_cap, "System Sans");
            }
        }
        FcPatternDestroy(match);
    }
    FcPatternDestroy(pat);
    return ok;
}

static void linux_init_fonts(void) {
    if (FT_Init_FreeType(&g_gfx.ft_lib) != 0) {
        snprintf(g_gfx.font_name, sizeof(g_gfx.font_name), "Fallback");
        snprintf(g_gfx.mono_font_name, sizeof(g_gfx.mono_font_name), "Fallback Mono");
        return;
    }
    FcInit();

    char reg_path[512] = {0}, bold_path[512] = {0};
    char ar_reg_path[512] = {0}, ar_bold_path[512] = {0};
    char mono_path[512] = {0}, mono_bold_path[512] = {0};
    char fam[128] = "DejaVu Sans";
    char mfam[128] = "DejaVu Sans Mono";

    /* Prefer clean modern sans-serif UI fonts with crisp Latin & Arabic */
    const char *ui_queries[] = {
        "Ubuntu:style=Regular",
        "Cantarell:style=Regular",
        "DejaVu Sans:style=Book",
        "Liberation Sans:style=Regular",
        "sans-serif:style=Regular"
    };
    const char *ui_bold_queries[] = {
        "Ubuntu:style=Bold",
        "Cantarell:style=Bold",
        "DejaVu Sans:style=Bold",
        "Liberation Sans:style=Bold",
        "sans-serif:style=Bold"
    };
    for (size_t i = 0; i < sizeof(ui_queries)/sizeof(ui_queries[0]); i++) {
        if (fc_find_font(ui_queries[i], reg_path, sizeof(reg_path), fam, sizeof(fam))) {
            if (FT_New_Face(g_gfx.ft_lib, reg_path, 0, &g_gfx.ft_reg) == 0) break;
        }
    }
    for (size_t i = 0; i < sizeof(ui_bold_queries)/sizeof(ui_bold_queries[0]); i++) {
        if (fc_find_font(ui_bold_queries[i], bold_path, sizeof(bold_path), NULL, 0)) {
            if (FT_New_Face(g_gfx.ft_lib, bold_path, 0, &g_gfx.ft_bold) == 0) break;
        }
    }

    /* Dedicated Arabic fallback face (ensures crisp Arabic regardless of primary UI font) */
    if (fc_find_font("DejaVu Sans:lang=ar:style=Book", ar_reg_path, sizeof(ar_reg_path), NULL, 0) ||
        fc_find_font("sans-serif:lang=ar", ar_reg_path, sizeof(ar_reg_path), NULL, 0)) {
        FT_New_Face(g_gfx.ft_lib, ar_reg_path, 0, &g_gfx.ft_ar_reg);
    }
    if (fc_find_font("DejaVu Sans:lang=ar:style=Bold", ar_bold_path, sizeof(ar_bold_path), NULL, 0) ||
        fc_find_font("sans-serif:lang=ar:weight=bold", ar_bold_path, sizeof(ar_bold_path), NULL, 0)) {
        FT_New_Face(g_gfx.ft_lib, ar_bold_path, 0, &g_gfx.ft_ar_bold);
    }

    /* Monospace font for Notepad & code views */
    const char *mono_queries[] = {
        "JetBrains Mono:style=Regular",
        "DejaVu Sans Mono:style=Book",
        "Liberation Mono:style=Regular",
        "monospace:style=Regular"
    };
    const char *mono_bold_queries[] = {
        "JetBrains Mono:style=Bold",
        "DejaVu Sans Mono:style=Bold",
        "Liberation Mono:style=Bold",
        "monospace:style=Bold"
    };
    for (size_t i = 0; i < sizeof(mono_queries)/sizeof(mono_queries[0]); i++) {
        if (fc_find_font(mono_queries[i], mono_path, sizeof(mono_path), mfam, sizeof(mfam))) {
            if (FT_New_Face(g_gfx.ft_lib, mono_path, 0, &g_gfx.ft_mono) == 0) break;
        }
    }
    for (size_t i = 0; i < sizeof(mono_bold_queries)/sizeof(mono_bold_queries[0]); i++) {
        if (fc_find_font(mono_bold_queries[i], mono_bold_path, sizeof(mono_bold_path), NULL, 0)) {
            if (FT_New_Face(g_gfx.ft_lib, mono_bold_path, 0, &g_gfx.ft_mono_bold) == 0) break;
        }
    }

    snprintf(g_gfx.font_name, sizeof(g_gfx.font_name), "%s (FreeType2)", fam);
    snprintf(g_gfx.mono_font_name, sizeof(g_gfx.mono_font_name), "%s (FreeType2)", mfam);
}

static int clamp_px(int64_t px_size) {
    if (px_size < 9) return 9;
    if (px_size > 64) return 64;
    return (int)px_size;
}

static const QGfxGlyph *get_glyph(uint32_t cp, int px, bool bold, bool mono) {
    FT_Face primary = mono ? (bold && g_gfx.ft_mono_bold ? g_gfx.ft_mono_bold : g_gfx.ft_mono)
                           : (bold && g_gfx.ft_bold ? g_gfx.ft_bold : g_gfx.ft_reg);
    if (!primary) primary = g_gfx.ft_reg;
    if (!primary) return NULL;

    FT_Face face = primary;
    uint32_t face_id = (mono ? 2u : 0u) | (bold ? 1u : 0u);
    if (FT_Get_Char_Index(face, cp) == 0) {
        FT_Face fb = bold && g_gfx.ft_ar_bold ? g_gfx.ft_ar_bold : g_gfx.ft_ar_reg;
        if (fb && FT_Get_Char_Index(fb, cp) != 0) {
            face = fb;
            face_id = 4u | (bold ? 1u : 0u);
        }
    }

    uint64_t key = ((uint64_t)cp << 12) | ((uint64_t)(px & 0xFF) << 4) | (uint64_t)face_id;
    uint32_t h = (uint32_t)((key * 2654435761ULL) >> 20) & (QGFX_GLYPH_CACHE_N - 1);
    for (int probe = 0; probe < 16; probe++) {
        QGfxGlyph *s = &g_gfx.glyph_cache[(h + probe) & (QGFX_GLYPH_CACHE_N - 1)];
        if (s->used && s->key == key) return s;
        if (!s->used) {
            FT_Set_Pixel_Sizes(face, 0, (FT_UInt)px);
            if (FT_Load_Char(face, cp, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT) != 0) return NULL;
            FT_GlyphSlot gs = face->glyph;
            s->key  = key;
            s->used = true;
            s->adv  = (int16_t)(gs->advance.x >> 6);
            s->left = (int16_t)gs->bitmap_left;
            s->top  = (int16_t)gs->bitmap_top;
            s->w    = (uint16_t)gs->bitmap.width;
            s->h    = (uint16_t)gs->bitmap.rows;
            if (s->w > 0 && s->h > 0) {
                s->alpha = (uint8_t *)malloc((size_t)s->w * s->h);
                if (s->alpha) {
                    for (uint16_t r = 0; r < s->h; r++) {
                        memcpy(s->alpha + (size_t)r * s->w,
                               gs->bitmap.buffer + (size_t)r * (size_t)gs->bitmap.pitch, s->w);
                    }
                }
            }
            return s;
        }
    }
    return NULL;
}

static void draw_text_impl(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size, bool bold, bool mono) {
    if (!g_gfx.pixels) return;
    const char *s = quds_str_data(&text);
    size_t len = (size_t)quds_str_len(text);
    if (!s || len == 0) return;

    int px = clamp_px(px_size);
    uint32_t vis[1024];
    int vn = shape_and_bidi(s, len, vis, 1024);
    int baseline = (int)y + (px * 82) / 100;
    int pen_x = (int)x;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;

    for (int i = 0; i < vn; i++) {
        const QGfxGlyph *g = get_glyph(vis[i], px, bold, mono);
        if (!g) { pen_x += px / 2; continue; }
        if (g->alpha) {
            int gx0 = pen_x + g->left;
            int gy0 = baseline - g->top;
            for (int r = 0; r < g->h; r++) {
                int py = gy0 + r;
                if (py < g_gfx.clip_y0 || py >= g_gfx.clip_y1) continue;
                uint32_t *row = g_gfx.pixels + py * g_gfx.width;
                const uint8_t *arow = g->alpha + (size_t)r * g->w;
                for (int col = 0; col < g->w; col++) {
                    uint8_t a = arow[col];
                    if (a == 0) continue;
                    int pxx = gx0 + col;
                    if (pxx < g_gfx.clip_x0 || pxx >= g_gfx.clip_x1) continue;
                    row[pxx] = blend_pixel(row[pxx], c, a);
                }
            }
        }
        pen_x += g->adv;
    }
}

static int64_t measure_text_impl(QudsString text, int64_t px_size, bool mono) {
    const char *s = quds_str_data(&text);
    size_t len = (size_t)quds_str_len(text);
    if (!s || len == 0) return 0;
    int px = clamp_px(px_size);
    uint32_t vis[1024];
    int vn = shape_and_bidi(s, len, vis, 1024);
    int64_t total = 0;
    for (int i = 0; i < vn; i++) {
        const QGfxGlyph *g = get_glyph(vis[i], px, false, mono);
        total += g ? g->adv : (px / 2);
    }
    return total;
}

void qgfx_text_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size) {
    draw_text_impl(x, y, text, rgb, px_size, false, false);
}
void qgfx_text_bold_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size) {
    draw_text_impl(x, y, text, rgb, px_size, true, false);
}
int64_t qgfx_text_width_px(QudsString text, int64_t px_size) {
    return measure_text_impl(text, px_size, false);
}
void qgfx_code_text_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size) {
    draw_text_impl(x, y, text, rgb, px_size, false, true);
}
void qgfx_code_text_bold_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size) {
    draw_text_impl(x, y, text, rgb, px_size, true, true);
}
int64_t qgfx_code_text_width_px(QudsString text, int64_t px_size) {
    return measure_text_impl(text, px_size, true);
}

/* =========================================================================
 * X11 Window, Resize, Input & Clipboard
 * ========================================================================= */
static void linux_resize_fb(int new_w, int new_h) {
    if (new_w < 320) new_w = 320;
    if (new_h < 240) new_h = 240;
    if (new_w == g_gfx.width && new_h == g_gfx.height && g_gfx.pixels) return;
    if (g_gfx.ximg) {
        g_gfx.ximg->data = NULL;
        XDestroyImage(g_gfx.ximg);
        g_gfx.ximg = NULL;
    }
    free(g_gfx.pixels);
    g_gfx.width = new_w;
    g_gfx.height = new_h;
    g_gfx.pixels = (uint32_t *)calloc((size_t)new_w * (size_t)new_h, sizeof(uint32_t));
    if (g_gfx.dpy && g_gfx.win) {
        int scr = DefaultScreen(g_gfx.dpy);
        g_gfx.ximg = XCreateImage(g_gfx.dpy, DefaultVisual(g_gfx.dpy, scr),
                                  (unsigned int)DefaultDepth(g_gfx.dpy, scr), ZPixmap, 0,
                                  (char *)g_gfx.pixels, (unsigned int)new_w, (unsigned int)new_h, 32, 0);
    }
    qgfx_clip_reset();
}

bool qgfx_init(QudsString title, int64_t width, int64_t height) {
    memset(&g_gfx, 0, sizeof(g_gfx));
    int w = (int)(width > 0 ? width : 1120);
    int h = (int)(height > 0 ? height : 720);
    linux_init_fonts();

    g_gfx.dpy = XOpenDisplay(NULL);
    if (!g_gfx.dpy) {
        g_gfx.headless = true;
        g_gfx.running = true;
        linux_resize_fb(w, h);
        return true;
    }
    int scr = DefaultScreen(g_gfx.dpy);
    g_gfx.win = XCreateSimpleWindow(g_gfx.dpy, RootWindow(g_gfx.dpy, scr),
                                    80, 60, (unsigned int)w, (unsigned int)h, 0,
                                    0x1E1E1Eu, 0x1E1E1Eu);
    g_gfx.wm_delete = XInternAtom(g_gfx.dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(g_gfx.dpy, g_gfx.win, &g_gfx.wm_delete, 1);
    g_gfx.atom_clipboard = XInternAtom(g_gfx.dpy, "CLIPBOARD", False);
    g_gfx.atom_utf8      = XInternAtom(g_gfx.dpy, "UTF8_STRING", False);
    g_gfx.atom_targets   = XInternAtom(g_gfx.dpy, "TARGETS", False);
    g_gfx.atom_prop      = XInternAtom(g_gfx.dpy, "QUDS_CLIP_PROP", False);
    g_gfx.atom_net_wm_name = XInternAtom(g_gfx.dpy, "_NET_WM_NAME", False);

    XSelectInput(g_gfx.dpy, g_gfx.win,
                 ExposureMask | KeyPressMask | KeyReleaseMask |
                 ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                 StructureNotifyMask);
    g_gfx.gc = XCreateGC(g_gfx.dpy, g_gfx.win, 0, NULL);
    qgfx_set_title(title);
    XMapWindow(g_gfx.dpy, g_gfx.win);
    XFlush(g_gfx.dpy);

    linux_resize_fb(w, h);
    g_gfx.running = true;
    return true;
}

void qgfx_set_title(QudsString title) {
    if (!g_gfx.dpy || !g_gfx.win) return;
    const char *s = quds_str_data(&title);
    size_t len = (size_t)quds_str_len(title);
    char buf[256];
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    memcpy(buf, s, len);
    buf[len] = '\0';
    XStoreName(g_gfx.dpy, g_gfx.win, buf);
    XChangeProperty(g_gfx.dpy, g_gfx.win, g_gfx.atom_net_wm_name, g_gfx.atom_utf8,
                    8, PropModeReplace, (const unsigned char *)buf, (int)len);
}

void qgfx_set_window_dark(bool dark) { (void)dark; }

void qgfx_shutdown(void) {
    for (int i = 0; i < QGFX_GLYPH_CACHE_N; i++) {
        free(g_gfx.glyph_cache[i].alpha);
        g_gfx.glyph_cache[i].alpha = NULL;
        g_gfx.glyph_cache[i].used = false;
    }
    if (g_gfx.ft_reg) FT_Done_Face(g_gfx.ft_reg);
    if (g_gfx.ft_bold) FT_Done_Face(g_gfx.ft_bold);
    if (g_gfx.ft_ar_reg) FT_Done_Face(g_gfx.ft_ar_reg);
    if (g_gfx.ft_ar_bold) FT_Done_Face(g_gfx.ft_ar_bold);
    if (g_gfx.ft_mono) FT_Done_Face(g_gfx.ft_mono);
    if (g_gfx.ft_mono_bold) FT_Done_Face(g_gfx.ft_mono_bold);
    if (g_gfx.ft_lib) FT_Done_FreeType(g_gfx.ft_lib);

    if (g_gfx.ximg) {
        g_gfx.ximg->data = NULL;
        XDestroyImage(g_gfx.ximg);
    }
    if (g_gfx.dpy) {
        if (g_gfx.gc) XFreeGC(g_gfx.dpy, g_gfx.gc);
        if (g_gfx.win) XDestroyWindow(g_gfx.dpy, g_gfx.win);
        XCloseDisplay(g_gfx.dpy);
    }
    free(g_gfx.pixels);
    free(g_gfx.clip_buf);
    memset(&g_gfx, 0, sizeof(g_gfx));
}

bool qgfx_is_running(void) { return g_gfx.running; }

static int map_keysym_to_down_idx(KeySym ks) {
    if (ks >= 'A' && ks <= 'Z') return (int)(ks - 'A' + 'a');
    if (ks >= 32 && ks < 127) return (int)ks;
    if (ks == XK_Up) return 256;
    if (ks == XK_Down) return 257;
    if (ks == XK_Left) return 258;
    if (ks == XK_Right) return 259;
    if (ks == XK_space) return ' ';
    return -1;
}

void qgfx_poll_events(void) {
    g_gfx.mouse_clicked = false;
    g_gfx.mouse_dbl_clicked = false;
    g_gfx.mouse_rclicked = false;
    g_gfx.wheel_delta = 0;
    g_gfx.had_input_event = false;
    if (!g_gfx.dpy) return;

    while (XPending(g_gfx.dpy) > 0) {
        XEvent ev;
        XNextEvent(g_gfx.dpy, &ev);
        if (ev.type == ClientMessage && (Atom)ev.xclient.data.l[0] == g_gfx.wm_delete) {
            g_gfx.running = false;
        } else if (ev.type == ConfigureNotify) {
            if (ev.xconfigure.width != g_gfx.width || ev.xconfigure.height != g_gfx.height) {
                linux_resize_fb(ev.xconfigure.width, ev.xconfigure.height);
                g_gfx.had_input_event = true;
            }
        } else if (ev.type == MotionNotify) {
            g_gfx.mouse_x = ev.xmotion.x;
            g_gfx.mouse_y = ev.xmotion.y;
        } else if (ev.type == ButtonPress) {
            g_gfx.mouse_x = ev.xbutton.x;
            g_gfx.mouse_y = ev.xbutton.y;
            if (ev.xbutton.button == Button1) {
                g_gfx.mouse_down = true;
                g_gfx.mouse_clicked = true;
                int64_t t = now_ms();
                if (t - g_gfx.last_click_ms < 360 &&
                    abs(g_gfx.mouse_x - g_gfx.last_click_x) < 8 &&
                    abs(g_gfx.mouse_y - g_gfx.last_click_y) < 8) {
                    g_gfx.mouse_dbl_clicked = true;
                }
                g_gfx.last_click_ms = t;
                g_gfx.last_click_x = g_gfx.mouse_x;
                g_gfx.last_click_y = g_gfx.mouse_y;
                g_gfx.had_input_event = true;
            } else if (ev.xbutton.button == Button3) {
                g_gfx.mouse_rdown = true;
                g_gfx.mouse_rclicked = true;
                g_gfx.had_input_event = true;
            } else if (ev.xbutton.button == Button4) {
                g_gfx.wheel_delta += 3;
                g_gfx.had_input_event = true;
            } else if (ev.xbutton.button == Button5) {
                g_gfx.wheel_delta -= 3;
                g_gfx.had_input_event = true;
            }
        } else if (ev.type == ButtonRelease) {
            if (ev.xbutton.button == Button1) g_gfx.mouse_down = false;
            else if (ev.xbutton.button == Button3) g_gfx.mouse_rdown = false;
        } else if (ev.type == KeyRelease) {
            KeySym ks = XLookupKeysym(&ev.xkey, 0);
            int idx = map_keysym_to_down_idx(ks);
            if (idx >= 0 && idx < 1024) g_gfx.keys_down[idx] = false;
        } else if (ev.type == KeyPress) {
            g_gfx.mod_ctrl  = (ev.xkey.state & ControlMask) != 0;
            g_gfx.mod_shift = (ev.xkey.state & ShiftMask) != 0;
            KeySym ks = NoSymbol;
            char buf[16] = {0};
            int n = XLookupString(&ev.xkey, buf, (int)sizeof(buf) - 1, &ks, NULL);
            int idx = map_keysym_to_down_idx(ks);
            if (idx >= 0 && idx < 1024) g_gfx.keys_down[idx] = true;

            if (g_gfx.mod_ctrl) {
                if (ks == XK_a || ks == XK_A) push_key(2097);
                else if (ks == XK_c || ks == XK_C) push_key(2099);
                else if (ks == XK_f || ks == XK_F) push_key(2102);
                else if (ks == XK_g || ks == XK_G) push_key(2103);
                else if (ks == XK_n || ks == XK_N) push_key(2110);
                else if (ks == XK_o || ks == XK_O) push_key(2111);
                else if (ks == XK_s || ks == XK_S) push_key(2115);
                else if (ks == XK_t || ks == XK_T) push_key(2116);
                else if (ks == XK_v || ks == XK_V) push_key(2118);
                else if (ks == XK_w || ks == XK_W) push_key(2119);
                else if (ks == XK_x || ks == XK_X) push_key(2120);
                else if (ks == XK_y || ks == XK_Y) push_key(2121);
                else if (ks == XK_z || ks == XK_Z) push_key(2122);
                else if (ks == XK_plus || ks == XK_equal) push_key(2130);
                else if (ks == XK_minus) push_key(2131);
            } else {
                if (ks == XK_BackSpace) push_key(8);
                else if (ks == XK_Tab) push_key(9);
                else if (ks == XK_Return || ks == XK_KP_Enter) push_key(13);
                else if (ks == XK_Escape) push_key(27);
                else if (ks == XK_Up) push_key(1001);
                else if (ks == XK_Down) push_key(1002);
                else if (ks == XK_Page_Up) push_key(1003);
                else if (ks == XK_Page_Down) push_key(1004);
                else if (ks == XK_Left) push_key(1005);
                else if (ks == XK_Right) push_key(1006);
                else if (ks == XK_Home) push_key(1007);
                else if (ks == XK_End) push_key(1008);
                else if (ks == XK_F2) push_key(1010);
                else if (ks == XK_F5) push_key(1011);
                else if (ks == XK_Delete) push_key(1012);
                else if (n > 0 && (unsigned char)buf[0] >= 32) {
                    push_text_utf8(buf, (size_t)n);
                    if (n == 1) push_key((unsigned char)buf[0]);
                }
            }
        } else if (ev.type == SelectionRequest) {
            XSelectionRequestEvent *req = &ev.xselectionrequest;
            XSelectionEvent resp;
            memset(&resp, 0, sizeof(resp));
            resp.type = SelectionNotify;
            resp.requestor = req->requestor;
            resp.selection = req->selection;
            resp.target = req->target;
            resp.time = req->time;
            resp.property = None;
            if (req->target == g_gfx.atom_targets) {
                Atom t[2] = { g_gfx.atom_utf8, XA_STRING };
                XChangeProperty(g_gfx.dpy, req->requestor, req->property, XA_ATOM, 32,
                                PropModeReplace, (unsigned char *)t, 2);
                resp.property = req->property;
            } else if (g_gfx.clip_buf && (req->target == g_gfx.atom_utf8 || req->target == XA_STRING)) {
                XChangeProperty(g_gfx.dpy, req->requestor, req->property, req->target, 8,
                                PropModeReplace, (unsigned char *)g_gfx.clip_buf, (int)g_gfx.clip_len);
                resp.property = req->property;
            }
            XSendEvent(g_gfx.dpy, req->requestor, False, 0, (XEvent *)&resp);
            XFlush(g_gfx.dpy);
        }
    }
}

void qgfx_present(void) {
    if (!g_gfx.dpy || !g_gfx.ximg || !g_gfx.pixels) return;
    XPutImage(g_gfx.dpy, g_gfx.win, g_gfx.gc, g_gfx.ximg,
              0, 0, 0, 0, (unsigned int)g_gfx.width, (unsigned int)g_gfx.height);
    XFlush(g_gfx.dpy);
}

void qgfx_sleep_ms(int64_t ms) {
    if (ms <= 0) return;
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

bool qgfx_save_bmp(QudsString path) {
    if (!g_gfx.pixels || g_gfx.width <= 0 || g_gfx.height <= 0) return false;
    const char *p = quds_str_data(&path);
    FILE *fp = fopen(p, "wb");
    if (!fp) return false;
    uint32_t w = (uint32_t)g_gfx.width, h = (uint32_t)g_gfx.height;
    uint32_t row_bytes = w * 3;
    uint32_t pad = (4 - (row_bytes % 4)) % 4;
    uint32_t img_size = (row_bytes + pad) * h;
    uint32_t file_size = 54 + img_size;
    uint8_t hdr[54] = {0};
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_size); hdr[3] = (uint8_t)(file_size >> 8);
    hdr[4] = (uint8_t)(file_size >> 16); hdr[5] = (uint8_t)(file_size >> 24);
    hdr[10] = 54; hdr[14] = 40;
    hdr[18] = (uint8_t)w; hdr[19] = (uint8_t)(w >> 8); hdr[20] = (uint8_t)(w >> 16); hdr[21] = (uint8_t)(w >> 24);
    hdr[22] = (uint8_t)h; hdr[23] = (uint8_t)(h >> 8); hdr[24] = (uint8_t)(h >> 16); hdr[25] = (uint8_t)(h >> 24);
    hdr[26] = 1; hdr[28] = 24;
    hdr[34] = (uint8_t)img_size; hdr[35] = (uint8_t)(img_size >> 8);
    hdr[36] = (uint8_t)(img_size >> 16); hdr[37] = (uint8_t)(img_size >> 24);
    fwrite(hdr, 1, 54, fp);
    uint8_t *line = (uint8_t *)malloc(row_bytes + pad);
    if (!line) { fclose(fp); return false; }
    for (int y = (int)h - 1; y >= 0; y--) {
        const uint32_t *src = g_gfx.pixels + (size_t)y * w;
        for (uint32_t x = 0; x < w; x++) {
            uint32_t c = src[x];
            line[x * 3 + 0] = (uint8_t)(c & 0xFFu);
            line[x * 3 + 1] = (uint8_t)((c >> 8) & 0xFFu);
            line[x * 3 + 2] = (uint8_t)((c >> 16) & 0xFFu);
        }
        for (uint32_t k = 0; k < pad; k++) line[row_bytes + k] = 0;
        fwrite(line, 1, row_bytes + pad, fp);
    }
    free(line);
    fclose(fp);
    return true;
}

QudsString qgfx_clipboard_get(void) {
    if (g_gfx.clip_buf && g_gfx.clip_len > 0) {
        return quds_str_from_utf8(g_gfx.clip_buf, (int64_t)g_gfx.clip_len);
    }
    return quds_str_lit("", 0);
}

bool qgfx_clipboard_set(QudsString text) {
    const char *s = quds_str_data(&text);
    size_t len = (size_t)quds_str_len(text);
    free(g_gfx.clip_buf);
    g_gfx.clip_buf = (char *)malloc(len + 1);
    if (!g_gfx.clip_buf) { g_gfx.clip_len = 0; return false; }
    if (len > 0) memcpy(g_gfx.clip_buf, s, len);
    g_gfx.clip_buf[len] = '\0';
    g_gfx.clip_len = len;
    if (g_gfx.dpy && g_gfx.win) {
        XSetSelectionOwner(g_gfx.dpy, g_gfx.atom_clipboard, g_gfx.win, CurrentTime);
        XFlush(g_gfx.dpy);
    }
    return true;
}

int64_t  qgfx_width(void)  { return g_gfx.width; }
int64_t  qgfx_height(void) { return g_gfx.height; }
int64_t  qgfx_mouse_x(void) { return g_gfx.mouse_x; }
int64_t  qgfx_mouse_y(void) { return g_gfx.mouse_y; }
bool     qgfx_mouse_down(void) { return g_gfx.mouse_down; }
bool     qgfx_mouse_clicked(void) { return g_gfx.mouse_clicked; }
bool     qgfx_mouse_double_clicked(void) { return g_gfx.mouse_dbl_clicked; }
bool     qgfx_mouse_right_clicked(void) { return g_gfx.mouse_rclicked; }
int64_t  qgfx_wheel_delta(void) { return g_gfx.wheel_delta; }
bool     qgfx_key_ctrl(void) { return g_gfx.mod_ctrl; }
bool     qgfx_key_shift(void) { return g_gfx.mod_shift; }
bool     qgfx_has_input_event(void) { return g_gfx.had_input_event; }
uint32_t *qgfx_framebuffer(void) { return g_gfx.pixels; }

bool qgfx_key_down(int64_t code) {
    if (code >= 'A' && code <= 'Z') code = code - 'A' + 'a';
    if (code == 1001) code = 256;
    else if (code == 1002) code = 257;
    else if (code == 1005) code = 258;
    else if (code == 1006) code = 259;
    if (code < 0 || code >= 1024) return false;
    return g_gfx.keys_down[code];
}

int64_t qgfx_poll_key(void) {
    if (g_gfx.key_head == g_gfx.key_tail) return 0;
    int64_t k = g_gfx.key_q[g_gfx.key_head];
    g_gfx.key_head = (g_gfx.key_head + 1) % QGFX_KEY_Q_SIZE;
    return k;
}

QudsString qgfx_poll_text(void) {
    if (g_gfx.text_head == g_gfx.text_tail) return quds_str_lit("", 0);
    const char *s = g_gfx.text_q[g_gfx.text_head];
    g_gfx.text_head = (g_gfx.text_head + 1) % QGFX_TEXT_Q_SIZE;
    return quds_str_from_utf8(s, (int64_t)strlen(s));
}

QudsString qgfx_platform_name(void) {
    const char *s = "Linux (X11 + FreeType2)";
    return quds_str_lit(s, (int64_t)strlen(s));
}

QudsString qgfx_style_name(void) {
    const char *s = "Adwaita";
    return quds_str_lit(s, (int64_t)strlen(s));
}

QudsString qgfx_font_name(void) {
    return quds_str_from_utf8(g_gfx.font_name, (int64_t)strlen(g_gfx.font_name));
}

QudsString qgfx_mono_font_name(void) {
    return quds_str_from_utf8(g_gfx.mono_font_name, (int64_t)strlen(g_gfx.mono_font_name));
}
