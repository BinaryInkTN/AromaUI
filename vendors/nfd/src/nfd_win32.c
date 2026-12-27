/*
 * Windows backend for NFD using the Win32 common dialogs.
 *
 * Paths cross the NFD boundary as UTF-8 and are converted to UTF-16 for the
 * wide Win32 APIs, so non-ASCII folder and file names work.
 */

#ifndef _WIN32_WINNT
#  define _WIN32_WINNT 0x0600
#endif
#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <objbase.h>

#include "nfd_internal.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define NFD_WIN_PATH_CHARS 32768
#define NFD_WIN_FILTER_CHARS 4096
#define NFD_WIN_PATTERN_CHARS 2048

static wchar_t *nfd_win_from_utf8(const char *text)
{
    if (!text)
        return NULL;
    int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1,
                                     NULL, 0);
    if (needed <= 0)
        needed = MultiByteToWideChar(CP_ACP, 0, text, -1, NULL, 0);
    if (needed <= 0)
        return NULL;
    wchar_t *out = (wchar_t *)malloc((size_t)needed * sizeof(wchar_t));
    if (!out)
        return NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, out,
                            needed) <= 0 &&
        MultiByteToWideChar(CP_ACP, 0, text, -1, out, needed) <= 0) {
        free(out);
        return NULL;
    }
    return out;
}

static char *nfd_win_to_utf8(const wchar_t *text)
{
    int needed = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
    if (needed <= 0)
        return NULL;
    char *out = (char *)malloc((size_t)needed);
    if (!out)
        return NULL;
    if (WideCharToMultiByte(CP_UTF8, 0, text, -1, out, needed, NULL, NULL) <=
        0) {
        free(out);
        return NULL;
    }
    return out;
}

static int nfd_win_wappend(wchar_t *dst, size_t cap, size_t *used,
                           const wchar_t *src)
{
    size_t len = wcslen(src);
    if (*used + len + 1 > cap)
        return 0;
    memcpy(dst + *used, src, (len + 1) * sizeof(wchar_t));
    *used += len;
    return 1;
}

static int nfd_win_wappend_utf8(wchar_t *dst, size_t cap, size_t *used,
                                const char *src)
{
    if (*used >= cap)
        return 0;
    int got = MultiByteToWideChar(CP_UTF8, 0, src, -1, dst + *used,
                                  (int)(cap - *used));
    if (got <= 0)
        got = MultiByteToWideChar(CP_ACP, 0, src, -1, dst + *used,
                                  (int)(cap - *used));
    if (got <= 0)
        return 0;
    *used += (size_t)(got - 1);
    return 1;
}

static void nfd_win_default_filter(wchar_t *filter, size_t cap)
{
    size_t used = 0;
    filter[0] = L'\0';
    if (!nfd_win_wappend(filter, cap, &used, L"All Files (*.*)") ||
        !nfd_win_wappend(filter, cap, &used, L"*.*")) {
        if (cap > 0)
            filter[0] = L'\0';
        return;
    }
    if (used + 1 < cap) {
        filter[used] = L'\0';
        filter[used + 1] = L'\0';
    }
}

static int nfd_win_make_pattern(const char *token, size_t len, wchar_t *out,
                                size_t out_cap)
{
    while (len > 0 && (token[0] == ' ' || token[0] == '\t')) {
        ++token;
        --len;
    }
    while (len > 0 && (token[len - 1] == ' ' || token[len - 1] == '\t'))
        --len;
    if (len == 0)
        return 0;

    char pattern[160];
    size_t used = 0;
    if (len >= 2 && token[0] == '*' && token[1] == '.') {
        if (len >= sizeof(pattern))
            len = sizeof(pattern) - 1;
        memcpy(pattern, token, len);
        used = len;
    } else if (token[0] == '*' || memchr(token, '*', len) ||
               memchr(token, '?', len)) {
        if (len >= sizeof(pattern))
            len = sizeof(pattern) - 1;
        memcpy(pattern, token, len);
        used = len;
    } else {
        const char *prefix = token[0] == '.' ? "*" : "*.";
        size_t plen = strlen(prefix);
        if (plen + len >= sizeof(pattern))
            len = sizeof(pattern) - plen - 1;
        memcpy(pattern, prefix, plen);
        memcpy(pattern + plen, token, len);
        used = plen + len;
    }
    pattern[used] = '\0';

    int got = MultiByteToWideChar(CP_UTF8, 0, pattern, -1, out, (int)out_cap);
    if (got <= 0)
        got = MultiByteToWideChar(CP_ACP, 0, pattern, -1, out, (int)out_cap);
    return got > 0 ? 1 : 0;
}

