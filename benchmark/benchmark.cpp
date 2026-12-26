// Compares Milk Tea Player with VLC on the PC it runs on, from the outside and with
// the same steps for both: how long until the window and the picture appear, and the
// memory and processor time while playing. Results go to results.txt and the clipboard.
//
// Next to the exe it needs the folder MilkTeaPlayer (the contents of the release zip)
// and clip.mp4, whose middle is always magenta so that the picture can be recognised
// on the screen:
//   ffmpeg -f lavfi -i testsrc2=s=1920x1080:r=30 -f lavfi -i anullsrc=r=48000:cl=stereo
//     -vf "drawbox=x=480:y=220:w=960:h=640:color=magenta:t=fill" -t 45 -c:v libx264
//     -b:v 6M -pix_fmt yuv420p -c:a aac -movflags +faststart clip.mp4

#include <windows.h>

#include <intrin.h>
#include <timeapi.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

constexpr int kStarts = 7;            // measured starts of each player, after one warm-up
constexpr DWORD kTimeout = 20000;     // ms to wait for a window or the picture
constexpr DWORD kSettle = 8000;       // ms of playback before measuring
constexpr DWORD kPlayback = 20000;    // ms of measured playback
constexpr int kWidth = 1280, kHeight = 800;  // window size while measuring playback

struct Player {
    std::wstring name, exe, arguments;
    std::vector<double> window, picture;  // ms from the start of the process
    double memory = 0, cpu = 0;           // MB, percent of the whole processor
    double tickCpu = 0;                   // the same from the coarser process times
    double moving = 0;                    // percent of checks in which the picture had changed
};

double now() {
    static const double frequency = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return double(f.QuadPart);
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart * 1000.0 / frequency;
}

HWND mainWindowOf(DWORD process) {
    struct Search {
        DWORD process;
        HWND window;
        LONG area;
    } search{process, nullptr, 200 * 150};
    EnumWindows(
        [](HWND hwnd, LPARAM p) -> BOOL {
            auto& s = *reinterpret_cast<Search*>(p);
            DWORD owner = 0;
            GetWindowThreadProcessId(hwnd, &owner);
            RECT r;
            if (owner == s.process && IsWindowVisible(hwnd) && GetWindowRect(hwnd, &r)) {
                LONG area = (r.right - r.left) * (r.bottom - r.top);
                if (area > s.area) s.area = area, s.window = hwnd;
            }
            return TRUE;
        },
        LPARAM(&search));
    return search.window;
}

bool showsClip(HWND window) {
    RECT r;
    if (!GetWindowRect(window, &r)) return false;
    HDC screen = GetDC(nullptr);
    COLORREF c = GetPixel(screen, (r.left + r.right) / 2, (r.top + r.bottom) / 2);
    ReleaseDC(nullptr, screen);
    return c != CLR_INVALID && GetRValue(c) > 180 && GetGValue(c) < 100 && GetBValue(c) > 180;
}

// A small copy of a part of the picture that changes with every frame of the clip.
std::vector<uint32_t> pictureSample(HWND window) {
    constexpr int kColumns = 192, kRows = 32;
    RECT r;
    GetWindowRect(window, &r);
    const int width = r.right - r.left, height = r.bottom - r.top;
    std::vector<uint32_t> pixels(kColumns * kRows);
    HDC screen = GetDC(nullptr), memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, kColumns, kRows);
    HGDIOBJ old = SelectObject(memory, bitmap);
    // Away from the controls of either player, which may move while the picture does not.
    StretchBlt(memory, 0, 0, kColumns, kRows, screen, r.left + width / 10, r.top + height * 3 / 10,
               width * 8 / 10, height * 4 / 10, SRCCOPY);
    SelectObject(memory, old);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof info.bmiHeader, kColumns, -kRows, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    GetDIBits(screen, bitmap, 0, kRows, pixels.data(), &info, DIB_RGB_COLORS);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return pixels;
}

