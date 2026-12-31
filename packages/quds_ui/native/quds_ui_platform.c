#if !defined(_WIN32)
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#endif

#include "quds_ui_platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#else
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#endif

#define QUI_KEY_Q_SIZE    64
#define QUI_TEXT_Q_SIZE   64
#define QUI_GLYPH_CACHE_N 2048

#if !defined(_WIN32)
typedef struct QuiGlyphSlot {
    uint32_t key;
    bool     used;
    int16_t  adv;
    int16_t  left;
    int16_t  top;
    uint16_t w;
    uint16_t h;
    uint8_t *alpha;
} QuiGlyphSlot;
#endif

typedef struct QuiState {
    int width;
    int height;
    uint32_t *pixels;
    bool running;
    bool headless;

    int clip_x0, clip_y0, clip_x1, clip_y1;

    int  mouse_x;
    int  mouse_y;
    bool mouse_down;
    bool prev_mouse_down;
    bool mouse_clicked;
    bool mouse_dbl_clicked;
    int64_t last_click_ms;
    int     last_click_x;
    int     last_click_y;
    bool mouse_rdown;
    bool prev_mouse_rdown;
    bool mouse_rclicked;
    int  wheel_delta;
    bool had_input_event;

    int64_t key_q[QUI_KEY_Q_SIZE];
    int     key_head;
    int     key_tail;

    char    text_q[QUI_TEXT_Q_SIZE][8];
    int     text_head;
    int     text_tail;

    bool    mod_ctrl;
    bool    mod_shift;
    bool    keys_down[1024];

    char   *clip_buf;
    size_t  clip_len;

    char font_name[128];
    char mono_font_name[128];

#if defined(_WIN32)
    HWND       hwnd;
    HDC        hdc;
    HDC        mem_dc;
    HBITMAP    dib_bmp;
    HBITMAP    old_bmp;
    HFONT      fonts[6];
    HFONT      mono_fonts[6];
    BITMAPINFO bmi;
#else
    Display *dpy;
    Window   win;
    GC       gc;
    XImage  *ximg;
    Atom     wm_delete;
    Atom     atom_clipboard;
    Atom     atom_utf8;
    Atom     atom_targets;
    Atom     atom_prop;

    FT_Library ft_lib;
    FT_Face    ft_reg;
    FT_Face    ft_bold;
    FT_Face    ft_mono;
    FT_Face    ft_mono_bold;
    QuiGlyphSlot glyph_cache[QUI_GLYPH_CACHE_N];
#endif
} QuiState;

static QuiState g_qui;
/* =========================================================================
 * UTF-8 Decoder + Arabic Contextual Shaper + BiDi Visual Engine
 * ========================================================================= */

typedef struct ArForm {
    uint16_t cp;
    uint16_t iso;
    uint16_t fin;
    uint16_t ini; /* 0 if right-joining only */
    uint16_t med; /* 0 if right-joining only */
} ArForm;

static const ArForm g_ar_forms[] = {
    { 0x0621, 0xFE80, 0xFE80, 0x0000, 0x0000 }, /* ء Hamza */
    { 0x0622, 0xFE81, 0xFE82, 0x0000, 0x0000 }, /* آ Alef Madda */
    { 0x0623, 0xFE83, 0xFE84, 0x0000, 0x0000 }, /* أ Alef Hamza Above */
    { 0x0624, 0xFE85, 0xFE86, 0x0000, 0x0000 }, /* ؤ Waw Hamza */
    { 0x0625, 0xFE87, 0xFE88, 0x0000, 0x0000 }, /* إ Alef Hamza Below */
    { 0x0626, 0xFE89, 0xFE8A, 0xFE8B, 0xFE8C }, /* ئ Yeh Hamza */
    { 0x0627, 0xFE8D, 0xFE8E, 0x0000, 0x0000 }, /* ا Alef */
    { 0x0628, 0xFE8F, 0xFE90, 0xFE91, 0xFE92 }, /* ب Beh */
    { 0x0629, 0xFE93, 0xFE94, 0x0000, 0x0000 }, /* ة Teh Marbuta */
    { 0x062A, 0xFE95, 0xFE96, 0xFE97, 0xFE98 }, /* ت Teh */
    { 0x062B, 0xFE99, 0xFE9A, 0xFE9B, 0xFE9C }, /* ث Theh */
    { 0x062C, 0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0 }, /* ج Jeem */
    { 0x062D, 0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4 }, /* ح Hah */
    { 0x062E, 0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8 }, /* خ Khah */
    { 0x062F, 0xFEA9, 0xFEAA, 0x0000, 0x0000 }, /* د Dal */
    { 0x0630, 0xFEAB, 0xFEAC, 0x0000, 0x0000 }, /* ذ Thal */
    { 0x0631, 0xFEAD, 0xFEAE, 0x0000, 0x0000 }, /* ر Reh */
    { 0x0632, 0xFEAF, 0xFEB0, 0x0000, 0x0000 }, /* ز Zain */
    { 0x0633, 0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4 }, /* س Seen */
    { 0x0634, 0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8 }, /* ش Sheen */
    { 0x0635, 0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC }, /* ص Sad */
    { 0x0636, 0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0 }, /* ض Dad */
    { 0x0637, 0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4 }, /* ط Tah */
    { 0x0638, 0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8 }, /* ظ Zah */
    { 0x0639, 0xFEC9, 0xFECA, 0xFECB, 0xFECC }, /* ع Ain */
    { 0x063A, 0xFECD, 0xFECE, 0xFECF, 0xFED0 }, /* غ Ghain */
    { 0x0640, 0x0640, 0x0640, 0x0640, 0x0640 }, /* ـ Tatweel */
    { 0x0641, 0xFED1, 0xFED2, 0xFED3, 0xFED4 }, /* ف Feh */
    { 0x0642, 0xFED5, 0xFED6, 0xFED7, 0xFED8 }, /* ق Qaf */
    { 0x0643, 0xFED9, 0xFEDA, 0xFEDB, 0xFEDC }, /* ك Kaf */
    { 0x0644, 0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0 }, /* ل Lam */
    { 0x0645, 0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4 }, /* م Meem */
    { 0x0646, 0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8 }, /* ن Noon */
    { 0x0647, 0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC }, /* ه Heh */
    { 0x0648, 0xFEED, 0xFEEE, 0x0000, 0x0000 }, /* و Waw */
    { 0x0649, 0xFEEF, 0xFEF0, 0x0000, 0x0000 }, /* ى Alef Maksura */
    { 0x064A, 0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4 }, /* ي Yeh */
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
    if (cp == '<') return '>';
    if (cp == '>') return '<';
    return cp;
}

static int utf8_to_codepoints(const char *s, int64_t byte_len, uint32_t *out, int max_out) {
    int n = 0;
    int64_t i = 0;
    while (i < byte_len && n < max_out) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) {
            out[n++] = (uint32_t)c;
            i += 1;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < byte_len) {
            uint32_t cp = ((uint32_t)(c & 0x1F) << 6) | ((uint32_t)((unsigned char)s[i + 1] & 0x3F));
            out[n++] = cp;
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < byte_len) {
            uint32_t cp = ((uint32_t)(c & 0x0F) << 12) |
                          ((uint32_t)((unsigned char)s[i + 1] & 0x3F) << 6) |
                          ((uint32_t)((unsigned char)s[i + 2] & 0x3F));
            out[n++] = cp;
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < byte_len) {
            uint32_t cp = ((uint32_t)(c & 0x07) << 18) |
                          ((uint32_t)((unsigned char)s[i + 1] & 0x3F) << 12) |
                          ((uint32_t)((unsigned char)s[i + 2] & 0x3F) << 6) |
                          ((uint32_t)((unsigned char)s[i + 3] & 0x3F));
            out[n++] = cp;
            i += 4;
        } else {
            out[n++] = '?';
            i += 1;
        }
    }
    return n;
}

