#if !defined(_WIN32)
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#endif

#include "fe_platform.h"
#include "fe_font.h"

#include <ctype.h>
#include <errno.h>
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
#include <shellapi.h>
#else
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <dirent.h>
#include <fcntl.h>
#include <pwd.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#define FE_MAX_ENTRIES 4096
#define FE_MAX_DRIVES  32
#define FE_MAX_QA      12
#define FE_KEY_Q_SIZE  64
#define FE_PATH_MAX    512

typedef struct FeEntry {
    char    name[256];
    char    path[FE_PATH_MAX];
    char    ext[32];
    bool    is_dir;
    bool    is_hidden;
    int64_t size;
    int64_t mtime_sec;
    char    mtime_str[32];
    char    perms_str[16];
} FeEntry;

typedef struct FeDrive {
    char    name[96];
    char    path[FE_PATH_MAX];
    char    fs[32];
    int64_t total_mb;
    int64_t free_mb;
    int64_t kind; /* 0=Fixed, 1=Removable, 2=Network */
} FeDrive;

typedef struct FeQA {
    char    name[64];
    char    path[FE_PATH_MAX];
    int64_t kind; /* 0=Home, 1=Desktop, 2=Documents, 3=Downloads, 4=Pictures, 5=Projects */
} FeQA;

typedef struct FeState {
    int width;
    int height;
    uint32_t *pixels;
    bool running;
    bool headless;

    int clip_x0, clip_y0, clip_x1, clip_y1;

    /* Input */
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

    int64_t key_q[FE_KEY_Q_SIZE];
    int     key_head;
    int     key_tail;

    /* Self telemetry */
    int64_t  start_ms;
    int64_t  first_frame_ms;
    bool     first_frame_marked;
    int64_t  self_pid;
    int64_t  self_rss_kb;
    int64_t  self_hwm_kb;
    int64_t  self_cpu_tenths;
    uint64_t prev_self_ticks;
    int64_t  prev_self_ms;
    int64_t  cpu_cores;

    /* Filesystem snapshots */
    FeEntry *entries;
    int64_t  entry_count;
    int64_t  entry_cap;

    FeDrive drives[FE_MAX_DRIVES];
    int64_t drive_count;

    FeQA    qa[FE_MAX_QA];
    int64_t qa_count;

    char home_dir[FE_PATH_MAX];
    char default_dir[FE_PATH_MAX];

#if defined(_WIN32)
    HWND       hwnd;
    HDC        hdc;
    BITMAPINFO bmi;
#else
    Display *dpy;
    Window   win;
    GC       gc;
    XImage  *ximg;
    Atom     wm_delete;
#endif
} FeState;

static FeState g_fe;

/* =========================================================================
 * Helpers
 * ========================================================================= */
static QudsString fe_make_str(const char *s) {
    if (!s) s = "";
    return quds_str_from_utf8(s, (int64_t)strlen(s));
}

static int64_t fe_now_ms(void) {
    return quds_time_monotonic_ms();
}

static bool env_is_headless(void) {
    const char *v = getenv("QUDS_GUI_HEADLESS");
    if (v && (strcmp(v, "1") == 0 || strcmp(v, "true") == 0)) return true;
    return false;
}

static void fe_push_key(int64_t k) {
    if (k <= 0) return;
    int next = (g_fe.key_tail + 1) % FE_KEY_Q_SIZE;
    if (next != g_fe.key_head) {
        g_fe.key_q[g_fe.key_tail] = k;
        g_fe.key_tail = next;
    }
    g_fe.had_input_event = true;
}

static void extract_ext_lower(const char *name, bool is_dir, char *out, size_t out_sz) {
    out[0] = '\0';
    if (is_dir || !name) return;
    const char *dot = strrchr(name, '.');
    if (!dot || dot == name || dot[1] == '\0') return;
    size_t i = 0;
    for (const char *p = dot + 1; *p && i + 1 < out_sz; p++, i++) {
        out[i] = (char)tolower((unsigned char)*p);
    }
    out[i] = '\0';
}

static void format_time_str(time_t t, char *out, size_t out_sz) {
    struct tm tmv;
#if defined(_WIN32)
    struct tm *pt = localtime(&t);
    if (pt) tmv = *pt;
    else memset(&tmv, 0, sizeof(tmv));
#else
    if (!localtime_r(&t, &tmv)) memset(&tmv, 0, sizeof(tmv));
#endif
    snprintf(out, out_sz, "%04d-%02d-%02d %02d:%02d",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min);
}

static bool cstr_is_dir(const char *p) {
    if (!p || !p[0]) return false;
#if defined(_WIN32)
    DWORD attr = GetFileAttributesA(p);
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) != 0);
#else
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static void add_qa_if_dir(const char *name, const char *path, int64_t kind) {
    if (g_fe.qa_count >= FE_MAX_QA || !path || !path[0]) return;
    /* Deduplicate by path */
    for (int64_t i = 0; i < g_fe.qa_count; i++) {
        if (strcmp(g_fe.qa[i].path, path) == 0) return;
    }
    if (!cstr_is_dir(path)) return;
    FeQA *q = &g_fe.qa[g_fe.qa_count++];
    snprintf(q->name, sizeof(q->name), "%s", name);
    snprintf(q->path, sizeof(q->path), "%s", path);
    q->kind = kind;
}

static FeEntry *fe_alloc_entry(void) {
    if (g_fe.entry_count >= FE_MAX_ENTRIES) return NULL;
    if (g_fe.entry_count >= g_fe.entry_cap) {
        int64_t new_cap = g_fe.entry_cap > 0 ? g_fe.entry_cap * 2 : 128;
        if (new_cap > FE_MAX_ENTRIES) new_cap = FE_MAX_ENTRIES;
        FeEntry *nb = (FeEntry *)realloc(g_fe.entries, (size_t)new_cap * sizeof(FeEntry));
        if (!nb) return NULL;
        g_fe.entries = nb;
        g_fe.entry_cap = new_cap;
    }
    FeEntry *e = &g_fe.entries[g_fe.entry_count++];
    memset(e, 0, sizeof(*e));
    return e;
}

/* =========================================================================
 * Windows Backend (Win32 API + GDI + K32GetProcessMemoryInfo)
 * ========================================================================= */
#if defined(_WIN32)

typedef struct FeProcessMemoryCounters {
    DWORD  cb;
    DWORD  PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
} FeProcessMemoryCounters;

typedef BOOL (WINAPI *FnGetProcessMemoryInfo)(HANDLE, FeProcessMemoryCounters *, DWORD);
static FnGetProcessMemoryInfo g_fn_get_pmi = NULL;

static void win_init_dyn(void) {
    if (g_fn_get_pmi) return;
    HMODULE k32 = GetModuleHandleA("kernel32.dll");
    if (k32) {
        g_fn_get_pmi = (FnGetProcessMemoryInfo)(void *)GetProcAddress(k32, "K32GetProcessMemoryInfo");
    }
    if (!g_fn_get_pmi) {
        HMODULE psapi = LoadLibraryA("psapi.dll");
        if (psapi) {
            g_fn_get_pmi = (FnGetProcessMemoryInfo)(void *)GetProcAddress(psapi, "GetProcessMemoryInfo");
        }
    }
}

static uint64_t ft_to_u64(FILETIME ft) {
    return ((uint64_t)ft.dwHighDateTime << 32) | (uint64_t)ft.dwLowDateTime;
}

static int64_t filetime_to_unix(FILETIME ft) {
    uint64_t v = ft_to_u64(ft);
    const uint64_t EPOCH_DIFF = 116444736000000000ULL;
    if (v < EPOCH_DIFF) return 0;
    return (int64_t)((v - EPOCH_DIFF) / 10000000ULL);
}

