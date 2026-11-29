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
