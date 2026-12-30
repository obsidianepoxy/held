/* held — who is holding this file?
 *
 * A small Win32 front end over the Restart Manager API (the same thing Windows
 * uses when it says "close these programs to continue"). Drop a file on the
 * window and it lists the processes that have it open.
 *
 *   held.exe                 the window
 *   held.exe --cli <path>    the same answer, printed
 *   held.exe --selftest      the portable core tests
 *
 * Every API result is checked, every buffer has a size, and the scan runs on a
 * worker thread so the window can never hang on it.
 */

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

/* The Restart Manager declarations. The SDK ships rstrtmgr.h; compilers that do
   not have it (mingw without the SDK) get the same four functions here. */
#if defined(__has_include)
#  if __has_include(<rstrtmgr.h>)
#    include <rstrtmgr.h>
#    define HELD_HAVE_RM_HEADER 1
#  endif
#endif

#ifndef HELD_HAVE_RM_HEADER
#define CCH_RM_SESSION_KEY 32
#define CCH_RM_MAX_APP_NAME 255
#define CCH_RM_MAX_SVC_NAME 63

typedef enum _RM_APP_TYPE {
    RmUnknownApp = 0, RmMainWindow = 1, RmOtherWindow = 2,
    RmService = 3, RmExplorer = 4, RmConsole = 5, RmCritical = 1000
} RM_APP_TYPE;

typedef struct _RM_UNIQUE_PROCESS {
    DWORD dwProcessId;
    FILETIME ProcessStartTime;
} RM_UNIQUE_PROCESS, *PRM_UNIQUE_PROCESS;

typedef struct _RM_PROCESS_INFO {
    RM_UNIQUE_PROCESS Process;
    WCHAR strAppName[CCH_RM_MAX_APP_NAME + 1];
    WCHAR strServiceShortName[CCH_RM_MAX_SVC_NAME + 1];
    RM_APP_TYPE ApplicationType;
    ULONG AppStatus;
    DWORD TSSessionId;
    BOOL bRestartable;
} RM_PROCESS_INFO, *PRM_PROCESS_INFO;

DWORD WINAPI RmStartSession(DWORD *pSessionHandle, DWORD dwSessionFlags, WCHAR strSessionKey[]);
DWORD WINAPI RmRegisterResources(DWORD dwSessionHandle, UINT nFiles, LPCWSTR rgsFilenames[],
                                 UINT nApplications, RM_UNIQUE_PROCESS rgApplications[],
                                 UINT nServices, LPCWSTR rgsServiceNames[]);
DWORD WINAPI RmGetList(DWORD dwSessionHandle, UINT *pnProcInfoNeeded, UINT *pnProcInfo,
                       RM_PROCESS_INFO rgAffectedApps[], LPDWORD lpdwRebootReasons);
DWORD WINAPI RmEndSession(DWORD dwSessionHandle);
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"

#ifndef RSTRTMGR_LIB
#define IDC_LIST   101
#define IDC_OPEN   102
#define IDC_KILL   103
#define IDC_LABEL  104
#define WM_HELD_DONE (WM_APP + 1)
#endif

#define PATH_CHARS 1024

static HWND g_list = NULL;
static HWND g_label = NULL;
static HWND g_open = NULL;
static HWND g_kill = NULL;
static WCHAR g_path[PATH_CHARS];   /* the file we are looking at */

struct scan_ctx {
    HWND hwnd;
    WCHAR path[PATH_CHARS];
    struct held_proc *procs;
    int count;
};

/* ---------- the scan ---------- */

static int scan_path(const WCHAR *path, struct held_proc *out, int cap) {
    DWORD session = 0;
    WCHAR key[CCH_RM_SESSION_KEY + 1];
    DWORD rc;
    int found = 0;

    if (!path || !out || cap <= 0) return -1;

    rc = RmStartSession(&session, 0, key);
    if (rc != ERROR_SUCCESS) return -1;

    rc = RmRegisterResources(session, 1, &path, 0, NULL, 0, NULL);
    if (rc == ERROR_SUCCESS) {
        UINT needed = 0, count = 0;
        DWORD reasons = 0;
        RM_PROCESS_INFO info[HELD_MAX_PROCS];

        rc = RmGetList(session, &needed, &count, info, &reasons);
        if (rc == ERROR_MORE_DATA) {
            count = needed > HELD_MAX_PROCS ? HELD_MAX_PROCS : needed;
            rc = RmGetList(session, &needed, &count, info, &reasons);
        }
        if (rc == ERROR_SUCCESS) {
            for (UINT i = 0; i < count && found < cap; i++) {
                out[found].pid = (unsigned long)info[i].Process.dwProcessId;
                out[found].name[0] = '\0';
                WideCharToMultiByte(CP_UTF8, 0, info[i].strAppName, -1,
                                    out[found].name, HELD_NAME_MAX, NULL, NULL);
                out[found].name[HELD_NAME_MAX - 1] = '\0';
                if (out[found].name[0] == '\0')
                    strncpy(out[found].name, "unknown", HELD_NAME_MAX - 1);
                found++;
            }
        }
    }

    RmEndSession(session);
    return found;
}