static LRESULT CALLBACK fe_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            g_fe.running = false;
            PostQuitMessage(0);
            return 0;
        case WM_MOUSEMOVE:
            g_fe.mouse_x = GET_X_LPARAM(lp);
            g_fe.mouse_y = GET_Y_LPARAM(lp);
            return 0;
        case WM_LBUTTONDOWN: {
            int x = GET_X_LPARAM(lp);
            int y = GET_Y_LPARAM(lp);
            int64_t now = fe_now_ms();
            g_fe.mouse_x = x;
            g_fe.mouse_y = y;
            g_fe.mouse_down = true;
            if (now - g_fe.last_click_ms <= 420 &&
                abs(x - g_fe.last_click_x) <= 8 &&
                abs(y - g_fe.last_click_y) <= 8) {
                g_fe.mouse_dbl_clicked = true;
                g_fe.last_click_ms = 0;
            } else {
                g_fe.last_click_ms = now;
                g_fe.last_click_x = x;
                g_fe.last_click_y = y;
            }
            g_fe.had_input_event = true;
            return 0;
        }
        case WM_LBUTTONDBLCLK:
            g_fe.mouse_x = GET_X_LPARAM(lp);
            g_fe.mouse_y = GET_Y_LPARAM(lp);
            g_fe.mouse_dbl_clicked = true;
            g_fe.had_input_event = true;
            return 0;
        case WM_LBUTTONUP:
            g_fe.mouse_down = false;
            return 0;
        case WM_RBUTTONDOWN:
            g_fe.mouse_x = GET_X_LPARAM(lp);
            g_fe.mouse_y = GET_Y_LPARAM(lp);
            g_fe.mouse_rdown = true;
            g_fe.had_input_event = true;
            return 0;
        case WM_RBUTTONUP:
            g_fe.mouse_rdown = false;
            return 0;
        case WM_MOUSEWHEEL:
            g_fe.wheel_delta += (GET_WHEEL_DELTA_WPARAM(wp) > 0) ? 1 : -1;
            g_fe.had_input_event = true;
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) fe_push_key(27);
            else if (wp == VK_RETURN) fe_push_key(13);
            else if (wp == VK_BACK) fe_push_key(8);
            else if (wp == VK_UP) fe_push_key(1001);
            else if (wp == VK_DOWN) fe_push_key(1002);
            else if (wp == VK_PRIOR) fe_push_key(1003);
            else if (wp == VK_NEXT) fe_push_key(1004);
            else if (wp == VK_LEFT) fe_push_key(1005);
            else if (wp == VK_RIGHT) fe_push_key(1006);
            else if (wp == VK_F2) fe_push_key(1010);
            else if (wp == VK_F5) fe_push_key(1011);
            else if (wp == VK_DELETE) fe_push_key(1012);
            return 0;
        case WM_CHAR:
            if (wp >= 32 && wp <= 126) fe_push_key((int64_t)wp);
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

static bool backend_open(const char *title) {
    HINSTANCE hinst = GetModuleHandleA(NULL);
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = fe_wndproc;
    wc.hInstance = hinst;
    wc.lpszClassName = "QudsFileExplorerWin32";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassA(&wc);

    RECT rc = {0, 0, g_fe.width, g_fe.height};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rc, style, FALSE);

    g_fe.hwnd = CreateWindowA(
        "QudsFileExplorerWin32", title, style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, hinst, NULL
    );
    if (!g_fe.hwnd) return false;

    g_fe.hdc = GetDC(g_fe.hwnd);
    memset(&g_fe.bmi, 0, sizeof(g_fe.bmi));
    g_fe.bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    g_fe.bmi.bmiHeader.biWidth = g_fe.width;
    g_fe.bmi.bmiHeader.biHeight = -g_fe.height;
    g_fe.bmi.bmiHeader.biPlanes = 1;
    g_fe.bmi.bmiHeader.biBitCount = 32;
    g_fe.bmi.bmiHeader.biCompression = BI_RGB;

    ShowWindow(g_fe.hwnd, SW_SHOW);
    UpdateWindow(g_fe.hwnd);
    return true;
}

static void backend_poll(void) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            g_fe.running = false;
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

static void backend_present(void) {
    if (!g_fe.hdc || !g_fe.pixels) return;
    StretchDIBits(
        g_fe.hdc,
        0, 0, g_fe.width, g_fe.height,
        0, 0, g_fe.width, g_fe.height,
        g_fe.pixels, &g_fe.bmi, DIB_RGB_COLORS, SRCCOPY
    );
}

static void backend_close(void) {
    if (g_fe.hwnd && g_fe.hdc) ReleaseDC(g_fe.hwnd, g_fe.hdc);
    if (g_fe.hwnd) DestroyWindow(g_fe.hwnd);
    g_fe.hwnd = NULL;
    g_fe.hdc = NULL;
}

static void os_init_dirs(void) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    g_fe.cpu_cores = si.dwNumberOfProcessors > 0 ? (int64_t)si.dwNumberOfProcessors : 1;
    g_fe.self_pid = (int64_t)GetCurrentProcessId();
    win_init_dyn();

    const char *up = getenv("USERPROFILE");
    if (up && up[0]) snprintf(g_fe.home_dir, sizeof(g_fe.home_dir), "%s", up);
    else snprintf(g_fe.home_dir, sizeof(g_fe.home_dir), "C:\\");

    char cwd[FE_PATH_MAX];
    if (GetCurrentDirectoryA((DWORD)sizeof(cwd), cwd) > 0) {
        snprintf(g_fe.default_dir, sizeof(g_fe.default_dir), "%s", cwd);
    } else {
        snprintf(g_fe.default_dir, sizeof(g_fe.default_dir), "%s", g_fe.home_dir);
    }
}

void fe_refresh_quick_access(void) {
    g_fe.qa_count = 0;
    add_qa_if_dir("Home", g_fe.home_dir, 0);

    char buf[FE_PATH_MAX];
    snprintf(buf, sizeof(buf), "%s\\Desktop", g_fe.home_dir);
    add_qa_if_dir("Desktop", buf, 1);
    snprintf(buf, sizeof(buf), "%s\\Documents", g_fe.home_dir);
    add_qa_if_dir("Documents", buf, 2);
    snprintf(buf, sizeof(buf), "%s\\Downloads", g_fe.home_dir);
    add_qa_if_dir("Downloads", buf, 3);
    snprintf(buf, sizeof(buf), "%s\\Pictures", g_fe.home_dir);
    add_qa_if_dir("Pictures", buf, 4);

    /* Useful workspace pins when present */
    add_qa_if_dir("Quds Compiler", "Z:\\home\\antigravity\\MohammedAsaadAsaad\\quds", 5);
    add_qa_if_dir("Quds Examples", "Z:\\home\\antigravity\\MohammedAsaadAsaad\\quds_native_examples", 5);
    add_qa_if_dir("Windows C:", "C:\\", 5);
}

void fe_refresh_drives(void) {
    g_fe.drive_count = 0;
    DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26 && g_fe.drive_count < FE_MAX_DRIVES; i++) {
        if (!(mask & (1U << i))) continue;
        char root[8];
        snprintf(root, sizeof(root), "%c:\\", 'A' + i);
        UINT dt = GetDriveTypeA(root);
        if (dt == DRIVE_UNKNOWN || dt == DRIVE_NO_ROOT_DIR) continue;

        FeDrive *d = &g_fe.drives[g_fe.drive_count++];
        memset(d, 0, sizeof(*d));
        snprintf(d->path, sizeof(d->path), "%s", root);

        char vol[64] = {0};
        char fs[32] = {0};
        GetVolumeInformationA(root, vol, sizeof(vol), NULL, NULL, NULL, fs, sizeof(fs));
        if (vol[0]) {
            snprintf(d->name, sizeof(d->name), "%s (%c:)", vol, 'A' + i);
        } else if (dt == DRIVE_REMOTE) {
            snprintf(d->name, sizeof(d->name), "Network Drive (%c:)", 'A' + i);
        } else if (dt == DRIVE_REMOVABLE) {
            snprintf(d->name, sizeof(d->name), "Removable Disk (%c:)", 'A' + i);
        } else {
            snprintf(d->name, sizeof(d->name), "Local Disk (%c:)", 'A' + i);
        }
        snprintf(d->fs, sizeof(d->fs), "%s", fs[0] ? fs : "NTFS");

        ULARGE_INTEGER avail, total, freeb;
        if (GetDiskFreeSpaceExA(root, &avail, &total, &freeb)) {
            d->total_mb = (int64_t)(total.QuadPart / (1024ULL * 1024ULL));
            d->free_mb  = (int64_t)(avail.QuadPart / (1024ULL * 1024ULL));
        }
        d->kind = (dt == DRIVE_REMOVABLE) ? 1 : ((dt == DRIVE_REMOTE) ? 2 : 0);
    }
}

