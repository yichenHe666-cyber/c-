#include "Win32Helper.h"

#include <commdlg.h>
#include <shlobj.h>

#include <cstring>

namespace {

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

bool setClipboardUnicodeText(const std::wstring& text) {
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

bool setClipboardDropFiles(const std::vector<std::wstring>& filePaths) {
    size_t chars = 1;  // 末尾双 NUL 的第二个结束符
    for (const std::wstring& path : filePaths) {
        if (!path.empty()) {
            chars += path.size() + 1;
        }
    }
    if (chars <= 1) {
        return false;
    }
    const size_t totalBytes = sizeof(DROPFILES) + chars * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, totalBytes);
    if (mem == nullptr) {
        return false;
    }
    auto* df = static_cast<DROPFILES*>(GlobalLock(mem));
    if (df == nullptr) {
        GlobalFree(mem);
        return false;
    }
    df->pFiles = sizeof(DROPFILES);
    df->fWide = TRUE;
    auto* dst = reinterpret_cast<wchar_t*>(reinterpret_cast<BYTE*>(df) + sizeof(DROPFILES));
    for (const std::wstring& path : filePaths) {
        if (path.empty()) {
            continue;
        }
        std::memcpy(dst, path.c_str(), (path.size() + 1) * sizeof(wchar_t));
        dst += path.size() + 1;
    }
    *dst = L'\0';
    GlobalUnlock(mem);
    if (SetClipboardData(CF_HDROP, mem) == nullptr) {
        GlobalFree(mem);
        return false;
    }
    return true;
}

}  // namespace

bool Clipboard::copyText(HWND owner, const std::wstring& text) {
    ClipboardLock lock(owner);
    if (!lock.isOpen()) {
        return false;
    }
    EmptyClipboard();
    return setClipboardUnicodeText(text);
}

bool Clipboard::copyFeedbackBundle(HWND owner, const std::wstring& jsonText,
                                   const std::vector<std::wstring>& filePaths) {
    ClipboardLock lock(owner);
    if (!lock.isOpen()) {
        return false;
    }
    EmptyClipboard();
    const bool textOk = setClipboardUnicodeText(jsonText);
    const bool filesOk = setClipboardDropFiles(filePaths);
    return textOk && filesOk;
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