static void nfd_win_build_filter(const char *filterlist, wchar_t *filter,
                                 size_t cap)
{
    size_t used = 0;
    filter[0] = L'\0';
    int added = 0;

    if (filterlist && filterlist[0]) {
        const char *cursor = filterlist;
        while (*cursor) {
            const char *group_end = strchr(cursor, ';');
            if (!group_end)
                group_end = cursor + strlen(cursor);
            const char *group_start = cursor;
            cursor = *group_end ? group_end + 1 : group_end;

            const char *colon = (const char *)memchr(group_start, ':',
                                                     (size_t)(group_end -
                                                              group_start));
            const char *name_start = group_start;
            size_t name_len = (size_t)(group_end - group_start);
            const char *ext_start = group_start;
            size_t ext_len = name_len;
            if (colon) {
                name_len = (size_t)(colon - group_start);
                ext_start = colon + 1;
                ext_len = (size_t)(group_end - ext_start);
            }
            while (name_len > 0 &&
                   (name_start[0] == ' ' || name_start[0] == '\t')) {
                ++name_start;
                --name_len;
            }
            while (name_len > 0 && (name_start[name_len - 1] == ' ' ||
                                    name_start[name_len - 1] == '\t'))
                --name_len;

            wchar_t patterns[NFD_WIN_PATTERN_CHARS];
            size_t pat_used = 0;
            patterns[0] = L'\0';
            int pat_added = 0;
            const char *p = ext_start;
            const char *ext_end = ext_start + ext_len;
            while (p <= ext_end) {
                const char *comma = (const char *)memchr(p, ',',
                                                        (size_t)(ext_end - p));
                const char *tok_end = comma ? comma : ext_end;
                wchar_t token[160];
                if (tok_end > p &&
                    nfd_win_make_pattern(p, (size_t)(tok_end - p), token,
                                          sizeof(token) / sizeof(token[0]))) {
                    if (pat_added &&
                        !nfd_win_wappend(patterns, sizeof(patterns) /
                                                       sizeof(patterns[0]),
                                         &pat_used, L";"))
                        pat_added = -1;
                    if (pat_added >= 0 &&
                        nfd_win_wappend(patterns, sizeof(patterns) /
                                                       sizeof(patterns[0]),
                                        &pat_used, token))
                        pat_added = 1;
                }
                if (!comma)
                    break;
                p = comma + 1;
            }

            if (pat_added > 0) {
                char name[128];
                if (name_len == 0) {
                    strcpy(name, "Files");
                } else {
                    if (name_len >= sizeof(name))
                        name_len = sizeof(name) - 1;
                    memcpy(name, name_start, name_len);
                    name[name_len] = '\0';
                }
                if (!nfd_win_wappend_utf8(filter, cap, &used, name))
                    break;
                if (used + 1 >= cap)
                    break;
                ++used; /* terminate the display-name string */
                if (!nfd_win_wappend(filter, cap, &used, patterns))
                    break;
                added = 1;
            }
            if (!*group_end)
                break;
        }
    }

    if (!added) {
        nfd_win_default_filter(filter, cap);
        return;
    }

    if (!nfd_win_wappend(filter, cap, &used, L"All Files (*.*)") ||
        !nfd_win_wappend(filter, cap, &used, L"*.*")) {
        nfd_win_default_filter(filter, cap);
        return;
    }
    if (used + 1 >= cap) {
        nfd_win_default_filter(filter, cap);
        return;
    }
    filter[used] = L'\0';
    filter[used + 1] = L'\0';
}