bool fe_list_dir(QudsString path, bool show_hidden) {
    const char *dir = quds_str_cstr(&path);
    if (!dir || !dir[0]) return false;

    char clean[FE_PATH_MAX];
    snprintf(clean, sizeof(clean), "%s", dir);
    size_t len = strlen(clean);
    while (len > 3 && (clean[len - 1] == '\\' || clean[len - 1] == '/')) {
        clean[--len] = '\0';
    }

    char pattern[FE_PATH_MAX + 8];
    if (len > 0 && (clean[len - 1] == '\\' || clean[len - 1] == '/')) {
        snprintf(pattern, sizeof(pattern), "%s*", clean);
    } else {
        snprintf(pattern, sizeof(pattern), "%s\\*", clean);
    }

    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        g_fe.entry_count = 0;
        return false;
    }

    g_fe.entry_count = 0;
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
        bool is_hidden = (fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0 || fd.cFileName[0] == '.';
        if (!show_hidden && is_hidden) continue;
        FeEntry *e = fe_alloc_entry();
        if (!e) break;
        snprintf(e->name, sizeof(e->name), "%s", fd.cFileName);
        if (len > 0 && (clean[len - 1] == '\\' || clean[len - 1] == '/')) {
            snprintf(e->path, sizeof(e->path), "%s%s", clean, fd.cFileName);
        } else {
            snprintf(e->path, sizeof(e->path), "%s\\%s", clean, fd.cFileName);
        }
        e->is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        e->is_hidden = is_hidden;
        extract_ext_lower(e->name, e->is_dir, e->ext, sizeof(e->ext));
        e->size = e->is_dir ? 0 : (((int64_t)fd.nFileSizeHigh << 32) | (int64_t)fd.nFileSizeLow);
        e->mtime_sec = filetime_to_unix(fd.ftLastWriteTime);
        format_time_str((time_t)e->mtime_sec, e->mtime_str, sizeof(e->mtime_str));

        snprintf(e->perms_str, sizeof(e->perms_str), "%c%c%c%c",
                 e->is_dir ? 'D' : '-',
                 (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) ? 'R' : 'W',
                 (fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) ? 'H' : '-',
                 (fd.dwFileAttributes & FILE_ATTRIBUTE_ARCHIVE) ? 'A' : '-');
    } while (FindNextFileA(h, &fd));

    FindClose(h);
    return true;
}

bool fe_path_exists(QudsString path) {
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return false;
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}

bool fe_path_is_dir(QudsString path) {
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return false;
    DWORD attr = GetFileAttributesA(p);
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

bool fe_mkdir(QudsString path) {
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return false;
    return CreateDirectoryA(p, NULL) ? true : false;
}

bool fe_rename_item(QudsString old_path, QudsString new_path) {
    const char *op = quds_str_cstr(&old_path);
    const char *np = quds_str_cstr(&new_path);
    if (!op || !np || !op[0] || !np[0]) return false;
    return MoveFileExA(op, np, MOVEFILE_COPY_ALLOWED) ? true : false;
}

static bool win_delete_recursive(const char *path) {
    DWORD attr = GetFileAttributesA(path);
    if (attr == INVALID_FILE_ATTRIBUTES) return false;
    if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        return DeleteFileA(path) ? true : false;
    }
    /* Refuse drive roots like C:\ */
    if (strlen(path) <= 3) return false;
    char pattern[FE_PATH_MAX + 8];
    snprintf(pattern, sizeof(pattern), "%s\\*", path);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
            char child[FE_PATH_MAX];
            snprintf(child, sizeof(child), "%s\\%s", path, fd.cFileName);
            win_delete_recursive(child);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    return RemoveDirectoryA(path) ? true : false;
}

bool fe_delete_item(QudsString path) {
    const char *p = quds_str_cstr(&path);
    if (!p || strlen(p) <= 3) return false;
    return win_delete_recursive(p);
}

static bool win_copy_recursive(const char *src, const char *dst) {
    DWORD attr = GetFileAttributesA(src);
    if (attr == INVALID_FILE_ATTRIBUTES) return false;
    if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        return CopyFileA(src, dst, FALSE) ? true : false;
    }
    CreateDirectoryA(dst, NULL);
    char pattern[FE_PATH_MAX + 8];
    snprintf(pattern, sizeof(pattern), "%s\\*", src);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return true;
    bool ok = true;
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
        char csrc[FE_PATH_MAX], cdst[FE_PATH_MAX];
        snprintf(csrc, sizeof(csrc), "%s\\%s", src, fd.cFileName);
        snprintf(cdst, sizeof(cdst), "%s\\%s", dst, fd.cFileName);
        if (!win_copy_recursive(csrc, cdst)) ok = false;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return ok;
}

bool fe_copy_item(QudsString src_path, QudsString dst_path) {
    const char *s = quds_str_cstr(&src_path);
    const char *d = quds_str_cstr(&dst_path);
    if (!s || !d || !s[0] || !d[0] || strcmp(s, d) == 0) return false;
    return win_copy_recursive(s, d);
}

bool fe_move_item(QudsString src_path, QudsString dst_path) {
    if (fe_rename_item(src_path, dst_path)) return true;
    if (fe_copy_item(src_path, dst_path)) {
        return fe_delete_item(src_path);
    }
    return false;
}

bool fe_open_item(QudsString path) {
    if (g_fe.headless) return false;
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return false;
    HINSTANCE res = ShellExecuteA(NULL, "open", p, NULL, NULL, SW_SHOWNORMAL);
    return ((intptr_t)res) > 32;
}

void fe_refresh_self_metrics(void) {
    win_init_dyn();
    HANDLE self = GetCurrentProcess();
    if (g_fn_get_pmi) {
        FeProcessMemoryCounters pmc;
        memset(&pmc, 0, sizeof(pmc));
        pmc.cb = sizeof(pmc);
        if (g_fn_get_pmi(self, &pmc, sizeof(pmc))) {
            g_fe.self_rss_kb = (int64_t)(pmc.WorkingSetSize / 1024ULL);
            g_fe.self_hwm_kb = (int64_t)(pmc.PeakWorkingSetSize / 1024ULL);
        }
    }
    FILETIME c, e, kt, ut;
    int64_t now_ms = fe_now_ms();
    if (GetProcessTimes(self, &c, &e, &kt, &ut)) {
        uint64_t ticks = ft_to_u64(kt) + ft_to_u64(ut);
        if (g_fe.prev_self_ms > 0 && now_ms > g_fe.prev_self_ms && ticks >= g_fe.prev_self_ticks) {
            uint64_t d_ms = (ticks - g_fe.prev_self_ticks) / 10000ULL;
            uint64_t dt_ms = (uint64_t)(now_ms - g_fe.prev_self_ms);
            int64_t pct = (int64_t)((d_ms * 1000ULL) / (dt_ms * (uint64_t)g_fe.cpu_cores));
            if (pct > 1000) pct = 1000;
            g_fe.self_cpu_tenths = pct;
        }
        g_fe.prev_self_ticks = ticks;
        g_fe.prev_self_ms = now_ms;
    }
}

QudsString fe_platform_name(void) { return fe_make_str("Windows (Win32)"); }
QudsString fe_path_sep(void)      { return fe_make_str("\\"); }

/* =========================================================================
 * Linux / POSIX Backend (X11 + POSIX dirent/stat/statvfs + /proc)
 * ========================================================================= */
#else

