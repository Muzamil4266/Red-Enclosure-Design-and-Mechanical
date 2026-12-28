// Flatten Local storage files by size (Windows). View only; changes happen only on Delete / rename.
// MSVC : cl /std:c++17 /EHsc /O2 /utf-8 /DUNICODE /D_UNICODE flatten.cpp /link /SUBSYSTEM:WINDOWS
// MinGW: g++ -std=c++17 -O2 -municode -mwindows -static flatten.cpp -o flatten.exe -lcomctl32 -lole32 -lshell32 -lshlwapi -luuid
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <atomic>
#include <cwctype>
#include <string>
#include <thread>
#include <vector>
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "advapi32.lib")

struct Item { std::wstring path; unsigned long long size; bool on = false; };
enum { ID_ADD = 1, ID_CLEAR, ID_SCAN, ID_ALL, ID_RENAME, ID_DELETE, ID_REVEAL };
const UINT WM_DONE = WM_APP + 1;

static HWND g_win, g_list, g_min, g_folders, g_status, g_btn[7], g_scan;
static HFONT g_font, g_big;
static int g_dpi = 96, g_tick = 0;
static int S(int v) { return MulDiv(v, g_dpi, 96); }
static void updateButtons();
static std::vector<std::wstring> g_roots;
static std::vector<Item> g_items;
static std::thread g_worker;
static std::atomic<bool> g_stop{false};
static std::atomic<size_t> g_seen{0};
static bool g_busy = false;

static std::wstring lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}
static std::wstring longPath(const std::wstring& p) {
    return p.size() > 2 && p[1] == L':' ? L"\\\\?\\" + p : p;
}

// System locations. Checked for every folder, including the ones the user picked.
static bool isProtected(std::wstring p) {
    p = lower(p);
    if (p.empty()) return true;
    if (p.back() != L'\\') p += L'\\';

    for (const wchar_t* var : {L"SystemRoot", L"ProgramFiles", L"ProgramFiles(x86)", L"ProgramW6432", L"ProgramData"}) {
        wchar_t buf[MAX_PATH];
        DWORD n = GetEnvironmentVariableW(var, buf, MAX_PATH);
        if (n && n < MAX_PATH && p.rfind(lower(buf) + L"\\", 0) == 0) return true;
    }
    if (p.size() > 3 && p[1] == L':') {  // top folders of any drive
        std::wstring top = p.substr(3, p.find(L'\\', 3) - 3);
        for (const wchar_t* n : {L"windows", L"windows.old", L"program files", L"program files (x86)", L"programdata",
                                 L"$recycle.bin", L"system volume information", L"recovery", L"boot", L"efi",
                                 L"$winreagent", L"$windows.~bt", L"$windows.~ws", L"config.msi", L"msocache", L"perflogs"})
            if (top == n) return true;
        if (top == L"users" && p.find(L"\\appdata\\") != std::wstring::npos) return true;
    }
    return false;
}

static void walk(const std::vector<std::wstring>& roots, unsigned long long minBytes) {
    auto* out = new std::vector<Item>();
    size_t skipped = 0;
    std::vector<std::wstring> todo = roots;
    while (!todo.empty() && !g_stop) {
        std::wstring dir = todo.back();
        todo.pop_back();
        if (isProtected(dir)) continue;
        if (dir.back() != L'\\') dir += L'\\';

        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileExW(longPath(dir + L"*").c_str(), FindExInfoBasic, &f,
                                    FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) { ++skipped; continue; }
        do {
            std::wstring name = f.cFileName;
            if (name == L"." || name == L"..") continue;
            DWORD a = f.dwFileAttributes;
            // links and junctions would loop or leak into system folders (OneDrive folders still pass)
            if ((a & FILE_ATTRIBUTE_REPARSE_POINT) && IsReparseTagNameSurrogate(f.dwReserved0)) continue;
            if (a & FILE_ATTRIBUTE_DIRECTORY) { todo.push_back(dir + name); continue; }
            // system files, and cloud-only files (0x400000) that use no disk space
            if (a & (FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_OFFLINE | 0x400000)) continue;
            if (lower(name).rfind(L"ntuser", 0) == 0) continue;
            unsigned long long size = ((unsigned long long)f.nFileSizeHigh << 32) | f.nFileSizeLow;
            ++g_seen;
            if (size >= minBytes) out->push_back({dir + name, size});
        } while (!g_stop && FindNextFileW(h, &f));
        FindClose(h);
    }
    // largest first; overlapping picked folders must not list a file twice
    std::sort(out->begin(), out->end(), [](const Item& a, const Item& b) {
        return a.size != b.size ? a.size > b.size : _wcsicmp(a.path.c_str(), b.path.c_str()) < 0;
    });
    out->erase(std::unique(out->begin(), out->end(), [](const Item& a, const Item& b) {
        return _wcsicmp(a.path.c_str(), b.path.c_str()) == 0;
    }), out->end());
    if (!PostMessageW(g_win, WM_DONE, skipped, (LPARAM)out)) delete out;
}

