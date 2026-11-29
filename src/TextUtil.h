// 文本与文件工具：UTF-8 <-> UTF-16 转换、空白判断、文件读写。
#pragma once

#include <string>

namespace text {

std::wstring toWide(const std::string& utf8);
std::string toUtf8(const std::wstring& wide);

// 去掉首尾空白（含全角空格）。
std::wstring trim(const std::wstring& s);
bool isBlank(const std::wstring& s);

// 截断到 maxChars 个字符，超出部分用省略号表示，并把换行替换成空格（用于列表摘要）。
std::wstring ellipsize(const std::wstring& s, size_t maxChars);

// 取路径中的文件名、去掉扩展名的文件名、所在目录。
std::wstring fileName(const std::wstring& path);
std::wstring baseName(const std::wstring& path);
std::wstring directoryOf(const std::wstring& path);

// 以二进制方式读写整个文件（内容为 UTF-8 字节），失败时抛出 std::runtime_error。
std::string readFile(const std::wstring& path);
void writeFile(const std::wstring& path, const std::string& bytes);

}  // namespace text