static bool backend_open(const char *title) {
    g_fe.dpy = XOpenDisplay(NULL);
    if (!g_fe.dpy) return false;

    int scr = DefaultScreen(g_fe.dpy);
    Window root = RootWindow(g_fe.dpy, scr);
    Visual *vis = DefaultVisual(g_fe.dpy, scr);
    int depth = DefaultDepth(g_fe.dpy, scr);

    g_fe.win = XCreateSimpleWindow(
        g_fe.dpy, root, 60, 40,
        (unsigned int)g_fe.width, (unsigned int)g_fe.height,
        1, BlackPixel(g_fe.dpy, scr), BlackPixel(g_fe.dpy, scr)
    );
    XStoreName(g_fe.dpy, g_fe.win, title);

    XSizeHints *hints = XAllocSizeHints();
    if (hints) {
        hints->flags = PMinSize | PMaxSize;
        hints->min_width = hints->max_width = g_fe.width;
        hints->min_height = hints->max_height = g_fe.height;
        XSetWMNormalHints(g_fe.dpy, g_fe.win, hints);
        XFree(hints);
    }

    g_fe.wm_delete = XInternAtom(g_fe.dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(g_fe.dpy, g_fe.win, &g_fe.wm_delete, 1);

    XSelectInput(
        g_fe.dpy, g_fe.win,
        ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask |
        PointerMotionMask | StructureNotifyMask
    );

    g_fe.gc = XCreateGC(g_fe.dpy, g_fe.win, 0, NULL);
    g_fe.ximg = XCreateImage(
        g_fe.dpy, vis, (unsigned int)depth, ZPixmap, 0,
        (char *)g_fe.pixels, (unsigned int)g_fe.width, (unsigned int)g_fe.height,
        32, 0
    );

    XMapWindow(g_fe.dpy, g_fe.win);
    XFlush(g_fe.dpy);
    return true;
}

static void backend_poll(void) {
    if (!g_fe.dpy) return;
    while (XPending(g_fe.dpy) > 0) {
        XEvent ev;
        XNextEvent(g_fe.dpy, &ev);
        switch (ev.type) {
            case ClientMessage:
                if ((Atom)ev.xclient.data.l[0] == g_fe.wm_delete) {
                    g_fe.running = false;
                }
                break;
            case DestroyNotify:
                g_fe.running = false;
                break;
            case MotionNotify:
                g_fe.mouse_x = ev.xmotion.x;
                g_fe.mouse_y = ev.xmotion.y;
                break;
            case ButtonPress:
                g_fe.mouse_x = ev.xbutton.x;
                g_fe.mouse_y = ev.xbutton.y;
                if (ev.xbutton.button == Button1) {
                    int64_t now = fe_now_ms();
                    g_fe.mouse_down = true;
                    if (now - g_fe.last_click_ms <= 420 &&
                        abs(g_fe.mouse_x - g_fe.last_click_x) <= 8 &&
                        abs(g_fe.mouse_y - g_fe.last_click_y) <= 8) {
                        g_fe.mouse_dbl_clicked = true;
                        g_fe.last_click_ms = 0;
                    } else {
                        g_fe.last_click_ms = now;
                        g_fe.last_click_x = g_fe.mouse_x;
                        g_fe.last_click_y = g_fe.mouse_y;
                    }
                    g_fe.had_input_event = true;
                } else if (ev.xbutton.button == Button3) {
                    g_fe.mouse_rdown = true;
                    g_fe.had_input_event = true;
                } else if (ev.xbutton.button == Button4) {
                    g_fe.wheel_delta += 1;
                    g_fe.had_input_event = true;
                } else if (ev.xbutton.button == Button5) {
                    g_fe.wheel_delta -= 1;
                    g_fe.had_input_event = true;
                }
                break;
            case ButtonRelease:
                if (ev.xbutton.button == Button1) g_fe.mouse_down = false;
                else if (ev.xbutton.button == Button3) g_fe.mouse_rdown = false;
                break;
            case KeyPress: {
                char buf[16];
                KeySym ks = NoSymbol;
                int n = XLookupString(&ev.xkey, buf, (int)sizeof(buf) - 1, &ks, NULL);
                if (ks == XK_Escape) fe_push_key(27);
                else if (ks == XK_Return || ks == XK_KP_Enter) fe_push_key(13);
                else if (ks == XK_BackSpace) fe_push_key(8);
                else if (ks == XK_Up) fe_push_key(1001);
                else if (ks == XK_Down) fe_push_key(1002);
                else if (ks == XK_Page_Up) fe_push_key(1003);
                else if (ks == XK_Page_Down) fe_push_key(1004);
                else if (ks == XK_Left) fe_push_key(1005);
                else if (ks == XK_Right) fe_push_key(1006);
                else if (ks == XK_F2) fe_push_key(1010);
                else if (ks == XK_F5) fe_push_key(1011);
                else if (ks == XK_Delete) fe_push_key(1012);
                else if (n > 0 && (unsigned char)buf[0] >= 32 && (unsigned char)buf[0] <= 126) {
                    fe_push_key((int64_t)(unsigned char)buf[0]);
                }
                break;
            }
            default:
                break;
        }
    }
}

static void backend_present(void) {
    if (!g_fe.dpy || !g_fe.ximg) return;
    XPutImage(
        g_fe.dpy, g_fe.win, g_fe.gc, g_fe.ximg,
        0, 0, 0, 0, (unsigned int)g_fe.width, (unsigned int)g_fe.height
    );
    XFlush(g_fe.dpy);
}

static void backend_close(void) {
    if (g_fe.ximg) {
        g_fe.ximg->data = NULL;
        XDestroyImage(g_fe.ximg);
        g_fe.ximg = NULL;
    }
    if (g_fe.dpy) {
        if (g_fe.gc) XFreeGC(g_fe.dpy, g_fe.gc);
        if (g_fe.win) XDestroyWindow(g_fe.dpy, g_fe.win);
        XCloseDisplay(g_fe.dpy);
        g_fe.dpy = NULL;
    }
}

static void os_init_dirs(void) {
    long cores = sysconf(_SC_NPROCESSORS_ONLN);
    g_fe.cpu_cores = cores > 0 ? (int64_t)cores : 1;
    g_fe.self_pid = (int64_t)getpid();

    const char *home = getenv("HOME");
    if (!home || !home[0]) {
        struct passwd *pw = getpwuid(getuid());
        home = pw ? pw->pw_dir : "/";
    }
    snprintf(g_fe.home_dir, sizeof(g_fe.home_dir), "%s", home);

    char cwd[FE_PATH_MAX];
    if (getcwd(cwd, sizeof(cwd))) {
        snprintf(g_fe.default_dir, sizeof(g_fe.default_dir), "%s", cwd);
    } else {
        snprintf(g_fe.default_dir, sizeof(g_fe.default_dir), "%s", g_fe.home_dir);
    }
}

void fe_refresh_quick_access(void) {
    g_fe.qa_count = 0;
    add_qa_if_dir("Home", g_fe.home_dir, 0);

    char buf[FE_PATH_MAX];
    snprintf(buf, sizeof(buf), "%s/Desktop", g_fe.home_dir);
    add_qa_if_dir("Desktop", buf, 1);
    snprintf(buf, sizeof(buf), "%s/Documents", g_fe.home_dir);
    add_qa_if_dir("Documents", buf, 2);
    snprintf(buf, sizeof(buf), "%s/Downloads", g_fe.home_dir);
    add_qa_if_dir("Downloads", buf, 3);
    snprintf(buf, sizeof(buf), "%s/Pictures", g_fe.home_dir);
    add_qa_if_dir("Pictures", buf, 4);

    snprintf(buf, sizeof(buf), "%s/MohammedAsaadAsaad/quds", g_fe.home_dir);
    add_qa_if_dir("Quds Compiler", buf, 5);
    snprintf(buf, sizeof(buf), "%s/MohammedAsaadAsaad/quds_native_examples", g_fe.home_dir);
    add_qa_if_dir("Quds Examples", buf, 5);
    add_qa_if_dir("Root (/)", "/", 5);
}

static void add_linux_drive(const char *label, const char *path, const char *fs, int64_t kind) {
    if (g_fe.drive_count >= FE_MAX_DRIVES) return;
    for (int64_t i = 0; i < g_fe.drive_count; i++) {
        if (strcmp(g_fe.drives[i].path, path) == 0) return;
    }
    struct statvfs st;
    if (statvfs(path, &st) != 0) return;
    uint64_t total_b = (uint64_t)st.f_blocks * (uint64_t)st.f_frsize;
    uint64_t free_b  = (uint64_t)st.f_bavail * (uint64_t)st.f_frsize;
    if (total_b == 0) return;

    FeDrive *d = &g_fe.drives[g_fe.drive_count++];
    memset(d, 0, sizeof(*d));
    snprintf(d->name, sizeof(d->name), "%s", label);
    snprintf(d->path, sizeof(d->path), "%s", path);
    snprintf(d->fs, sizeof(d->fs), "%s", fs && fs[0] ? fs : "ext4");
    d->total_mb = (int64_t)(total_b / (1024ULL * 1024ULL));
    d->free_mb  = (int64_t)(free_b / (1024ULL * 1024ULL));
    d->kind = kind;
}

void fe_refresh_drives(void) {
    g_fe.drive_count = 0;
    FILE *fp = fopen("/proc/mounts", "r");
    if (fp) {
        char dev[128], mnt[256], fstype[64], rest[256];
        while (fscanf(fp, "%127s %255s %63s %255[^\n]\n", dev, mnt, fstype, rest) == 4) {
            bool real_fs = (
                strcmp(fstype, "ext4") == 0 || strcmp(fstype, "ext3") == 0 ||
                strcmp(fstype, "xfs") == 0 || strcmp(fstype, "btrfs") == 0 ||
                strcmp(fstype, "overlay") == 0 || strcmp(fstype, "vfat") == 0 ||
                strcmp(fstype, "ntfs") == 0 || strcmp(fstype, "fuseblk") == 0 ||
                strcmp(fstype, "9p") == 0 || strcmp(fstype, "virtiofs") == 0
            );
            if (!real_fs) continue;
            if (strncmp(mnt, "/proc", 5) == 0 || strncmp(mnt, "/sys", 4) == 0 ||
                strncmp(mnt, "/dev", 4) == 0 || strncmp(mnt, "/run", 4) == 0 ||
                strncmp(mnt, "/var/lib/", 9) == 0 || strncmp(mnt, "/.vm", 4) == 0 ||
                strncmp(mnt, "/overlay", 8) == 0 || strncmp(mnt, "/etc/", 5) == 0) continue;
            char label[96];
            if (strcmp(mnt, "/") == 0) snprintf(label, sizeof(label), "System Root (/)");
            else if (strcmp(mnt, "/home") == 0) snprintf(label, sizeof(label), "Home Volume (/home)");
            else {
                const char *base = strrchr(mnt, '/');
                snprintf(label, sizeof(label), "%s (%s)", (base && base[1]) ? base + 1 : mnt, mnt);
            }
            int64_t kind = (strcmp(fstype, "9p") == 0 || strcmp(fstype, "virtiofs") == 0) ? 2 : 0;
            add_linux_drive(label, mnt, fstype, kind);
        }
        fclose(fp);
    }
    if (g_fe.drive_count == 0) {
        add_linux_drive("System Root (/)", "/", "ext4", 0);
    }
    /* Always show Home & Workspace mounts if distinct or as logical volumes */
    if (g_fe.drive_count < 2 && g_fe.home_dir[0]) {
        add_linux_drive("Home Directory", g_fe.home_dir, "ext4", 0);
    }
    add_linux_drive("Temporary Storage (/tmp)", "/tmp", "tmpfs", 1);
}

bool fe_list_dir(QudsString path, bool show_hidden) {
    const char *dir = quds_str_cstr(&path);
    if (!dir || !dir[0]) return false;

    DIR *dp = opendir(dir);
    if (!dp) {
        g_fe.entry_count = 0;
        return false;
    }

    char clean[FE_PATH_MAX];
    snprintf(clean, sizeof(clean), "%s", dir);
    size_t len = strlen(clean);
    while (len > 1 && clean[len - 1] == '/') clean[--len] = '\0';

    g_fe.entry_count = 0;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        bool is_hidden = (de->d_name[0] == '.');
        if (!show_hidden && is_hidden) continue;
        FeEntry *e = fe_alloc_entry();
        if (!e) break;
        snprintf(e->name, sizeof(e->name), "%s", de->d_name);
        if (strcmp(clean, "/") == 0) {
            snprintf(e->path, sizeof(e->path), "/%s", de->d_name);
        } else {
            snprintf(e->path, sizeof(e->path), "%s/%s", clean, de->d_name);
        }

        struct stat st;
        if (stat(e->path, &st) == 0) {
            e->is_dir = S_ISDIR(st.st_mode);
            e->size = e->is_dir ? 0 : (int64_t)st.st_size;
            e->mtime_sec = (int64_t)st.st_mtime;
            format_time_str(st.st_mtime, e->mtime_str, sizeof(e->mtime_str));
            snprintf(e->perms_str, sizeof(e->perms_str), "%c%c%c%c%c%c%c%c%c%c",
                     e->is_dir ? 'd' : '-',
                     (st.st_mode & S_IRUSR) ? 'r' : '-',
                     (st.st_mode & S_IWUSR) ? 'w' : '-',
                     (st.st_mode & S_IXUSR) ? 'x' : '-',
                     (st.st_mode & S_IRGRP) ? 'r' : '-',
                     (st.st_mode & S_IWGRP) ? 'w' : '-',
                     (st.st_mode & S_IXGRP) ? 'x' : '-',
                     (st.st_mode & S_IROTH) ? 'r' : '-',
                     (st.st_mode & S_IWOTH) ? 'w' : '-',
                     (st.st_mode & S_IXOTH) ? 'x' : '-');
        } else {
            snprintf(e->mtime_str, sizeof(e->mtime_str), "-");
            snprintf(e->perms_str, sizeof(e->perms_str), "----------");
        }
        e->is_hidden = is_hidden;
        extract_ext_lower(e->name, e->is_dir, e->ext, sizeof(e->ext));
    }

    closedir(dp);
    return true;
}

