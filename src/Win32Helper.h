// Win32 通用辅助类：系统剪贴板写入与文件选择对话框封装。
#pragma once

#include <string>
#include <vector>

#include "Win32Common.h"

class Clipboard {
public:
    static bool copyText(HWND owner, const std::wstring& text);
    // 同时向剪贴板写入文本（CF_UNICODETEXT）和配套文件列表（CF_HDROP），方便粘贴到文本或 AI 对话框。
    static bool copyFeedbackBundle(HWND owner, const std::wstring& jsonText,
                                   const std::vector<std::wstring>& filePaths);
};

class FileDialog {
public:
    static std::wstring openFile(HWND owner, const wchar_t* title, const wchar_t* filter);
    static std::wstring saveFile(HWND owner, const wchar_t* title, const wchar_t* filter,
                                 const wchar_t* defaultExt, const std::wstring& suggestedName);
};

class DpiHelper {
public:
    static void enablePerMonitorDpiAwareness();
    static UINT windowDpi(HWND hwnd);
    static int scale(int px, UINT dpi);
    static float scaleFactor(UINT dpi);
};