static int shape_and_bidi_visual(const char *s, int64_t byte_len, uint32_t *vis_out, int max_out) {
    uint32_t raw[512];
    int raw_n = utf8_to_codepoints(s, byte_len, raw, 512);
    if (raw_n <= 0) return 0;

    bool has_rtl = false;
    for (int i = 0; i < raw_n; i++) {
        if (is_rtl_cp(raw[i])) { has_rtl = true; break; }
    }
    if (!has_rtl) {
        int cnt = raw_n < max_out ? raw_n : max_out;
        for (int i = 0; i < cnt; i++) vis_out[i] = raw[i];
        return cnt;
    }

    /* Step 1: Strip combining Arabic diacritics for clean joining */
    uint32_t clean[512];
    int cn = 0;
    for (int i = 0; i < raw_n && cn < 512; i++) {
        if (!is_ar_diacritic(raw[i])) clean[cn++] = raw[i];
    }

    /* Step 2: Arabic Contextual Shaping + Lam-Alef Ligatures */
    uint32_t shaped[512];
    int sn = 0;
    for (int i = 0; i < cn && sn < 512; i++) {
        uint32_t cur = clean[i];
        const ArForm *f = find_ar_form(cur);
        if (!f) {
            shaped[sn++] = cur;
            continue;
        }
        bool prev_joins = false;
        if (i > 0) {
            const ArForm *pf = find_ar_form(clean[i - 1]);
            if (pf && pf->ini != 0) prev_joins = true;
        }
        /* Check Lam-Alef ligatures (لا لأ لإ لآ) */
        if (cur == 0x0644 && i + 1 < cn) {
            uint32_t nx = clean[i + 1];
            uint16_t lig_iso = 0, lig_fin = 0;
            if (nx == 0x0622)      { lig_iso = 0xFEF5; lig_fin = 0xFEF6; }
            else if (nx == 0x0623) { lig_iso = 0xFEF7; lig_fin = 0xFEF8; }
            else if (nx == 0x0625) { lig_iso = 0xFEF9; lig_fin = 0xFEFA; }
            else if (nx == 0x0627) { lig_iso = 0xFEFB; lig_fin = 0xFEFC; }
            if (lig_iso != 0) {
                shaped[sn++] = prev_joins ? lig_fin : lig_iso;
                i++; /* consume Alef */
                continue;
            }
        }
        bool next_joins = false;
        if (i + 1 < cn) {
            const ArForm *nf = find_ar_form(clean[i + 1]);
            if (nf && nf->cp != 0x0621) next_joins = true;
        }
        if (prev_joins && next_joins && f->med != 0) shaped[sn++] = f->med;
        else if (prev_joins && f->fin != 0)           shaped[sn++] = f->fin;
        else if (next_joins && f->ini != 0)           shaped[sn++] = f->ini;
        else                                          shaped[sn++] = f->iso;
    }

    /* Step 3: BiDi visual reordering for RTL base paragraph.
     * Reverse the full shaped sequence, then un-reverse contiguous LTR runs
     * (ASCII letters/digits/paths/units like "5.5 MB", "Makefile", "Z:\\home"). */
    int cnt = sn < max_out ? sn : max_out;
    for (int i = 0; i < cnt; i++) {
        vis_out[i] = mirror_bracket(shaped[cnt - 1 - i]);
    }

    int pos = 0;
    while (pos < cnt) {
        if (is_ltr_strong(vis_out[pos])) {
            int start = pos;
            int end = pos;
            while (pos < cnt) {
                uint32_t c = vis_out[pos];
                if (is_ltr_strong(c)) {
                    end = pos;
                    pos++;
                } else if ((c == ' ' || is_ltr_inner_punct(c)) && pos + 1 < cnt) {
                    /* Look ahead: include space/punct only if followed by another LTR token */
                    int k = pos + 1;
                    while (k < cnt && is_ltr_inner_punct(vis_out[k])) k++;
                    if (k < cnt && is_ltr_strong(vis_out[k])) {
                        pos++;
                    } else if (is_ltr_inner_punct(c) && (c == '%' || c == ':' || c == '+')) {
                        /* Trailing unit like % or C: belongs to the LTR token */
                        end = pos;
                        pos++;
                    } else {
                        break;
                    }
                } else {
                    break;
                }
            }
            /* Reverse visual slice [start..end] back to LTR order */
            int l = start, r = end;
            while (l < r) {
                uint32_t tmp = vis_out[l];
                vis_out[l] = vis_out[r];
                vis_out[r] = tmp;
                l++;
                r--;
            }
            /* Restore brackets inside LTR runs */
            for (int k = start; k <= end; k++) vis_out[k] = mirror_bracket(vis_out[k]);
        } else {
            pos++;
        }
    }

    return cnt;
}

/* =========================================================================
 * General Helpers
 * ========================================================================= */
static QudsString qui_make_str(const char *s) {
    if (!s) s = "";
    return quds_str_from_utf8(s, (int64_t)strlen(s));
}

static int64_t qui_now_ms(void) {
    return quds_time_monotonic_ms();
}

static bool env_is_headless(void) {
    const char *v = getenv("QUDS_GUI_HEADLESS");
    if (v && (strcmp(v, "1") == 0 || strcmp(v, "true") == 0)) return true;
    return false;
}

static void qui_push_key(int64_t k) {
    if (k <= 0) return;
    int next = (g_qui.key_tail + 1) % QUI_KEY_Q_SIZE;
    if (next != g_qui.key_head) {
        g_qui.key_q[g_qui.key_tail] = k;
        g_qui.key_tail = next;
    }
    g_qui.had_input_event = true;
}

