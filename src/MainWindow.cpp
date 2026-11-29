#include "MainWindow.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "AnnotationStatistics.h"
#include "FeedbackValidator.h"
#include "Serialization.h"
#include "TextUtil.h"

namespace {
constexpr wchar_t kMainClassName[] = L"EditHereLiteMainWindow";
constexpr int kPanelWidth = 336;
constexpr int kMargin = 10;
}  // namespace

MainWindow::MainWindow() : canvas_(doc_, history_, image_) {}

MainWindow::~MainWindow() {
    if (accel_ != nullptr) {
        DestroyAcceleratorTable(accel_);
        accel_ = nullptr;
    }
    if (uiFont_ != nullptr) {
        DeleteObject(uiFont_);
        uiFont_ = nullptr;
    }
    if (boldFont_ != nullptr) {
        DeleteObject(boldFont_);
        boldFont_ = nullptr;
    }
}

bool MainWindow::createMain(HINSTANCE instance, int cmdShow) {
    instance_ = instance;
    if (!registerClass(instance, kMainClassName, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1),
                       LoadCursorW(nullptr, IDC_ARROW))) {
        return false;
    }
    createMenus();

    const int screenW = GetSystemMetrics(SM_CXSCREEN);
    const int screenH = GetSystemMetrics(SM_CYSCREEN);
    const int initW = std::min(1360, std::max(980, screenW - 80));
    const int initH = std::min(860, std::max(640, screenH - 80));
    const int initX = std::max(0, (screenW - initW) / 2);
    const int initY = std::max(0, (screenH - initH) / 2);

    if (create(instance, kMainClassName, L"EditHere Lite (C++ 原生图形版)",
               WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 0, initX, initY, initW, initH, nullptr, menuBar_) == nullptr) {
        return false;
    }

    ACCEL accels[] = {
        {FCONTROL | FVIRTKEY, 'O', ID_FILE_OPEN_IMAGE},
        {FCONTROL | FVIRTKEY, 'V', ID_FILE_PASTE_IMAGE},
        {FCONTROL | FVIRTKEY, 'N', ID_FILE_NEW_SAMPLE},
        {FCONTROL | FSHIFT | FVIRTKEY, 'O', ID_FILE_OPEN_PROJECT},
        {FCONTROL | FVIRTKEY, 'S', ID_FILE_SAVE_PROJECT},
        {FCONTROL | FVIRTKEY, 'E', ID_FILE_EXPORT_JSON},
        {FCONTROL | FVIRTKEY, 'Z', ID_EDIT_UNDO},
        {FCONTROL | FVIRTKEY, 'Y', ID_EDIT_REDO},
        {FCONTROL | FVIRTKEY, 'G', ID_EDIT_ADD_GLOBAL},
        {FVIRTKEY, VK_DELETE, ID_EDIT_DELETE},
        {FCONTROL | FVIRTKEY, VK_OEM_PLUS, ID_VIEW_ZOOM_IN},
        {FCONTROL | FVIRTKEY, VK_ADD, ID_VIEW_ZOOM_IN},
        {FCONTROL | FVIRTKEY, VK_OEM_MINUS, ID_VIEW_ZOOM_OUT},
        {FCONTROL | FVIRTKEY, VK_SUBTRACT, ID_VIEW_ZOOM_OUT},
        {FCONTROL | FVIRTKEY, '0', ID_VIEW_FIT},
        {FCONTROL | FVIRTKEY, VK_RETURN, ID_ACTION_SAVE_COMMENT},
        {FVIRTKEY, VK_F5, ID_ANALYZE_VALIDATE},
        {FVIRTKEY, VK_F6, ID_ANALYZE_STATS},
        {FVIRTKEY, VK_F1, ID_HELP_USAGE},
    };
    accel_ = CreateAcceleratorTableW(accels, static_cast<int>(sizeof(accels) / sizeof(accels[0])));

    ShowWindow(hwnd(), cmdShow);
    UpdateWindow(hwnd());
    openSampleCanvas();
    return true;
}

