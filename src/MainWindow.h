// 主窗口：组织菜单栏、画布视图、右侧属性/列表面板和状态栏。
// 协调文档（AnnotationDocument）、撤销历史（CommandHistory）、图片资源（ImageResource）
// 以及校验、统计、项目读写和反馈导出模块。
#pragma once

#include <memory>
#include <string>

#include "AnnotationDocument.h"
#include "CanvasView.h"
#include "Commands.h"
#include "ImageResource.h"
#include "Window.h"

class MainWindow : public Window {
public:
    enum CmdId {
        ID_FILE_OPEN_IMAGE = 1001,
        ID_FILE_PASTE_IMAGE,
        ID_FILE_NEW_SAMPLE,
        ID_FILE_OPEN_PROJECT,
        ID_FILE_SAVE_PROJECT,
        ID_FILE_SAVE_PROJECT_AS,
        ID_FILE_EXPORT_JSON,
        ID_FILE_COPY_JSON,
        ID_FILE_EXPORT_PREVIEW,
        ID_FILE_EXIT,

        ID_EDIT_UNDO = 1101,
        ID_EDIT_REDO,
        ID_EDIT_DELETE,
        ID_EDIT_RESET_MOVE,
        ID_EDIT_CLEAR_ALL,
        ID_EDIT_ADD_GLOBAL,

        ID_TOOL_SELECT = 1201,
        ID_TOOL_POINT,
        ID_TOOL_REGION,
        ID_TOOL_SMART,
        ID_TOOL_EXPLODE,

        ID_VIEW_ZOOM_IN = 1301,
        ID_VIEW_ZOOM_OUT,
        ID_VIEW_FIT,

        ID_ANALYZE_VALIDATE = 1401,
        ID_ANALYZE_STATS,

        ID_ACTION_SAVE_COMMENT = 1501,
        ID_HELP_USAGE = 1601,
        ID_HELP_ABOUT,

        ID_CTRL_LIST = 2001,
        ID_CTRL_COMMENT = 2002,
    };

    MainWindow();
    ~MainWindow() override;

    bool createMain(HINSTANCE instance, int cmdShow);
    HACCEL acceleratorTable() const { return accel_; }
    HWND commentEditHwnd() const { return commentEdit_; }

    // 供外部或自动化稳定性测试直接调用的公共操作入口。
    void openSampleCanvas();
    void openImageFile(const std::wstring& path);
    void openProjectFile(const std::wstring& path);
    bool saveProjectToPath(const std::wstring& path);
    void setTool(Tool tool);
    bool commitCommentEdit();
    void dispatchCommand(WORD id) { onCommand(id, 0); }
    const AnnotationDocument& document() const { return doc_; }
    const CommandHistory& history() const { return history_; }

protected:
    LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) override;

private:
    void createMenus();
    void createControls(HINSTANCE instance);
    void layoutControls(int width, int height);
    void syncUiFromDocument();
    void syncSelectionPanel();
    void syncToolButtons();
    void updateTitleAndStatus();

    void onCommand(WORD id, WORD notifyCode);
    void onDropFiles(HDROP drop);
    bool confirmDiscardChanges();
    void setStatus(const std::wstring& text);
    void showError(const std::wstring& title, const std::wstring& message);

    void cmdOpenImage();
    void cmdPasteImage();
    void cmdOpenProject();
    bool cmdSaveProject(bool saveAs);
    void cmdExportFeedbackJson();
    void cmdCopyFeedbackJson();
    void cmdExportPreviewPng();
    void cmdAddGlobalAnnotation();
    void cmdDeleteSelected();
    void cmdResetMovement();
    void cmdClearAll();
    void cmdValidate();
    void cmdShowStats();
    void cmdShowUsage();
    void cmdShowAbout();

    std::wstring promptOpenPath(const wchar_t* title, const wchar_t* filter);
    std::wstring promptSavePath(const wchar_t* title, const wchar_t* filter, const wchar_t* defaultExt,
                                const std::wstring& suggestedName);
    bool writeTextToClipboard(const std::wstring& text);
    bool runExportValidation();

    AnnotationDocument doc_;
    CommandHistory history_;
    ImageResource image_;
    CanvasView canvas_;

    std::wstring projectPath_;
    std::wstring statusText_ = L"就绪";
    int editingId_ = -1;
    bool commentDirty_ = false;
    bool updatingUi_ = false;
    bool firstLayout_ = true;

    HINSTANCE instance_ = nullptr;
    HMENU menuBar_ = nullptr;
    HACCEL accel_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT boldFont_ = nullptr;

    // 右侧面板与状态栏控件句柄
    HWND statusBar_ = nullptr;
    HWND lblTools_ = nullptr;
    HWND btnToolSelect_ = nullptr;
    HWND btnToolPoint_ = nullptr;
    HWND btnToolRegion_ = nullptr;
    HWND btnToolSmart_ = nullptr;
    HWND btnToolExplode_ = nullptr;

    HWND btnFit_ = nullptr;
    HWND btnZoomIn_ = nullptr;
    HWND btnZoomOut_ = nullptr;
    HWND btnUndo_ = nullptr;
    HWND btnRedo_ = nullptr;

    HWND btnAddGlobal_ = nullptr;
    HWND btnDelete_ = nullptr;
    HWND btnResetMove_ = nullptr;
    HWND btnClear_ = nullptr;

    HWND lblList_ = nullptr;
    HWND listBox_ = nullptr;
    HWND lblDetail_ = nullptr;
    HWND lblComment_ = nullptr;
    HWND commentEdit_ = nullptr;
    HWND btnSaveComment_ = nullptr;
    HWND btnValidate_ = nullptr;
    HWND btnStats_ = nullptr;
    HWND btnCopyJson_ = nullptr;
    HWND btnExportJson_ = nullptr;
    HWND btnSaveProj_ = nullptr;
};