static std::wstring sizeText(unsigned long long n) {
    wchar_t buf[32];
    StrFormatByteSizeW((LONGLONG)n, buf, 32);
    return buf;
}

static void showItems(const std::wstring& note) {
    unsigned long long total = 0;
    for (auto& i : g_items) total += i.size;
    ListView_SetItemCountEx(g_list, (int)g_items.size(), 0);
    InvalidateRect(g_list, nullptr, TRUE);
    SetWindowTextW(g_status, (std::to_wstring(g_items.size()) + L" files, " + sizeText(total) + note).c_str());
    updateButtons();
}

static int checkedCount() {
    return (int)std::count_if(g_items.begin(), g_items.end(), [](const Item& i) { return i.on; });
}
static void updateButtons() {
    int n = checkedCount();
    for (int id : {ID_ADD, ID_CLEAR, ID_SCAN, ID_REVEAL}) EnableWindow(g_btn[id - 1], !g_busy);
    EnableWindow(g_btn[ID_ALL - 1], !g_busy && !g_items.empty());
    EnableWindow(g_btn[ID_RENAME - 1], !g_busy && n == 1);  // one file only
    EnableWindow(g_btn[ID_DELETE - 1], !g_busy && n);
    SetWindowTextW(g_btn[ID_DELETE - 1], n ? (L"Delete (" + std::to_wstring(n) + L")").c_str() : L"Delete");
    for (HWND b : g_btn) InvalidateRect(b, nullptr, TRUE);
}
static void setBusy(bool busy) { g_busy = busy; updateButtons(); }

// classic "Scanning" box in the centre of the screen
static LRESULT CALLBACK scanProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_CLOSE || (m == WM_COMMAND && HIWORD(wp) == BN_CLICKED)) { g_stop = true; return 0; }
    if (m == WM_TIMER) { g_tick += S(8); InvalidateRect(w, nullptr, TRUE); return 0; }
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, g_big);
        RECT t = {0, S(18), S(440), S(58)};
        DrawTextW(dc, L"Scanning, please wait...", -1, &t, DT_CENTER);
        SelectObject(dc, g_font);
        RECT c = {0, S(64), S(440), S(88)};
        std::wstring n = std::to_wstring(g_seen.load()) + L" files checked";
        DrawTextW(dc, n.c_str(), -1, &c, DT_CENTER);
        RECT bar = {S(30), S(98), S(410), S(116)};
        FillRect(dc, &bar, (HBRUSH)GetStockObject(LTGRAY_BRUSH));
        int x = S(30) + g_tick % S(380);
        RECT run = {x, S(98), std::min(x + S(90), (int)bar.right), S(116)};
        HBRUSH orange = CreateSolidBrush(RGB(230, 126, 34));
        FillRect(dc, &run, orange);
        DeleteObject(orange);
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static void startScan() {
    if (g_busy || g_roots.empty()) return;
    wchar_t buf[16];
    GetWindowTextW(g_min, buf, 16);
    unsigned long long minBytes = wcstoull(buf, nullptr, 10) * 1048576ULL;
    if (g_worker.joinable()) g_worker.join();
    g_items.clear();
    g_seen = 0;
    g_stop = false;
    g_busy = true;
    showItems(L"");
    RECT a;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &a, 0);
    RECT r = {0, 0, S(440), S(176)};
    AdjustWindowRect(&r, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE);
    int cw = r.right - r.left, ch = r.bottom - r.top;
    g_scan = CreateWindowExW(WS_EX_DLGMODALFRAME, L"RedScan", L"Scanning", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                             (a.left + a.right - cw) / 2, (a.top + a.bottom - ch) / 2, cw, ch, g_win, nullptr, nullptr, nullptr);
    HWND cancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE, S(170), S(132), S(100), S(30),
                                  g_scan, nullptr, nullptr, nullptr);
    SendMessageW(cancel, WM_SETFONT, (WPARAM)g_font, TRUE);
    SetTimer(g_scan, 1, 40, nullptr);
    EnableWindow(g_win, FALSE);
    g_worker = std::thread(walk, g_roots, minBytes);
}

