#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <objbase.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string>
#include <vector>
#include <thread>
#include "WebView2.h"
#include "embedded_assets.h"

#define WM_APP_JS (WM_APP + 1)

static HWND g_hwnd = nullptr;
static ICoreWebView2Controller* g_ctrl = nullptr;
static ICoreWebView2* g_wv = nullptr;
static std::wstring g_tempDir;
static std::wstring g_selfExe;
static bool g_isUninstall = false;
static bool g_lastFullUninstall = false;
static std::wstring g_uninstallDir;

static void PostJS(const std::wstring& js) {
    if (!g_hwnd) return;
    auto* p = new std::wstring(js);
    PostMessageW(g_hwnd, WM_APP_JS, 0, (LPARAM)p);
}

static std::wstring JsonEsc(const std::wstring& s) {
    std::wstring o;
    o.reserve(s.size() + 16);
    for (wchar_t c : s) {
        if (c == L'\\') o += L"\\\\";
        else if (c == L'"') o += L"\\\"";
        else if (c == L'\n') o += L"\\n";
        else if (c == L'\r') continue;
        else o += c;
    }
    return o;
}

static bool WriteBytes(const std::wstring& path, const unsigned char* data, unsigned int len) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = WriteFile(h, data, len, &wr, nullptr);
    CloseHandle(h);
    return ok && wr == len;
}