static int nfd_win_path_is_dir(const wchar_t *path)
{
    size_t len = wcslen(path);
    if (len > 0 && (path[len - 1] == L'\\' || path[len - 1] == L'/'))
        return 1;
    DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES &&
           (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static nfdresult_t nfd_win_file_dialog(int save, const char *title,
                                      const char *filterlist,
                                      const char *default_path,
                                      char **out_path)
{
    if (!out_path)
        return NFD_ERROR;
    *out_path = NULL;
    nfd_clear_error();

    wchar_t *wtitle = nfd_win_from_utf8(title);
    wchar_t *wdefault = nfd_win_from_utf8(default_path);
    wchar_t filter[NFD_WIN_FILTER_CHARS];
    wchar_t file[NFD_WIN_PATH_CHARS];
    file[0] = L'\0';
    nfd_win_build_filter(filterlist, filter,
                         sizeof(filter) / sizeof(filter[0]));

    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = file;
    ofn.nMaxFile = sizeof(file) / sizeof(file[0]);
    ofn.lpstrTitle = wtitle && wtitle[0] ? wtitle : NULL;

    if (wdefault && wdefault[0]) {
        if (nfd_win_path_is_dir(wdefault)) {
            ofn.lpstrInitialDir = wdefault;
        } else {
            wcsncpy(file, wdefault, ofn.nMaxFile - 1);
            file[ofn.nMaxFile - 1] = L'\0';
        }
    }

    if (save) {
        ofn.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST |
                    OFN_NOCHANGEDIR;
    } else {
        ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST |
                    OFN_NOCHANGEDIR;
    }

    BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    nfdresult_t result;
    if (!ok) {
        DWORD err = CommDlgExtendedError();
        if (err == 0) {
            result = NFD_CANCEL;
        } else {
            nfd_set_error("NFD: file dialog failed (error 0x%lx)",
                          (unsigned long)err);
            result = NFD_ERROR;
        }
    } else {
        char *utf8 = nfd_win_to_utf8(file);
        if (!utf8) {
            nfd_set_error("NFD: out of memory converting the selected path");
            result = NFD_ERROR;
        } else {
            *out_path = utf8;
            result = NFD_OKAY;
        }
    }

    free(wtitle);
    free(wdefault);
    return result;
}

static int CALLBACK nfd_win_browse_callback(HWND hwnd, UINT message,
                                            LPARAM lparam, LPARAM data)
{
    (void)lparam;
    if (message == BFFM_INITIALIZED && data != 0) {
        const wchar_t *initial = (const wchar_t *)(uintptr_t)data;
        if (initial && initial[0])
            SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, (LPARAM)initial);
    }
    return 0;
}

nfdresult_t NFD_OpenDialogWithTitle(const nfdchar_t *title,
                                    const nfdchar_t *filterlist,
                                    const nfdchar_t *default_path,
                                    nfdchar_t **out_path)
{
    return nfd_win_file_dialog(0, title, filterlist, default_path, out_path);
}

nfdresult_t NFD_SaveDialogWithTitle(const nfdchar_t *title,
                                    const nfdchar_t *filterlist,
                                    const nfdchar_t *default_path,
                                    nfdchar_t **out_path)
{
    return nfd_win_file_dialog(1, title, filterlist, default_path, out_path);
}

nfdresult_t NFD_PickFolderWithTitle(const nfdchar_t *title,
                                    const nfdchar_t *default_path,
                                    nfdchar_t **out_path)
{
    if (!out_path)
        return NFD_ERROR;
    *out_path = NULL;
    nfd_clear_error();

    wchar_t *wtitle = nfd_win_from_utf8(title);
    wchar_t *wdefault = nfd_win_from_utf8(default_path);

    int com_initialized = 0;
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(hr))
        com_initialized = 1;

    BROWSEINFOW bi;
    memset(&bi, 0, sizeof(bi));
    bi.hwndOwner = GetActiveWindow();
    bi.lpszTitle = wtitle && wtitle[0] ? wtitle : L"Select folder";
    bi.ulFlags = BIF_RETURNONLYFSDIRS;
    if (com_initialized)
        bi.ulFlags |= BIF_NEWDIALOGSTYLE;
    bi.lpfn = nfd_win_browse_callback;
    bi.lParam = wdefault && wdefault[0] ? (LPARAM)(uintptr_t)wdefault : 0;

    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    nfdresult_t result;
    if (!pidl) {
        result = NFD_CANCEL;
    } else {
        wchar_t path[NFD_WIN_PATH_CHARS];
        if (!SHGetPathFromIDListW(pidl, path)) {
            nfd_set_error("NFD: could not read the selected folder path");
            result = NFD_ERROR;
        } else {
            char *utf8 = nfd_win_to_utf8(path);
            if (!utf8) {
                nfd_set_error(
                    "NFD: out of memory converting the selected folder path");
                result = NFD_ERROR;
            } else {
                *out_path = utf8;
                result = NFD_OKAY;
            }
        }
        ILFree(pidl);
    }

    if (com_initialized)
        CoUninitialize();
    free(wtitle);
    free(wdefault);
    return result;
}

int NFD_IsAvailable(void)
{
    return 1;
}