static void pickFolders() {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(L"Pick folder(s) to inspect (Ctrl+click for several)");
    IShellItemArray* arr = nullptr;
    if (SUCCEEDED(dlg->Show(g_win)) && SUCCEEDED(dlg->GetResults(&arr))) {
        DWORD n = 0;
        arr->GetCount(&n);
        for (DWORD i = 0; i < n; ++i) {
            IShellItem* it = nullptr;
            PWSTR path = nullptr;
            if (SUCCEEDED(arr->GetItemAt(i, &it))) {
                if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                    g_roots.push_back(path);
                    CoTaskMemFree(path);
                }
                it->Release();
            }
        }
        arr->Release();
    }
    dlg->Release();
    std::wstring text;
    for (auto& r : g_roots) text += (text.empty() ? L"" : L"  |  ") + r;
    SetWindowTextW(g_folders, text.empty() ? L"No folder picked" : text.c_str());
}

// Refuses anything Windows would remove for good instead of recycling.
static bool fitsBin(const std::wstring& path, unsigned long long size, unsigned long long used[26]) {
    wchar_t vol[MAX_PATH], guid[64];
    if (path.size() >= MAX_PATH || !GetVolumePathNameW(path.c_str(), vol, MAX_PATH)) return false;
    if (GetDriveTypeW(vol) != DRIVE_FIXED || !GetVolumeNameForVolumeMountPointW(vol, guid, 64)) return false;
    std::wstring g = guid;  // \\?\Volume{id}\ .
    size_t a = g.find(L'{'), b = g.find(L'}');
    if (a == std::wstring::npos || b == std::wstring::npos) return false;
    std::wstring key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\BitBucket\\Volume\\" + g.substr(a, b - a + 1);
    DWORD nuke = 0, mb = 0, len = sizeof(DWORD);
    RegGetValueW(HKEY_CURRENT_USER, key.c_str(), L"NukeOnDelete", RRF_RT_REG_DWORD, nullptr, &nuke, &len);
    len = sizeof(DWORD);
    RegGetValueW(HKEY_CURRENT_USER, key.c_str(), L"MaxCapacity", RRF_RT_REG_DWORD, nullptr, &mb, &len);
    ULARGE_INTEGER total = {};
    GetDiskFreeSpaceExW(vol, nullptr, &total, nullptr);
    unsigned long long cap = mb ? mb * 1048576ULL : total.QuadPart / 20;
    unsigned long long& sum = used[(towupper(path[0]) - L'A') % 26];
    if (nuke || sum + size > cap) return false;
    sum += size;
    return true;
}