static bool FileExistsW(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static bool DirExistsW(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static void EnsureDirW(const std::wstring& p) {
    for (size_t i = 0; i < p.size(); i++) {
        if (p[i] == L'\\' || p[i] == L'/') {
            std::wstring sub = p.substr(0, i);
            if (sub.size() > 2) CreateDirectoryW(sub.c_str(), nullptr);
        }
    }
    CreateDirectoryW(p.c_str(), nullptr);
}

static std::wstring DetectManhuntDir() {
    std::wstring def = L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Manhunt";
    if (DirExistsW(def)) return def;
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", 0, KEY_READ, &hk) == ERROR_SUCCESS) {
        wchar_t buf[MAX_PATH] = {};
        DWORD sz = sizeof(buf);
        if (RegQueryValueExW(hk, L"InstallPath", nullptr, nullptr, (LPBYTE)buf, &sz) == ERROR_SUCCESS) {
            std::wstring p = std::wstring(buf) + L"\\steamapps\\common\\Manhunt";
            if (DirExistsW(p)) { RegCloseKey(hk); return p; }
        }
        RegCloseKey(hk);
    }
    std::wstring rstar = L"C:\\Program Files (x86)\\Rockstar Games\\Manhunt";
    if (DirExistsW(rstar)) return rstar;
    return def;
}

static bool ValidateUpgradeDir(const std::wstring& dir, std::wstring& outMsg) {
    if (!FileExistsW(dir + L"\\manhunt.exe")) {
        outMsg = L"\\u2717 manhunt.exe not found in selected folder";
        return false;
    }
    if (!DirExistsW(dir + L"\\_HDMod_Backup") && !FileExistsW(dir + L"\\scripts\\MHP.asi")) {
        outMsg = L"\\u2717 Manhunt HD Remaster v2.0.0.0 not detected (install v2.0.0.0 first)";
        return false;
    }
    outMsg = L"\\u2713 Manhunt HD Remaster v2.0.0.0 detected — ready to upgrade (~4 MB)";
    return true;
}

static void CheckDirAndNotify(const std::wstring& dir) {
    std::wstring msg;
    bool ok = ValidateUpgradeDir(dir, msg);
    PostJS(L"window.hostDirCheck(" + std::wstring(ok ? L"true" : L"false") + L",\"" + msg + L"\")");
}

static void BackupTree(const std::wstring& src, const std::wstring& bak) {
    if (!DirExistsW(src)) return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((src + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring s = src + L"\\" + fd.cFileName;
        std::wstring b = bak + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            BackupTree(s, b);
        } else if (!FileExistsW(b)) {
            EnsureDirW(bak);
            CopyFileW(s.c_str(), b.c_str(), FALSE);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void RestoreTree(const std::wstring& bak, const std::wstring& dst) {
    if (!DirExistsW(bak)) return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((bak + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring b = bak + L"\\" + fd.cFileName;
        std::wstring d = dst + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            EnsureDirW(d);
            RestoreTree(b, d);
            RemoveDirectoryW(b.c_str());
        } else {
            SetFileAttributesW(d.c_str(), FILE_ATTRIBUTE_NORMAL);
            CopyFileW(b.c_str(), d.c_str(), FALSE);
            DeleteFileW(b.c_str());
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void DeleteTreeW(const std::wstring& dir) {
    if (!DirExistsW(dir)) return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring p = dir + L"\\" + fd.cFileName;
        SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) DeleteTreeW(p);
        else DeleteFileW(p.c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    RemoveDirectoryW(dir.c_str());
}

static DWORD GetPEStubSize(const std::wstring& exePath) {
    HANDLE h = CreateFileW(exePath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD fileSz = GetFileSize(h, nullptr);
    IMAGE_DOS_HEADER dos = {};
    DWORD rd = 0;
    ReadFile(h, &dos, sizeof(dos), &rd, nullptr);
    if (dos.e_magic != IMAGE_DOS_SIGNATURE) { CloseHandle(h); return fileSz; }
    SetFilePointer(h, dos.e_lfanew, nullptr, FILE_BEGIN);
    IMAGE_NT_HEADERS32 nt = {};
    ReadFile(h, &nt, sizeof(nt), &rd, nullptr);
    DWORD maxEnd = dos.e_lfanew + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) + nt.FileHeader.SizeOfOptionalHeader;
    SetFilePointer(h, maxEnd, nullptr, FILE_BEGIN);
    for (WORD i = 0; i < nt.FileHeader.NumberOfSections; i++) {
        IMAGE_SECTION_HEADER sec = {};
        ReadFile(h, &sec, sizeof(sec), &rd, nullptr);
        DWORD end = sec.PointerToRawData + sec.SizeOfRawData;
        if (end > maxEnd) maxEnd = end;
    }
    CloseHandle(h);
    return maxEnd < fileSz ? maxEnd : fileSz;
}

static bool RunHiddenWait(const std::wstring& exe, const std::wstring& args, const std::wstring& cwd) {
    std::wstring cmd = L"\"" + exe + L"\" " + args;
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, cwd.c_str(), &si, &pi)) return false;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return code == 0;
}

static void BackupFileIfExists(const std::wstring& src, const std::wstring& dst) {
    if (!FileExistsW(src) || FileExistsW(dst)) return;
    size_t sl = dst.find_last_of(L"\\/");
    if (sl != std::wstring::npos) EnsureDirW(dst.substr(0, sl));
    CopyFileW(src.c_str(), dst.c_str(), FALSE);
}

static std::wstring FindManhuntDocSaves() {
    wchar_t buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, 0x0005 /* CSIDL_MYDOCUMENTS */, nullptr, 0, buf))) {
        std::wstring p = std::wstring(buf) + L"\\Manhunt User Files";
        if (DirExistsW(p)) return p;
    }
    wchar_t up[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"USERPROFILE", up, MAX_PATH)) {
        std::wstring p1 = std::wstring(up) + L"\\Documents\\Manhunt User Files";
        if (DirExistsW(p1)) return p1;
        std::wstring p2 = std::wstring(up) + L"\\OneDrive\\Documents\\Manhunt User Files";
        if (DirExistsW(p2)) return p2;
    }
    return L"";
}

static void RunInstallThread(std::wstring dir) {
    PostJS(L"window.hostProgress(5, \"[BACKUP] Backing up replaced v2.0.0.0 files to _HDMod_Backup_v21...\")");
    std::wstring bak = dir + L"\\_HDMod_Backup_v21";
    EnsureDirW(bak);
    if (FileExistsW(dir + L"\\dinput8.dll")) {
        BackupFileIfExists(dir + L"\\dinput8.dll", bak + L"\\dinput8.dll");
        HANDLE hm = CreateFileW((bak + L"\\.had_dinput8").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hm != INVALID_HANDLE_VALUE) CloseHandle(hm);
    }
    BackupFileIfExists(dir + L"\\scripts\\Manhunt.WidescreenFix.ini", bak + L"\\scripts\\Manhunt.WidescreenFix.ini");
    BackupFileIfExists(dir + L"\\scripts\\ManhuntHDRemasterPad.ini", bak + L"\\scripts\\ManhuntHDRemasterPad.ini");

    PostJS(L"window.hostProgress(20, \"[EXTRACT] Extracting v2.1.0.0 controller upgrade...\")");
    std::wstring sevenZ = g_tempDir + L"\\7zr.exe";
    WriteBytes(sevenZ, g_7zrExe, g_7zrExe_len);

    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
    HANDLE hRead = nullptr, hWrite = nullptr;
    CreatePipe(&hRead, &hWrite, &sa, 0);
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    std::wstring cmd = L"\"" + sevenZ + L"\" x \"" + g_selfExe + L"\" -o\"" + dir + L"\" -aoa -bsp1";
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi)) {
        CloseHandle(hRead); CloseHandle(hWrite);
        PostJS(L"window.hostDone(false, \"Failed to launch 7zr.exe\")");
        return;
    }
    CloseHandle(hWrite);

    char buf[512];
    DWORD rd = 0;
    int lastPct = 20;
    std::string acc;
    while (ReadFile(hRead, buf, sizeof(buf) - 1, &rd, nullptr) && rd > 0) {
        buf[rd] = 0;
        acc += buf;
        size_t pos;
        while ((pos = acc.find_first_of("\r\n")) != std::string::npos) {
            std::string line = acc.substr(0, pos);
            acc.erase(0, pos + 1);
            int pct = -1;
            const char* p = strchr(line.c_str(), '%');
            if (p && p > line.c_str()) {
                const char* d = p - 1;
                while (d > line.c_str() && isdigit((unsigned char)*(d - 1))) d--;
                pct = atoi(d);
            }
            if (pct >= 0 && pct <= 100) {
                int scaled = 20 + (pct * 70) / 100;
                if (scaled > lastPct) {
                    lastPct = scaled;
                    PostJS(L"window.hostProgress(" + std::to_wstring(scaled) + L", \"\")");
                }
            }
        }
    }
    CloseHandle(hRead);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);

    if (exitCode != 0) {
        PostJS(L"window.hostDone(false, \"Extraction failed (code " + std::to_wstring(exitCode) + L")\")");
        return;
    }

    if (FileExistsW(dir + L"\\scripts\\PluginMH.asi")) {
        std::wstring docSaves = FindManhuntDocSaves();
        if (!docSaves.empty()) {
            PostJS(L"window.hostProgress(92, \"[SAVES] PluginMH detected — migrating Documents saves to game folder...\")");
            BackupTree(docSaves, dir + L"\\Manhunt User Files");
        }
    }

    PostJS(L"window.hostProgress(94, \"[REG] Updating uninstaller to v2.1.0.0...\")");
    DWORD stubSz = GetPEStubSize(g_selfExe);
    std::wstring uninstExe = dir + L"\\Uninstall.exe";
    HANDLE hIn = CreateFileW(g_selfExe.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    HANDLE hOut = CreateFileW(uninstExe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hIn != INVALID_HANDLE_VALUE && hOut != INVALID_HANDLE_VALUE) {
        std::vector<char> cbuf(65536);
        DWORD rem = stubSz;
        while (rem > 0) {
            DWORD chunk = rem > 65536 ? 65536 : rem;
            DWORD n = 0, w = 0;
            ReadFile(hIn, cbuf.data(), chunk, &n, nullptr);
            if (!n) break;
            WriteFile(hOut, cbuf.data(), n, &w, nullptr);
            rem -= n;
        }
    }
    if (hIn != INVALID_HANDLE_VALUE) CloseHandle(hIn);
    if (hOut != INVALID_HANDLE_VALUE) CloseHandle(hOut);

    HKEY hk = nullptr;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\ManhuntHDRemaster",
        0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) == ERROR_SUCCESS) {
        auto setStr = [&](const wchar_t* k, const std::wstring& v) {
            RegSetValueExW(hk, k, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
        };
        setStr(L"DisplayName", L"Manhunt HD Remaster Pack");
        setStr(L"DisplayVersion", L"2.1.0.0");
        setStr(L"Publisher", L"Manhunt HD Remaster");
        setStr(L"InstallLocation", dir);
        setStr(L"DisplayIcon", dir + L"\\manhunt.exe");
        setStr(L"UninstallString", L"\"" + uninstExe + L"\" --uninstall");
        DWORD noMod = 1;
        RegSetValueExW(hk, L"NoModify", 0, REG_DWORD, (const BYTE*)&noMod, sizeof(noMod));
        RegSetValueExW(hk, L"NoRepair", 0, REG_DWORD, (const BYTE*)&noMod, sizeof(noMod));
        RegCloseKey(hk);
    }

    PostJS(L"window.hostProgress(100, \"[DONE] Upgraded cleanly to v2.1.0.0.\")");
    PostJS(L"window.hostDone(true, \"OK\")");
}