// Playback runs until the object is destroyed. The player is ended without closing it
// properly, so that it does not store the window size used here in its settings.
class Playback {
public:
    Playback(const Player& player, const fs::path& clip) {
        std::wstring command =
            L"\"" + player.exe + L"\" " + player.arguments + L" \"" + clip.wstring() + L"\"";
        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        const double start = now();
        if (!CreateProcessW(player.exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0,
                            nullptr, fs::path(player.exe).parent_path().c_str(), &startup,
                            &process_))
            return;
        while (now() - start < kTimeout && WaitForSingleObject(process_.hProcess, 1) != 0) {
            HWND hwnd = mainWindowOf(process_.dwProcessId);
            if (!hwnd) continue;
            if (hwnd != window) {
                if (windowTime == 0) windowTime = now() - start;
                window = hwnd;
                SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
            }
            if (showsClip(hwnd)) {
                pictureTime = now() - start;
                return;
            }
        }
    }
    ~Playback() {
        if (!process_.hProcess) return;
        TerminateProcess(process_.hProcess, 0);
        WaitForSingleObject(process_.hProcess, 5000);
        CloseHandle(process_.hProcess);
        CloseHandle(process_.hThread);
    }
    Playback(const Playback&) = delete;
    Playback& operator=(const Playback&) = delete;