void MainWindow::createMenus() {
    menuBar_ = CreateMenu();

    HMENU fileMenu = CreatePopupMenu();
    AppendMenuW(fileMenu, MF_STRING, ID_FILE_OPEN_IMAGE, L"打开图片(&O)...\tCtrl+O");
    AppendMenuW(fileMenu, MF_STRING, ID_FILE_PASTE_IMAGE, L"粘贴剪贴板图片(&P)\tCtrl+V");
    AppendMenuW(fileMenu, MF_STRING, ID_FILE_NEW_SAMPLE, L"新建示例画布(&N)\tCtrl+N");
    AppendMenuW(fileMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(fileMenu, MF_STRING, ID_FILE_OPEN_PROJECT, L"打开项目(.ehproj)...\tCtrl+Shift+O");
    AppendMenuW(fileMenu, MF_STRING, ID_FILE_SAVE_PROJECT, L"保存项目(&S)\tCtrl+S");
    AppendMenuW(fileMenu, MF_STRING, ID_FILE_SAVE_PROJECT_AS, L"项目另存为(&A)...");
    AppendMenuW(fileMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(fileMenu, MF_STRING, ID_FILE_EXPORT_JSON, L"导出反馈 JSON(&E)...\tCtrl+E");
    AppendMenuW(fileMenu, MF_STRING, ID_FILE_COPY_JSON, L"复制反馈 JSON 到剪贴板(&C)");
    AppendMenuW(fileMenu, MF_STRING, ID_FILE_EXPORT_PREVIEW, L"导出批注预览图(PNG)...");
    AppendMenuW(fileMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(fileMenu, MF_STRING, ID_FILE_EXIT, L"退出(&X)\tAlt+F4");

    HMENU editMenu = CreatePopupMenu();
    AppendMenuW(editMenu, MF_STRING, ID_EDIT_UNDO, L"撤销(&U)\tCtrl+Z");
    AppendMenuW(editMenu, MF_STRING, ID_EDIT_REDO, L"重做(&R)\tCtrl+Y");
    AppendMenuW(editMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(editMenu, MF_STRING, ID_EDIT_ADD_GLOBAL, L"添加全局意见(&G)\tCtrl+G");
    AppendMenuW(editMenu, MF_STRING, ID_EDIT_DELETE, L"删除选中批注(&D)\tDelete");
    AppendMenuW(editMenu, MF_STRING, ID_EDIT_RESET_MOVE, L"复原大爆炸位移(&M)");
    AppendMenuW(editMenu, MF_STRING, ID_EDIT_CLEAR_ALL, L"清空全部批注(&L)");

    HMENU toolMenu = CreatePopupMenu();
    AppendMenuW(toolMenu, MF_STRING, ID_TOOL_SELECT, L"选择 / 平移(&S)\t1");
    AppendMenuW(toolMenu, MF_STRING, ID_TOOL_POINT, L"点批注(&P)\t2");
    AppendMenuW(toolMenu, MF_STRING, ID_TOOL_REGION, L"框批注(&R)\t3");
    AppendMenuW(toolMenu, MF_STRING, ID_TOOL_SMART, L"智能选块(&B)\t4");
    AppendMenuW(toolMenu, MF_STRING, ID_TOOL_EXPLODE, L"大爆炸布局移动(&E)\t5");
    AppendMenuW(toolMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(toolMenu, MF_STRING, ID_VIEW_ZOOM_IN, L"放大(&I)\tCtrl++");
    AppendMenuW(toolMenu, MF_STRING, ID_VIEW_ZOOM_OUT, L"缩小(&O)\tCtrl+-");
    AppendMenuW(toolMenu, MF_STRING, ID_VIEW_FIT, L"适应窗口(&F)\tCtrl+0");

    HMENU analyzeMenu = CreatePopupMenu();
    AppendMenuW(analyzeMenu, MF_STRING, ID_ANALYZE_VALIDATE, L"校验反馈业务规则(&V)\tF5");
    AppendMenuW(analyzeMenu, MF_STRING, ID_ANALYZE_STATS, L"查看批注统计报告(&S)\tF6");

    HMENU helpMenu = CreatePopupMenu();
    AppendMenuW(helpMenu, MF_STRING, ID_HELP_USAGE, L"操作指南(&U)\tF1");
    AppendMenuW(helpMenu, MF_STRING, ID_HELP_ABOUT, L"关于(&A)");

    AppendMenuW(menuBar_, MF_POPUP, reinterpret_cast<UINT_PTR>(fileMenu), L"文件(&F)");
    AppendMenuW(menuBar_, MF_POPUP, reinterpret_cast<UINT_PTR>(editMenu), L"编辑(&E)");
    AppendMenuW(menuBar_, MF_POPUP, reinterpret_cast<UINT_PTR>(toolMenu), L"工具(&T)");
    AppendMenuW(menuBar_, MF_POPUP, reinterpret_cast<UINT_PTR>(analyzeMenu), L"分析(&A)");
    AppendMenuW(menuBar_, MF_POPUP, reinterpret_cast<UINT_PTR>(helpMenu), L"帮助(&H)");
}

void MainWindow::createControls(HINSTANCE instance) {
    uiFont_ = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    boldFont_ = CreateFontW(-14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");

    canvas_.createChild(instance, hwnd());
    canvas_.setCallbacks({
        [this](int id) {
            commitCommentEdit();
            syncSelectionPanel();
            for (int i = 0; i < static_cast<int>(doc_.count()); ++i) {
                if (static_cast<int>(SendMessageW(listBox_, LB_GETITEMDATA, i, 0)) == id) {
                    updatingUi_ = true;
                    SendMessageW(listBox_, LB_SETCURSEL, i, 0);
                    updatingUi_ = false;
                    break;
                }
            }
            if (id < 0) {
                updatingUi_ = true;
                SendMessageW(listBox_, LB_SETCURSEL, -1, 0);
                updatingUi_ = false;
            }
        },
        [this](int) {
            syncSelectionPanel();
            SetFocus(commentEdit_);
        },
        [this](const std::wstring& s) { setStatus(s); },
        [this](const std::wstring& e) { showError(L"操作错误", e); },
    });

    doc_.setChangeListener([this]() { syncUiFromDocument(); });

    auto mkLabel = [&](const wchar_t* text, bool bold = false) {
        HWND h = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd(), nullptr, instance,
                                 nullptr);
        SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(bold ? boldFont_ : uiFont_), TRUE);
        return h;
    };
    auto mkBtn = [&](const wchar_t* text, WORD id) {
        HWND h = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 10, 10,
                                 hwnd(), reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), instance, nullptr);
        SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);
        return h;
    };

    lblTools_ = mkLabel(L"工具模式", true);
    btnToolSelect_ = mkBtn(L"选择 [1]", ID_TOOL_SELECT);
    btnToolPoint_ = mkBtn(L"点批注 [2]", ID_TOOL_POINT);
    btnToolRegion_ = mkBtn(L"框批注 [3]", ID_TOOL_REGION);
    btnToolSmart_ = mkBtn(L"智能选块 [4]", ID_TOOL_SMART);
    btnToolExplode_ = mkBtn(L"大爆炸 [5]", ID_TOOL_EXPLODE);

    btnFit_ = mkBtn(L"适应", ID_VIEW_FIT);
    btnZoomIn_ = mkBtn(L"放大", ID_VIEW_ZOOM_IN);
    btnZoomOut_ = mkBtn(L"缩小", ID_VIEW_ZOOM_OUT);
    btnUndo_ = mkBtn(L"撤销", ID_EDIT_UNDO);
    btnRedo_ = mkBtn(L"重做", ID_EDIT_REDO);

    btnAddGlobal_ = mkBtn(L"全局意见", ID_EDIT_ADD_GLOBAL);
    btnDelete_ = mkBtn(L"删除", ID_EDIT_DELETE);
    btnResetMove_ = mkBtn(L"复原位移", ID_EDIT_RESET_MOVE);
    btnClear_ = mkBtn(L"清空", ID_EDIT_CLEAR_ALL);

    lblList_ = mkLabel(L"批注列表 (0)", true);
    listBox_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                               WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                               0, 0, 10, 10, hwnd(), reinterpret_cast<HMENU>(static_cast<UINT_PTR>(ID_CTRL_LIST)),
                               instance, nullptr);
    SendMessageW(listBox_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);

    lblDetail_ = mkLabel(L"未选中批注");
    lblComment_ = mkLabel(L"修改意见（Ctrl+Enter 确认）", true);
    commentEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, 0, 0, 10, 10,
        hwnd(), reinterpret_cast<HMENU>(static_cast<UINT_PTR>(ID_CTRL_COMMENT)), instance, nullptr);
    SendMessageW(commentEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);
    SendMessageW(commentEdit_, EM_SETLIMITTEXT, Annotation::kMaxCommentLength, 0);
    EnableWindow(commentEdit_, FALSE);

    btnSaveComment_ = mkBtn(L"保存意见", ID_ACTION_SAVE_COMMENT);
    btnValidate_ = mkBtn(L"规则校验", ID_ANALYZE_VALIDATE);
    btnStats_ = mkBtn(L"统计报告", ID_ANALYZE_STATS);

    btnCopyJson_ = mkBtn(L"复制 JSON", ID_FILE_COPY_JSON);
    btnExportJson_ = mkBtn(L"导出 JSON", ID_FILE_EXPORT_JSON);
    btnSaveProj_ = mkBtn(L"保存项目", ID_FILE_SAVE_PROJECT);

    statusBar_ = CreateWindowExW(0, STATUSCLASSNAMEW, nullptr, WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0, 0, 0,
                                 hwnd(), nullptr, instance, nullptr);
    SendMessageW(statusBar_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);
    syncToolButtons();
}