static void RunUninstallThread(std::wstring dir, bool fullUninstall) {
    g_lastFullUninstall = fullUninstall;
    std::wstring bak21 = dir + L"\\_HDMod_Backup_v21";

    if (!fullUninstall) {
        PostJS(L"window.hostProgress(20, \"[ROLLBACK] Removing v2.1.0.0 controller files...\")");
        DeleteTreeW(dir + L"\\scripts\\pad_assets");
        DeleteFileW((dir + L"\\scripts\\ManhuntHDRemasterPad.asi").c_str());
        DeleteFileW((dir + L"\\scripts\\ManhuntHDRemasterPad.ini").c_str());
        DeleteFileW((dir + L"\\Ultimate-ASI-Loader-LICENSE.txt").c_str());
        if (!FileExistsW(bak21 + L"\\.had_dinput8")) {
            DeleteFileW((dir + L"\\dinput8.dll").c_str());
        } else {
            DeleteFileW((bak21 + L"\\.had_dinput8").c_str());
        }

        PostJS(L"window.hostProgress(65, \"[RESTORE] Restoring v2.0.0.0 files from _HDMod_Backup_v21...\")");
        RestoreTree(bak21, dir);
        DeleteTreeW(bak21);

        HKEY hk = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\ManhuntHDRemaster", 0, KEY_WRITE, &hk) == ERROR_SUCCESS) {
            std::wstring ver = L"2.0.0.0";
            RegSetValueExW(hk, L"DisplayVersion", 0, REG_SZ, (const BYTE*)ver.c_str(), (DWORD)((ver.size() + 1) * sizeof(wchar_t)));
            RegCloseKey(hk);
        }

        PostJS(L"window.hostProgress(100, \"[DONE] Rolled back to Manhunt HD Remaster v2.0.0.0.\")");
        PostJS(L"window.hostDone(true, \"OK\")");
        return;
    }

    PostJS(L"window.hostProgress(15, \"[RESTORE] Restoring vanilla files from _HDMod_Backup...\")");
    DeleteTreeW(bak21);
    RestoreTree(dir + L"\\_HDMod_Backup", dir);

    PostJS(L"window.hostProgress(55, \"[CLEAN] Removing all v2.1.0.0 & v2.0.0.0 mod files...\")");
    const wchar_t* dirs[] = { L"scripts", L"data", L"modloader", L"SweetFX", L"SweetFX_x64", L"_HDMod_Backup", L"_HDMod_Backup_v21" };
    for (auto* d : dirs) DeleteTreeW(dir + L"\\" + d);

    const wchar_t* files[] = {
        L"winmm.dll", L"d3dx9_43.dll", L"d3d8.dll", L"d3d8.ini", L"d3d9.dll", L"dinput8.dll",
        L"Ultimate-ASI-Loader-LICENSE.txt",
        L"injector.ini", L"wndmode.ini", L"SweetFX_settings.txt", L"SweetFX_settings_nobloom.txt",
        L"SweetFX_preset.txt", L"SweetFX readme.txt", L"enbconvertor.ini", L"exepatch.exe",
        L"Patch4GB.exe", L"AudioFix.asi", L"log.log", L"manhunt.exe.backup"
    };
    for (auto* f : files) {
        std::wstring p = dir + L"\\" + f;
        SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(p.c_str());
    }

    RegDeleteKeyW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\ManhuntHDRemaster");
    PostJS(L"window.hostProgress(100, \"[DONE] Manhunt restored to clean vanilla.\")");
    PostJS(L"window.hostDone(true, \"OK\")");
}