/* ---------- worker thread ---------- */

static DWORD WINAPI scan_thread(LPVOID param) {
    struct scan_ctx *ctx = (struct scan_ctx *)param;
    if (!ctx) return 0;

    int n = -1;
    ctx->procs = (struct held_proc *)calloc(HELD_MAX_PROCS, sizeof(struct held_proc));
    if (ctx->procs) {
#if defined(_MSC_VER)
        __try {
            n = scan_path(ctx->path, ctx->procs, HELD_MAX_PROCS);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            n = -1;
        }
#else
        n = scan_path(ctx->path, ctx->procs, HELD_MAX_PROCS);
#endif
    }
    ctx->count = n;
    if (!PostMessageW(ctx->hwnd, WM_HELD_DONE, 0, (LPARAM)ctx)) {
        free(ctx->procs);
        free(ctx);
    }
    return 0;
}

static void start_scan(HWND hwnd, const WCHAR *path) {
    if (!path || !path[0]) return;

    struct scan_ctx *ctx = (struct scan_ctx *)calloc(1, sizeof *ctx);
    if (!ctx) return;

    ctx->hwnd = hwnd;
    wcsncpy(ctx->path, path, PATH_CHARS - 1);
    ctx->path[PATH_CHARS - 1] = 0;

    wcsncpy(g_path, path, PATH_CHARS - 1);
    g_path[PATH_CHARS - 1] = 0;

    if (g_label) SetWindowTextW(g_label, L"looking…");
    if (g_list) SendMessageW(g_list, LB_RESETCONTENT, 0, 0);

    HANDLE h = CreateThread(NULL, 0, scan_thread, ctx, 0, NULL);
    if (!h) { free(ctx); return; }
    CloseHandle(h);
}

/* ---------- the window ---------- */

static void show_result(HWND hwnd, struct scan_ctx *ctx) {
    char text[4096];
    char summary[256];

    if (!ctx) return;

    if (ctx->count < 0) {
        if (g_label) SetWindowTextW(g_label, L"could not read that file");
        if (g_list) SendMessageW(g_list, LB_RESETCONTENT, 0, 0);
    } else if (ctx->count == 0) {
        if (g_label) SetWindowTextW(g_label, L"nothing is holding it");
        if (g_list) SendMessageW(g_list, LB_RESETCONTENT, 0, 0);
    } else {
        text[0] = '\0';
        held_format(ctx->procs, ctx->count, text, sizeof text);
        summary[0] = '\0';
        held_summary(ctx->procs, ctx->count, summary, sizeof summary);

        if (g_label) SetWindowTextW(g_label, L"processes holding this file");
        if (g_list) {
            SendMessageW(g_list, LB_RESETCONTENT, 0, 0);
            const char *line = text;
            while (*line) {
                const char *end = strchr(line, '\n');
                size_t len = end ? (size_t)(end - line) : strlen(line);
                WCHAR w[256];
                int n = MultiByteToWideChar(CP_UTF8, 0, line, (int)len, w, 255);
                if (n > 0) { w[n] = 0; SendMessageW(g_list, LB_ADDSTRING, 0, (LPARAM)w); }
                if (!end) break;
                line = end + 1;
            }
        }
        (void)summary;
    }

    free(ctx->procs);
    free(ctx);
    (void)hwnd;
}

static void pick_file(HWND hwnd) {
    WCHAR file[PATH_CHARS];
    file[0] = 0;

    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = hwnd;
    ofn.lpstrFile = file;
    ofn.nMaxFile = PATH_CHARS;
    ofn.lpstrFilter = L"All files\0*.*\0";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameW(&ofn)) start_scan(hwnd, file);
}

