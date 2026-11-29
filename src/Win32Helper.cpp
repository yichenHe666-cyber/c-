#include "Win32Helper.h"

#include <commdlg.h>

#include <cstring>

class ClipboardLock {
public:
    explicit ClipboardLock(HWND owner) : opened_(OpenClipboard(owner) != FALSE) {}
    ~ClipboardLock() {
        if (opened_) {
            CloseClipboard();
        }
    }
    ClipboardLock(const ClipboardLock&) = delete;
    ClipboardLock& operator=(const ClipboardLock&) = delete;

    bool isOpen() const { return opened_; }

private:
    bool opened_ = false;
};

bool Clipboard::copyText(HWND owner, const std::wstring& text) {
    ClipboardLock lock(owner);
    if (!lock.isOpen()) {
        return false;
    }
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem == nullptr) {
        return false;
    }
    void* ptr = GlobalLock(mem);
    if (ptr == nullptr) {
        GlobalFree(mem);
        return false;
    }
    std::memcpy(ptr, text.c_str(), bytes);
    GlobalUnlock(mem);
    if (SetClipboardData(CF_UNICODETEXT, mem) == nullptr) {
        GlobalFree(mem);
        return false;
    }
    return true;
}

std::wstring FileDialog::openFile(HWND owner, const wchar_t* title, const wchar_t* filter) {
    wchar_t path[MAX_PATH] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&ofn) ? std::wstring(path) : std::wstring();
}

std::wstring FileDialog::saveFile(HWND owner, const wchar_t* title, const wchar_t* filter,
                                  const wchar_t* defaultExt, const std::wstring& suggestedName) {
    wchar_t path[MAX_PATH] = L"";
    wcsncpy_s(path, suggestedName.c_str(), MAX_PATH - 1);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = defaultExt;
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetSaveFileNameW(&ofn) ? std::wstring(path) : std::wstring();
}