static std::wstring JsonGetStr(const std::wstring& json, const wchar_t* key) {
    std::wstring pat = std::wstring(L"\"") + key + L"\":\"";
    size_t p = json.find(pat);
    if (p == std::wstring::npos) return L"";
    p += pat.size();
    std::wstring out;
    while (p < json.size() && json[p] != L'"') {
        if (json[p] == L'\\' && p + 1 < json.size()) { p++; out += json[p++]; }
        else out += json[p++];
    }
    return out;
}

static bool JsonGetBool(const std::wstring& json, const wchar_t* key) {
    std::wstring pat = std::wstring(L"\"") + key + L"\":true";
    return json.find(pat) != std::wstring::npos;
}

class MsgHandler : public ICoreWebView2WebMessageReceivedEventHandler {
    LONG ref = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2WebMessageReceivedEventHandler) { *ppv = this; AddRef(); return S_OK; }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref); }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) override {
        LPWSTR raw = nullptr;
        if (SUCCEEDED(args->TryGetWebMessageAsString(&raw)) && raw) {
            std::wstring msg(raw);
            CoTaskMemFree(raw);
            std::wstring cmd = JsonGetStr(msg, L"cmd");
            if (cmd == L"min") ShowWindow(g_hwnd, SW_MINIMIZE);
            else if (cmd == L"close") DestroyWindow(g_hwnd);
            else if (cmd == L"drag") { ReleaseCapture(); SendMessageW(g_hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
            else if (cmd == L"checkDir") CheckDirAndNotify(JsonGetStr(msg, L"dir"));
            else if (cmd == L"browse") {
                IFileOpenDialog* dlg = nullptr;
                if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_IFileOpenDialog, (void**)&dlg))) {
                    DWORD opts = 0; dlg->GetOptions(&opts); dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
                    if (SUCCEEDED(dlg->Show(g_hwnd))) {
                        IShellItem* it = nullptr;
                        if (SUCCEEDED(dlg->GetResult(&it))) {
                            LPWSTR path = nullptr;
                            if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                                PostJS(L"window.hostSetPath(\"" + JsonEsc(path) + L"\")");
                                CoTaskMemFree(path);
                            }
                            it->Release();
                        }
                    }
                    dlg->Release();
                }
            } else if (cmd == L"install") {
                std::wstring dir = JsonGetStr(msg, L"dir");
                std::thread(RunInstallThread, dir).detach();
            } else if (cmd == L"uninstall") {
                std::wstring dir = JsonGetStr(msg, L"dir");
                std::wstring mode = JsonGetStr(msg, L"mode");
                bool full = (mode == L"full");
                std::thread(RunUninstallThread, dir, full).detach();
            } else if (cmd == L"finish") {
                if (JsonGetBool(msg, L"launch")) {
                    std::wstring dir = JsonGetStr(msg, L"dir");
                    ShellExecuteW(nullptr, L"open", (dir + L"\\manhunt.exe").c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
                }
                if (g_isUninstall && g_lastFullUninstall) {
                    std::wstring sc = L"/c ping 127.0.0.1 -n 2 > nul & del /f /q \"" + g_selfExe + L"\"";
                    ShellExecuteW(nullptr, L"open", L"cmd.exe", sc.c_str(), nullptr, SW_HIDE);
                }
                DestroyWindow(g_hwnd);
            }
        }
        return S_OK;
    }
};