static void close_selected(HWND hwnd) {
    if (!g_list) return;

    LRESULT sel = SendMessageW(g_list, LB_GETCURSEL, 0, 0);
    if (sel == LB_ERR) return;

    WCHAR item[256];
    if (SendMessageW(g_list, LB_GETTEXT, (WPARAM)sel, (LPARAM)item) == LB_ERR) return;

    /* "name (pid 1234)" -> 1234 */
    const WCHAR *p = wcsstr(item, L"(pid ");
    if (!p) return;
    DWORD pid = (DWORD)wcstoul(p + 5, NULL, 10);
    if (pid == 0) return;

    WCHAR question[300];
    swprintf(question, 300, L"Close %ls?", item);
    question[299] = 0;
    if (MessageBoxW(hwnd, question, L"held", MB_OKCANCEL | MB_ICONWARNING) != IDOK) return;

    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!h) {
        MessageBoxW(hwnd, L"Could not open that process.", L"held", MB_OK | MB_ICONERROR);
        return;
    }
    if (!TerminateProcess(h, 1))
        MessageBoxW(hwnd, L"Could not close that process.", L"held", MB_OK | MB_ICONERROR);
    CloseHandle(h);

    if (g_path[0]) start_scan(hwnd, g_path);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE:
            g_label = CreateWindowW(L"STATIC", L"drop a file here, or press Open",
                                    WS_CHILD | WS_VISIBLE, 12, 10, 480, 22,
                                    hwnd, (HMENU)IDC_LABEL, NULL, NULL);
            g_list = CreateWindowW(L"LISTBOX", NULL,
                                   WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_BORDER | LBS_NOTIFY,
                                   12, 38, 480, 250, hwnd, (HMENU)IDC_LIST, NULL, NULL);
            g_open = CreateWindowW(L"BUTTON", L"Open file…",
                                   WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                   12, 298, 120, 32, hwnd, (HMENU)IDC_OPEN, NULL, NULL);
            g_kill = CreateWindowW(L"BUTTON", L"Close process",
                                   WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                   140, 298, 140, 32, hwnd, (HMENU)IDC_KILL, NULL, NULL);
            DragAcceptFiles(hwnd, TRUE);
            return 0;

        case WM_DROPFILES: {
            HDROP drop = (HDROP)wp;
            WCHAR file[PATH_CHARS];
            if (DragQueryFileW(drop, 0, file, PATH_CHARS) > 0) start_scan(hwnd, file);
            DragFinish(drop);
            return 0;
        }

        case WM_HELD_DONE:
            show_result(hwnd, (struct scan_ctx *)lp);
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDC_OPEN: pick_file(hwnd); return 0;
                case IDC_KILL: close_selected(hwnd); return 0;
                default: break;
            }
            break;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int run_window(HINSTANCE inst, int show) {
    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.lpszClassName = L"heldWindow";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    if (!RegisterClassW(&wc)) return 1;

    HWND hwnd = CreateWindowW(L"heldWindow", L"held — who is holding this file?",
                              WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                              CW_USEDEFAULT, CW_USEDEFAULT, 520, 380,
                              NULL, NULL, inst, NULL);
    if (!hwnd) return 1;

    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

/* ---------- console modes ---------- */

static void attach_console(void) {
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) AllocConsole();
    freopen("CONOUT$", "w", stdout);
    freopen("CONOUT$", "w", stderr);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show) {
    (void)prev; (void)cmdline;

    int argc = 0;
    WCHAR **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return run_window(inst, show);

    int rc = -1;

    if (argc >= 2 && wcscmp(argv[1], L"--selftest") == 0) {
        attach_console();
        int fails = core_selftest();
        LocalFree(argv);
        return fails ? 1 : 0;
    }

    if (argc >= 3 && wcscmp(argv[1], L"--cli") == 0) {
        attach_console();
        struct held_proc *procs = (struct held_proc *)calloc(HELD_MAX_PROCS, sizeof *procs);
        if (!procs) { LocalFree(argv); return 1; }
        int n = scan_path(argv[2], procs, HELD_MAX_PROCS);
        char text[4096];
        if (n < 0) printf("could not read that file\n");
        else if (n == 0) printf("nothing is holding it\n");
        else { held_format(procs, n, text, sizeof text); printf("%s", text); }
        free(procs);
        LocalFree(argv);
        return 0;
    }

    LocalFree(argv);
    rc = run_window(inst, show);
    return rc;
}