static void qui_push_utf8_cp(uint32_t cp) {
    if (cp < 32 || cp == 127 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return;
    int next = (g_qui.text_tail + 1) % QUI_TEXT_Q_SIZE;
    if (next == g_qui.text_head) return;
    char *dst = g_qui.text_q[g_qui.text_tail];
    if (cp < 0x80) {
        dst[0] = (char)cp; dst[1] = '\0';
    } else if (cp < 0x800) {
        dst[0] = (char)(0xC0 | (cp >> 6));
        dst[1] = (char)(0x80 | (cp & 0x3F));
        dst[2] = '\0';
    } else if (cp < 0x10000) {
        dst[0] = (char)(0xE0 | (cp >> 12));
        dst[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        dst[2] = (char)(0x80 | (cp & 0x3F));
        dst[3] = '\0';
    } else {
        dst[0] = (char)(0xF0 | (cp >> 18));
        dst[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        dst[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        dst[3] = (char)(0x80 | (cp & 0x3F));
        dst[4] = '\0';
    }
    g_qui.text_tail = next;
    g_qui.had_input_event = true;
}

#if defined(_WIN32)
static void utf8_to_wide(const char *s, wchar_t *wout, int wcap) {
    if (!wout || wcap <= 0) return;
    if (!s || !s[0]) { wout[0] = 0; return; }
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, wout, wcap);
    if (n <= 0) wout[0] = 0;
}

static bool win_resize_surface(int nw, int nh) {
    if (nw < 240) nw = 240;
    if (nh < 160) nh = 160;
    if (nw == g_qui.width && nh == g_qui.height && g_qui.pixels) return true;
    if (!g_qui.mem_dc) return false;
    BITMAPINFO nbmi;
    memset(&nbmi, 0, sizeof(nbmi));
    nbmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    nbmi.bmiHeader.biWidth = nw;
    nbmi.bmiHeader.biHeight = -nh;
    nbmi.bmiHeader.biPlanes = 1;
    nbmi.bmiHeader.biBitCount = 32;
    nbmi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HBITMAP nbmp = CreateDIBSection(g_qui.mem_dc, &nbmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!nbmp || !bits) return false;
    SelectObject(g_qui.mem_dc, nbmp);
    if (g_qui.dib_bmp) DeleteObject(g_qui.dib_bmp);
    g_qui.dib_bmp = nbmp;
    g_qui.bmi = nbmi;
    g_qui.pixels = (uint32_t *)bits;
    g_qui.width = nw;
    g_qui.height = nh;
    g_qui.clip_x0 = 0; g_qui.clip_y0 = 0;
    g_qui.clip_x1 = nw; g_qui.clip_y1 = nh;
    return true;
}

static LRESULT CALLBACK qui_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            g_qui.running = false;
            PostQuitMessage(0);
            return 0;
        case WM_SIZE: {
            int nw = LOWORD(lp);
            int nh = HIWORD(lp);
            if (nw > 0 && nh > 0) {
                win_resize_surface(nw, nh);
                g_qui.had_input_event = true;
            }
            return 0;
        }
        case WM_MOUSEMOVE:
            g_qui.mouse_x = GET_X_LPARAM(lp);
            g_qui.mouse_y = GET_Y_LPARAM(lp);
            return 0;
        case WM_LBUTTONDOWN: {
            int x = GET_X_LPARAM(lp);
            int y = GET_Y_LPARAM(lp);
            int64_t now = qui_now_ms();
            g_qui.mouse_x = x;
            g_qui.mouse_y = y;
            g_qui.mouse_down = true;
            if (now - g_qui.last_click_ms <= 420 &&
                abs(x - g_qui.last_click_x) <= 8 &&
                abs(y - g_qui.last_click_y) <= 8) {
                g_qui.mouse_dbl_clicked = true;
                g_qui.last_click_ms = 0;
            } else {
                g_qui.last_click_ms = now;
                g_qui.last_click_x = x;
                g_qui.last_click_y = y;
            }
            g_qui.had_input_event = true;
            return 0;
        }
        case WM_LBUTTONDBLCLK:
            g_qui.mouse_x = GET_X_LPARAM(lp);
            g_qui.mouse_y = GET_Y_LPARAM(lp);
            g_qui.mouse_dbl_clicked = true;
            g_qui.had_input_event = true;
            return 0;
        case WM_LBUTTONUP:
            g_qui.mouse_down = false;
            return 0;
        case WM_RBUTTONDOWN:
            g_qui.mouse_x = GET_X_LPARAM(lp);
            g_qui.mouse_y = GET_Y_LPARAM(lp);
            g_qui.mouse_rdown = true;
            g_qui.had_input_event = true;
            return 0;
        case WM_RBUTTONUP:
            g_qui.mouse_rdown = false;
            return 0;
        case WM_MOUSEWHEEL:
            g_qui.wheel_delta += (GET_WHEEL_DELTA_WPARAM(wp) > 0) ? 1 : -1;
            g_qui.had_input_event = true;
            return 0;
        case WM_KEYDOWN: {
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            g_qui.mod_ctrl = ctrl;
            g_qui.mod_shift = shift;
            if (wp >= 'A' && wp <= 'Z') g_qui.keys_down[(int)(wp - 'A' + 'a')] = true;
            else if (wp >= '0' && wp <= '9') g_qui.keys_down[(int)wp] = true;
            else if (wp == VK_SPACE) g_qui.keys_down[32] = true;
            else if (wp == VK_ESCAPE) g_qui.keys_down[27] = true;
            else if (wp == VK_RETURN) g_qui.keys_down[13] = true;
            else if (wp == VK_UP) g_qui.keys_down[1001] = true;
            else if (wp == VK_DOWN) g_qui.keys_down[1002] = true;
            else if (wp == VK_LEFT) g_qui.keys_down[1005] = true;
            else if (wp == VK_RIGHT) g_qui.keys_down[1006] = true;
            if (ctrl && wp >= 'A' && wp <= 'Z') {
                qui_push_key(2000 + (int64_t)(wp - 'A' + 'a'));
                return 0;
            }
            if (wp == VK_ESCAPE) qui_push_key(27);
            else if (wp == VK_RETURN) qui_push_key(13);
            else if (wp == VK_BACK) qui_push_key(8);
            else if (wp == VK_TAB) qui_push_key(9);
            else if (wp == VK_UP) qui_push_key(1001);
            else if (wp == VK_DOWN) qui_push_key(1002);
            else if (wp == VK_PRIOR) qui_push_key(1003);
            else if (wp == VK_NEXT) qui_push_key(1004);
            else if (wp == VK_LEFT) qui_push_key(1005);
            else if (wp == VK_RIGHT) qui_push_key(1006);
            else if (wp == VK_HOME) qui_push_key(1007);
            else if (wp == VK_END) qui_push_key(1008);
            else if (wp == VK_F2) qui_push_key(1010);
            else if (wp == VK_F5) qui_push_key(1011);
            else if (wp == VK_DELETE) qui_push_key(1012);
            return 0;
        }
        case WM_KEYUP: {
            if (wp >= 'A' && wp <= 'Z') g_qui.keys_down[(int)(wp - 'A' + 'a')] = false;
            else if (wp >= '0' && wp <= '9') g_qui.keys_down[(int)wp] = false;
            else if (wp == VK_SPACE) g_qui.keys_down[32] = false;
            else if (wp == VK_ESCAPE) g_qui.keys_down[27] = false;
            else if (wp == VK_RETURN) g_qui.keys_down[13] = false;
            else if (wp == VK_UP) g_qui.keys_down[1001] = false;
            else if (wp == VK_DOWN) g_qui.keys_down[1002] = false;
            else if (wp == VK_LEFT) g_qui.keys_down[1005] = false;
            else if (wp == VK_RIGHT) g_qui.keys_down[1006] = false;
            return 0;
        }
        case WM_CHAR:
            if ((GetKeyState(VK_CONTROL) & 0x8000) == 0 && wp >= 32) {
                if (wp <= 126) qui_push_key((int64_t)wp);
                qui_push_utf8_cp((uint32_t)wp);
            }
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

static const wchar_t *win_pick_family(const wchar_t *const *cands, const char *const *cnames, int count,
                                      DWORD pitch, char *out_name, size_t out_sz) {
    const wchar_t *chosen = cands[count - 1];
    snprintf(out_name, out_sz, "%s", cnames[count - 1]);
    for (int c = 0; c < count; c++) {
        HFONT tf = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                               ANTIALIASED_QUALITY, pitch, cands[c]);
        if (tf) {
            HGDIOBJ old = SelectObject(g_qui.mem_dc, tf);
            wchar_t face[64] = {0};
            GetTextFaceW(g_qui.mem_dc, 64, face);
            SelectObject(g_qui.mem_dc, old);
            DeleteObject(tf);
            if (_wcsicmp(face, cands[c]) == 0) {
                chosen = cands[c];
                snprintf(out_name, out_sz, "%s", cnames[c]);
                break;
            }
        }
    }
    return chosen;
}

static void win_init_fonts(void) {
    const wchar_t *ui_cands[] = { L"Segoe UI", L"DejaVu Sans", L"Tahoma", L"Arial" };
    const char *ui_names[] = { "Segoe UI (Win32 GDI)", "DejaVu Sans (Win32 GDI)", "Tahoma (Win32 GDI)", "Arial (Win32 GDI)" };
    const wchar_t *ui_fam = win_pick_family(ui_cands, ui_names, 4, DEFAULT_PITCH | FF_SWISS,
                                            g_qui.font_name, sizeof(g_qui.font_name));

    const wchar_t *mono_cands[] = { L"Cascadia Mono", L"Consolas", L"DejaVu Sans Mono", L"Courier New" };
    const char *mono_names[] = { "Cascadia Mono (Win32)", "Consolas (Win32)", "DejaVu Sans Mono (Win32)", "Courier New (Win32)" };
    const wchar_t *mono_fam = win_pick_family(mono_cands, mono_names, 4, FIXED_PITCH | FF_MODERN,
                                              g_qui.mono_font_name, sizeof(g_qui.mono_font_name));

    int heights[3] = { -11, -13, -20 };
    int mono_h[3]  = { -12, -14, -18 };
    for (int sc = 0; sc < 3; sc++) {
        g_qui.fonts[sc * 2 + 0] = CreateFontW(
            heights[sc], 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, ui_fam);
        g_qui.fonts[sc * 2 + 1] = CreateFontW(
            heights[sc], 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, ui_fam);
        g_qui.mono_fonts[sc * 2 + 0] = CreateFontW(
            mono_h[sc], 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, mono_fam);
        g_qui.mono_fonts[sc * 2 + 1] = CreateFontW(
            mono_h[sc], 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, mono_fam);
    }
}

static bool backend_init_surface(void) {
    memset(&g_qui.bmi, 0, sizeof(g_qui.bmi));
    g_qui.bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    g_qui.bmi.bmiHeader.biWidth = g_qui.width;
    g_qui.bmi.bmiHeader.biHeight = -g_qui.height;
    g_qui.bmi.bmiHeader.biPlanes = 1;
    g_qui.bmi.bmiHeader.biBitCount = 32;
    g_qui.bmi.bmiHeader.biCompression = BI_RGB;

    g_qui.mem_dc = CreateCompatibleDC(NULL);
    if (!g_qui.mem_dc) return false;
    void *bits = NULL;
    g_qui.dib_bmp = CreateDIBSection(g_qui.mem_dc, &g_qui.bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!g_qui.dib_bmp || !bits) return false;
    g_qui.old_bmp = (HBITMAP)SelectObject(g_qui.mem_dc, g_qui.dib_bmp);
    g_qui.pixels = (uint32_t *)bits;
    SetBkMode(g_qui.mem_dc, TRANSPARENT);
    win_init_fonts();
    return true;
}

static bool backend_open(const char *title) {
    HINSTANCE hinst = GetModuleHandleW(NULL);
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = qui_wndproc;
    wc.hInstance = hinst;
    wc.lpszClassName = L"QudsUIWindowWin32W";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassW(&wc);

    RECT rc = {0, 0, g_qui.width, g_qui.height};
    DWORD style = WS_OVERLAPPEDWINDOW;
    AdjustWindowRect(&rc, style, FALSE);

    wchar_t wtitle[256];
    utf8_to_wide(title, wtitle, 256);

    g_qui.hwnd = CreateWindowW(
        L"QudsUIWindowWin32W", wtitle, style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, hinst, NULL
    );
    if (!g_qui.hwnd) return false;

    g_qui.hdc = GetDC(g_qui.hwnd);
    ShowWindow(g_qui.hwnd, SW_SHOW);
    UpdateWindow(g_qui.hwnd);
    return true;
}

static void backend_set_title(const char *title) {
    if (!g_qui.hwnd || !title) return;
    wchar_t wt[256];
    utf8_to_wide(title, wt, 256);
    SetWindowTextW(g_qui.hwnd, wt);
}

static void backend_poll(void) {
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            g_qui.running = false;
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_qui.mod_ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    g_qui.mod_shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
}

static void backend_present(void) {
    GdiFlush();
    if (!g_qui.hdc || !g_qui.mem_dc) return;
    BitBlt(g_qui.hdc, 0, 0, g_qui.width, g_qui.height, g_qui.mem_dc, 0, 0, SRCCOPY);
}

static void backend_close(void) {
    if (g_qui.hwnd && g_qui.hdc) ReleaseDC(g_qui.hwnd, g_qui.hdc);
    if (g_qui.hwnd) DestroyWindow(g_qui.hwnd);
    g_qui.hwnd = NULL;
    g_qui.hdc = NULL;
}

static void backend_free_surface(void) {
    for (int i = 0; i < 6; i++) {
        if (g_qui.fonts[i]) { DeleteObject(g_qui.fonts[i]); g_qui.fonts[i] = NULL; }
        if (g_qui.mono_fonts[i]) { DeleteObject(g_qui.mono_fonts[i]); g_qui.mono_fonts[i] = NULL; }
    }
    if (g_qui.mem_dc) {
        if (g_qui.old_bmp) SelectObject(g_qui.mem_dc, g_qui.old_bmp);
        DeleteDC(g_qui.mem_dc);
        g_qui.mem_dc = NULL;
    }
    if (g_qui.dib_bmp) {
        DeleteObject(g_qui.dib_bmp);
        g_qui.dib_bmp = NULL;
    }
    g_qui.pixels = NULL;
}

static HFONT win_pick_font(int64_t scale, bool bold, bool mono) {
    int idx = (scale <= 0) ? 0 : ((scale >= 2) ? 4 : 2);
    if (bold) idx += 1;
    return mono ? g_qui.mono_fonts[idx] : g_qui.fonts[idx];
}

static void draw_text_mode(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale, bool bold, bool mono) {
    if (!g_qui.mem_dc) return;
    const char *s = quds_str_data(&text);
    int64_t len = quds_str_len(text);
    if (len <= 0) return;

    uint32_t vis[512];
    int n = shape_and_bidi_visual(s, len, vis, 512);
    if (n <= 0) return;

    wchar_t wbuf[512];
    for (int i = 0; i < n; i++) wbuf[i] = (wchar_t)(vis[i] <= 0xFFFF ? vis[i] : '?');

    HFONT f = win_pick_font(scale, bold, mono);
    HGDIOBJ old = SelectObject(g_qui.mem_dc, f);
    uint32_t r = (uint32_t)((rgb >> 16) & 0xFF);
    uint32_t g = (uint32_t)((rgb >>  8) & 0xFF);
    uint32_t b = (uint32_t)( rgb        & 0xFF);
    SetTextColor(g_qui.mem_dc, RGB(r, g, b));

    RECT clip_rc = { g_qui.clip_x0, g_qui.clip_y0, g_qui.clip_x1, g_qui.clip_y1 };
    ExtTextOutW(g_qui.mem_dc, (int)x, (int)y, ETO_CLIPPED | ETO_IGNORELANGUAGE, &clip_rc, wbuf, (UINT)n, NULL);
    SelectObject(g_qui.mem_dc, old);
}

static int64_t measure_text_mode(QudsString text, int64_t scale, bool mono) {
    if (!g_qui.mem_dc) return 0;
    const char *s = quds_str_data(&text);
    int64_t len = quds_str_len(text);
    if (len <= 0) return 0;

    uint32_t vis[512];
    int n = shape_and_bidi_visual(s, len, vis, 512);
    if (n <= 0) return 0;
    wchar_t wbuf[512];
    for (int i = 0; i < n; i++) wbuf[i] = (wchar_t)(vis[i] <= 0xFFFF ? vis[i] : '?');

    HGDIOBJ old = SelectObject(g_qui.mem_dc, win_pick_font(scale, false, mono));
    SIZE sz;
    sz.cx = 0;
    GetTextExtentPoint32W(g_qui.mem_dc, wbuf, n, &sz);
    SelectObject(g_qui.mem_dc, old);
    return (int64_t)sz.cx;
}

static void draw_text_impl(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale, bool bold) {
    draw_text_mode(x, y, text, rgb, scale, bold, false);
}

int64_t qui_text_width(QudsString text, int64_t scale) {
    return measure_text_mode(text, scale, false);
}

void qui_code_text(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale) {
    draw_text_mode(x, y, text, rgb, scale, false, true);
}

void qui_code_text_bold(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale) {
    draw_text_mode(x, y, text, rgb, scale, true, true);
}

int64_t qui_code_text_width(QudsString text, int64_t scale) {
    return measure_text_mode(text, scale, true);
}

QudsString qui_clipboard_get(void) {
    if (OpenClipboard(g_qui.hwnd)) {
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        if (h) {
            const wchar_t *ws = (const wchar_t *)GlobalLock(h);
            if (ws) {
                int need = WideCharToMultiByte(CP_UTF8, 0, ws, -1, NULL, 0, NULL, NULL);
                QudsString out = quds_str_lit("", 0);
                if (need > 1) {
                    char *buf = (char *)malloc((size_t)need);
                    if (buf) {
                        WideCharToMultiByte(CP_UTF8, 0, ws, -1, buf, need, NULL, NULL);
                        out = quds_str_from_utf8(buf, (int64_t)(need - 1));
                        free(buf);
                    }
                }
                GlobalUnlock(h);
                CloseClipboard();
                return out;
            }
        }
        CloseClipboard();
    }
    if (g_qui.clip_buf && g_qui.clip_len > 0) {
        return quds_str_from_utf8(g_qui.clip_buf, (int64_t)g_qui.clip_len);
    }
    return quds_str_lit("", 0);
}

bool qui_clipboard_set(QudsString text) {
    const char *s = quds_str_data(&text);
    int64_t len = quds_str_len(text);
    free(g_qui.clip_buf);
    g_qui.clip_buf = (char *)malloc((size_t)len + 1);
    if (g_qui.clip_buf) {
        if (len > 0) memcpy(g_qui.clip_buf, s, (size_t)len);
        g_qui.clip_buf[len] = '\0';
        g_qui.clip_len = (size_t)len;
    }
    if (!OpenClipboard(g_qui.hwnd)) return true;
    EmptyClipboard();
    int wlen = MultiByteToWideChar(CP_UTF8, 0, s, (int)len, NULL, 0);
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (size_t)(wlen + 1) * sizeof(wchar_t));
    if (hg) {
        wchar_t *wd = (wchar_t *)GlobalLock(hg);
        if (wd) {
            if (wlen > 0) MultiByteToWideChar(CP_UTF8, 0, s, (int)len, wd, wlen);
            wd[wlen] = 0;
            GlobalUnlock(hg);
            SetClipboardData(CF_UNICODETEXT, hg);
        } else {
            GlobalFree(hg);
        }
    }
    CloseClipboard();
    return true;
}

#else
static bool find_host_font_file(const char *pattern_str, char *out_path, size_t out_sz, char *out_fam, size_t fam_sz) {
    FcConfig *cfg = FcInitLoadConfigAndFonts();
    if (!cfg) return false;
    FcPattern *pat = FcNameParse((const FcChar8 *)pattern_str);
    if (!pat) { FcConfigDestroy(cfg); return false; }
    FcConfigSubstitute(cfg, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);
    FcResult res;
    FcPattern *match = FcFontMatch(cfg, pat, &res);
    bool ok = false;
    if (match) {
        FcChar8 *file = NULL;
        FcChar8 *fam = NULL;
        if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file) {
            snprintf(out_path, out_sz, "%s", (const char *)file);
            ok = true;
        }
        if (out_fam && fam_sz > 0 && FcPatternGetString(match, FC_FAMILY, 0, &fam) == FcResultMatch && fam) {
            snprintf(out_fam, fam_sz, "%s", (const char *)fam);
        }
        FcPatternDestroy(match);
    }
    FcPatternDestroy(pat);
    FcConfigDestroy(cfg);
    return ok;
}

