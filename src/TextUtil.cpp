#include "TextUtil.h"

#include <windows.h>

#include <cwctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

// ================================================================== TextUtil

std::wstring TextUtil::toWide(const std::string& utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int len = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (len <= 0) {
        throw std::runtime_error("invalid UTF-8 text");
    }
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), len);
    return out;
}

std::string TextUtil::toUtf8(const std::wstring& wide) {
    if (wide.empty()) {
        return {};
    }
    const int len = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0,
                                        nullptr, nullptr);
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), len, nullptr, nullptr);
    return out;
}

bool TextUtil::isSpace(wchar_t c) {
    return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == L'\v' || c == L'\f' || c == 0x3000;
}

std::wstring TextUtil::trim(const std::wstring& s) {
    size_t begin = 0;
    size_t end = s.size();
    while (begin < end && isSpace(s[begin])) {
        ++begin;
    }
    while (end > begin && isSpace(s[end - 1])) {
        --end;
    }
    return s.substr(begin, end - begin);
}

bool TextUtil::isBlank(const std::wstring& s) {
    for (wchar_t c : s) {
        if (!isSpace(c)) {
            return false;
        }
    }
    return true;
}

std::wstring TextUtil::toLower(const std::wstring& s) {
    std::wstring out = s;
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = static_cast<wchar_t>(std::towlower(out[i]));
    }
    return out;
}

std::wstring TextUtil::ellipsize(const std::wstring& s, size_t maxChars) {
    std::wstring flat;
    flat.reserve(s.size());
    for (wchar_t c : s) {
        flat.push_back((c == L'\r' || c == L'\n' || c == L'\t') ? L' ' : c);
    }
    if (flat.size() <= maxChars) {
        return flat;
    }
    return flat.substr(0, maxChars) + L"…";
}

// ================================================================== FileUtil

namespace {

std::filesystem::path normalizeAbsolutePath(const std::wstring& raw) {
    std::error_code ec;
    std::filesystem::path p(raw);
    std::filesystem::path absPath = std::filesystem::absolute(p, ec);
    if (ec) {
        absPath = p;
    }
    std::wstring s = absPath.lexically_normal().wstring();
    // 统一 Windows 盘符大小写，避免 libstdc++ lexically_relative 因盘符大小写不同返回空路径。
    if (s.size() >= 2 && s[1] == L':' && s[0] >= L'a' && s[0] <= L'z') {
        s[0] = static_cast<wchar_t>(std::towupper(s[0]));
    }
    // 去掉非根目录末尾的斜杠，保证路径比较和相对路径计算一致。
    while (s.size() > 1 && (s.back() == L'\\' || s.back() == L'/')) {
        if (s.size() == 3 && s[1] == L':') {
            break;
        }
        s.pop_back();
    }
    return std::filesystem::path(s);
}

}  // namespace

std::wstring FileUtil::fileName(const std::wstring& path) {
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? path : path.substr(pos + 1);
}

std::wstring FileUtil::baseName(const std::wstring& path) {
    const std::wstring name = fileName(path);
    const size_t dot = name.find_last_of(L'.');
    return dot == std::wstring::npos || dot == 0 ? name : name.substr(0, dot);
}

std::wstring FileUtil::directoryOf(const std::wstring& path) {
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? std::wstring() : path.substr(0, pos);
}

std::wstring FileUtil::extensionOf(const std::wstring& path) {
    const std::wstring name = fileName(path);
    const size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos) {
        return {};
    }
    return TextUtil::toLower(name.substr(dot));
}

std::wstring FileUtil::joinPath(const std::wstring& dir, const std::wstring& name) {
    if (dir.empty()) {
        return name;
    }
    return (std::filesystem::path(dir) / name).lexically_normal().wstring();
}

std::wstring FileUtil::siblingPath(const std::wstring& filePath, const std::wstring& siblingName) {
    return joinPath(directoryOf(filePath), siblingName);
}

std::wstring FileUtil::relativePath(const std::wstring& targetPath, const std::wstring& baseDir) {
    if (targetPath.empty() || baseDir.empty()) {
        return targetPath;
    }
    const std::filesystem::path normTarget = normalizeAbsolutePath(targetPath);
    const std::filesystem::path normBase = normalizeAbsolutePath(baseDir);
    const std::wstring targetRoot = TextUtil::toLower(normTarget.root_name().wstring());
    const std::wstring baseRoot = TextUtil::toLower(normBase.root_name().wstring());
    if (!targetRoot.empty() && !baseRoot.empty() && targetRoot != baseRoot) {
        return normTarget.wstring();
    }
    const std::filesystem::path rel = normTarget.lexically_relative(normBase);
    if (rel.empty()) {
        return normTarget.wstring();
    }
    return rel.generic_wstring();
}

std::wstring FileUtil::resolveRelativePath(const std::wstring& storedPath, const std::wstring& baseDir) {
    const std::filesystem::path p(storedPath);
    if (p.is_relative() && !baseDir.empty()) {
        return (std::filesystem::path(baseDir) / p).lexically_normal().wstring();
    }
    return p.lexically_normal().wstring();
}

bool FileUtil::isSameDirectory(const std::wstring& dirA, const std::wstring& dirB) {
    if (dirA.empty() && dirB.empty()) {
        return true;
    }
    if (dirA.empty() || dirB.empty()) {
        return false;
    }
    const std::filesystem::path normA = normalizeAbsolutePath(dirA);
    const std::filesystem::path normB = normalizeAbsolutePath(dirB);
    return TextUtil::toLower(normA.wstring()) == TextUtil::toLower(normB.wstring());
}

std::wstring FileUtil::tempDirectory() {
    std::error_code ec;
    const std::filesystem::path tmp = std::filesystem::temp_directory_path(ec);
    return ec ? std::wstring() : tmp.wstring();
}

std::wstring FileUtil::localAppDataDir() {
    const DWORD needed = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (needed > 1) {
        std::wstring buf(needed, L'\0');
        const DWORD copied = GetEnvironmentVariableW(L"LOCALAPPDATA", buf.data(), needed);
        if (copied > 0 && copied < needed) {
            buf.resize(copied);
            return buf;
        }
    }
    return tempDirectory();
}

bool FileUtil::exists(const std::wstring& path) {
    return !path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::string FileUtil::readAll(const std::wstring& path) {
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open file for reading: " + TextUtil::toUtf8(path));
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

void FileUtil::writeAll(const std::wstring& path, const std::string& bytes) {
    // 先写临时文件再替换，避免写到一半崩溃导致项目文件损坏。
    const std::wstring tmp = path + L".tmp";
    {
        std::ofstream out(std::filesystem::path(tmp), std::ios::binary | std::ios::trunc);
        if (!out) {
            throw std::runtime_error("cannot open file for writing: " + TextUtil::toUtf8(path));
        }
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            throw std::runtime_error("write failed: " + TextUtil::toUtf8(path));
        }
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        throw std::runtime_error("cannot replace file: " + TextUtil::toUtf8(path));
    }
}