void MainWindow::layoutControls(int width, int height) {
    if (statusBar_ == nullptr) {
        return;
    }
    SendMessageW(statusBar_, WM_SIZE, 0, 0);
    RECT sbRect{};
    GetWindowRect(statusBar_, &sbRect);
    const int sbH = sbRect.bottom - sbRect.top;

    const int parts[3] = {std::max(260, width - 360), std::max(360, width - 110), -1};
    SendMessageW(statusBar_, SB_SETPARTS, 3, reinterpret_cast<LPARAM>(parts));

    const int workH = std::max(200, height - sbH);
    const int panelW = std::min(kPanelWidth, std::max(260, width / 3));
    const int canvasW = std::max(100, width - panelW);
    MoveWindow(canvas_.hwnd(), 0, 0, canvasW, workH, TRUE);

    const int px = canvasW + kMargin;
    const int pw = std::max(120, panelW - kMargin * 2);
    const int gap = 6;
    const int btnH = 28;
    const int lblH = 20;
    int y = kMargin;

    auto placeRow = [&](std::initializer_list<HWND> controls, int h) {
        const int n = static_cast<int>(controls.size());
        const int cellW = (pw - gap * (n - 1)) / n;
        int x = px;
        int idx = 0;
        for (HWND c : controls) {
            const int w = (idx == n - 1) ? (px + pw - x) : cellW;
            MoveWindow(c, x, y, w, h, TRUE);
            x += w + gap;
            ++idx;
        }
        y += h + gap;
    };

    MoveWindow(lblTools_, px, y, pw, lblH, TRUE);
    y += lblH + 4;
    placeRow({btnToolSelect_, btnToolPoint_, btnToolRegion_}, btnH);
    placeRow({btnToolSmart_, btnToolExplode_}, btnH);
    placeRow({btnFit_, btnZoomIn_, btnZoomOut_, btnUndo_, btnRedo_}, btnH);
    placeRow({btnAddGlobal_, btnDelete_, btnResetMove_, btnClear_}, btnH);

    // 底部区域从下往上计算，中间弹性空间全部给批注列表。
    const int bottomFixed = (btnH + gap) * 2 + 104 + gap + lblH + 4 + 38 + gap;
    const int listY = y + lblH + 4;
    const int listH = std::max(90, workH - kMargin - bottomFixed - listY);

    MoveWindow(lblList_, px, y, pw, lblH, TRUE);
    MoveWindow(listBox_, px, listY, pw, listH, TRUE);
    y = listY + listH + gap;

    MoveWindow(lblDetail_, px, y, pw, 38, TRUE);
    y += 38 + gap;

    MoveWindow(lblComment_, px, y, pw, lblH, TRUE);
    y += lblH + 4;
    MoveWindow(commentEdit_, px, y, pw, 104, TRUE);
    y += 104 + gap;

    placeRow({btnSaveComment_, btnValidate_, btnStats_}, btnH);
    placeRow({btnCopyJson_, btnExportJson_, btnSaveProj_}, btnH);
}

