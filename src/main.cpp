#include "MainWindow.h"

#include <commctrl.h>
#include <shellapi.h>

#include <exception>
#include <string>

#include "TextUtil.h"

namespace {

class GdiplusSession {
public:
    GdiplusSession() {
        Gdiplus::GdiplusStartupInput input;
        ok_ = (Gdiplus::GdiplusStartup(&token_, &input, nullptr) == Gdiplus::Ok);
    }
    ~GdiplusSession() {
        if (ok_) {
            Gdiplus::GdiplusShutdown(token_);
        }
    }
    GdiplusSession(const GdiplusSession&) = delete;
    GdiplusSession& operator=(const GdiplusSession&) = delete;
    bool ok() const { return ok_; }

private:
    ULONG_PTR token_ = 0;
    bool ok_ = false;
};

void openInitialArgument(MainWindow& win) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr) {
        return;
    }
    struct Guard {
        LPWSTR* ptr;
        ~Guard() { LocalFree(ptr); }
    } guard{argv};

    if (argc < 2) {
        return;
    }
    const std::wstring path = argv[1];
    const size_t dot = path.find_last_of(L'.');
    std::wstring ext = dot == std::wstring::npos ? L"" : path.substr(dot);
    for (wchar_t& c : ext) {
        c = static_cast<wchar_t>(towlower(c));
    }
    try {
        if (ext == L".ehproj") {
            win.openProjectFile(path);
        } else {
            win.openImageFile(path);
        }
    } catch (const std::exception& e) {
        const std::wstring msg = L"无法打开启动参数指定的文件：\r\n" + text::toWide(e.what());
        MessageBoxW(win.hwnd(), msg.c_str(), L"EditHere Lite", MB_OK | MB_ICONWARNING);
    }
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int cmdShow) {
    SetProcessDPIAware();

    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_BAR_CLASSES};
    InitCommonControlsEx(&icc);

    GdiplusSession gdiplus;
    if (!gdiplus.ok()) {
        MessageBoxW(nullptr, L"初始化 GDI+ 图形引擎失败。", L"EditHere Lite", MB_OK | MB_ICONERROR);
        return 1;
    }

    MainWindow mainWindow;
    if (!mainWindow.createMain(instance, cmdShow)) {
        MessageBoxW(nullptr, L"创建主窗口失败。", L"EditHere Lite", MB_OK | MB_ICONERROR);
        return 1;
    }

    openInitialArgument(mainWindow);

    MSG msg{};
    const HACCEL accel = mainWindow.acceleratorTable();
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        const HWND focus = GetFocus();
        const bool inCommentEdit = (focus == mainWindow.commentEditHwnd());

        if (msg.message == WM_KEYDOWN && !inCommentEdit) {
            const bool noMod = !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000);
            if (noMod && msg.wParam >= '1' && msg.wParam <= '5') {
                mainWindow.setTool(static_cast<Tool>(msg.wParam - '1'));
                continue;
            }
        }

        const bool isEditControlKey =
            msg.message == WM_KEYDOWN &&
            (msg.wParam == VK_DELETE ||
             ((GetKeyState(VK_CONTROL) & 0x8000) &&
              (msg.wParam == 'Z' || msg.wParam == 'Y' || msg.wParam == 'C' || msg.wParam == 'X' ||
               msg.wParam == 'V' || msg.wParam == 'A')));

        if (accel != nullptr && !(inCommentEdit && isEditControlKey) &&
            TranslateAcceleratorW(mainWindow.hwnd(), accel, &msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