    struct Usage {
        double cpuTime = 0;  // ms
        double memory = 0;   // MB, as in the "Memory" column of Task Manager
    };
    Usage usage() const {
        using Query = LONG(WINAPI*)(int, void*, ULONG, ULONG*);
        static const Query query = reinterpret_cast<Query>(reinterpret_cast<void*>(
            GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation")));
        constexpr LONG kTooSmall = LONG(0xC0000004);
        std::vector<char> data(1 << 20);
        LONG status;
        while ((status = query(5, data.data(), ULONG(data.size()), nullptr)) == kTooSmall)
            data.resize(data.size() * 2);
        // The start of each SYSTEM_PROCESS_INFORMATION on 64-bit Windows.
        struct Entry {
            uint32_t next, threads;
            int64_t privateWorkingSet;
            uint32_t reserved[2];
            uint64_t cycles;
            int64_t created, user, kernel;  // times in units of 100 ns
            uint64_t name[2];
            uint64_t priority, id;
        } entry;
        static_assert(offsetof(Entry, id) == 0x50);
        for (size_t at = 0; status >= 0; at += entry.next) {
            memcpy(&entry, &data[at], sizeof entry);
            if (entry.id == process_.dwProcessId)
                return {(entry.user + entry.kernel) / 1e4, entry.privateWorkingSet / 1048576.0};
            if (!entry.next) break;
        }
        return {};
    }

    // Processor cycles used so far. Unlike the process times, which are counted in
    // steps of the system timer, these include work that takes less than a step.
    double cycles() const {
        ULONG64 value = 0;
        return QueryProcessCycleTime(process_.hProcess, &value) ? double(value) : 0;
    }

    HWND window = nullptr;
    double windowTime = 0, pictureTime = 0;

private:
    PROCESS_INFORMATION process_{};
};

void measurePlayback(Player& player, const fs::path& clip) {
    Playback playback(player, clip);
    if (!playback.pictureTime) return;
    ShowWindow(playback.window, SW_RESTORE);
    SetWindowPos(playback.window, HWND_TOPMOST, 40, 40, kWidth, kHeight, SWP_NOACTIVATE);
    Sleep(kSettle);
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    const double cpu = playback.usage().cpuTime, cycles = playback.cycles(), start = now();
    const double clock = double(__rdtsc());
    double memory = 0;
    int samples = 0, changes = 0;
    std::vector<uint32_t> last = pictureSample(playback.window);
    while (now() - start < kPlayback) {
        Sleep(1000);
        memory += playback.usage().memory;
        std::vector<uint32_t> picture = pictureSample(playback.window);
        changes += picture != last;
        last = std::move(picture);
        ++samples;
    }
    const double share = 100.0 / system.dwNumberOfProcessors;
    player.cpu = (playback.cycles() - cycles) / (double(__rdtsc()) - clock) * share;
    player.tickCpu = (playback.usage().cpuTime - cpu) / (now() - start) * share;
    player.memory = memory / samples;
    player.moving = 100.0 * changes / samples;
}

std::wstring readRegistry(HKEY root, const wchar_t* key, const wchar_t* value) {
    wchar_t text[512];
    DWORD size = sizeof text;
    return RegGetValueW(root, key, value, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, text,
                        &size)
               ? L""
               : text;
}

std::wstring versionOf(const std::wstring& exe) {
    DWORD size = GetFileVersionInfoSizeW(exe.c_str(), nullptr);
    std::vector<char> data(size);
    VS_FIXEDFILEINFO* info = nullptr;
    UINT length = 0;
    if (!size || !GetFileVersionInfoW(exe.c_str(), 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length))
        return L"";
    return std::to_wstring(HIWORD(info->dwFileVersionMS)) + L"." +
           std::to_wstring(LOWORD(info->dwFileVersionMS)) + L"." +
           std::to_wstring(HIWORD(info->dwFileVersionLS));
}

double folderSize(const fs::path& folder) {  // MB
    double bytes = 0;
    std::error_code error;
    for (const auto& entry : fs::recursive_directory_iterator(folder, error))
        if (entry.is_regular_file(error)) bytes += double(entry.file_size(error));
    return bytes / 1048576;
}

std::wstring systemInfo() {
    const wchar_t* key = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    std::wstring build = readRegistry(HKEY_LOCAL_MACHINE, key, L"CurrentBuildNumber");
    std::wstring cpu =
        readRegistry(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                     L"ProcessorNameString");
    cpu.erase(cpu.find_last_not_of(L' ') + 1);
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof memory;
    GlobalMemoryStatusEx(&memory);
    DISPLAY_DEVICEW display{};
    std::wstring gpu;
    for (DWORD i = 0; display.cb = sizeof display, EnumDisplayDevicesW(nullptr, i, &display, 0); ++i)
        if (display.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) gpu = display.DeviceString;
    return std::wstring(_wtoi(build.c_str()) >= 22000 ? L"Windows 11" : L"Windows 10") +
           L" (build " + build + L"), " + cpu + L", " +
           std::to_wstring((memory.ullTotalPhys + (1ull << 29)) >> 30) + L" GB RAM, " + gpu +
           L", " + std::to_wstring(GetSystemMetrics(SM_CXSCREEN)) + L" x " +
           std::to_wstring(GetSystemMetrics(SM_CYSCREEN));
}

double median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

std::wstring number(double value, int decimals, const wchar_t* unit) {
    if (value <= 0) return L"n/a";
    wchar_t text[64];
    swprintf(text, 64, L"%.*f%ls", decimals, value, unit);
    return text;
}

std::wstring report(const std::vector<Player>& players) {
    std::wstring out = systemInfo() + L"\r\n\r\n|  |";
    auto row = [&](const wchar_t* label, auto value) {
        out += std::wstring(L"| ") + label + L" |";
        for (const Player& p : players) out += L" " + value(p) + L" |";
        out += L"\r\n";
    };
    for (const Player& p : players) out += L" " + p.name + L" " + versionOf(p.exe) + L" |";
    out += L"\r\n|---|";
    for (size_t i = 0; i < players.size(); ++i) out += L"---:|";
    out += L"\r\n";
    row(L"Until the window appears",
        [](const Player& p) { return number(median(p.window) / 1000, 2, L" s"); });
    row(L"Until the picture appears",
        [](const Player& p) { return number(median(p.picture) / 1000, 2, L" s"); });
    row(L"Memory while playing", [](const Player& p) { return number(p.memory, 0, L" MB"); });
    row(L"CPU while playing", [](const Player& p) { return number(p.cpu, 2, L"%"); });
    row(L"Size on disk", [](const Player& p) {
        return number(folderSize(fs::path(p.exe).parent_path()), 0, L" MB");
    });
    out += L"\r\nAll starts in ms (window / picture)\r\n";
    for (const Player& p : players) {
        out += p.name + L":";
        for (size_t i = 0; i < p.window.size(); ++i)
            out += L" " + number(p.window[i], 0, L"/") + number(p.picture[i], 0, L"");
        out += L"\r\n";
    }
    out += L"\r\nChecks of the playback (picture moving / CPU from process times)\r\n";
    for (const Player& p : players)
        out += p.name + L": " + number(p.moving, 0, L"%") + L" / " + number(p.tickCpu, 2, L"%") +
               L"\r\n";
    return out;
}

void save(const std::wstring& text, const fs::path& file) {
    int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string utf8(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, utf8.data(), size, nullptr, nullptr);
    if (FILE* f = _wfopen(file.c_str(), L"wb")) {
        fwrite(utf8.data(), 1, size - 1, f);
        fclose(f);
    }
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t))) {
        memcpy(GlobalLock(memory), text.c_str(), (text.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(memory);
        SetClipboardData(CF_UNICODETEXT, memory);
    }
    CloseClipboard();
}

int finish(const wchar_t* message, int code) {
    wprintf(L"\n%ls\nPress Enter to close.\n", message);
    getwchar();
    return code;
}

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const fs::path folder = fs::path(self).parent_path();
    const fs::path clip = folder / L"clip.mp4", player = folder / L"MilkTeaPlayer/MilkTeaPlayer.exe";
    if (!fs::exists(clip) || !fs::exists(player))
        return finish(L"Files are missing. Extract everything from the zip first.", 1);

    std::vector<Player> players;
    players.push_back({L"Milk Tea Player", player.wstring(), L"", {}, {}});
    // VLC with its usual settings, but without questions or an entry in its recent files.
    std::wstring vlc = argc > 1 ? argv[1] : readRegistry(HKEY_LOCAL_MACHINE,
                                                         L"SOFTWARE\\VideoLAN\\VLC", L"InstallDir");
    if (vlc.empty()) vlc = L"C:\\Program Files\\VideoLAN\\VLC";
    if (fs::exists(fs::path(vlc) / L"vlc.exe"))
        players.push_back({L"VLC", (fs::path(vlc) / L"vlc.exe").wstring(),
                           L"--no-one-instance --no-qt-privacy-ask --no-qt-recentplay", {}, {}});
    else
        wprintf(L"VLC was not found, so only Milk Tea Player is measured.\n");

    // A player that is already open would take over the file.
    while (FindWindowW(L"MilkTeaPlayer", nullptr)) {
        wprintf(L"Please close Milk Tea Player, then press Enter.\n");
        getwchar();
    }
    wprintf(L"This takes about %d minutes. Windows open and close by themselves.\n"
            L"Please do not use the mouse or keyboard until it is finished.\n\n",
            players.size() > 1 ? 2 : 1);

    // Downloaded files are checked again on every start; an installed player's are not.
    std::error_code error;
    for (const auto& entry : fs::recursive_directory_iterator(folder / L"MilkTeaPlayer", error))
        DeleteFileW((entry.path().wstring() + L":Zone.Identifier").c_str());

    timeBeginPeriod(1);
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
    for (int i = 0; i <= kStarts; ++i) {
        wprintf(L"\rStarting the players: %d of %d", i + 1, kStarts + 1);
        for (Player& p : players) {
            {
                Playback playback(p, clip);
                if (i > 0) {
                    p.window.push_back(playback.windowTime);
                    p.picture.push_back(playback.pictureTime);
                }
                Sleep(500);
            }
            Sleep(700);
        }
    }
    wprintf(L"\nPlaying a video\n");
    for (Player& p : players) measurePlayback(p, clip);

    std::wstring text = report(players);
    save(text, folder / L"results.txt");
    wprintf(L"\n%ls", text.c_str());
    return finish(L"Finished. The results are in results.txt and on the clipboard.", 0);
}