class CtrlHandler : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
    LONG ref = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler) { *ppv = this; AddRef(); return S_OK; }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref); }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Controller* ctrl) override {
        if (FAILED(res) || !ctrl) { PostQuitMessage(1); return res; }
        g_ctrl = ctrl; g_ctrl->AddRef();
        g_ctrl->get_CoreWebView2(&g_wv);
        RECT rc; GetClientRect(g_hwnd, &rc);
        g_ctrl->put_Bounds(rc);
        ICoreWebView2Settings* s = nullptr;
        if (SUCCEEDED(g_wv->get_Settings(&s)) && s) {
            s->put_AreDefaultContextMenusEnabled(FALSE);
            s->put_AreDevToolsEnabled(FALSE);
            s->put_IsStatusBarEnabled(FALSE);
            s->Release();
        }
        EventRegistrationToken tok = {};
        g_wv->add_WebMessageReceived(new MsgHandler(), &tok);
        std::wstring htmlPath = g_tempDir + L"\\setup_ui.html";
        WriteBytes(htmlPath, g_setupHtml, g_setupHtml_len);
        std::wstring url = L"file:///" + htmlPath;
        for (auto& c : url) if (c == L'\\') c = L'/';
        g_wv->Navigate(url.c_str());

        std::wstring initDir = g_isUninstall ? g_uninstallDir : DetectManhuntDir();
        std::wstring msg;
        bool valid = g_isUninstall ? FileExistsW(initDir + L"\\manhunt.exe") : ValidateUpgradeDir(initDir, msg);
        if (g_isUninstall) {
            msg = valid ? L"\\u2713 Manhunt installation verified — choose Rollback or Complete Uninstall"
                        : L"\\u2717 manhunt.exe not found in uninstall folder";
        }
        std::wstring script = L"setTimeout(()=>{ window.hostInit({dir:\"" + JsonEsc(initDir) + L"\",valid:" +
            std::wstring(valid ? L"true" : L"false") + L",msg:\"" + msg + L"\",uninstall:" +
            std::wstring(g_isUninstall ? L"true" : L"false") + L"}); }, 120);";
        PostJS(script);
        return S_OK;
    }
};