bool fe_path_exists(QudsString path) {
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return false;
    struct stat st;
    return stat(p, &st) == 0;
}

bool fe_path_is_dir(QudsString path) {
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return false;
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

bool fe_mkdir(QudsString path) {
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return false;
    return mkdir(p, 0755) == 0;
}

bool fe_rename_item(QudsString old_path, QudsString new_path) {
    const char *op = quds_str_cstr(&old_path);
    const char *np = quds_str_cstr(&new_path);
    if (!op || !np || !op[0] || !np[0]) return false;
    return rename(op, np) == 0;
}

static bool posix_delete_recursive(const char *path) {
    if (!path || strcmp(path, "/") == 0 || strcmp(path, "/home") == 0) return false;
    struct stat st;
    if (lstat(path, &st) != 0) return false;
    if (!S_ISDIR(st.st_mode)) {
        return unlink(path) == 0;
    }
    DIR *dp = opendir(path);
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
            char child[FE_PATH_MAX];
            snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
            posix_delete_recursive(child);
        }
        closedir(dp);
    }
    return rmdir(path) == 0;
}

bool fe_delete_item(QudsString path) {
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return false;
    return posix_delete_recursive(p);
}

static bool posix_copy_file(const char *src, const char *dst, mode_t mode) {
    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) return false;
    int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, mode & 0777);
    if (out_fd < 0) {
        close(in_fd);
        return false;
    }
    char buf[16384];
    ssize_t n;
    bool ok = true;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t w = 0;
        while (w < n) {
            ssize_t r = write(out_fd, buf + w, (size_t)(n - w));
            if (r <= 0) { ok = false; break; }
            w += r;
        }
        if (!ok) break;
    }
    if (n < 0) ok = false;
    close(in_fd);
    close(out_fd);
    return ok;
}

static bool posix_copy_recursive(const char *src, const char *dst) {
    struct stat st;
    if (stat(src, &st) != 0) return false;
    if (!S_ISDIR(st.st_mode)) {
        return posix_copy_file(src, dst, st.st_mode);
    }
    if (mkdir(dst, st.st_mode & 0777) != 0 && errno != EEXIST) return false;
    DIR *dp = opendir(src);
    if (!dp) return false;
    bool ok = true;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char csrc[FE_PATH_MAX], cdst[FE_PATH_MAX];
        snprintf(csrc, sizeof(csrc), "%s/%s", src, de->d_name);
        snprintf(cdst, sizeof(cdst), "%s/%s", dst, de->d_name);
        if (!posix_copy_recursive(csrc, cdst)) ok = false;
    }
    closedir(dp);
    return ok;
}

bool fe_copy_item(QudsString src_path, QudsString dst_path) {
    const char *s = quds_str_cstr(&src_path);
    const char *d = quds_str_cstr(&dst_path);
    if (!s || !d || !s[0] || !d[0] || strcmp(s, d) == 0) return false;
    return posix_copy_recursive(s, d);
}

bool fe_move_item(QudsString src_path, QudsString dst_path) {
    if (fe_rename_item(src_path, dst_path)) return true;
    if (fe_copy_item(src_path, dst_path)) {
        return fe_delete_item(src_path);
    }
    return false;
}

bool fe_open_item(QudsString path) {
    if (g_fe.headless) return false;
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return false;
    pid_t pid = fork();
    if (pid == 0) {
        execlp("xdg-open", "xdg-open", p, (char *)NULL);
        _exit(127);
    }
    return pid > 0;
}