static bool backend_init_surface(void) {
    g_qui.pixels = (uint32_t *)calloc((size_t)g_qui.width * (size_t)g_qui.height, sizeof(uint32_t));
    if (!g_qui.pixels) return false;

    snprintf(g_qui.font_name, sizeof(g_qui.font_name), "Linux Host Font");
    snprintf(g_qui.mono_font_name, sizeof(g_qui.mono_font_name), "Linux Host Mono");
    if (FT_Init_FreeType(&g_qui.ft_lib) == 0) {
        char reg_path[512] = {0}, bold_path[512] = {0}, fam[64] = {0};
        if (!find_host_font_file("DejaVu Sans:lang=ar", reg_path, sizeof(reg_path), fam, sizeof(fam))) {
            find_host_font_file("sans-serif:lang=ar", reg_path, sizeof(reg_path), fam, sizeof(fam));
        }
        if (!find_host_font_file("DejaVu Sans:bold:lang=ar", bold_path, sizeof(bold_path), NULL, 0)) {
            find_host_font_file("sans-serif:bold:lang=ar", bold_path, sizeof(bold_path), NULL, 0);
        }
        if (reg_path[0] && FT_New_Face(g_qui.ft_lib, reg_path, 0, &g_qui.ft_reg) == 0) {
            snprintf(g_qui.font_name, sizeof(g_qui.font_name), "%s (FreeType)", fam[0] ? fam : "Host Sans");
        }
        if (bold_path[0]) {
            FT_New_Face(g_qui.ft_lib, bold_path, 0, &g_qui.ft_bold);
        }
        if (!g_qui.ft_bold) g_qui.ft_bold = g_qui.ft_reg;

        char m_path[512] = {0}, mb_path[512] = {0}, mfam[64] = {0};
        if (!find_host_font_file("DejaVu Sans Mono", m_path, sizeof(m_path), mfam, sizeof(mfam))) {
            find_host_font_file("monospace", m_path, sizeof(m_path), mfam, sizeof(mfam));
        }
        if (!find_host_font_file("DejaVu Sans Mono:bold", mb_path, sizeof(mb_path), NULL, 0)) {
            find_host_font_file("monospace:bold", mb_path, sizeof(mb_path), NULL, 0);
        }
        if (m_path[0] && FT_New_Face(g_qui.ft_lib, m_path, 0, &g_qui.ft_mono) == 0) {
            snprintf(g_qui.mono_font_name, sizeof(g_qui.mono_font_name), "%s (FreeType)", mfam[0] ? mfam : "Host Mono");
        } else {
            g_qui.ft_mono = g_qui.ft_reg;
        }
        if (mb_path[0]) {
            FT_New_Face(g_qui.ft_lib, mb_path, 0, &g_qui.ft_mono_bold);
        }
        if (!g_qui.ft_mono_bold) g_qui.ft_mono_bold = g_qui.ft_mono;
    }
    return true;
}

