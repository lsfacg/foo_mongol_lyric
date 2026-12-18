#pragma once
// ============================================================================
// mongol_config.h —— 设置写到文件（二选一版，跟 foobar 自己的便携/标准逻辑一致）：
//
//   · 便携版：exe 旁边存在 profile 文件夹 → 全程读写
//        <exe所在目录>\profile\configuration\foo_mongol_lyric_settings.cfg
//   · 标准版：exe 旁边没有 profile 文件夹 → 全程读写
//        %APPDATA%\foobar2000-v2\configuration\foo_mongol_lyric_settings.cfg
//
//   ★ 只认一个路径，绝不两头写（避免两份配置不同步）。
//     判定方式 = foobar 官方口径：v1.6 起便携版首次运行会在 exe 旁建 profile 文件夹，
//     有 profile = 便携，没有 = 标准。
//   ★ 盘符不写死：GetModuleFileNameW(NULL,...) 问系统"exe自己在哪"，D/F/G/Z盘自动适配。
//   ★ 文件名不用 <dll名>.cfg（那是 foobar 保留的 config_stream 私有二进制格式），
//     故用 foo_mongol_lyric_settings.cfg。
//
//   读写机制(PrivateProfile INI API)与你原版一致，仅"路径选择"改成二选一。
// ============================================================================

#include <windows.h>
#include <shlobj.h>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cwchar>

#pragma comment(lib, "shell32.lib")

#define MONGOL_CFG_SEC_DESKTOP  L"Desktop"
#define MONGOL_CFG_SEC_PANEL    L"Panel"
#define MONGOL_CFG_SEC_EDITOR   L"Editor"

class MongolConfig {
public:
    static const wchar_t* FileName() { return L"foo_mongol_lyric_settings.cfg"; }

    // ---- exe 所在目录（含盘符，自动适配 D/F/G/Z）----
    static std::wstring GetExeFolder() {
        wchar_t exePath[MAX_PATH] = { 0 };
        GetModuleFileNameW(NULL, exePath, MAX_PATH);   // NULL = 当前进程(exe)自身
        wchar_t* slash = wcsrchr(exePath, L'\\');
        if (!slash) return std::wstring();
        *(slash + 1) = L'\0';                            // 截到 exe 目录（含反斜杠）
        return std::wstring(exePath);
    }

    // ---- 便携判定：exe 旁 profile 文件夹是否真实存在（等价 bat: if exist）----
    static bool IsPortable() {
        std::wstring exeDir = GetExeFolder();
        if (exeDir.empty()) return false;
        std::wstring profDir = exeDir + L"profile";
        DWORD attr = GetFileAttributesW(profDir.c_str());
        return (attr != INVALID_FILE_ATTRIBUTES) && (attr & FILE_ATTRIBUTE_DIRECTORY);
    }

    // ---- 配置目录：二选一 ----
    static std::wstring GetDir() {
        // ① 便携：exe 旁有 profile → 用 profile\configuration
        if (IsPortable()) {
            std::wstring dir = GetExeFolder() + L"profile\\configuration";
            CreateDirectoryW(dir.c_str(), NULL);        // 没有 configuration 就建(幂等)
            return dir;
        }
        // ② 标准：%APPDATA%\foobar2000-v2\configuration（你原版逻辑）
        wchar_t appdata[MAX_PATH] = { 0 };
        if (FAILED(SHGetFolderPathW(NULL, CSIDL_APPDATA | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, appdata)))
            appdata[0] = L'\0';
        if (appdata[0] == L'\0') {
            DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
            if (n == 0 || n >= MAX_PATH) appdata[0] = L'\0';
        }
        if (appdata[0] == L'\0') return std::wstring();
        std::wstring dir = appdata;
        if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
        dir += L"foobar2000-v2\\configuration";
        CreateDirectoryW(dir.c_str(), NULL);
        return dir;
    }

    static std::wstring GetFilePath() {
        std::wstring dir = GetDir();
        std::wstring full = dir;
        if (!full.empty() && full.back() != L'\\') full += L'\\';
        full += FileName();
        return full;
    }