void MainWindow::syncUiFromDocument() {
    updatingUi_ = true;
    const int curSelId = canvas_.selectedId();
    SendMessageW(listBox_, LB_RESETCONTENT, 0, 0);
    int selectIdx = -1;
    for (size_t i = 0; i < doc_.count(); ++i) {
        const Annotation* a = doc_.at(i);
        const std::wstring text = a->summary();
        const LRESULT idx = SendMessageW(listBox_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
        if (idx >= 0) {
            SendMessageW(listBox_, LB_SETITEMDATA, static_cast<WPARAM>(idx), static_cast<LPARAM>(a->id()));
            if (a->id() == curSelId) {
                selectIdx = static_cast<int>(idx);
            }
        }
    }
    if (selectIdx >= 0) {
        SendMessageW(listBox_, LB_SETCURSEL, selectIdx, 0);
    } else if (curSelId >= 0) {
        canvas_.select(-1);
    }
    updatingUi_ = false;

    const std::wstring title = L"批注列表 (" + std::to_wstring(doc_.count()) + L")";
    SetWindowTextW(lblList_, title.c_str());

    EnableWindow(btnUndo_, history_.canUndo());
    EnableWindow(btnRedo_, history_.canRedo());
    EnableWindow(btnClear_, !doc_.empty());

    syncSelectionPanel();
    updateTitleAndStatus();
    canvas_.invalidate();
}

void MainWindow::syncSelectionPanel() {
    const Annotation* sel = doc_.findById(canvas_.selectedId());
    updatingUi_ = true;
    if (sel == nullptr) {
        editingId_ = -1;
        commentDirty_ = false;
        SetWindowTextW(lblDetail_, L"未选中批注（点击画布或列表选择）");
        SetWindowTextW(commentEdit_, L"");
        EnableWindow(commentEdit_, FALSE);
        EnableWindow(btnSaveComment_, FALSE);
        EnableWindow(btnDelete_, FALSE);
        EnableWindow(btnResetMove_, FALSE);
    } else {
        const bool preserveDraft = (sel->id() == editingId_ && commentDirty_);
        editingId_ = sel->id();
        std::wstring info = L"#" + std::to_wstring(sel->number()) + L"  " + sel->kindLabel() + L"\r\n";
        if (const auto* p = dynamic_cast<const PointAnnotation*>(sel)) {
            info += L"位置 (" + std::to_wstring(p->position().x) + L", " + std::to_wstring(p->position().y) + L")";
        } else if (const auto* r = dynamic_cast<const RegionAnnotation*>(sel)) {
            const RectI& src = r->source();
            info += L"原区 (" + std::to_wstring(src.x1) + L"," + std::to_wstring(src.y1) + L") " +
                    std::to_wstring(src.width()) + L"×" + std::to_wstring(src.height());
            if (r->isMoved()) {
                wchar_t buf[96];
                std::swprintf(buf, 96, L"  位移(%+d,%+d) 缩放%.2f×%.2f", r->target().x1 - src.x1,
                              r->target().y1 - src.y1, r->scaleX(), r->scaleY());
                info += buf;
            }
        } else {
            info += L"作用于整张画面的总体要求";
        }
        SetWindowTextW(lblDetail_, info.c_str());
        if (!preserveDraft) {
            commentDirty_ = false;
            SetWindowTextW(commentEdit_, sel->comment().c_str());
        }
        EnableWindow(commentEdit_, TRUE);
        EnableWindow(btnSaveComment_, TRUE);
        EnableWindow(btnDelete_, TRUE);
        const auto* region = dynamic_cast<const RegionAnnotation*>(sel);
        EnableWindow(btnResetMove_, region != nullptr && region->isMoved());
    }
    updatingUi_ = false;
}

void MainWindow::syncToolButtons() {
    const Tool t = canvas_.tool();
    auto setLabel = [&](HWND btn, const wchar_t* name, Tool target) {
        const std::wstring s = (t == target) ? (std::wstring(L"● ") + name) : std::wstring(name);
        SetWindowTextW(btn, s.c_str());
    };
    setLabel(btnToolSelect_, L"选择 [1]", Tool::Select);
    setLabel(btnToolPoint_, L"点批注 [2]", Tool::Point);
    setLabel(btnToolRegion_, L"框批注 [3]", Tool::Region);
    setLabel(btnToolSmart_, L"智能选块 [4]", Tool::SmartRegion);
    setLabel(btnToolExplode_, L"大爆炸 [5]", Tool::Explode);

    if (menuBar_ != nullptr) {
        CheckMenuRadioItem(menuBar_, ID_TOOL_SELECT, ID_TOOL_EXPLODE,
                           ID_TOOL_SELECT + static_cast<UINT>(t), MF_BYCOMMAND);
    }
}

void MainWindow::updateTitleAndStatus() {
    std::wstring docName;
    if (!projectPath_.empty()) {
        docName = text::fileName(projectPath_);
    } else if (!doc_.imagePath().empty()) {
        docName = text::fileName(doc_.imagePath());
    } else if (doc_.isSampleCanvas()) {
        docName = L"示例画布";
    } else {
        docName = L"未打开图片";
    }

    std::wstring title = docName;
    if (doc_.isDirty()) {
        title += L" *";
    }
    title += L" - EditHere Lite (C++)";
    SetWindowTextW(hwnd(), title.c_str());

    if (statusBar_ != nullptr) {
        std::wstring summary = std::to_wstring(doc_.canvas().width) + L"×" + std::to_wstring(doc_.canvas().height) +
                               L"  |  批注 " + std::to_wstring(doc_.count()) + L" 条" +
                               (doc_.isDirty() ? L"  [未保存]" : L"");
        SendMessageW(statusBar_, SB_SETTEXTW, 1, reinterpret_cast<LPARAM>(summary.c_str()));

        std::wstring zoomStr = std::to_wstring(static_cast<int>(std::lround(canvas_.zoom() * 100))) + L"%";
        SendMessageW(statusBar_, SB_SETTEXTW, 2, reinterpret_cast<LPARAM>(zoomStr.c_str()));
    }
}

void MainWindow::setStatus(const std::wstring& text) {
    statusText_ = text;
    if (statusBar_ != nullptr) {
        SendMessageW(statusBar_, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(statusText_.c_str()));
        std::wstring zoomStr = std::to_wstring(static_cast<int>(std::lround(canvas_.zoom() * 100))) + L"%";
        SendMessageW(statusBar_, SB_SETTEXTW, 2, reinterpret_cast<LPARAM>(zoomStr.c_str()));
    }
}

void MainWindow::showError(const std::wstring& title, const std::wstring& message) {
    MessageBoxW(hwnd(), message.c_str(), title.c_str(), MB_OK | MB_ICONERROR);
}

bool MainWindow::commitCommentEdit() {
    if (!commentDirty_ || editingId_ <= 0) {
        return false;
    }
    Annotation* target = doc_.findById(editingId_);
    if (target == nullptr) {
        commentDirty_ = false;
        return false;
    }
    const int len = GetWindowTextLengthW(commentEdit_);
    std::wstring textBuf(static_cast<size_t>(len) + 1, L'\0');
    GetWindowTextW(commentEdit_, textBuf.data(), len + 1);
    textBuf.resize(static_cast<size_t>(len));

    commentDirty_ = false;
    if (textBuf == target->comment()) {
        return false;
    }
    auto before = target->clone();
    target->setComment(textBuf);
    history_.record(std::make_unique<ModifyAnnotationCommand>(std::move(before), target->clone(), L"编辑修改意见"));
    doc_.notifyChanged();
    setStatus(L"已更新 #" + std::to_wstring(target->number()) + L" 的修改意见");
    return true;
}

void MainWindow::setTool(Tool tool) {
    canvas_.setTool(tool);
    syncToolButtons();
}

void MainWindow::openSampleCanvas() {
    if (!confirmDiscardChanges()) {
        return;
    }
    const SizeI size{1120, 760};
    image_.createSample(size);
    projectPath_.clear();
    history_.clear();
    canvas_.clearSmartBlockCache();
    doc_.reset(size, L"");
    canvas_.fitToWindow();
    setStatus(L"已创建示例商城画布，可直接点批注、框批注、智能选块或大爆炸");
}

void MainWindow::openImageFile(const std::wstring& path) {
    if (!confirmDiscardChanges()) {
        return;
    }
    image_.loadFromFile(path);
    projectPath_.clear();
    history_.clear();
    canvas_.clearSmartBlockCache();
    doc_.reset(image_.size(), path);
    canvas_.fitToWindow();
    setStatus(L"已打开图片：" + text::fileName(path));
}

void MainWindow::openProjectFile(const std::wstring& path) {
    if (!confirmDiscardChanges()) {
        return;
    }
    const std::string bytes = text::readFile(path);
    ProjectSerializer ser;
    auto loaded = ser.load(bytes, path);

    if (loaded.imagePath.empty()) {
        image_.createSample(loaded.canvas);
    } else {
        image_.loadFromFile(loaded.imagePath);
    }
    projectPath_ = path;
    history_.clear();
    canvas_.clearSmartBlockCache();
    ser.apply(loaded, doc_);
    canvas_.fitToWindow();
    setStatus(L"已打开项目：" + text::fileName(path));
}

bool MainWindow::saveProjectToPath(const std::wstring& path) {
    commitCommentEdit();
    const std::string json = ProjectSerializer().save(doc_);
    text::writeFile(path, json);
    projectPath_ = path;
    doc_.markClean();
    updateTitleAndStatus();
    setStatus(L"项目已保存：" + text::fileName(path));
    return true;
}

bool MainWindow::confirmDiscardChanges() {
    commitCommentEdit();
    if (!doc_.isDirty()) {
        return true;
    }
    const int res = MessageBoxW(hwnd(), L"当前批注尚未保存到项目文件，是否先保存？", L"EditHere Lite",
                                MB_YESNOCANCEL | MB_ICONQUESTION);
    if (res == IDCANCEL) {
        return false;
    }
    if (res == IDYES) {
        return cmdSaveProject(false);
    }
    return true;
}

void MainWindow::cmdOpenImage() {
    const std::wstring path =
        promptOpenPath(L"打开图片", L"图片文件 (*.png;*.jpg;*.jpeg;*.bmp;*.gif)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0所有文件 (*.*)\0*.*\0");
    if (!path.empty()) {
        openImageFile(path);
    }
}

void MainWindow::cmdPasteImage() {
    if (!confirmDiscardChanges()) {
        return;
    }
    image_.loadFromClipboard(hwnd());
    projectPath_.clear();
    history_.clear();
    canvas_.clearSmartBlockCache();
    doc_.reset(image_.size(), L"");
    canvas_.fitToWindow();
    setStatus(L"已从剪贴板粘贴图片（" + std::to_wstring(image_.size().width) + L"×" +
              std::to_wstring(image_.size().height) + L"）");
}

void MainWindow::cmdOpenProject() {
    const std::wstring path =
        promptOpenPath(L"打开项目文件", L"EditHere Lite 项目 (*.ehproj)\0*.ehproj\0所有文件 (*.*)\0*.*\0");
    if (!path.empty()) {
        openProjectFile(path);
    }
}

bool MainWindow::cmdSaveProject(bool saveAs) {
    commitCommentEdit();
    if (!doc_.hasCanvas()) {
        showError(L"无法保存", L"当前没有打开画布");
        return false;
    }
    std::wstring target = projectPath_;
    if (saveAs || target.empty()) {
        const std::wstring base = doc_.imagePath().empty() ? L"annotation" : text::baseName(doc_.imagePath());
        target = promptSavePath(L"保存项目", L"EditHere Lite 项目 (*.ehproj)\0*.ehproj\0", L"ehproj", base + L".ehproj");
        if (target.empty()) {
            return false;
        }
    }
    return saveProjectToPath(target);
}

bool MainWindow::runExportValidation() {
    commitCommentEdit();
    const auto issues = FeedbackValidator().validate(doc_);
    if (issues.empty()) {
        return true;
    }
    const std::wstring report = FeedbackValidator::format(issues, doc_);
    if (FeedbackValidator::hasErrors(issues)) {
        MessageBoxW(hwnd(), (L"存在阻塞导出的错误，请先修正：\r\n\r\n" + report).c_str(), L"导出前校验未通过",
                    MB_OK | MB_ICONERROR);
        return false;
    }
    const int res = MessageBoxW(hwnd(), (report + L"\r\n存在上述警告，是否仍继续导出？").c_str(), L"校验警告",
                                MB_YESNO | MB_ICONWARNING);
    return res == IDYES;
}

void MainWindow::cmdExportFeedbackJson() {
    if (!runExportValidation()) {
        return;
    }
    const std::wstring imgName = doc_.imagePath().empty() ? L"sample.png" : text::fileName(doc_.imagePath());
    const std::wstring suggested = text::baseName(imgName) + L".feedback.json";
    const std::wstring path =
        promptSavePath(L"导出反馈 JSON", L"JSON 文件 (*.json)\0*.json\0", L"json", suggested);
    if (path.empty()) {
        return;
    }
    const JsonValue fb = FeedbackExporter().build(doc_, imgName);
    text::writeFile(path, fb.dump(2));
    setStatus(L"已导出 feedback-minimal-4 JSON：" + text::fileName(path));
}

void MainWindow::cmdCopyFeedbackJson() {
    if (!runExportValidation()) {
        return;
    }
    const std::wstring imgName = doc_.imagePath().empty() ? L"sample.png" : text::fileName(doc_.imagePath());
    const JsonValue fb = FeedbackExporter().build(doc_, imgName);
    if (writeTextToClipboard(text::toWide(fb.dump(2)))) {
        setStatus(L"已复制 feedback-minimal-4 JSON 到剪贴板");
    } else {
        showError(L"复制失败", L"无法写入系统剪贴板");
    }
}

void MainWindow::cmdExportPreviewPng() {
    commitCommentEdit();
    if (!doc_.hasCanvas() || !image_.isLoaded()) {
        showError(L"无法导出", L"当前没有打开画布");
        return;
    }
    const std::wstring base = doc_.imagePath().empty() ? L"sample" : text::baseName(doc_.imagePath());
    const std::wstring path =
        promptSavePath(L"导出批注预览图", L"PNG 图片 (*.png)\0*.png\0", L"png", base + L"_annotated.png");
    if (path.empty()) {
        return;
    }
    image_.saveAnnotatedPreviewPng(path, doc_);
    setStatus(L"已导出批注预览图：" + text::fileName(path));
}

void MainWindow::cmdAddGlobalAnnotation() {
    commitCommentEdit();
    if (!doc_.hasCanvas()) {
        showError(L"提示", L"请先打开图片或新建示例画布");
        return;
    }
    auto g = std::make_unique<GlobalAnnotation>(doc_.allocateId());
    const int id = g->id();
    history_.execute(std::make_unique<AddAnnotationCommand>(std::move(g)), doc_);
    canvas_.select(id);
    syncSelectionPanel();
    for (int i = 0; i < static_cast<int>(doc_.count()); ++i) {
        if (static_cast<int>(SendMessageW(listBox_, LB_GETITEMDATA, i, 0)) == id) {
            updatingUi_ = true;
            SendMessageW(listBox_, LB_SETCURSEL, i, 0);
            updatingUi_ = false;
            break;
        }
    }
    SetFocus(commentEdit_);
    setStatus(L"已添加全局意见，请在右侧输入总体修改建议");
}

void MainWindow::cmdDeleteSelected() {
    commitCommentEdit();
    const int id = canvas_.selectedId();
    if (id <= 0 || doc_.findById(id) == nullptr) {
        return;
    }
    history_.execute(std::make_unique<DeleteAnnotationCommand>(id), doc_);
    canvas_.select(-1);
    syncSelectionPanel();
    setStatus(L"已删除选中批注（Ctrl+Z 可撤销）");
}

void MainWindow::cmdResetMovement() {
    commitCommentEdit();
    auto* r = dynamic_cast<RegionAnnotation*>(doc_.findById(canvas_.selectedId()));
    if (r == nullptr || !r->isMoved()) {
        return;
    }
    auto before = r->clone();
    r->resetMovement();
    history_.record(std::make_unique<ModifyAnnotationCommand>(std::move(before), r->clone(), L"复原大爆炸位移"));
    doc_.notifyChanged();
    setStatus(L"已复原框批注到原始位置");
}

void MainWindow::cmdClearAll() {
    commitCommentEdit();
    if (doc_.empty()) {
        return;
    }
    if (MessageBoxW(hwnd(), L"确定清空全部批注吗？（可通过 Ctrl+Z 撤销）", L"清空确认",
                    MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return;
    }
    history_.execute(std::make_unique<ClearAllCommand>(), doc_);
    canvas_.select(-1);
    syncSelectionPanel();
    setStatus(L"已清空全部批注");
}

void MainWindow::cmdValidate() {
    commitCommentEdit();
    const auto issues = FeedbackValidator().validate(doc_);
    const std::wstring msg = FeedbackValidator::format(issues, doc_);
    MessageBoxW(hwnd(), msg.c_str(), L"业务规则校验结果",
                FeedbackValidator::hasErrors(issues) ? (MB_OK | MB_ICONERROR) : (MB_OK | MB_ICONINFORMATION));
}

void MainWindow::cmdShowStats() {
    commitCommentEdit();
    if (!doc_.hasCanvas()) {
        MessageBoxW(hwnd(), L"尚未打开画布。", L"批注统计报告", MB_OK | MB_ICONINFORMATION);
        return;
    }
    const AnnotationStatistics stats(doc_);
    MessageBoxW(hwnd(), stats.format().c_str(), L"批注统计报告", MB_OK | MB_ICONINFORMATION);
}

void MainWindow::cmdShowUsage() {
    const wchar_t* text =
        L"EditHere Lite (C++ 原生桌面版) 操作指南：\r\n\r\n"
        L"1. 打开图片(Ctrl+O)、从剪贴板粘贴(Ctrl+V)、拖入图片，或新建示例画布(Ctrl+N)。\r\n"
        L"2. 选择工具模式：\r\n"
        L"   [1] 选择：选中批注、拖动移动、拖拽空白处平移画布，方向键微调（Shift+方向键 10px）。\r\n"
        L"   [2] 点批注：单击图中位置添加指向点。\r\n"
        L"   [3] 框批注：按住左键拖出矩形区域。\r\n"
        L"   [4] 智能选块：移动鼠标自动识别按钮/卡片/文字块，单击直接框选。\r\n"
        L"   [5] 大爆炸：拖动框批注改变目标位置或拖动四角缩放，示意期望布局。\r\n"
        L"3. 在右侧填写修改意见（切换批注或 Ctrl+Enter 自动保存），支持全局意见(Ctrl+G)。\r\n"
        L"4. 缩放视图：Ctrl+滚轮、Ctrl++ / Ctrl+- / Ctrl+0 适应窗口；按住空格或中键拖拽平移。\r\n"
        L"5. 规则校验(F5)、统计报告(F6)、导出 feedback-minimal-4 JSON(Ctrl+E) 或保存 .ehproj 项目(Ctrl+S)。";
    MessageBoxW(hwnd(), text, L"操作指南", MB_OK | MB_ICONINFORMATION);
}

void MainWindow::cmdShowAbout() {
    const wchar_t* text =
        L"EditHere Lite - C++ 面向对象图片批注与布局反馈工具\r\n\r\n"
        L"核心自研模块（C++20 / Win32 / GDI+）：\r\n"
        L"• 自定义 JSON 解析与序列化引擎 (JsonValue)\r\n"
        L"• 批注多态体系 (Annotation -> Point / Region / Global)\r\n"
        L"• 命令模式撤销/重做栈 (CommandHistory)\r\n"
        L"• 像素级智能选块检测器 (BlockDetector)\r\n"
        L"• 业务规则校验与扫描线覆盖率统计 (Validator / Statistics)\r\n"
        L"• 兼容 EditHere feedback-minimal-4 协议导出";
    MessageBoxW(hwnd(), text, L"关于 EditHere Lite", MB_OK | MB_ICONINFORMATION);
}

std::wstring MainWindow::promptOpenPath(const wchar_t* title, const wchar_t* filter) {
    wchar_t path[MAX_PATH] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd();
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&ofn) ? std::wstring(path) : std::wstring();
}

std::wstring MainWindow::promptSavePath(const wchar_t* title, const wchar_t* filter, const wchar_t* defaultExt,
                                        const std::wstring& suggestedName) {
    wchar_t path[MAX_PATH] = L"";
    wcsncpy_s(path, suggestedName.c_str(), MAX_PATH - 1);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd();
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = defaultExt;
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetSaveFileNameW(&ofn) ? std::wstring(path) : std::wstring();
}

bool MainWindow::writeTextToClipboard(const std::wstring& text) {
    if (!OpenClipboard(hwnd())) {
        return false;
    }
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem == nullptr) {
        CloseClipboard();
        return false;
    }
    void* ptr = GlobalLock(mem);
    if (ptr == nullptr) {
        GlobalFree(mem);
        CloseClipboard();
        return false;
    }
    memcpy(ptr, text.c_str(), bytes);
    GlobalUnlock(mem);
    if (SetClipboardData(CF_UNICODETEXT, mem) == nullptr) {
        GlobalFree(mem);
        CloseClipboard();
        return false;
    }
    CloseClipboard();
    return true;
}