void fe_refresh_self_metrics(void) {
    FILE *fp = fopen("/proc/self/status", "r");
    if (fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            long val = 0;
            if (strncmp(line, "VmRSS:", 6) == 0 && sscanf(line + 6, "%ld", &val) == 1) {
                g_fe.self_rss_kb = (int64_t)val;
            } else if (strncmp(line, "VmHWM:", 6) == 0 && sscanf(line + 6, "%ld", &val) == 1) {
                g_fe.self_hwm_kb = (int64_t)val;
            }
        }
        fclose(fp);
    }
    FILE *sp = fopen("/proc/self/stat", "r");
    int64_t now_ms = fe_now_ms();
    if (sp) {
        char buf[1024];
        size_t n = fread(buf, 1, sizeof(buf) - 1, sp);
        fclose(sp);
        buf[n] = '\0';
        char *rp = strrchr(buf, ')');
        if (rp) {
            unsigned long ut = 0, st = 0;
            /* fields after ') ': state(3) ppid(4) pgrp(5) session(6) tty(7) tpgid(8) flags(9) minflt(10) cminflt(11) majflt(12) cmajflt(13) utime(14) stime(15) */
            if (sscanf(rp + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &ut, &st) == 2) {
                uint64_t ticks = (uint64_t)ut + (uint64_t)st;
                long hz = sysconf(_SC_CLK_TCK);
                if (hz <= 0) hz = 100;
                if (g_fe.prev_self_ms > 0 && now_ms > g_fe.prev_self_ms && ticks >= g_fe.prev_self_ticks) {
                    uint64_t d_ms = ((ticks - g_fe.prev_self_ticks) * 1000ULL) / (uint64_t)hz;
                    uint64_t dt_ms = (uint64_t)(now_ms - g_fe.prev_self_ms);
                    int64_t pct = (int64_t)((d_ms * 1000ULL) / (dt_ms * (uint64_t)g_fe.cpu_cores));
                    if (pct > 1000) pct = 1000;
                    g_fe.self_cpu_tenths = pct;
                }
                g_fe.prev_self_ticks = ticks;
                g_fe.prev_self_ms = now_ms;
            }
        }
    }
}

QudsString fe_platform_name(void) { return fe_make_str("Linux (X11)"); }
QudsString fe_path_sep(void)      { return fe_make_str("/"); }

#endif

/* =========================================================================
 * Portable Path Utilities, Preview & Folder Child Count
 * ========================================================================= */
QudsString fe_parent_path(QudsString path) {
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return fe_make_str("");
    char buf[FE_PATH_MAX];
    snprintf(buf, sizeof(buf), "%s", p);
    size_t len = strlen(buf);
#if defined(_WIN32)
    while (len > 3 && (buf[len - 1] == '\\' || buf[len - 1] == '/')) buf[--len] = '\0';
    if (len <= 3 && buf[1] == ':') return fe_make_str(buf);
    char *sep = strrchr(buf, '\\');
    char *sep2 = strrchr(buf, '/');
    if (sep2 > sep) sep = sep2;
    if (!sep) return fe_make_str(buf);
    if (sep == buf + 2 && buf[1] == ':') {
        sep[1] = '\0';
    } else {
        *sep = '\0';
    }
    return fe_make_str(buf);
#else
    while (len > 1 && buf[len - 1] == '/') buf[--len] = '\0';
    if (len <= 1) return fe_make_str("/");
    char *sep = strrchr(buf, '/');
    if (!sep) return fe_make_str("/");
    if (sep == buf) {
        buf[1] = '\0';
    } else {
        *sep = '\0';
    }
    return fe_make_str(buf);
#endif
}

QudsString fe_join_path(QudsString dir, QudsString name) {
    const char *d = quds_str_cstr(&dir);
    const char *n = quds_str_cstr(&name);
    if (!d) d = "";
    if (!n) n = "";
    char buf[FE_PATH_MAX];
    size_t dl = strlen(d);
#if defined(_WIN32)
    if (dl > 0 && (d[dl - 1] == '\\' || d[dl - 1] == '/')) {
        snprintf(buf, sizeof(buf), "%s%s", d, n);
    } else {
        snprintf(buf, sizeof(buf), "%s\\%s", d, n);
    }
#else
    if (dl > 0 && d[dl - 1] == '/') {
        snprintf(buf, sizeof(buf), "%s%s", d, n);
    } else {
        snprintf(buf, sizeof(buf), "%s/%s", d, n);
    }
#endif
    return fe_make_str(buf);
}

QudsString fe_read_preview(QudsString path, int64_t max_bytes) {
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return fe_make_str("");
    if (max_bytes <= 0) max_bytes = 1200;
    if (max_bytes > 2048) max_bytes = 2048;

    FILE *fp = fopen(p, "rb");
    if (!fp) return fe_make_str("[Unable to read file]");
    unsigned char raw[2049];
    size_t n = fread(raw, 1, (size_t)max_bytes, fp);
    fclose(fp);

    if (n == 0) return fe_make_str("[Empty file — 0 bytes]");

    /* Detect binary content (NUL bytes or high ratio of non-printable bytes) */
    size_t non_print = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = raw[i];
        if (c == 0) {
            non_print = n;
            break;
        }
        if (c < 32 && c != '\n' && c != '\r' && c != '\t') non_print++;
    }

    char out[2400];
    size_t oi = 0;
    if (non_print * 10 > n) {
        /* Clean hex header preview for binary files (ELF / PE / PNG / etc.) */
        const char *tag = "Binary file";
        if (n >= 4 && raw[0] == 0x7F && raw[1] == 'E' && raw[2] == 'L' && raw[3] == 'F') tag = "ELF Native Executable";
        else if (n >= 2 && raw[0] == 'M' && raw[1] == 'Z') tag = "Windows PE Executable (MZ)";
        else if (n >= 4 && raw[0] == 0x89 && raw[1] == 'P' && raw[2] == 'N' && raw[3] == 'G') tag = "PNG Raster Image";
        else if (n >= 2 && raw[0] == 'B' && raw[1] == 'M') tag = "BMP Bitmap Image";
        else if (n >= 2 && raw[0] == 'P' && raw[1] == 'K') tag = "ZIP Archive";

        oi += (size_t)snprintf(out + oi, sizeof(out) - oi, "[%s]\nHex header:\n", tag);
        size_t show = n < 96 ? n : 96;
        for (size_t row = 0; row < show && oi + 64 < sizeof(out); row += 8) {
            oi += (size_t)snprintf(out + oi, sizeof(out) - oi, "%04X: ", (unsigned)row);
            for (size_t col = 0; col < 8 && row + col < show; col++) {
                oi += (size_t)snprintf(out + oi, sizeof(out) - oi, "%02X ", (unsigned)raw[row + col]);
            }
            out[oi++] = '\n';
        }
        out[oi] = '\0';
        return fe_make_str(out);
    }

    /* Clean text preview (tabs -> 2 spaces, strip CR) */
    for (size_t i = 0; i < n && oi + 4 < sizeof(out); i++) {
        unsigned char c = raw[i];
        if (c == '\r') continue;
        if (c == '\t') {
            out[oi++] = ' ';
            out[oi++] = ' ';
        } else if (c == '\n' || (c >= 32 && c <= 126)) {
            out[oi++] = (char)c;
        } else {
            out[oi++] = '.';
        }
    }
    out[oi] = '\0';
    return fe_make_str(out);
}

int64_t fe_dir_child_count(QudsString path) {
    const char *dir = quds_str_cstr(&path);
    if (!dir || !dir[0]) return 0;
    int64_t count = 0;
#if defined(_WIN32)
    char pattern[FE_PATH_MAX + 8];
    size_t len = strlen(dir);
    if (len > 0 && (dir[len - 1] == '\\' || dir[len - 1] == '/')) {
        snprintf(pattern, sizeof(pattern), "%s*", dir);
    } else {
        snprintf(pattern, sizeof(pattern), "%s\\*", dir);
    }
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
        count++;
        if (count >= 9999) break;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *dp = opendir(dir);
    if (!dp) return 0;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        count++;
        if (count >= 9999) break;
    }
    closedir(dp);
#endif
    return count;
}

/* =========================================================================
 * Lifecycle & Input API
 * ========================================================================= */
bool fe_init(QudsString title, int64_t width, int64_t height) {
    memset(&g_fe, 0, sizeof(g_fe));
    g_fe.start_ms = fe_now_ms();
    g_fe.width = (int)(width > 320 ? width : 1280);
    g_fe.height = (int)(height > 240 ? height : 780);
    g_fe.pixels = (uint32_t *)calloc((size_t)g_fe.width * (size_t)g_fe.height, sizeof(uint32_t));
    if (!g_fe.pixels) return false;
    g_fe.clip_x0 = 0;
    g_fe.clip_y0 = 0;
    g_fe.clip_x1 = g_fe.width;
    g_fe.clip_y1 = g_fe.height;
    g_fe.headless = env_is_headless();
    g_fe.running = true;

    os_init_dirs();
    fe_refresh_quick_access();
    fe_refresh_drives();
    fe_refresh_self_metrics();

    if (!g_fe.headless) {
        const char *t = quds_str_cstr(&title);
        if (!backend_open(t && t[0] ? t : "File Explorer - Quds Native")) {
            g_fe.headless = true;
        }
    }
    return true;
}

