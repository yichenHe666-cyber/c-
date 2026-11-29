// Win32 通用辅助类：系统剪贴板写入与文件选择对话框封装。
#pragma once

#include <string>

#include "Win32Common.h"

class Clipboard {
public:
    static bool copyText(HWND owner, const std::wstring& text);
};

class FileDialog {
public:
    static std::wstring openFile(HWND owner, const wchar_t* title, const wchar_t* filter);
    static std::wstring saveFile(HWND owner, const wchar_t* title, const wchar_t* filter,
                                 const wchar_t* defaultExt, const std::wstring& suggestedName);
};
