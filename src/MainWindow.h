// 主窗口：组织菜单栏、画布视图、右侧属性/列表面板和状态栏。
// 实现 DocumentObserver 与 CanvasListener 接口，协调文档、撤销历史与图片资源。
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "AnnotationDocument.h"
#include "AppState.h"
#include "CanvasView.h"
#include "Commands.h"
#include "ImageResource.h"
#include "Window.h"

class MainWindow : public Window, public DocumentObserver, public CanvasListener {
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
        ID_FILE_COPY_ANNOTATED,
        ID_FILE_EXPORT_PREVIEW,
        ID_FILE_EXIT,
        ID_FILE_CAPTURE_SCREEN,

        ID_FILE_RECENT_BASE = 1050,
        ID_FILE_RECENT_CLEAR = 1060,

        ID_EDIT_UNDO = 1101,
        ID_EDIT_REDO,
        ID_EDIT_DELETE,
        ID_EDIT_RESET_MOVE,
        ID_EDIT_RESET_ALL_MOVES,
        ID_EDIT_CLEAR_ALL,
        ID_EDIT_ADD_GLOBAL,
        ID_EDIT_EMBED_IMAGE,

        ID_TOOL_SELECT = 1201,
        ID_TOOL_POINT,
        ID_TOOL_REGION,
        ID_TOOL_SMART,
        ID_TOOL_EXPLODE,
        ID_TOOL_ARROW,
        ID_TOOL_BRUSH,
        ID_TOOL_MOSAIC,

        ID_SMART_SENS_LOW = 1221,
        ID_SMART_SENS_MEDIUM,
        ID_SMART_SENS_HIGH,

        ID_VIEW_ZOOM_IN = 1301,
        ID_VIEW_ZOOM_OUT,
        ID_VIEW_FIT,
        ID_VIEW_ACTUAL_SIZE,
        ID_VIEW_HIDE_ANNOTATIONS,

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
    void enableSessionPersistence(const std::wstring& appDataDir);
    void enableGlobalHotKey();
    bool promptRecoveryIfAvailable();
    HACCEL acceleratorTable() const { return accel_; }
    HWND commentEditHwnd() const { return commentEdit_; }

    // 供外部或自动化稳定性测试直接调用的公共操作入口。
    void openSampleCanvas();
    void openImageFile(const std::wstring& path);
    void embedImageFile(const std::wstring& path);
    void openProjectFile(const std::wstring& path);
    void openFileByPath(const std::wstring& path);
    bool saveProjectToPath(const std::wstring& path);
    void setTool(Tool tool);
    bool commitCommentEdit();
    void dispatchCommand(WORD id) { onCommand(id, 0); }
    const AnnotationDocument& document() const { return doc_; }
    const CommandHistory& history() const { return history_; }

    // DocumentObserver
    void onDocumentChanged() override;

    // CanvasListener
    void onSelectionChanged(int id) override;
    void onAnnotationCreated(int id) override;
    void onStatusMessage(const std::wstring& message) override;
    void onErrorMessage(const std::wstring& message) override;

protected:
    LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) override;

private:
    static constexpr int kPanelWidth = 336;
    static constexpr int kMargin = 10;
    static constexpr UINT_PTR kAutoSaveTimerId = 1;
    static constexpr UINT kAutoSaveIntervalMs = 30000;
    static constexpr int kCaptureHotKeyId = 1;

    int dp(int px) const;
    void recreateFonts();
    void createMenus();
    void rebuildRecentMenu();
    void recordRecentFile(const std::wstring& path);
    void clearAutoSave();
    void performAutoSave();
    void onDpiChanged(UINT newDpi, const RECT* suggestedRect);
    void createControls(HINSTANCE instance);
    HWND createLabel(const wchar_t* text, bool bold = false);
    HWND createButton(const wchar_t* text, WORD id);
    void layoutControls(int width, int height);
    void layoutRow(const std::vector<HWND>& controls, int x, int& y, int width, int height, int gap);
    void syncUiFromDocument();
    void syncSelectionPanel();
    void syncToolButtons();
    void syncSmartSensitivityMenu();
    void updateToolButton(HWND btn, const wchar_t* name, Tool target, Tool current);
    void selectListById(int id);
    void updateTitleAndStatus();
    std::wstring defaultStem(const wchar_t* sampleFallback = L"sample") const;
    void finishWorkspaceLoad(const std::wstring& statusMsg);
    void resetWorkspace(SizeI size, const std::wstring& imagePath, CanvasSource source,
                        const std::wstring& statusMsg);

    void onCommand(WORD id, WORD notifyCode);
    void onDropFiles(HDROP drop);
    bool confirmDiscardChanges();
    void setStatus(const std::wstring& text);
    void showError(const std::wstring& title, const std::wstring& message);

    void cmdOpenImage();
    void cmdCaptureScreen();
    void cmdPasteImage();
    void cmdOpenProject();
    bool cmdSaveProject(bool saveAs);
    void cmdExportFeedbackJson();
    void cmdCopyFeedbackJson();
    void cmdCopyAnnotatedImage();
    void cmdExportPreviewPng();
    void cmdAddGlobalAnnotation();
    void cmdEmbedImage();
    void cmdDeleteSelected();
    void cmdResetMovement();
    void cmdResetAllMovements();
    void cmdToggleHideAnnotations();
    void cmdClearAll();
    void cmdValidate();
    void cmdShowStats();
    void cmdShowUsage();
    void cmdShowAbout();

    bool runExportValidation();

    AnnotationDocument doc_;
    CommandHistory history_;
    ImageResource image_;
    CanvasView canvas_;
    std::unique_ptr<RecentFiles> recentFiles_;
    std::unique_ptr<AutoSaveStore> autoSave_;

    std::wstring projectPath_;
    std::wstring statusText_ = L"就绪";
    int editingId_ = -1;
    bool commentDirty_ = false;
    bool updatingUi_ = false;
    bool firstLayout_ = true;
    UINT dpi_ = 96;
    uint64_t docChangeSeq_ = 0;
    uint64_t lastAutoSavedSeq_ = 0;

    HINSTANCE instance_ = nullptr;
    HMENU menuBar_ = nullptr;
    HMENU recentMenu_ = nullptr;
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
    HWND btnToolArrow_ = nullptr;
    HWND btnToolBrush_ = nullptr;
    HWND btnToolMosaic_ = nullptr;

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