void fe_shutdown(void) {
    if (!g_fe.headless) backend_close();
    free(g_fe.pixels);
    g_fe.pixels = NULL;
    free(g_fe.entries);
    g_fe.entries = NULL;
    g_fe.entry_count = 0;
    g_fe.entry_cap = 0;
    g_fe.running = false;
}

bool fe_is_running(void) { return g_fe.running; }

void fe_poll_events(void) {
    g_fe.wheel_delta = 0;
    g_fe.had_input_event = false;
    g_fe.mouse_dbl_clicked = false;
    if (!g_fe.headless) backend_poll();
    g_fe.mouse_clicked = (g_fe.mouse_down && !g_fe.prev_mouse_down);
    g_fe.prev_mouse_down = g_fe.mouse_down;
    g_fe.mouse_rclicked = (g_fe.mouse_rdown && !g_fe.prev_mouse_rdown);
    g_fe.prev_mouse_rdown = g_fe.mouse_rdown;
}

void fe_present(void) {
    if (!g_fe.headless) backend_present();
}

void fe_sleep_ms(int64_t ms) {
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

void fe_mark_first_frame(void) {
    if (!g_fe.first_frame_marked) {
        g_fe.first_frame_ms = fe_now_ms() - g_fe.start_ms;
        g_fe.first_frame_marked = true;
    }
}

bool fe_save_bmp(QudsString path) {
    if (!g_fe.pixels) return false;
    const char *p = quds_str_cstr(&path);
    if (!p || !p[0]) return false;
    FILE *fp = fopen(p, "wb");
    if (!fp) return false;

    uint32_t w = (uint32_t)g_fe.width;
    uint32_t h = (uint32_t)g_fe.height;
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
    for (int y = g_fe.height - 1; y >= 0; y--) {
        const uint32_t *src = &g_fe.pixels[(size_t)y * (size_t)g_fe.width];
        for (int x = 0; x < g_fe.width; x++) {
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

int64_t fe_width(void)               { return (int64_t)g_fe.width; }
int64_t fe_height(void)              { return (int64_t)g_fe.height; }
int64_t fe_mouse_x(void)             { return (int64_t)g_fe.mouse_x; }
int64_t fe_mouse_y(void)             { return (int64_t)g_fe.mouse_y; }
bool    fe_mouse_down(void)          { return g_fe.mouse_down; }
bool    fe_mouse_clicked(void)       { return g_fe.mouse_clicked; }
bool    fe_mouse_double_clicked(void){ return g_fe.mouse_dbl_clicked; }
bool    fe_mouse_right_clicked(void) { return g_fe.mouse_rclicked; }
int64_t fe_wheel_delta(void)         { return (int64_t)g_fe.wheel_delta; }
bool    fe_has_input_event(void)     { return g_fe.had_input_event; }

int64_t fe_poll_key(void) {
    if (g_fe.key_head == g_fe.key_tail) return 0;
    int64_t k = g_fe.key_q[g_fe.key_head];
    g_fe.key_head = (g_fe.key_head + 1) % FE_KEY_Q_SIZE;
    return k;
}

/* =========================================================================
 * 2D Drawing Primitives & Anti-aliased Font Renderer
 * ========================================================================= */
static inline uint32_t blend_px(uint32_t dst, uint32_t src, uint32_t a) {
    uint32_t ia = 255U - a;
    uint32_t r = (((src >> 16) & 0xFFU) * a + ((dst >> 16) & 0xFFU) * ia) / 255U;
    uint32_t g = (((src >>  8) & 0xFFU) * a + ((dst >>  8) & 0xFFU) * ia) / 255U;
    uint32_t b = (( src        & 0xFFU) * a + ( dst        & 0xFFU) * ia) / 255U;
    return (r << 16) | (g << 8) | b;
}

static inline void put_px_clip(int x, int y, uint32_t c) {
    if (x < g_fe.clip_x0 || x >= g_fe.clip_x1 || y < g_fe.clip_y0 || y >= g_fe.clip_y1) return;
    g_fe.pixels[(size_t)y * (size_t)g_fe.width + (size_t)x] = c;
}

static inline void put_px_blend(int x, int y, uint32_t c, uint32_t a) {
    if (x < g_fe.clip_x0 || x >= g_fe.clip_x1 || y < g_fe.clip_y0 || y >= g_fe.clip_y1) return;
    uint32_t *p = &g_fe.pixels[(size_t)y * (size_t)g_fe.width + (size_t)x];
    *p = (a >= 255U) ? c : blend_px(*p, c, a);
}

void fe_clip_set(int64_t x, int64_t y, int64_t w, int64_t h) {
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_fe.width) x1 = g_fe.width;
    if (y1 > g_fe.height) y1 = g_fe.height;
    g_fe.clip_x0 = x0; g_fe.clip_y0 = y0;
    g_fe.clip_x1 = x1; g_fe.clip_y1 = y1;
}

void fe_clip_reset(void) {
    g_fe.clip_x0 = 0; g_fe.clip_y0 = 0;
    g_fe.clip_x1 = g_fe.width; g_fe.clip_y1 = g_fe.height;
}

void fe_clear(int64_t rgb) {
    if (!g_fe.pixels) return;
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    size_t n = (size_t)g_fe.width * (size_t)g_fe.height;
    for (size_t i = 0; i < n; i++) g_fe.pixels[i] = c;
}

void fe_px(int64_t x, int64_t y, int64_t rgb) {
    if (!g_fe.pixels) return;
    put_px_clip((int)x, (int)y, (uint32_t)(rgb & 0x00FFFFFF));
}

void fe_rect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb) {
    if (!g_fe.pixels || w <= 0 || h <= 0) return;
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < g_fe.clip_x0) x0 = g_fe.clip_x0;
    if (y0 < g_fe.clip_y0) y0 = g_fe.clip_y0;
    if (x1 > g_fe.clip_x1) x1 = g_fe.clip_x1;
    if (y1 > g_fe.clip_y1) y1 = g_fe.clip_y1;
    if (x0 >= x1 || y0 >= y1) return;
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = &g_fe.pixels[(size_t)yy * (size_t)g_fe.width];
        for (int xx = x0; xx < x1; xx++) row[xx] = c;
    }
}

void fe_rect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb, int64_t alpha) {
    if (!g_fe.pixels || w <= 0 || h <= 0 || alpha <= 0) return;
    if (alpha >= 255) { fe_rect(x, y, w, h, rgb); return; }
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < g_fe.clip_x0) x0 = g_fe.clip_x0;
    if (y0 < g_fe.clip_y0) y0 = g_fe.clip_y0;
    if (x1 > g_fe.clip_x1) x1 = g_fe.clip_x1;
    if (y1 > g_fe.clip_y1) y1 = g_fe.clip_y1;
    if (x0 >= x1 || y0 >= y1) return;
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    uint32_t a = (uint32_t)alpha;
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = &g_fe.pixels[(size_t)yy * (size_t)g_fe.width];
        for (int xx = x0; xx < x1; xx++) row[xx] = blend_px(row[xx], c, a);
    }
}

void fe_rect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb) {
    fe_rect(x, y, w, 1, rgb);
    fe_rect(x, y + h - 1, w, 1, rgb);
    fe_rect(x, y, 1, h, rgb);
    fe_rect(x + w - 1, y, 1, h, rgb);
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
    if (!g_fe.pixels || w <= 0 || h <= 0 || a == 0) return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r == 0) {
        if (a >= 255) fe_rect(x, y, w, h, (int64_t)c);
        else fe_rect_a(x, y, w, h, (int64_t)c, (int64_t)a);
        return;
    }
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h), rad = (int)r;
    for (int yy = y0; yy < y1; yy++) {
        if (yy < g_fe.clip_y0 || yy >= g_fe.clip_y1) continue;
        int inset = 0, dy = 0;
        if (yy < y0 + rad) dy = (y0 + rad) - yy;
        else if (yy >= y1 - rad) dy = yy - (y1 - rad - 1);
        if (dy > 0) {
            int dx2 = rad * rad - dy * dy;
            int dx = dx2 > 0 ? isqrt_i32(dx2) : 0;
            inset = rad - dx;
        }
        int sx = x0 + inset, ex = x1 - inset;
        if (sx < g_fe.clip_x0) sx = g_fe.clip_x0;
        if (ex > g_fe.clip_x1) ex = g_fe.clip_x1;
        uint32_t *row = &g_fe.pixels[(size_t)yy * (size_t)g_fe.width];
        if (a >= 255) {
            for (int xx = sx; xx < ex; xx++) row[xx] = c;
        } else {
            for (int xx = sx; xx < ex; xx++) row[xx] = blend_px(row[xx], c, a);
        }
    }
}