static void backend_free_surface(void) {
    for (int i = 0; i < QUI_GLYPH_CACHE_N; i++) {
        free(g_qui.glyph_cache[i].alpha);
        g_qui.glyph_cache[i].alpha = NULL;
        g_qui.glyph_cache[i].used = false;
    }
    if (g_qui.ft_mono_bold && g_qui.ft_mono_bold != g_qui.ft_mono && g_qui.ft_mono_bold != g_qui.ft_reg) FT_Done_Face(g_qui.ft_mono_bold);
    if (g_qui.ft_mono && g_qui.ft_mono != g_qui.ft_reg) FT_Done_Face(g_qui.ft_mono);
    if (g_qui.ft_bold && g_qui.ft_bold != g_qui.ft_reg) FT_Done_Face(g_qui.ft_bold);
    if (g_qui.ft_reg) FT_Done_Face(g_qui.ft_reg);
    g_qui.ft_mono_bold = NULL;
    g_qui.ft_mono = NULL;
    g_qui.ft_bold = NULL;
    g_qui.ft_reg = NULL;
    if (g_qui.ft_lib) { FT_Done_FreeType(g_qui.ft_lib); g_qui.ft_lib = NULL; }
    free(g_qui.pixels);
    g_qui.pixels = NULL;
}

static const QuiGlyphSlot *ft_get_glyph(uint32_t cp, int64_t scale, bool bold, bool mono) {
    int sc = (scale <= 0) ? 0 : ((scale >= 2) ? 2 : 1);
    uint32_t key = (cp << 5) | (mono ? 16U : 0U) | ((uint32_t)sc << 1) | (bold ? 1U : 0U);
    uint32_t idx = (key * 2654435761U) & (QUI_GLYPH_CACHE_N - 1);

    for (int probe = 0; probe < 8; probe++) {
        QuiGlyphSlot *sl = &g_qui.glyph_cache[(idx + (uint32_t)probe) & (QUI_GLYPH_CACHE_N - 1)];
        if (sl->used && sl->key == key) return sl;
        if (!sl->used) {
            idx = (idx + (uint32_t)probe) & (QUI_GLYPH_CACHE_N - 1);
            break;
        }
    }

    QuiGlyphSlot *slot = &g_qui.glyph_cache[idx];
    free(slot->alpha);
    memset(slot, 0, sizeof(*slot));
    slot->key = key;
    slot->used = true;

    FT_Face primary = mono
        ? ((bold && g_qui.ft_mono_bold) ? g_qui.ft_mono_bold : g_qui.ft_mono)
        : ((bold && g_qui.ft_bold) ? g_qui.ft_bold : g_qui.ft_reg);
    FT_Face fallback = (bold && g_qui.ft_bold) ? g_qui.ft_bold : g_qui.ft_reg;
    FT_Face face = primary;
    if (!face) face = fallback;
    if (!face) return slot;

    /* Fallback to UI Arabic-capable face when a glyph (e.g. Arabic) is absent from mono face */
    if (mono && fallback && FT_Get_Char_Index(face, (FT_ULong)cp) == 0 && FT_Get_Char_Index(fallback, (FT_ULong)cp) != 0) {
        face = fallback;
    }

    FT_UInt px_h = mono
        ? ((sc == 0) ? 12 : ((sc == 2) ? 18 : 14))
        : ((sc == 0) ? 11 : ((sc == 2) ? 20 : 13));
    FT_Set_Pixel_Sizes(face, 0, px_h);
    if (FT_Load_Char(face, (FT_ULong)cp, FT_LOAD_RENDER) != 0) return slot;

    FT_GlyphSlot g = face->glyph;
    slot->adv = (int16_t)(g->advance.x >> 6);
    slot->left = (int16_t)g->bitmap_left;
    slot->top = (int16_t)g->bitmap_top;
    slot->w = (uint16_t)g->bitmap.width;
    slot->h = (uint16_t)g->bitmap.rows;
    if (slot->w > 0 && slot->h > 0 && g->bitmap.buffer) {
        size_t sz = (size_t)slot->w * (size_t)slot->h;
        slot->alpha = (uint8_t *)malloc(sz);
        if (slot->alpha) {
            for (uint16_t r = 0; r < slot->h; r++) {
                memcpy(slot->alpha + (size_t)r * slot->w,
                       g->bitmap.buffer + (size_t)r * (size_t)abs(g->bitmap.pitch),
                       slot->w);
            }
        }
    }
    return slot;
}

static inline uint32_t blend_px(uint32_t dst, uint32_t src, uint32_t a);
static inline void put_px_blend(int x, int y, uint32_t c, uint32_t a);

static void draw_text_mode(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale, bool bold, bool mono) {
    if (!g_qui.pixels || !g_qui.ft_reg) return;
    const char *s = quds_str_data(&text);
    int64_t len = quds_str_len(text);
    if (len <= 0) return;

    uint32_t vis[512];
    int n = shape_and_bidi_visual(s, len, vis, 512);
    if (n <= 0) return;

    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    int baseline = mono
        ? ((scale <= 0) ? 11 : ((scale >= 2) ? 16 : 13))
        : ((scale <= 0) ? 10 : ((scale >= 2) ? 18 : 12));
    int pen_x = (int)x;
    int pen_y = (int)y + baseline;

    for (int i = 0; i < n; i++) {
        const QuiGlyphSlot *g = ft_get_glyph(vis[i], scale, bold, mono);
        if (g->alpha && g->w > 0 && g->h > 0) {
            int gx0 = pen_x + (int)g->left;
            int gy0 = pen_y - (int)g->top;
            for (int yy = 0; yy < (int)g->h; yy++) {
                int py = gy0 + yy;
                const uint8_t *row = g->alpha + (size_t)yy * (size_t)g->w;
                for (int xx = 0; xx < (int)g->w; xx++) {
                    uint32_t a = row[xx];
                    if (a > 0) put_px_blend(gx0 + xx, py, c, a);
                }
            }
        }
        pen_x += (int)g->adv;
    }
}

static int64_t measure_text_mode(QudsString text, int64_t scale, bool mono) {
    if (!g_qui.ft_reg) return 0;
    const char *s = quds_str_data(&text);
    int64_t len = quds_str_len(text);
    if (len <= 0) return 0;

    uint32_t vis[512];
    int n = shape_and_bidi_visual(s, len, vis, 512);
    int64_t w = 0;
    for (int i = 0; i < n; i++) {
        const QuiGlyphSlot *g = ft_get_glyph(vis[i], scale, false, mono);
        w += (int64_t)g->adv;
    }
    return w;
}

static void draw_text_impl(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale, bool bold) {
    draw_text_mode(x, y, text, rgb, scale, bold, false);
}

int64_t qui_text_width(QudsString text, int64_t scale) {
    return measure_text_mode(text, scale, false);
}

void qui_code_text(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale) {
    draw_text_mode(x, y, text, rgb, scale, false, true);
}

void qui_code_text_bold(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale) {
    draw_text_mode(x, y, text, rgb, scale, true, true);
}

int64_t qui_code_text_width(QudsString text, int64_t scale) {
    return measure_text_mode(text, scale, true);
}

static void x11_resize_surface(int nw, int nh) {
    if (nw < 240) nw = 240;
    if (nh < 160) nh = 160;
    if (nw == g_qui.width && nh == g_qui.height) return;
    uint32_t *npix = (uint32_t *)calloc((size_t)nw * (size_t)nh, sizeof(uint32_t));
    if (!npix) return;
    if (g_qui.ximg) {
        g_qui.ximg->data = NULL;
        XDestroyImage(g_qui.ximg);
        g_qui.ximg = NULL;
    }
    free(g_qui.pixels);
    g_qui.pixels = npix;
    g_qui.width = nw;
    g_qui.height = nh;
    g_qui.clip_x0 = 0; g_qui.clip_y0 = 0;
    g_qui.clip_x1 = nw; g_qui.clip_y1 = nh;
    if (g_qui.dpy) {
        int scr = DefaultScreen(g_qui.dpy);
        Visual *vis = DefaultVisual(g_qui.dpy, scr);
        int depth = DefaultDepth(g_qui.dpy, scr);
        g_qui.ximg = XCreateImage(g_qui.dpy, vis, (unsigned int)depth, ZPixmap, 0,
                                  (char *)g_qui.pixels, (unsigned int)nw, (unsigned int)nh, 32, 0);
    }
}

static uint32_t x11_keysym_to_unicode(KeySym ks) {
    if (ks >= 0x0020 && ks <= 0x007E) return (uint32_t)ks;
    if ((ks & 0xFF000000UL) == 0x01000000UL) return (uint32_t)(ks & 0x00FFFFFFUL);
    /* X11 Arabic KeySym block (0x05A0..0x05FF -> Unicode U+0600..U+065F) */
    if (ks >= 0x05A0 && ks <= 0x05FF) return (uint32_t)(ks - 0x05A0 + 0x0600);
    return 0;
}

