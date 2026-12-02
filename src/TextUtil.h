// 文本与文件工具类：UTF-8 <-> UTF-16 转换、空白处理、路径解析与文件读写。
#pragma once

#include <string>

class TextUtil {
public:
    static std::wstring toWide(const std::string& utf8);
    static std::string toUtf8(const std::wstring& wide);

    // 去掉首尾空白（含全角空格）。
    static std::wstring trim(const std::wstring& s);
    static bool isBlank(const std::wstring& s);
    static std::wstring toLower(const std::wstring& s);

    // 截断到 maxChars 个字符，超出部分用省略号表示，并把换行替换成空格（用于列表摘要）。
    static std::wstring ellipsize(const std::wstring& s, size_t maxChars);

private:
    static bool isSpace(wchar_t c);
};

class FileUtil {
public:
    // 取路径中的文件名、去掉扩展名的文件名、所在目录、小写扩展名（含 '.'）。
    static std::wstring fileName(const std::wstring& path);
    static std::wstring baseName(const std::wstring& path);
    static std::wstring directoryOf(const std::wstring& path);
    static std::wstring extensionOf(const std::wstring& path);
    static std::wstring joinPath(const std::wstring& dir, const std::wstring& name);
    static std::wstring siblingPath(const std::wstring& filePath, const std::wstring& siblingName);
    static std::wstring relativePath(const std::wstring& targetPath, const std::wstring& baseDir);
    static std::wstring resolveRelativePath(const std::wstring& storedPath, const std::wstring& baseDir);
    static bool isSameDirectory(const std::wstring& dirA, const std::wstring& dirB);
    static std::wstring tempDirectory();
    static std::wstring localAppDataDir();
    static bool exists(const std::wstring& path);

    // 以二进制方式读写整个文件（内容为 UTF-8 字节），失败时抛出 std::runtime_error。
    static std::string readAll(const std::wstring& path);
    static void writeAll(const std::wstring& path, const std::string& bytes);
};