struct Sink : IFileOperationProgressSink {  // blocks any delete that would not use the bin
    STDMETHODIMP QueryInterface(REFIID id, void** p) override {
        if (id == IID_IUnknown || id == IID_IFileOperationProgressSink) { *p = this; return S_OK; }
        *p = nullptr; return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 1; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP PreDeleteItem(DWORD f, IShellItem*) override { return (f & TSF_DELETE_RECYCLE_IF_POSSIBLE) ? S_OK : E_ABORT; }
    STDMETHODIMP StartOperations() override { return S_OK; }
    STDMETHODIMP FinishOperations(HRESULT) override { return S_OK; }
    STDMETHODIMP PreRenameItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    STDMETHODIMP PostRenameItem(DWORD, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    STDMETHODIMP PreMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    STDMETHODIMP PostMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    STDMETHODIMP PreCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    STDMETHODIMP PostCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    STDMETHODIMP PostDeleteItem(DWORD, IShellItem*, HRESULT, IShellItem*) override { return S_OK; }
    STDMETHODIMP PreNewItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    STDMETHODIMP PostNewItem(DWORD, IShellItem*, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem*) override { return S_OK; }
    STDMETHODIMP UpdateProgress(UINT, UINT) override { return S_OK; }
    STDMETHODIMP ResetTimer() override { return S_OK; }
    STDMETHODIMP PauseTimer() override { return S_OK; }
    STDMETHODIMP ResumeTimer() override { return S_OK; }
};

static void deleteChecked() {
    int n = checkedCount();
    std::wstring q = L"Move " + std::to_wstring(n) + L" file(s) to Recycle Bin?";
    if (!n || MessageBoxW(g_win, q.c_str(), L"Delete", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    IFileOperation* op = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&op)))) return;
    op->SetOperationFlags(FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOFX_RECYCLEONDELETE);
    op->SetOwnerWindow(g_win);
    unsigned long long used[26] = {};
    int refused = 0;
    Sink sink;
    for (auto& i : g_items) {
        if (!i.on) continue;
        IShellItem* item = nullptr;
        if (fitsBin(i.path, i.size, used) && SUCCEEDED(SHCreateItemFromParsingName(i.path.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
            op->DeleteItem(item, &sink);
            item->Release();
        } else ++refused;
    }
    op->PerformOperations();
    op->Release();
    g_items.erase(std::remove_if(g_items.begin(), g_items.end(), [](const Item& i) {
        return GetFileAttributesW(longPath(i.path).c_str()) == INVALID_FILE_ATTRIBUTES;
    }), g_items.end());
    showItems(L"");
    if (refused) MessageBoxW(g_win, (std::to_wstring(refused) + L" file(s) kept: they cannot go to the Recycle Bin "
                             L"(too big, USB or network drive, or bin turned off).").c_str(), L"Not deleted", MB_ICONINFORMATION);
}

static void renameTicked() {
    if (checkedCount() != 1) return;
    int i = (int)(std::find_if(g_items.begin(), g_items.end(), [](const Item& f) { return f.on; }) - g_items.begin());
    SetFocus(g_list);
    ListView_EnsureVisible(g_list, i, FALSE);
    ListView_EditLabel(g_list, i);
}
static void toggle(int i) {
    if (i < 0 || i >= (int)g_items.size()) return;
    g_items[i].on = !g_items[i].on;
    ListView_RedrawItems(g_list, i, i);
    updateButtons();
}

static void reveal() {
    // ticked file first, otherwise the highlighted row
    auto t = std::find_if(g_items.begin(), g_items.end(), [](const Item& f) { return f.on; });
    int i = t != g_items.end() ? (int)(t - g_items.begin()) : ListView_GetNextItem(g_list, -1, LVNI_SELECTED);
    if (i < 0) {
        MessageBoxW(g_win, L"Tick or click a file first.", L"Show in Explorer", MB_ICONINFORMATION);
        return;
    }
    PIDLIST_ABSOLUTE id = ILCreateFromPathW(g_items[i].path.c_str());
    if (!id || FAILED(SHOpenFolderAndSelectItems(id, 0, nullptr, 0)))
        MessageBoxW(g_win, L"Cannot open this location.", L"Show in Explorer", MB_ICONERROR);
    if (id) ILFree(id);
}

static HWND make(const wchar_t* cls, const wchar_t* text, DWORD style, int id = 0) {
    HWND h = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, g_win,
                             (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE);
    return h;
}
static void place(HWND h, int x, int y, int w, int ht) { MoveWindow(h, x, y, w, ht, TRUE); }

static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    static HBRUSH noteBrush = CreateSolidBrush(RGB(255, 243, 224));
    switch (m) {
    case WM_CREATE: {
        g_win = w;
        const wchar_t* names[] = {L"Add folders", L"Clear Screen", L"Scan", L"Select all / none", L"Rename", L"Delete", L"Show in Explorer"};
        for (int i = 0; i < 7; ++i) g_btn[i] = make(L"BUTTON", names[i], BS_OWNERDRAW, ID_ADD + i);
        SendMessageW(make(L"STATIC", L"Flatten Local storage files by size", 0, 102), WM_SETFONT, (WPARAM)g_big, TRUE);
        make(L"STATIC", L"Flatten Local Storage by Size lets you see every file in your PC folders as a single list, from whichever "
             L"folder you pick. Files from any folder \x2014 no matter how deeply nested \x2014 are gathered together and sorted by size, "
             L"with the largest at the top and the smallest at the bottom. This makes it easy to find and delete large files "
             L"directly, instead of opening each folder one by one. You can also rename files from here if you want.", 0, 103);
        make(L"STATIC", L"Min MB:", 0, 100);
        g_min = make(L"EDIT", L"100", WS_BORDER | ES_NUMBER, 101);
        SendMessageW(g_min, EM_SETLIMITTEXT, 7, 0);
        g_folders = make(L"STATIC", L"No folder picked", SS_PATHELLIPSIS);
        g_status = make(L"STATIC", L"Pick folders, then Scan. 0 MB = all files.", 0);
        g_list = make(WC_LISTVIEWW, L"", LVS_REPORT | LVS_OWNERDATA | LVS_EDITLABELS | WS_BORDER);
        ListView_SetExtendedListViewStyle(g_list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
        ListView_SetCallbackMask(g_list, LVIS_STATEIMAGEMASK);
        const wchar_t* cols[] = {L"Name", L"Size", L"Folder"};
        int widths[] = {360, 110, 600};
        for (int i = 0; i < 3; ++i) {
            LVCOLUMNW c = {LVCF_TEXT | LVCF_WIDTH};
            c.pszText = (LPWSTR)cols[i];
            c.cx = S(widths[i]);
            ListView_InsertColumn(g_list, i, &c);
        }
        updateButtons();
        return 0;
    }
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), m16 = S(16), full = W - S(32);
        place(GetDlgItem(w, 102), m16, S(10), full, S(34));
        // measure the note so every line shows, then push the rest down
        HWND note = GetDlgItem(w, 103);
        wchar_t text[1024];
        GetWindowTextW(note, text, 1024);
        HDC dc = GetDC(note);
        HGDIOBJ old = SelectObject(dc, g_font);
        RECT need = {0, 0, full, 0};
        DrawTextW(dc, text, -1, &need, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        ReleaseDC(note, dc);
        int noteH = need.bottom + S(6), d = noteH - S(66);
        place(note, m16, S(48), full, noteH);
        place(g_btn[0], m16, S(124) + d, S(120), S(34));
        place(g_btn[1], S(144), S(124) + d, S(120), S(34));
        place(GetDlgItem(w, 100), S(280), S(130) + d, S(62), S(24));
        place(g_min, S(344), S(128) + d, S(80), S(26));
        place(g_btn[2], S(436), S(124) + d, S(120), S(34));
        place(g_folders, m16, S(166) + d, full, S(22));
        place(g_list, m16, S(192) + d, full, H - S(276) - d);
        place(g_btn[3], m16, H - S(74), S(150), S(34));
        place(g_btn[4], S(174), H - S(74), S(100), S(34));
        place(g_btn[5], S(282), H - S(74), S(120), S(34));
        place(g_btn[6], S(410), H - S(74), S(150), S(34));
        place(g_status, m16, H - S(30), full, S(24));
        // repaint children too, or old text stays on screen after a resize
        RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        return 0;
    }
    case WM_GETMINMAXINFO: {  // maximize keeps the top 20% free for the main program
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi);
        RECT a = mi.rcWork;
        int top = (a.bottom - a.top) / 5;
        int edge = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);  // hidden border
        auto* mm = (MINMAXINFO*)lp;
        mm->ptMaxPosition = {a.left - mi.rcMonitor.left - edge, a.top - mi.rcMonitor.top + top};
        mm->ptMaxSize = {a.right - a.left + 2 * edge, a.bottom - a.top - top + edge};
        mm->ptMaxTrackSize = mm->ptMaxSize;  // dragging the border cannot cover it either
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        bool note = GetDlgCtrlID((HWND)lp) == 103;
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)(note ? noteBrush : (HBRUSH)GetStockObject(WHITE_BRUSH));
    }
    case WM_DRAWITEM: {
        auto* d = (DRAWITEMSTRUCT*)lp;
        bool off = d->itemState & ODS_DISABLED;
        COLORREF back = off ? RGB(235, 235, 235) : d->CtlID == ID_SCAN ? RGB(230, 126, 34)
                      : d->CtlID == ID_DELETE ? RGB(192, 57, 43) : RGB(52, 73, 94);
        HBRUSH b = CreateSolidBrush(back);
        FillRect(d->hDC, &d->rcItem, b);
        DeleteObject(b);
        wchar_t text[64];
        GetWindowTextW(d->hwndItem, text, 64);
        SetBkMode(d->hDC, TRANSPARENT);
        SetTextColor(d->hDC, off ? RGB(150, 150, 150) : RGB(255, 255, 255));
        DrawTextW(d->hDC, text, -1, &d->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return TRUE;
    }
    case WM_COMMAND:
        if (HIWORD(wp) != BN_CLICKED || g_busy) return 0;
        switch (LOWORD(wp)) {
        case ID_ADD: pickFolders(); break;
        case ID_CLEAR: g_roots.clear(); g_items.clear(); showItems(L"");
                       SetWindowTextW(g_folders, L"No folder picked"); break;
        case ID_SCAN: startScan(); break;
        case ID_ALL: {
            bool on = checkedCount() < (int)g_items.size();
            for (auto& i : g_items) i.on = on;
            InvalidateRect(g_list, nullptr, TRUE);
            updateButtons();
            break;
        }
        case ID_RENAME: renameTicked(); break;
        case ID_DELETE: deleteChecked(); break;
        case ID_REVEAL: reveal(); break;
        }
        return 0;
    case WM_DONE: {
        auto* res = (std::vector<Item>*)lp;
        g_items.swap(*res);
        delete res;
        EnableWindow(w, TRUE);
        DestroyWindow(g_scan);
        setBusy(false);
        std::wstring note = g_stop ? L"  (cancelled, list is partial)" : L"";
        if (wp) note += L"  (" + std::to_wstring(wp) + L" folders could not be read)";
        showItems(note);
        return 0;
    }
    case WM_NOTIFY: {
        NMHDR* n = (NMHDR*)lp;
        if (n->hwndFrom != g_list) break;
        if (n->code == LVN_GETDISPINFOW) {
            LVITEMW& it = ((NMLVDISPINFOW*)lp)->item;
            if (it.iItem < 0 || it.iItem >= (int)g_items.size()) return 0;
            const Item& f = g_items[it.iItem];
            if (it.mask & LVIF_STATE) {
                it.stateMask |= LVIS_STATEIMAGEMASK;
                it.state = (it.state & ~LVIS_STATEIMAGEMASK) | INDEXTOSTATEIMAGEMASK(f.on ? 2 : 1);
            }
            if (it.mask & LVIF_TEXT) {
                size_t cut = f.path.find_last_of(L'\\');
                std::wstring s = it.iSubItem == 0 ? f.path.substr(cut + 1)
                               : it.iSubItem == 1 ? sizeText(f.size) : f.path.substr(0, cut);
                lstrcpynW(it.pszText, s.c_str(), it.cchTextMax);
            }
        } else if (n->code == NM_CLICK || n->code == NM_DBLCLK) {
            LVHITTESTINFO h = {};
            h.pt = ((NMITEMACTIVATE*)lp)->ptAction;
            ListView_HitTest(g_list, &h);
            if (h.flags & LVHT_ONITEMSTATEICON) toggle(h.iItem);
            else if (n->code == NM_DBLCLK) reveal();
        } else if (n->code == LVN_KEYDOWN) {
            if (((NMLVKEYDOWN*)lp)->wVKey == VK_SPACE) toggle(ListView_GetNextItem(g_list, -1, LVNI_FOCUSED));
        } else if (n->code == LVN_ENDLABELEDITW) {
            LVITEMW& it = ((NMLVDISPINFOW*)lp)->item;
            if (!it.pszText) return FALSE;  // Esc
            std::wstring& old = g_items[it.iItem].path;
            std::wstring to = old.substr(0, old.find_last_of(L'\\') + 1) + it.pszText;
            if (!*it.pszText || wcspbrk(it.pszText, L"\\/") || !MoveFileW(longPath(old).c_str(), longPath(to).c_str()))
                MessageBoxW(w, L"Cannot rename.", L"Rename", MB_ICONERROR);
            else old = to;
            InvalidateRect(g_list, nullptr, TRUE);
            return FALSE;
        }
        return 0;
    }
    case WM_DESTROY:
        g_stop = true;
        if (g_worker.joinable()) g_worker.join();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static HFONT font(int size, int weight) {
    return CreateFontW(-S(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    SetProcessDPIAware();
    HDC screen = GetDC(nullptr);
    g_dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    g_font = font(15, FW_NORMAL);
    g_big = font(23, FW_BOLD);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX cc = {sizeof(cc), ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&cc);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    wc.lpszClassName = L"RedFlatten";
    RegisterClassW(&wc);
    wc.lpfnWndProc = scanProc;
    wc.lpszClassName = L"RedScan";
    RegisterClassW(&wc);
    RECT a;  // 70% of the screen's width and height, centred
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &a, 0);
    int W = (a.right - a.left) * 7 / 10, H = (a.bottom - a.top) * 7 / 10;
    CreateWindowExW(0, L"RedFlatten", L"Flatten Local storage files by size", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                    a.left + (a.right - a.left - W) / 2, a.top + (a.bottom - a.top - H) / 2, W, H,
                    nullptr, nullptr, inst, nullptr);
    ShowWindow(g_win, SW_SHOWNORMAL);
    UpdateWindow(g_win);
    pickFolders();  // ask for folders first
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return 0;
}
