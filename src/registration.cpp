#include "registration.h"

#include <shellapi.h>
#include <shlobj.h>

#include <string>

#include "media_types.h"
#include "strings.h"

namespace {

constexpr wchar_t kName[] = L"Milk Tea Player";
constexpr wchar_t kProgId[] = L"MilkTeaPlayer.Video";
constexpr wchar_t kClasses[] = L"Software\\Classes\\";
constexpr wchar_t kApplication[] = L"Software\\Classes\\Applications\\MilkTeaPlayer.exe";
constexpr wchar_t kOwnKey[] = L"Software\\MilkTeaPlayer";
constexpr wchar_t kCapabilities[] = L"Software\\MilkTeaPlayer\\Capabilities";
constexpr wchar_t kRegistered[] = L"Software\\RegisteredApplications";

bool set(const std::wstring& key, const wchar_t* name, const std::wstring& value) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, value.c_str(),
                           DWORD((value.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

}  // namespace

bool registration::add() {
    wchar_t exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (n == 0 || n == MAX_PATH) return false;
    const std::wstring path(exe, n);
    const std::wstring command = L"\"" + path + L"\" \"%1\"";
    const std::wstring progId = std::wstring(kClasses) + kProgId;
    const std::wstring capabilities = kCapabilities;

    bool ok = set(progId, nullptr, str::kVideoFile) &&
              set(progId + L"\\DefaultIcon", nullptr, path + L",0") &&
              set(progId + L"\\shell\\open", L"FriendlyAppName", kName) &&
              set(progId + L"\\shell\\open\\command", nullptr, command) &&
              set(kApplication, L"FriendlyAppName", kName) &&
              set(std::wstring(kApplication) + L"\\shell\\open\\command", nullptr, command) &&
              set(capabilities, L"ApplicationName", kName) &&
              set(capabilities, L"ApplicationDescription", str::kDescription) &&
              set(capabilities, L"ApplicationIcon", path + L",0");
    for (const wchar_t* type : kVideoTypes)
        ok = ok && set(capabilities + L"\\FileAssociations", type, kProgId) &&
             set(std::wstring(kClasses) + type + L"\\OpenWithProgids", kProgId, L"") &&
             set(std::wstring(kApplication) + L"\\SupportedTypes", type, L"");
    for (const wchar_t* type : kAudioTypes)
        ok = ok && set(std::wstring(kApplication) + L"\\SupportedTypes", type, L"");
    ok = ok && set(kRegistered, kName, kCapabilities);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return ok;
}

void registration::remove() {
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kRegistered, kName);
    for (const wchar_t* type : kVideoTypes)
        RegDeleteKeyValueW(HKEY_CURRENT_USER,
                           (std::wstring(kClasses) + type + L"\\OpenWithProgids").c_str(),
                           kProgId);
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(kClasses) + kProgId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, kApplication);
    RegDeleteTreeW(HKEY_CURRENT_USER, kOwnKey);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

bool registration::chooseDefaultApp(HWND owner) {
    if (!add()) return false;
    // Windows 11 goes straight to this app; Windows 10 shows the general page.
    auto result = reinterpret_cast<INT_PTR>(
        ShellExecuteW(owner, L"open", L"ms-settings:defaultapps?registeredAppUser=Milk%20Tea%20Player",
                      nullptr, nullptr, SW_SHOWNORMAL));
    return result > 32;
}