void fe_rrect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb) {
    rrect_internal(x, y, w, h, r, (uint32_t)(rgb & 0x00FFFFFF), 255);
}

void fe_rrect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb, int64_t alpha) {
    if (alpha <= 0) return;
    if (alpha > 255) alpha = 255;
    rrect_internal(x, y, w, h, r, (uint32_t)(rgb & 0x00FFFFFF), (uint32_t)alpha);
}

void fe_rrect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb) {
    if (!g_fe.pixels || w <= 1 || h <= 1) return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h), rad = (int)r;
    fe_rect(x0 + rad, y0, w - 2 * rad, 1, rgb);
    fe_rect(x0 + rad, y1 - 1, w - 2 * rad, 1, rgb);
    fe_rect(x0, y0 + rad, 1, h - 2 * rad, rgb);
    fe_rect(x1 - 1, y0 + rad, 1, h - 2 * rad, rgb);
    for (int dy = 1; dy <= rad; dy++) {
        int dx = isqrt_i32(rad * rad - dy * dy);
        put_px_clip(x0 + rad - dx, y0 + rad - dy, c);
        put_px_clip(x1 - 1 - rad + dx, y0 + rad - dy, c);
        put_px_clip(x0 + rad - dx, y1 - 1 - rad + dy, c);
        put_px_clip(x1 - 1 - rad + dx, y1 - 1 - rad + dy, c);
    }
}

void fe_line(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t rgb, int64_t thickness) {
    if (!g_fe.pixels) return;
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

void fe_circle_a(int64_t cx, int64_t cy, int64_t r, int64_t rgb, int64_t alpha) {
    if (!g_fe.pixels || r <= 0 || alpha <= 0) return;
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    uint32_t a = (uint32_t)(alpha > 255 ? 255 : alpha);
    int ir = (int)r, icx = (int)cx, icy = (int)cy;
    for (int dy = -ir; dy <= ir; dy++) {
        for (int dx = -ir; dx <= ir; dx++) {
            if (dx * dx + dy * dy <= ir * ir) put_px_blend(icx + dx, icy + dy, c, a);
        }
    }
}

static const TmFont *pick_font(int64_t scale, bool bold) {
    if (scale <= 0) return &tm_font_f11;
    if (scale >= 2) return &tm_font_f20b;
    return bold ? &tm_font_f13b : &tm_font_f13;
}

static void draw_text_impl(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale, bool bold) {
    if (!g_fe.pixels) return;
    const TmFont *fnt = pick_font(scale, bold);
    const char *s = quds_str_data(&text);
    int64_t len = quds_str_len(text);
    uint32_t c = (uint32_t)(rgb & 0x00FFFFFF);
    int pen_x = (int)x, pen_y = (int)y;
    for (int64_t i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch < 32 || ch > 126) ch = '?';
        const TmGlyph *g = &fnt->glyphs[ch - 32];
        if (g->w > 0 && g->h > 0) {
            int gx0 = pen_x + (int)g->xoff;
            int gy0 = pen_y + (int)g->yoff;
            const uint8_t *src = &fnt->alpha4[g->offset];
            int idx = 0;
            for (int yy = 0; yy < (int)g->h; yy++) {
                int py = gy0 + yy;
                for (int xx = 0; xx < (int)g->w; xx++) {
                    uint8_t byte = src[idx >> 1];
                    uint8_t a4 = (idx & 1) ? (byte & 0x0F) : (byte >> 4);
                    idx++;
                    if (a4 > 0) put_px_blend(gx0 + xx, py, c, (uint32_t)a4 * 17U);
                }
            }
        }
        pen_x += (int)g->adv;
    }
}

void fe_text(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale) {
    draw_text_impl(x, y, text, rgb, scale, false);
}

void fe_text_bold(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale) {
    draw_text_impl(x, y, text, rgb, scale, true);
}

int64_t fe_text_width(QudsString text, int64_t scale) {
    const TmFont *fnt = pick_font(scale, false);
    const char *s = quds_str_data(&text);
    int64_t len = quds_str_len(text);
    int64_t w = 0;
    for (int64_t i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch < 32 || ch > 126) ch = '?';
        w += (int64_t)fnt->glyphs[ch - 32].adv;
    }
    return w;
}

/* =========================================================================
 * Snapshot & Telemetry Getters
 * ========================================================================= */
QudsString fe_home_dir(void)    { return fe_make_str(g_fe.home_dir); }
QudsString fe_default_dir(void) { return fe_make_str(g_fe.default_dir); }

int64_t    fe_qa_count(void)            { return g_fe.qa_count; }
QudsString fe_qa_name(int64_t i)        { return (i >= 0 && i < g_fe.qa_count) ? fe_make_str(g_fe.qa[i].name) : fe_make_str(""); }
QudsString fe_qa_path(int64_t i)        { return (i >= 0 && i < g_fe.qa_count) ? fe_make_str(g_fe.qa[i].path) : fe_make_str(""); }
int64_t    fe_qa_kind(int64_t i)        { return (i >= 0 && i < g_fe.qa_count) ? g_fe.qa[i].kind : 0; }

int64_t    fe_drive_count(void)         { return g_fe.drive_count; }
QudsString fe_drive_name(int64_t i)     { return (i >= 0 && i < g_fe.drive_count) ? fe_make_str(g_fe.drives[i].name) : fe_make_str(""); }
QudsString fe_drive_path(int64_t i)     { return (i >= 0 && i < g_fe.drive_count) ? fe_make_str(g_fe.drives[i].path) : fe_make_str(""); }
QudsString fe_drive_fs(int64_t i)       { return (i >= 0 && i < g_fe.drive_count) ? fe_make_str(g_fe.drives[i].fs) : fe_make_str(""); }
int64_t    fe_drive_total_mb(int64_t i) { return (i >= 0 && i < g_fe.drive_count) ? g_fe.drives[i].total_mb : 0; }
int64_t    fe_drive_free_mb(int64_t i)  { return (i >= 0 && i < g_fe.drive_count) ? g_fe.drives[i].free_mb : 0; }
int64_t    fe_drive_kind(int64_t i)     { return (i >= 0 && i < g_fe.drive_count) ? g_fe.drives[i].kind : 0; }

int64_t    fe_entry_count(void)           { return g_fe.entry_count; }
QudsString fe_entry_name(int64_t i)       { return (i >= 0 && i < g_fe.entry_count) ? fe_make_str(g_fe.entries[i].name) : fe_make_str(""); }
QudsString fe_entry_path(int64_t i)       { return (i >= 0 && i < g_fe.entry_count) ? fe_make_str(g_fe.entries[i].path) : fe_make_str(""); }
QudsString fe_entry_ext(int64_t i)        { return (i >= 0 && i < g_fe.entry_count) ? fe_make_str(g_fe.entries[i].ext) : fe_make_str(""); }
bool       fe_entry_is_dir(int64_t i)     { return (i >= 0 && i < g_fe.entry_count) ? g_fe.entries[i].is_dir : false; }
bool       fe_entry_is_hidden(int64_t i)  { return (i >= 0 && i < g_fe.entry_count) ? g_fe.entries[i].is_hidden : false; }
int64_t    fe_entry_size(int64_t i)       { return (i >= 0 && i < g_fe.entry_count) ? g_fe.entries[i].size : 0; }
int64_t    fe_entry_mtime_sec(int64_t i)  { return (i >= 0 && i < g_fe.entry_count) ? g_fe.entries[i].mtime_sec : 0; }
QudsString fe_entry_mtime_str(int64_t i)  { return (i >= 0 && i < g_fe.entry_count) ? fe_make_str(g_fe.entries[i].mtime_str) : fe_make_str(""); }
QudsString fe_entry_perms_str(int64_t i)  { return (i >= 0 && i < g_fe.entry_count) ? fe_make_str(g_fe.entries[i].perms_str) : fe_make_str(""); }

int64_t fe_self_pid(void)        { return g_fe.self_pid; }
int64_t fe_self_rss_kb(void)     { return g_fe.self_rss_kb; }
int64_t fe_self_hwm_kb(void)     { return g_fe.self_hwm_kb; }
int64_t fe_self_cpu_tenths(void) { return g_fe.self_cpu_tenths; }
int64_t fe_startup_ms(void)      { return g_fe.first_frame_ms; }
int64_t fe_app_uptime_ms(void)   { return fe_now_ms() - g_fe.start_ms; }
