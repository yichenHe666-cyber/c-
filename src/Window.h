// Win32 窗口基类：把窗口过程转发给 C++ 对象的虚函数 handleMessage。
// MainWindow 与 CanvasView 继承它，只需关心各自的消息处理逻辑。
#pragma once

#include "Win32Common.h"

class Window {
public:
    Window() = default;
    virtual ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    HWND hwnd() const { return hwnd_; }
    void invalidate() const;

protected:
    static bool registerClass(HINSTANCE instance, const wchar_t* className, HBRUSH background, HCURSOR cursor);
    HWND create(HINSTANCE instance, const wchar_t* className, const wchar_t* title, DWORD style, DWORD exStyle,
                int x, int y, int width, int height, HWND parent, HMENU menu);

    virtual LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    // 消息处理中出现未捕获异常时调用（默认弹窗提示），保证程序不会因异常退出。
    virtual void onUnhandledException(const char* what);

private:
    static LRESULT CALLBACK staticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    HWND hwnd_ = nullptr;
};