void MainWindow::onCommand(WORD id, WORD notifyCode) {
    if (id == ID_CTRL_LIST && notifyCode == LBN_SELCHANGE && !updatingUi_) {
        commitCommentEdit();
        const LRESULT sel = SendMessageW(listBox_, LB_GETCURSEL, 0, 0);
        int annId = -1;
        if (sel != LB_ERR) {
            annId = static_cast<int>(SendMessageW(listBox_, LB_GETITEMDATA, static_cast<WPARAM>(sel), 0));
        }
        canvas_.select(annId);
        syncSelectionPanel();
        return;
    }
    if (id == ID_CTRL_COMMENT && notifyCode == EN_CHANGE && !updatingUi_) {
        commentDirty_ = true;
        return;
    }
    if (id == ID_CTRL_COMMENT && notifyCode == EN_KILLFOCUS && !updatingUi_) {
        commitCommentEdit();
        return;
    }

    switch (id) {
        case ID_FILE_OPEN_IMAGE: cmdOpenImage(); break;
        case ID_FILE_PASTE_IMAGE: cmdPasteImage(); break;
        case ID_FILE_NEW_SAMPLE: openSampleCanvas(); break;
        case ID_FILE_OPEN_PROJECT: cmdOpenProject(); break;
        case ID_FILE_SAVE_PROJECT: cmdSaveProject(false); break;
        case ID_FILE_SAVE_PROJECT_AS: cmdSaveProject(true); break;
        case ID_FILE_EXPORT_JSON: cmdExportFeedbackJson(); break;
        case ID_FILE_COPY_JSON: cmdCopyFeedbackJson(); break;
        case ID_FILE_EXPORT_PREVIEW: cmdExportPreviewPng(); break;
        case ID_FILE_EXIT: PostMessageW(hwnd(), WM_CLOSE, 0, 0); break;

        case ID_EDIT_UNDO:
            commitCommentEdit();
            if (history_.undo(doc_)) {
                setStatus(L"已撤销");
            }
            break;
        case ID_EDIT_REDO:
            commitCommentEdit();
            if (history_.redo(doc_)) {
                setStatus(L"已重做");
            }
            break;
        case ID_EDIT_DELETE: cmdDeleteSelected(); break;
        case ID_EDIT_RESET_MOVE: cmdResetMovement(); break;
        case ID_EDIT_CLEAR_ALL: cmdClearAll(); break;
        case ID_EDIT_ADD_GLOBAL: cmdAddGlobalAnnotation(); break;

        case ID_TOOL_SELECT: setTool(Tool::Select); break;
        case ID_TOOL_POINT: setTool(Tool::Point); break;
        case ID_TOOL_REGION: setTool(Tool::Region); break;
        case ID_TOOL_SMART: setTool(Tool::SmartRegion); break;
        case ID_TOOL_EXPLODE: setTool(Tool::Explode); break;

        case ID_VIEW_ZOOM_IN:
            canvas_.zoomBy(1.2);
            updateTitleAndStatus();
            break;
        case ID_VIEW_ZOOM_OUT:
            canvas_.zoomBy(1.0 / 1.2);
            updateTitleAndStatus();
            break;
        case ID_VIEW_FIT:
            canvas_.fitToWindow();
            updateTitleAndStatus();
            break;

        case ID_ANALYZE_VALIDATE: cmdValidate(); break;
        case ID_ANALYZE_STATS: cmdShowStats(); break;
        case ID_ACTION_SAVE_COMMENT: commitCommentEdit(); break;
        case ID_HELP_USAGE: cmdShowUsage(); break;
        case ID_HELP_ABOUT: cmdShowAbout(); break;
        default: break;
    }
}