static bool backend_open(const char *title) {
    g_qui.dpy = XOpenDisplay(NULL);
    if (!g_qui.dpy) return false;

    int scr = DefaultScreen(g_qui.dpy);
    Window root = RootWindow(g_qui.dpy, scr);
    Visual *vis = DefaultVisual(g_qui.dpy, scr);
    int depth = DefaultDepth(g_qui.dpy, scr);

    g_qui.win = XCreateSimpleWindow(
        g_qui.dpy, root, 60, 40,
        (unsigned int)g_qui.width, (unsigned int)g_qui.height,
        1, BlackPixel(g_qui.dpy, scr), BlackPixel(g_qui.dpy, scr)
    );
    XStoreName(g_qui.dpy, g_qui.win, title);

    XSizeHints *hints = XAllocSizeHints();
    if (hints) {
        hints->flags = PMinSize;
        hints->min_width = 480;
        hints->min_height = 320;
        XSetWMNormalHints(g_qui.dpy, g_qui.win, hints);
        XFree(hints);
    }

    g_qui.wm_delete = XInternAtom(g_qui.dpy, "WM_DELETE_WINDOW", False);
    g_qui.atom_clipboard = XInternAtom(g_qui.dpy, "CLIPBOARD", False);
    g_qui.atom_utf8 = XInternAtom(g_qui.dpy, "UTF8_STRING", False);
    g_qui.atom_targets = XInternAtom(g_qui.dpy, "TARGETS", False);
    g_qui.atom_prop = XInternAtom(g_qui.dpy, "QUDS_CLIP_PROP", False);
    XSetWMProtocols(g_qui.dpy, g_qui.win, &g_qui.wm_delete, 1);
    XSelectInput(
        g_qui.dpy, g_qui.win,
        ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask |
        PointerMotionMask | StructureNotifyMask
    );

    g_qui.gc = XCreateGC(g_qui.dpy, g_qui.win, 0, NULL);
    g_qui.ximg = XCreateImage(
        g_qui.dpy, vis, (unsigned int)depth, ZPixmap, 0,
        (char *)g_qui.pixels, (unsigned int)g_qui.width, (unsigned int)g_qui.height,
        32, 0
    );

    XMapWindow(g_qui.dpy, g_qui.win);
    XFlush(g_qui.dpy);
    return true;
}

static void backend_set_title(const char *title) {
    if (!g_qui.dpy || !g_qui.win || !title) return;
    XStoreName(g_qui.dpy, g_qui.win, title);
    XFlush(g_qui.dpy);
}

static void backend_poll(void) {
    if (!g_qui.dpy) return;
    while (XPending(g_qui.dpy) > 0) {
        XEvent ev;
        XNextEvent(g_qui.dpy, &ev);
        switch (ev.type) {
            case ClientMessage:
                if ((Atom)ev.xclient.data.l[0] == g_qui.wm_delete) g_qui.running = false;
                break;
            case DestroyNotify:
                g_qui.running = false;
                break;
            case ConfigureNotify:
                if (ev.xconfigure.width > 0 && ev.xconfigure.height > 0 &&
                    (ev.xconfigure.width != g_qui.width || ev.xconfigure.height != g_qui.height)) {
                    x11_resize_surface(ev.xconfigure.width, ev.xconfigure.height);
                    g_qui.had_input_event = true;
                }
                break;
            case SelectionRequest: {
                XSelectionRequestEvent *req = &ev.xselectionrequest;
                XSelectionEvent sev;
                memset(&sev, 0, sizeof(sev));
                sev.type = SelectionNotify;
                sev.display = req->display;
                sev.requestor = req->requestor;
                sev.selection = req->selection;
                sev.target = req->target;
                sev.time = req->time;
                sev.property = None;
                if (req->target == g_qui.atom_targets) {
                    Atom supported[2] = { g_qui.atom_utf8, XA_STRING };
                    XChangeProperty(req->display, req->requestor, req->property, XA_ATOM, 32,
                                    PropModeReplace, (unsigned char *)supported, 2);
                    sev.property = req->property;
                } else if ((req->target == g_qui.atom_utf8 || req->target == XA_STRING) && g_qui.clip_buf) {
                    XChangeProperty(req->display, req->requestor, req->property, req->target, 8,
                                    PropModeReplace, (unsigned char *)g_qui.clip_buf, (int)g_qui.clip_len);
                    sev.property = req->property;
                }
                XSendEvent(req->display, req->requestor, False, 0, (XEvent *)&sev);
                XFlush(req->display);
                break;
            }
            case MotionNotify:
                g_qui.mouse_x = ev.xmotion.x;
                g_qui.mouse_y = ev.xmotion.y;
                break;
            case ButtonPress:
                g_qui.mouse_x = ev.xbutton.x;
                g_qui.mouse_y = ev.xbutton.y;
                if (ev.xbutton.button == Button1) {
                    int64_t now = qui_now_ms();
                    g_qui.mouse_down = true;
                    if (now - g_qui.last_click_ms <= 420 &&
                        abs(g_qui.mouse_x - g_qui.last_click_x) <= 8 &&
                        abs(g_qui.mouse_y - g_qui.last_click_y) <= 8) {
                        g_qui.mouse_dbl_clicked = true;
                        g_qui.last_click_ms = 0;
                    } else {
                        g_qui.last_click_ms = now;
                        g_qui.last_click_x = g_qui.mouse_x;
                        g_qui.last_click_y = g_qui.mouse_y;
                    }
                    g_qui.had_input_event = true;
                } else if (ev.xbutton.button == Button3) {
                    g_qui.mouse_rdown = true;
                    g_qui.had_input_event = true;
                } else if (ev.xbutton.button == Button4) {
                    g_qui.wheel_delta += 1;
                    g_qui.had_input_event = true;
                } else if (ev.xbutton.button == Button5) {
                    g_qui.wheel_delta -= 1;
                    g_qui.had_input_event = true;
                }
                break;
            case ButtonRelease:
                if (ev.xbutton.button == Button1) g_qui.mouse_down = false;
                else if (ev.xbutton.button == Button3) g_qui.mouse_rdown = false;
                break;
            case KeyPress: {
                char buf[16];
                KeySym ks = NoSymbol;
                int n = XLookupString(&ev.xkey, buf, (int)sizeof(buf) - 1, &ks, NULL);
                if (ks >= 'A' && ks <= 'Z') g_qui.keys_down[(int)(ks - 'A' + 'a')] = true;
                else if (ks >= 'a' && ks <= 'z') g_qui.keys_down[(int)ks] = true;
                else if (ks >= '0' && ks <= '9') g_qui.keys_down[(int)ks] = true;
                else if (ks == XK_space) g_qui.keys_down[32] = true;
                else if (ks == XK_Escape) g_qui.keys_down[27] = true;
                else if (ks == XK_Return || ks == XK_KP_Enter) g_qui.keys_down[13] = true;
                else if (ks == XK_Up) g_qui.keys_down[1001] = true;
                else if (ks == XK_Down) g_qui.keys_down[1002] = true;
                else if (ks == XK_Left) g_qui.keys_down[1005] = true;
                else if (ks == XK_Right) g_qui.keys_down[1006] = true;
                bool ctrl = (ev.xkey.state & ControlMask) != 0;
                bool shift = (ev.xkey.state & ShiftMask) != 0;
                g_qui.mod_ctrl = ctrl;
                g_qui.mod_shift = shift;
                if (ctrl && ((ks >= 'a' && ks <= 'z') || (ks >= 'A' && ks <= 'Z'))) {
                    int64_t ch = (ks >= 'A' && ks <= 'Z') ? (int64_t)(ks - 'A' + 'a') : (int64_t)ks;
                    qui_push_key(2000 + ch);
                    break;
                }
                if (ks == XK_Escape) qui_push_key(27);
                else if (ks == XK_Return || ks == XK_KP_Enter) qui_push_key(13);
                else if (ks == XK_BackSpace) qui_push_key(8);
                else if (ks == XK_Tab) qui_push_key(9);
                else if (ks == XK_Up) qui_push_key(1001);
                else if (ks == XK_Down) qui_push_key(1002);
                else if (ks == XK_Page_Up) qui_push_key(1003);
                else if (ks == XK_Page_Down) qui_push_key(1004);
                else if (ks == XK_Left) qui_push_key(1005);
                else if (ks == XK_Right) qui_push_key(1006);
                else if (ks == XK_Home) qui_push_key(1007);
                else if (ks == XK_End) qui_push_key(1008);
                else if (ks == XK_F2) qui_push_key(1010);
                else if (ks == XK_F5) qui_push_key(1011);
                else if (ks == XK_Delete) qui_push_key(1012);
                else if (!ctrl) {
                    if (n > 0 && (unsigned char)buf[0] >= 32 && (unsigned char)buf[0] <= 126) {
                        qui_push_key((int64_t)(unsigned char)buf[0]);
                        qui_push_utf8_cp((uint32_t)(unsigned char)buf[0]);
                    } else {
                        uint32_t ucp = x11_keysym_to_unicode(ks);
                        if (ucp >= 32) qui_push_utf8_cp(ucp);
                    }
                }
                break;
            }
            case KeyRelease: {
                char buf[16];
                KeySym ks = NoSymbol;
                XLookupString(&ev.xkey, buf, (int)sizeof(buf) - 1, &ks, NULL);
                if (ks >= 'A' && ks <= 'Z') g_qui.keys_down[(int)(ks - 'A' + 'a')] = false;
                else if (ks >= 'a' && ks <= 'z') g_qui.keys_down[(int)ks] = false;
                else if (ks >= '0' && ks <= '9') g_qui.keys_down[(int)ks] = false;
                else if (ks == XK_space) g_qui.keys_down[32] = false;
                else if (ks == XK_Escape) g_qui.keys_down[27] = false;
                else if (ks == XK_Return || ks == XK_KP_Enter) g_qui.keys_down[13] = false;
                else if (ks == XK_Up) g_qui.keys_down[1001] = false;
                else if (ks == XK_Down) g_qui.keys_down[1002] = false;
                else if (ks == XK_Left) g_qui.keys_down[1005] = false;
                else if (ks == XK_Right) g_qui.keys_down[1006] = false;
                break;
            }
            default:
                break;
        }
    }
}

