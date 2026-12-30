#pragma once
#include <windows.h>
#include <shlobj.h>

#include "common/game_dir.h"
#include "common/ui_language.h"

// The launcher, setup and every copy of the mod use one per-user profile.
// The game reads it once, before the menu textures are built, even when
// started directly. Reading must not create files in a standalone install.
namespace desktop {
inline std::wstring default_ini(bool create = true) {
  wchar_t lab[MAX_PATH * 2];
  const DWORD n = GetEnvironmentVariableW(L"TMNTNET_LAUNCHER_INI", lab, MAX_PATH * 2);
  if (n && n < MAX_PATH * 2) return lab;
  PWSTR roaming = nullptr;
  std::wstring dir;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) dir = roaming;
  CoTaskMemFree(roaming);
  if (dir.empty()) return {};
  dir = gamedir::join(dir, L"tmntnet");
  if (create) CreateDirectoryW(dir.c_str(), nullptr);
  return gamedir::join(dir, L"launcher.ini");
}

inline bool write(const std::wstring& file, const wchar_t* key, const std::wstring& value) {
  if (file.empty()) return false;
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

inline std::wstring saved_language(const std::wstring& file) {
  if (file.empty()) return {};
  wchar_t stored[32] = {};
  GetPrivateProfileStringW(L"launcher", L"language", L"", stored, 32, file.c_str());
  if (wcscmp(stored, L"ru") == 0 || wcscmp(stored, L"en") == 0) return stored;
  return {};
}

// Return false when the displayed choice is just the Windows default.
inline bool load(const std::wstring& file, const std::wstring& override_code) {
  const std::wstring code = override_code.empty() ? saved_language(file) : override_code;
  lang::select(code == L"en" || (code != L"ru" && PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_RUSSIAN));
  return !code.empty();
}

inline const wchar_t* code() { return lang::pick(L"ru", L"en"); }

inline bool change(const std::wstring& file, bool english) {
  if (!write(file, L"language", english ? L"en" : L"ru")) return false;
  lang::select(english);
  return true;
}
}  // namespace desktop
