#pragma once
#include <windows.h>
#include <shlobj.h>

#include "common/game_dir.h"
#include "common/ui_language.h"

// The installer can run before a game folder exists. Use the same user
// preference as the launcher, separate from the game's [ui] language.
namespace desktop {
inline std::wstring default_ini() {
  PWSTR roaming = nullptr;
  std::wstring dir;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) dir = roaming;
  CoTaskMemFree(roaming);
  dir = gamedir::join(dir, L"tmntnet");
  CreateDirectoryW(dir.c_str(), nullptr);
  return gamedir::join(dir, L"launcher.ini");
}

inline bool write(const std::wstring& file, const wchar_t* key, const std::wstring& value) {
  if (!gamedir::exists(file)) {  // (UTF-16 with its mark: folders have any letters)
    HANDLE f = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
      const wchar_t head[] = L"\xFEFF; tmntnet-launcher: its own settings\r\n";
      DWORD n = 0;
      WriteFile(f, head, (DWORD)(wcslen(head) * sizeof(wchar_t)), &n, nullptr);
      CloseHandle(f);
    }
  }
  return WritePrivateProfileStringW(L"launcher", key, value.c_str(), file.c_str()) != FALSE;
}

inline void load(const std::wstring& file, const std::wstring& override_code) {
  wchar_t stored[32] = {};
  if (override_code.empty() && !file.empty())
    GetPrivateProfileStringW(L"launcher", L"language", L"", stored, 32, file.c_str());
  const std::wstring code = override_code.empty() ? stored : override_code;
  lang::select(code == L"en" || (code != L"ru" && PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_RUSSIAN));
}

inline const wchar_t* code() { return lang::pick(L"ru", L"en"); }

inline bool change(const std::wstring& file, bool english) {
  lang::select(english);
  return write(file, L"language", code());
}
}  // namespace desktop