    // ---- 基础读写（单一路径，跟你原版一致）----
    static int ReadInt(const wchar_t* sec, const wchar_t* key, int def) {
        return (int)GetPrivateProfileIntW(sec, key, (UINT)def, GetFilePath().c_str());
    }
    static void WriteInt(const wchar_t* sec, const wchar_t* key, int v) {
        wchar_t buf[64];
        swprintf_s(buf, L"%d", v);
        WritePrivateProfileStringW(sec, key, buf, GetFilePath().c_str());
    }

    static std::wstring ReadStr(const wchar_t* sec, const wchar_t* key, const wchar_t* def) {
        wchar_t buf[2048] = { 0 };
        GetPrivateProfileStringW(sec, key, def ? def : L"", buf, 2048, GetFilePath().c_str());
        return std::wstring(buf);
    }
    static void WriteStr(const wchar_t* sec, const wchar_t* key, const wchar_t* v) {
        WritePrivateProfileStringW(sec, key, v ? v : L"", GetFilePath().c_str());
    }

    static DWORD ReadColor(const wchar_t* sec, const wchar_t* key, DWORD defRgb) {
        std::wstring s = ReadStr(sec, key, L"");
        if (s.empty()) return defRgb;
        wchar_t* endp = NULL;
        unsigned long v = wcstoul(s.c_str(), &endp, 16);
        if (endp == s.c_str()) return defRgb;
        return (DWORD)v;
    }
    static void WriteColor(const wchar_t* sec, const wchar_t* key, DWORD rgb) {
        wchar_t buf[32];
        swprintf_s(buf, L"%06X", (unsigned)(rgb & 0xFFFFFF));
        WriteStr(sec, key, buf);
    }

    static bool ReadBinary(const wchar_t* sec, const wchar_t* key, void* data, size_t len) {
        std::wstring hex = ReadStr(sec, key, L"");
        if (hex.length() < len * 2) return false;
        unsigned char* p = (unsigned char*)data;
        for (size_t i = 0; i < len; i++) {
            wchar_t c2[3];
            c2[0] = hex[i * 2]; c2[1] = hex[i * 2 + 1]; c2[2] = L'\0';
            p[i] = (unsigned char)wcstoul(c2, NULL, 16);
        }
        return true;
    }
    static void WriteBinary(const wchar_t* sec, const wchar_t* key, const void* data, size_t len) {
        const unsigned char* p = (const unsigned char*)data;
        std::wstring hex;
        hex.reserve(len * 2);
        wchar_t tmp[4];
        for (size_t i = 0; i < len; i++) {
            swprintf_s(tmp, 4, L"%02X", p[i]);
            hex += tmp;
        }
        WriteStr(sec, key, hex.c_str());
    }
};

// ---- 兼容转发层（接口不变，既有 .cpp 调用无需改动）----
inline const wchar_t* MongolCfg_FileName() { return MongolConfig::FileName(); }
inline std::wstring  MongolCfg_GetDir() { return MongolConfig::GetDir(); }
inline std::wstring  MongolCfg_GetFilePath() { return MongolConfig::GetFilePath(); }

inline int  MongolCfg_ReadInt(const wchar_t* sec, const wchar_t* key, int def) { return MongolConfig::ReadInt(sec, key, def); }
inline void MongolCfg_WriteInt(const wchar_t* sec, const wchar_t* key, int v) { MongolConfig::WriteInt(sec, key, v); }

inline std::wstring MongolCfg_ReadStr(const wchar_t* sec, const wchar_t* key, const wchar_t* def) { return MongolConfig::ReadStr(sec, key, def); }
inline void MongolCfg_WriteStr(const wchar_t* sec, const wchar_t* key, const wchar_t* v) { MongolConfig::WriteStr(sec, key, v); }

inline DWORD MongolCfg_ReadColor(const wchar_t* sec, const wchar_t* key, DWORD defRgb) { return MongolConfig::ReadColor(sec, key, defRgb); }
inline void  MongolCfg_WriteColor(const wchar_t* sec, const wchar_t* key, DWORD rgb) { MongolConfig::WriteColor(sec, key, rgb); }

inline bool MongolCfg_ReadBinary(const wchar_t* sec, const wchar_t* key, void* data, size_t len) { return MongolConfig::ReadBinary(sec, key, data, len); }
inline void MongolCfg_WriteBinary(const wchar_t* sec, const wchar_t* key, const void* data, size_t len) { MongolConfig::WriteBinary(sec, key, data, len); }