static void backend_present(void) {
    if (!g_qui.dpy || !g_qui.ximg) return;
    XPutImage(g_qui.dpy, g_qui.win, g_qui.gc, g_qui.ximg,
              0, 0, 0, 0, (unsigned int)g_qui.width, (unsigned int)g_qui.height);
    XFlush(g_qui.dpy);
}

static void backend_close(void) {
    if (g_qui.ximg) {
        g_qui.ximg->data = NULL;
        XDestroyImage(g_qui.ximg);
        g_qui.ximg = NULL;
    }
    if (g_qui.dpy) {
        if (g_qui.gc) XFreeGC(g_qui.dpy, g_qui.gc);
        if (g_qui.win) XDestroyWindow(g_qui.dpy, g_qui.win);
        XCloseDisplay(g_qui.dpy);
        g_qui.dpy = NULL;
    }
}

QudsString qui_clipboard_get(void) {
    if (g_qui.clip_buf && g_qui.clip_len > 0) {
        return quds_str_from_utf8(g_qui.clip_buf, (int64_t)g_qui.clip_len);
    }
    return quds_str_lit("", 0);
}

bool qui_clipboard_set(QudsString text) {
    const char *s = quds_str_data(&text);
    int64_t len = quds_str_len(text);
    free(g_qui.clip_buf);
    g_qui.clip_buf = (char *)malloc((size_t)len + 1);
    if (g_qui.clip_buf) {
        if (len > 0) memcpy(g_qui.clip_buf, s, (size_t)len);
        g_qui.clip_buf[len] = '\0';
        g_qui.clip_len = (size_t)len;
    }
    if (g_qui.dpy && g_qui.win && g_qui.atom_clipboard != None) {
        XSetSelectionOwner(g_qui.dpy, g_qui.atom_clipboard, g_qui.win, CurrentTime);
        XFlush(g_qui.dpy);
    }
    return true;
}
#endif

bool qui_init(QudsString title, int64_t width, int64_t height) {
    memset(&g_qui, 0, sizeof(g_qui));
    g_qui.width = (int)(width > 200 ? width : 960);
    g_qui.height = (int)(height > 160 ? height : 640);
    g_qui.clip_x0 = 0; g_qui.clip_y0 = 0;
    g_qui.clip_x1 = g_qui.width; g_qui.clip_y1 = g_qui.height;
    g_qui.headless = env_is_headless();
    g_qui.running = true;

    if (!backend_init_surface()) return false;

    if (!g_qui.headless) {
        const char *t = quds_str_cstr(&title);
        if (!backend_open(t && t[0] ? t : "Quds UI App")) {
            g_qui.headless = true;
        }
    }
    return true;
}

void qui_shutdown(void) {
    if (!g_qui.headless) backend_close();
    backend_free_surface();
    free(g_qui.clip_buf);
    g_qui.clip_buf = NULL;
    g_qui.clip_len = 0;
    g_qui.running = false;
}

void qui_set_title(QudsString title) {
    if (!g_qui.headless) backend_set_title(quds_str_cstr(&title));
}

QudsString qui_platform_name(void) {
#if defined(_WIN32)
    return qui_make_str("Windows (Win32 GDI)");
#elif defined(__APPLE__)
    return qui_make_str("macOS");
#else
    return qui_make_str("Linux (X11 + FreeType)");
#endif
}

QudsString qui_font_name(void) {
    return qui_make_str(g_qui.font_name);
}

QudsString qui_mono_font_name(void) {
    return qui_make_str(g_qui.mono_font_name);
}

QudsString qui_poll_text(void) {
    if (g_qui.text_head == g_qui.text_tail) return quds_str_lit("", 0);
    const char *s = g_qui.text_q[g_qui.text_head];
    g_qui.text_head = (g_qui.text_head + 1) % QUI_TEXT_Q_SIZE;
    return quds_str_from_utf8(s, (int64_t)strlen(s));
}

bool qui_key_ctrl(void)  { return g_qui.mod_ctrl; }
bool qui_key_shift(void) { return g_qui.mod_shift; }

bool qui_is_running(void) { return g_qui.running; }

void qui_poll_events(void) {
    g_qui.wheel_delta = 0;
    g_qui.had_input_event = false;
    g_qui.mouse_dbl_clicked = false;
    if (!g_qui.headless) backend_poll();
    g_qui.mouse_clicked = (g_qui.mouse_down && !g_qui.prev_mouse_down);
    g_qui.prev_mouse_down = g_qui.mouse_down;
    g_qui.mouse_rclicked = (g_qui.mouse_rdown && !g_qui.prev_mouse_rdown);
    g_qui.prev_mouse_rdown = g_qui.mouse_rdown;
}

void qui_present(void) {
    if (!g_qui.headless) backend_present();
}

void qui_sleep_ms(int64_t ms) {
    if (ms <= 0) return;
#if defined(_WIN32)
    Sleep((DWORD)ms);
#else
    struct timespec ts;
    ts.tv_sec = (time_t)(ms / 1000);
    ts.tv_nsec = (long)((ms % 1000) * 1000000L);
    nanosleep(&ts, NULL);
#endif
}
bool qui_save_bmp(QudsString path) {
    if (!g_qui.pixels) return false;
#if defined(_WIN32)
    GdiFlush();
#endif
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return false;
    FILE *fp = fopen(p, "wb");
    if (!fp) return false;

    uint32_t w = (uint32_t)g_qui.width;
    uint32_t h = (uint32_t)g_qui.height;
    uint32_t row_bytes = w * 3;
    uint32_t pad = (4 - (row_bytes & 3)) & 3;
    uint32_t img_size = (row_bytes + pad) * h;
    uint32_t file_size = 54 + img_size;

    uint8_t hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_size & 0xFF);
    hdr[3] = (uint8_t)((file_size >> 8) & 0xFF);
    hdr[4] = (uint8_t)((file_size >> 16) & 0xFF);
    hdr[5] = (uint8_t)((file_size >> 24) & 0xFF);
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = (uint8_t)(w & 0xFF);
    hdr[19] = (uint8_t)((w >> 8) & 0xFF);
    hdr[20] = (uint8_t)((w >> 16) & 0xFF);
    hdr[21] = (uint8_t)((w >> 24) & 0xFF);
    hdr[22] = (uint8_t)(h & 0xFF);
    hdr[23] = (uint8_t)((h >> 8) & 0xFF);
    hdr[24] = (uint8_t)((h >> 16) & 0xFF);
    hdr[25] = (uint8_t)((h >> 24) & 0xFF);
    hdr[26] = 1;
    hdr[28] = 24;
    hdr[34] = (uint8_t)(img_size & 0xFF);
    hdr[35] = (uint8_t)((img_size >> 8) & 0xFF);
    hdr[36] = (uint8_t)((img_size >> 16) & 0xFF);
    hdr[37] = (uint8_t)((img_size >> 24) & 0xFF);
    fwrite(hdr, 1, sizeof(hdr), fp);

    uint8_t *row = (uint8_t *)malloc(row_bytes + pad);
    if (!row) { fclose(fp); return false; }
    for (int y = g_qui.height - 1; y >= 0; y--) {
        const uint32_t *src = &g_qui.pixels[(size_t)y * (size_t)g_qui.width];
        for (int x = 0; x < g_qui.width; x++) {
            uint32_t px = src[x];
            row[x * 3 + 0] = (uint8_t)(px & 0xFF);
            row[x * 3 + 1] = (uint8_t)((px >> 8) & 0xFF);
            row[x * 3 + 2] = (uint8_t)((px >> 16) & 0xFF);
        }
        for (uint32_t k = 0; k < pad; k++) row[row_bytes + k] = 0;
        fwrite(row, 1, row_bytes + pad, fp);
    }
    free(row);
    fclose(fp);
    return true;
}

int64_t qui_width(void)               { return (int64_t)g_qui.width; }
int64_t qui_height(void)              { return (int64_t)g_qui.height; }
int64_t qui_mouse_x(void)             { return (int64_t)g_qui.mouse_x; }
int64_t qui_mouse_y(void)             { return (int64_t)g_qui.mouse_y; }
bool    qui_mouse_down(void)          { return g_qui.mouse_down; }
bool    qui_mouse_clicked(void)       { return g_qui.mouse_clicked; }
bool    qui_mouse_double_clicked(void){ return g_qui.mouse_dbl_clicked; }
bool    qui_mouse_right_clicked(void) { return g_qui.mouse_rclicked; }
int64_t qui_wheel_delta(void)         { return (int64_t)g_qui.wheel_delta; }
bool    qui_has_input_event(void)     { return g_qui.had_input_event; }

int64_t qui_poll_key(void) {
    if (g_qui.key_head == g_qui.key_tail) return 0;
    int64_t k = g_qui.key_q[g_qui.key_head];
    g_qui.key_head = (g_qui.key_head + 1) % QUI_KEY_Q_SIZE;
    return k;
}

/* =========================================================================
 * 2D Drawing Primitives
 * ========================================================================= */