class EnvHandler : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
    LONG ref = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler) { *ppv = this; AddRef(); return S_OK; }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref); }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Environment* env) override {
        if (FAILED(res) || !env) {
            MessageBoxW(g_hwnd, L"Microsoft Edge WebView2 Runtime is required.", L"Manhunt HD Setup", MB_ICONERROR);
            PostQuitMessage(1);
            return res;
        }
        env->CreateCoreWebView2Controller(g_hwnd, new CtrlHandler());
        return S_OK;
    }
};

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_SIZE && g_ctrl) {
        RECT rc; GetClientRect(hwnd, &rc);
        g_ctrl->put_Bounds(rc);
    } else if (msg == WM_APP_JS) {
        auto* p = (std::wstring*)lp;
        if (g_wv && p) g_wv->ExecuteScript(p->c_str(), nullptr);
        delete p;
        return 0;
    } else if (msg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

typedef HRESULT (STDAPICALLTYPE *PFN_CreateWV2Env)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    wchar_t exeBuf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    g_selfExe = exeBuf;

    LPWSTR cmdW = GetCommandLineW();
    if (cmdW && wcsstr(cmdW, L"--uninstall")) {
        g_isUninstall = true;
        size_t sl = g_selfExe.find_last_of(L"\\/");
        g_uninstallDir = (sl != std::wstring::npos) ? g_selfExe.substr(0, sl) : L".";
    }

    wchar_t tmp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmp);
    g_tempDir = std::wstring(tmp) + L"mh_setup";
    EnsureDirW(g_tempDir);

    std::wstring loaderPath = g_tempDir + L"\\WebView2Loader.dll";
    WriteBytes(loaderPath, g_wv2Loader, g_wv2Loader_len);
    HMODULE hLoader = LoadLibraryW(loaderPath.c_str());
    auto pCreateEnv = hLoader ? (PFN_CreateWV2Env)GetProcAddress(hLoader, "CreateCoreWebView2EnvironmentWithOptions") : nullptr;
    if (!pCreateEnv) {
        MessageBoxW(nullptr, L"Failed to initialize WebView2Loader.dll", L"Manhunt HD Setup", MB_ICONERROR);
        return 1;
    }

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"ManhuntHDSetupWnd";
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassExW(&wc);

    int w = 840, h = 530;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"Manhunt HD Remaster Setup",
        WS_POPUP | WS_VISIBLE | WS_MINIMIZEBOX, sx, sy, w, h, nullptr, nullptr, hInst, nullptr);

    std::wstring udf = g_tempDir + L"\\wv2_data";
    pCreateEnv(nullptr, udf.c_str(), nullptr, new EnvHandler());

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    CoUninitialize();
    return 0;
}