void MainWindow::onDropFiles(HDROP drop) {
    const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
    std::wstring path;
    if (count > 0) {
        const UINT len = DragQueryFileW(drop, 0, nullptr, 0);
        path.resize(len);
        DragQueryFileW(drop, 0, path.data(), len + 1);
    }
    DragFinish(drop);
    if (path.empty()) {
        return;
    }
    const size_t dot = path.find_last_of(L'.');
    std::wstring ext = dot == std::wstring::npos ? L"" : path.substr(dot);
    for (wchar_t& c : ext) {
        c = static_cast<wchar_t>(towlower(c));
    }
    if (ext == L".ehproj") {
        openProjectFile(path);
    } else {
        openImageFile(path);
    }
}

LRESULT MainWindow::handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            createControls(instance_);
            DragAcceptFiles(hwnd(), TRUE);
            return 0;
        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED) {
                layoutControls(LOWORD(lParam), HIWORD(lParam));
                if (firstLayout_ && doc_.hasCanvas()) {
                    firstLayout_ = false;
                    canvas_.fitToWindow();
                }
            }
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = 760;
            mmi->ptMinTrackSize.y = 520;
            return 0;
        }
        case WM_COMMAND: onCommand(LOWORD(wParam), HIWORD(wParam)); return 0;
        case WM_DROPFILES: onDropFiles(reinterpret_cast<HDROP>(wParam)); return 0;
        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkMode(hdc, TRANSPARENT);
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        case WM_CLOSE:
            if (confirmDiscardChanges()) {
                DestroyWindow(hwnd());
            }
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        default: break;
    }
    return Window::handleMessage(msg, wParam, lParam);
}