static inline uint32_t blend_px(uint32_t dst, uint32_t src, uint32_t a) {
    uint32_t ia = 255U - a;
    uint32_t r = (((src >> 16) & 0xFFU) * a + ((dst >> 16) & 0xFFU) * ia) / 255U;
    uint32_t g = (((src >>  8) & 0xFFU) * a + ((dst >>  8) & 0xFFU) * ia) / 255U;
    uint32_t b = (( src        & 0xFFU) * a + ( dst        & 0xFFU) * ia) / 255U;
    return (r << 16) | (g << 8) | b;
}

static inline void put_px_clip(int x, int y, uint32_t c) {
    if (x < g_qui.clip_x0 || x >= g_qui.clip_x1 || y < g_qui.clip_y0 || y >= g_qui.clip_y1) return;
    g_qui.pixels[(size_t)y * (size_t)g_qui.width + (size_t)x] = c;
}

static inline void put_px_blend(int x, int y, uint32_t c, uint32_t a) {
    if (x < g_qui.clip_x0 || x >= g_qui.clip_x1 || y < g_qui.clip_y0 || y >= g_qui.clip_y1) return;
    uint32_t *p = &g_qui.pixels[(size_t)y * (size_t)g_qui.width + (size_t)x];
    *p = (a >= 255U) ? c : blend_px(*p, c, a);
}

void qui_clip_set(int64_t x, int64_t y, int64_t w, int64_t h) {
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_qui.width) x1 = g_qui.width;
    if (y1 > g_qui.height) y1 = g_qui.height;
    g_qui.clip_x0 = x0; g_qui.clip_y0 = y0;
    g_qui.clip_x1 = x1; g_qui.clip_y1 = y1;
}

void qui_clip_reset(void) {
    g_qui.clip_x0 = 0; g_qui.clip_y0 = 0;
    g_qui.clip_x1 = g_qui.width; g_qui.clip_y1 = g_qui.height;
}

void qui_clear(int64_t rgb) {
    if (!g_qui.pixels) return;
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    size_t n = (size_t)g_qui.width * (size_t)g_qui.height;
    for (size_t i = 0; i < n; i++) g_qui.pixels[i] = c;
}

void qui_px(int64_t x, int64_t y, int64_t rgb) {
    if (!g_qui.pixels) return;
    put_px_clip((int)x, (int)y, (uint32_t)(rgb & 0x00FFFFFF));
}

void qui_rect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb) {
    if (!g_qui.pixels || w <= 0 || h <= 0) return;
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < g_qui.clip_x0) x0 = g_qui.clip_x0;
    if (y0 < g_qui.clip_y0) y0 = g_qui.clip_y0;
    if (x1 > g_qui.clip_x1) x1 = g_qui.clip_x1;
    if (y1 > g_qui.clip_y1) y1 = g_qui.clip_y1;
    if (x0 >= x1 || y0 >= y1) return;
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = &g_qui.pixels[(size_t)yy * (size_t)g_qui.width];
        for (int xx = x0; xx < x1; xx++) row[xx] = c;
    }
}

void qui_rect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb, int64_t alpha) {
    if (!g_qui.pixels || w <= 0 || h <= 0 || alpha <= 0) return;
    if (alpha >= 255) { qui_rect(x, y, w, h, rgb); return; }
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < g_qui.clip_x0) x0 = g_qui.clip_x0;
    if (y0 < g_qui.clip_y0) y0 = g_qui.clip_y0;
    if (x1 > g_qui.clip_x1) x1 = g_qui.clip_x1;
    if (y1 > g_qui.clip_y1) y1 = g_qui.clip_y1;
    if (x0 >= x1 || y0 >= y1) return;
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    uint32_t a = (uint32_t)alpha;
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = &g_qui.pixels[(size_t)yy * (size_t)g_qui.width];
        for (int xx = x0; xx < x1; xx++) row[xx] = blend_px(row[xx], c, a);
    }
}

void qui_rect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb) {
    qui_rect(x, y, w, 1, rgb);
    qui_rect(x, y + h - 1, w, 1, rgb);
    qui_rect(x, y, 1, h, rgb);
    qui_rect(x + w - 1, y, 1, h, rgb);
}

static int isqrt_i32(int v) {
    if (v <= 0) return 0;
    int r = 0, bit = 1 << 14;
    while (bit > v) bit >>= 2;
    while (bit != 0) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}

static void rrect_internal(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, uint32_t c, uint32_t a) {
    if (!g_qui.pixels || w <= 0 || h <= 0 || a == 0) return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r == 0) {
        if (a >= 255) qui_rect(x, y, w, h, (int64_t)c);
        else qui_rect_a(x, y, w, h, (int64_t)c, (int64_t)a);
        return;
    }
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h), rad = (int)r;
    for (int yy = y0; yy < y1; yy++) {
        if (yy < g_qui.clip_y0 || yy >= g_qui.clip_y1) continue;
        int inset = 0, dy = 0;
        if (yy < y0 + rad) dy = (y0 + rad) - yy;
        else if (yy >= y1 - rad) dy = yy - (y1 - rad - 1);
        if (dy > 0) {
            int dx2 = rad * rad - dy * dy;
            int dx = dx2 > 0 ? isqrt_i32(dx2) : 0;
            inset = rad - dx;
        }
        int sx = x0 + inset, ex = x1 - inset;
        if (sx < g_qui.clip_x0) sx = g_qui.clip_x0;
        if (ex > g_qui.clip_x1) ex = g_qui.clip_x1;
        uint32_t *row = &g_qui.pixels[(size_t)yy * (size_t)g_qui.width];
        if (a >= 255) {
            for (int xx = sx; xx < ex; xx++) row[xx] = c;
        } else {
            for (int xx = sx; xx < ex; xx++) row[xx] = blend_px(row[xx], c, a);
        }
    }
}

void qui_rrect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb) {
    rrect_internal(x, y, w, h, r, (uint32_t)(rgb & 0x00FFFFFF), 255);
}

void qui_rrect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb, int64_t alpha) {
    if (alpha <= 0) return;
    if (alpha > 255) alpha = 255;
    rrect_internal(x, y, w, h, r, (uint32_t)(rgb & 0x00FFFFFF), (uint32_t)alpha);
}

void qui_rrect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb) {
    if (!g_qui.pixels || w <= 1 || h <= 1) return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h), rad = (int)r;
    qui_rect(x0 + rad, y0, w - 2 * rad, 1, rgb);
    qui_rect(x0 + rad, y1 - 1, w - 2 * rad, 1, rgb);
    qui_rect(x0, y0 + rad, 1, h - 2 * rad, rgb);
    qui_rect(x1 - 1, y0 + rad, 1, h - 2 * rad, rgb);
    for (int dy = 1; dy <= rad; dy++) {
        int dx = isqrt_i32(rad * rad - dy * dy);
        put_px_clip(x0 + rad - dx, y0 + rad - dy, c);
        put_px_clip(x1 - 1 - rad + dx, y0 + rad - dy, c);
        put_px_clip(x0 + rad - dx, y1 - 1 - rad + dy, c);
        put_px_clip(x1 - 1 - rad + dx, y1 - 1 - rad + dy, c);
    }
}

void qui_line(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t rgb, int64_t thickness) {
    if (!g_qui.pixels) return;
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    int ix0 = (int)x0, iy0 = (int)y0, ix1 = (int)x1, iy1 = (int)y1;
    int dx = abs(ix1 - ix0), sx = ix0 < ix1 ? 1 : -1;
    int dy = -abs(iy1 - iy0), sy = iy0 < iy1 ? 1 : -1;
    int err = dx + dy;
    int t = thickness < 1 ? 1 : (int)thickness;
    for (;;) {
        if (t == 1) {
            put_px_clip(ix0, iy0, c);
        } else {
            for (int oy = 0; oy < t; oy++)
                for (int ox = 0; ox < t; ox++)
                    put_px_clip(ix0 + ox, iy0 + oy, c);
        }
        if (ix0 == ix1 && iy0 == iy1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; ix0 += sx; }
        if (e2 <= dx) { err += dx; iy0 += sy; }
    }
}

void qui_circle_a(int64_t cx, int64_t cy, int64_t r, int64_t rgb, int64_t alpha) {
    if (!g_qui.pixels || r <= 0 || alpha <= 0) return;
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    uint32_t a = (uint32_t)(alpha > 255 ? 255 : alpha);
    int ir = (int)r, icx = (int)cx, icy = (int)cy;
    for (int dy = -ir; dy <= ir; dy++) {
        for (int dx = -ir; dx <= ir; dx++) {
            if (dx * dx + dy * dy <= ir * ir) put_px_blend(icx + dx, icy + dy, c, a);
        }
    }
}

void qui_text(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale) {
    draw_text_impl(x, y, text, rgb, scale, false);
}

void qui_text_bold(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale) {
    draw_text_impl(x, y, text, rgb, scale, true);
}

uint32_t *qui_framebuffer(void) {
    return g_qui.pixels;
}

bool qui_key_down(int64_t code) {
    if (code < 0 || code >= 1024) return false;
    return g_qui.keys_down[(int)code];
}

int64_t qui_time_us(void) {
#if defined(_WIN32)
    static LARGE_INTEGER freq = {0};
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (int64_t)((now.QuadPart * 1000000LL) / (freq.QuadPart ? freq.QuadPart : 1));
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000LL + (int64_t)(ts.tv_nsec / 1000L);
#endif
}


