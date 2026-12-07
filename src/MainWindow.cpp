#include "MainWindow.h"
#include "ConfigManager.h"
#include <commdlg.h>
#include <cstdio>
#include <ctime>
#include <string>
#include <algorithm>

// ---------------------------------------------------------------------------
// Dark-theme colour palette (matches C# static readonly Color fields)
// ---------------------------------------------------------------------------
static constexpr COLORREF clrPrimary   = RGB(10,  10,  10);   // BackgroundPrimary
static constexpr COLORREF clrSecondary = RGB(18,  18,  18);   // BackgroundSecondary
static constexpr COLORREF clrTertiary  = RGB(28,  28,  28);   // BackgroundTertiary
static constexpr COLORREF clrAccent    = RGB(120, 190, 255);  // Accent
static constexpr COLORREF clrFgPrimary = RGB(240, 240, 240);  // ForegroundPrimary
static constexpr COLORREF clrFgMuted   = RGB(190, 190, 190);  // ForegroundMuted

// ---------------------------------------------------------------------------
// Key option table — mirrors C# Enum.GetValues<Keys>().Where(...).Concat(...)
// A-Z, D0-D9, F1-F12
// ---------------------------------------------------------------------------
const KeyOption KEY_OPTIONS[] = {
    {"A",'A'},{"B",'B'},{"C",'C'},{"D",'D'},{"E",'E'},
    {"F",'F'},{"G",'G'},{"H",'H'},{"I",'I'},{"J",'J'},
    {"K",'K'},{"L",'L'},{"M",'M'},{"N",'N'},{"O",'O'},
    {"P",'P'},{"Q",'Q'},{"R",'R'},{"S",'S'},{"T",'T'},
    {"U",'U'},{"V",'V'},{"W",'W'},{"X",'X'},{"Y",'Y'},{"Z",'Z'},
    {"D0",'0'},{"D1",'1'},{"D2",'2'},{"D3",'3'},{"D4",'4'},
    {"D5",'5'},{"D6",'6'},{"D7",'7'},{"D8",'8'},{"D9",'9'},
    {"F1",VK_F1},{"F2",VK_F2},{"F3",VK_F3},{"F4",VK_F4},
    {"F5",VK_F5},{"F6",VK_F6},{"F7",VK_F7},{"F8",VK_F8},
    {"F9",VK_F9},{"F10",VK_F10},{"F11",VK_F11},{"F12",VK_F12},
};
const int KEY_OPTIONS_COUNT = static_cast<int>(sizeof(KEY_OPTIONS) / sizeof(KEY_OPTIONS[0]));

int FindKeyIndex(DWORD vk) {
    for (int i = 0; i < KEY_OPTIONS_COUNT; i++)
        if (KEY_OPTIONS[i].vk == vk) return i;
    return 0;
}

static const char* SELECT_MODE_NAMES[] = { "Keyboard", "Mouse" };
static const char* MOUSE_BTN_NAMES[]   = { "Left", "Right", "Middle", "X1", "X2" };

// ---------------------------------------------------------------------------
// Window class name
// ---------------------------------------------------------------------------
static constexpr const char* WND_CLASS = "MacroProMainWnd";

// ---------------------------------------------------------------------------
// RegisterWindowClass
// ---------------------------------------------------------------------------
bool MainWindow::RegisterWindowClass(HINSTANCE hInst) {
    WNDCLASSEXA wc = {};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(clrPrimary);
    wc.lpszClassName = WND_CLASS;
    return RegisterClassExA(&wc) != 0;
}

// ---------------------------------------------------------------------------
// Create
// ---------------------------------------------------------------------------
MainWindow* MainWindow::Create(HINSTANCE hInst) {
    MainWindow* wnd = new MainWindow();
    wnd->_hInst = hInst;

    HWND hwnd = CreateWindowExA(
        0, WND_CLASS, "MacroPro - Dark UI",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1180, 820,
        nullptr, nullptr, hInst, wnd);

    if (!hwnd) {
        delete wnd;
        return nullptr;
    }

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    return wnd;
}

MainWindow::~MainWindow() {
    delete _engine;
    if (_hFont)      DeleteObject(_hFont);
    if (_hbrPrimary)   DeleteObject(_hbrPrimary);
    if (_hbrSecondary) DeleteObject(_hbrSecondary);
    if (_hbrTertiary)  DeleteObject(_hbrTertiary);
}

// ---------------------------------------------------------------------------
// Message loop (equivalent of Application.Run)
// ---------------------------------------------------------------------------
int MainWindow::Run() {
    MSG msg = {};
    while (GetMessage(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return static_cast<int>(msg.wParam);
}

// ---------------------------------------------------------------------------
// Window procedure
// ---------------------------------------------------------------------------
LRESULT CALLBACK MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    MainWindow* wnd = FromHwnd(hwnd);

    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTA*>(lParam);
        wnd = reinterpret_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(wnd));
        if (!wnd->OnCreate(hwnd))
            return -1;
        return 0;
    }

    case WM_COMMAND: {
        if (!wnd) break;
        const WORD id   = LOWORD(wParam);
        const WORD code = HIWORD(wParam);

        // Button clicks
        if (code == BN_CLICKED) {
            switch (id) {
                case IDC_BTN_START_STOP: wnd->OnBtnStartStop(); return 0;
                case IDC_BTN_SAVE:       wnd->OnBtnSave();      return 0;
                case IDC_BTN_LOAD:       wnd->OnBtnLoad();      return 0;
                case IDC_BTN_RESET:      wnd->OnBtnReset();     return 0;

                // Checkboxes
                case IDC_CHK_MACRO_EN: case IDC_CHK_DEBUG:
                case IDC_CHK_ANTI_SPAM: case IDC_CHK_TAP_HOLD:
                case IDC_CHK_POST_SWITCH: case IDC_CHK_AUTO_TUNE:
                case IDC_CHK_EDIT_VERIFY:
                    if (!wnd->_suppressUpdate) wnd->OnAnyControlChanged();
                    return 0;
            }
        }

        // Combo selection changed
        if (code == CBN_SELCHANGE) {
            if (id == IDC_CBO_SELECT_MODE) {
                // Immediately refresh visibility + config
                HWND hCombo = reinterpret_cast<HWND>(lParam);
                int idx = (int)SendMessage(hCombo, CB_GETCURSEL, 0, 0);
                SelectInputMode mode = (idx == 1) ? SelectInputMode::Mouse : SelectInputMode::Keyboard;
                wnd->ToggleSelectInputVisibility(mode);
            }
            if (!wnd->_suppressUpdate) wnd->OnAnyControlChanged();
            return 0;
        }

        // Edit change — track/spin sync + config update
        if (code == EN_CHANGE) {
            HWND hEdit = reinterpret_cast<HWND>(lParam);
            TimingRow* row = wnd->FindRowByEdit(hEdit);
            if (row) wnd->SyncSpinToTrack(*row);
            if (!wnd->_suppressUpdate) wnd->OnAnyControlChanged();
            return 0;
        }

        // Text box changed (expected color)
        if (code == EN_CHANGE && id == IDC_TXT_COLOR) {
            if (!wnd->_suppressUpdate) wnd->OnAnyControlChanged();
            return 0;
        }
        break;
    }

    case WM_HSCROLL: {
        if (!wnd) break;
        HWND hTrack = reinterpret_cast<HWND>(lParam);
        TimingRow* row = wnd->FindRowByTrack(hTrack);
        if (row) {
            int pos = static_cast<int>(SendMessage(hTrack, TBM_GETPOS, 0, 0));
            wnd->SyncTrackToSpin(*row, pos);
            if (!wnd->_suppressUpdate) wnd->OnAnyControlChanged();
        }
        return 0;
    }

    case WM_NOTIFY: {
        if (!wnd) break;
        auto* nmhdr = reinterpret_cast<NMHDR*>(lParam);
        if (nmhdr->code == UDN_DELTAPOS) {
            // Spin button pressed — the buddy edit will fire EN_CHANGE automatically,
            // which will call SyncSpinToTrack and OnAnyControlChanged.
        }
        break;
    }

    // Dark theme: intercept WM_CTLCOLOR* for all control types
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORSCROLLBAR:
        if (wnd)
            return wnd->OnCtlColor(msg, reinterpret_cast<HDC>(wParam),
                                   reinterpret_cast<HWND>(lParam));
        break;

    case WM_ERASEBKGND: {
        if (!wnd) break;
        HDC hdc = reinterpret_cast<HDC>(wParam);
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, wnd->_hbrPrimary);
        return 1;
    }

    // Cross-thread UI updates (equivalent of C# BeginInvoke)
    case WM_APP_LOG: {
        if (!wnd) break;
        char* msg2 = reinterpret_cast<char*>(lParam);
        if (msg2) {
            int len = GetWindowTextLengthA(wnd->_txtLog);
            SendMessage(wnd->_txtLog, EM_SETSEL, (WPARAM)len, (LPARAM)len);
            SendMessageA(wnd->_txtLog, EM_REPLACESEL, FALSE, (LPARAM)msg2);
            free(msg2);
        }
        return 0;
    }
    case WM_APP_STATE: {
        if (!wnd || !wnd->_lblStateVal) break;
        MacroState s = static_cast<MacroState>(wParam);
        const char* label = (s == MacroState::Idle)      ? "Idle"      :
                             (s == MacroState::Triggered) ? "Triggered" :
                             (s == MacroState::Holding)   ? "Holding"   : "Releasing";
        SetWindowTextA(wnd->_lblStateVal, label);
        return 0;
    }
    case WM_APP_FEEDBACK: {
        if (!wnd || !wnd->_lblFeedbackVal) break;
        SetWindowTextA(wnd->_lblFeedbackVal, wParam ? "Edit key down" : "Edit key up");
        return 0;
    }
    case WM_APP_TOGGLE: {
        if (!wnd) break;
        bool cur = wnd->GetCheck(wnd->_chkMacroEn);
        wnd->SetCheck(wnd->_chkMacroEn, !cur);
        wnd->OnAnyControlChanged();
        {
            std::string s = !cur ? "Macro enabled via toggle hotkey."
                                 : "Macro disabled via toggle hotkey.";
            wnd->AppendLog(s);
        }
        return 0;
    }

    case WM_GETMINMAXINFO: {
        // MinimumSize = 1080×760
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        mmi->ptMinTrackSize.x = 1080;
        mmi->ptMinTrackSize.y = 760;
        return 0;
    }

    case WM_DESTROY:
        if (wnd) wnd->OnClosing();
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}

// ---------------------------------------------------------------------------
// OnCreate — equivalent of MainForm constructor body after InitializeComponent
// ---------------------------------------------------------------------------
bool MainWindow::OnCreate(HWND hwnd) {
    _hwnd = hwnd;

    _hbrPrimary   = CreateSolidBrush(clrPrimary);
    _hbrSecondary = CreateSolidBrush(clrSecondary);
    _hbrTertiary  = CreateSolidBrush(clrTertiary);

    // Equivalent of new Font("Segoe UI", 9F)
    _hFont = CreateFontA(
        -MulDiv(9, GetDeviceCaps(GetDC(nullptr), LOGPIXELSY), 72),
        0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");

    {
        INITCOMMONCONTROLSEX icc{};
        icc.dwSize = sizeof(icc);
        icc.dwICC  = ICC_BAR_CLASSES | ICC_UPDOWN_CLASS;
        InitCommonControlsEx(&icc);
    }

    CreateAllControls();
    PopulateSelectors();

    // Equivalent of engine + hook wiring in MainForm constructor
    _engine = new MacroEngine(
        _input,
        [this]() { return GetConfigSnapshot(); },
        [this](const std::string& msg) { AppendLog(msg); },
        [this](MacroState s) { OnMacroStateChanged(s); });

    _hook.KeyChanged           = [this](DWORD k, bool d) { OnGlobalKeyChanged(k, d); };
    _hook.ShouldSuppressKeyEvent = [this](DWORD k, bool d) { return ShouldSuppressGlobalKey(k, d); };

    LoadDefaultOrSavedProfile();
    LoadConfigIntoControls(_config);
    UpdateConfigFromControls();

    SetWindowTextA(_lblStatusVal,   "Stopped");
    SetWindowTextA(_lblStateVal,    "Idle");
    SetWindowTextA(_lblFeedbackVal, "Waiting");

    return true;
}

// ---------------------------------------------------------------------------
// CreateAllControls — equivalent of InitializeComponent
// Positions match C# Designer code (explicit Location/Size values).
// ---------------------------------------------------------------------------
void MainWindow::CreateAllControls() {
    // ---- Header panel area (y=0..58) ----
    MakeLabel(_hwnd, "Fortnite Edit Macro", 18, 12, 200, 20);
    MakeLabel(_hwnd, "Hook:",    18, 40, 40, 20);
    _lblStatusVal  = MakeLabel(_hwnd, "",  64, 40, 70, 20, true);   SetWindowLongPtr(_lblStatusVal,  GWL_ID, IDC_LBL_STATUS_VAL);
    MakeLabel(_hwnd, "Binding:", 154, 40, 56, 20);
    _lblBindingVal = MakeLabel(_hwnd, "",  219, 40, 400, 20, true);  SetWindowLongPtr(_lblBindingVal, GWL_ID, IDC_LBL_BINDING_VAL);
    MakeLabel(_hwnd, "Macro:",   774, 40, 44, 20);
    _lblMacroEnVal = MakeLabel(_hwnd, "",  832, 40, 80, 20, true);   SetWindowLongPtr(_lblMacroEnVal, GWL_ID, IDC_LBL_MACRO_EN_VAL);

    // ---- Left panel (x=14..638, y=68..) ----
    // grpKeybinds — Location(0,0), Size(610,218) relative to leftPanel (offset +14, +68)
    const int LX = 14; // left panel x offset
    const int LY = 68; // left panel y offset (below header)

    HWND grpKeybinds = MakeGroup(_hwnd, "Keybinds", LX, LY, 610, 218);

    MakeLabel(grpKeybinds, "Edit Key",      18,  30);
    _cboEditKey   = MakeCombo(grpKeybinds, 180,  26, 190, IDC_CBO_EDIT_KEY);
    MakeLabel(grpKeybinds, "Toggle Macro",  18,  64);
    _cboToggleKey = MakeCombo(grpKeybinds, 180,  60, 190, IDC_CBO_TOGGLE_KEY);
    MakeLabel(grpKeybinds, "Select Mode",   18,  98);
    _cboSelectMode= MakeCombo(grpKeybinds, 180,  94, 190, IDC_CBO_SELECT_MODE);
    _lblSelectKey = MakeLabel(grpKeybinds, "Select Key",   18, 132);
    _cboSelectKey = MakeCombo(grpKeybinds, 180, 128, 190, IDC_CBO_SELECT_KEY);
    _lblSelectMouse=MakeLabel(grpKeybinds, "Select Mouse", 18, 166);
    _cboSelectMouse=MakeCombo(grpKeybinds, 180, 162, 190, IDC_CBO_SELECT_MOUSE);
    _chkMacroEn   = MakeCheck(grpKeybinds, "Macro Enabled", 400, 30, IDC_CHK_MACRO_EN);

    // grpTiming — Location(0,230), Size(610,258) relative to leftPanel
    HWND grpTiming = MakeGroup(_hwnd, "Timing Settings", LX, LY+230, 610, 258);

    _rowDrag    = MakeTimingRow(grpTiming, "Drag Delay",    0, 80,  16,  26,  IDC_TRK_DRAG,     IDC_EDT_DRAG,    IDC_SPN_DRAG);
    _rowLoop    = MakeTimingRow(grpTiming, "Loop Delay",    0, 20,   2,  72,  IDC_TRK_LOOP,     IDC_EDT_LOOP,    IDC_SPN_LOOP);
    _rowRelease = MakeTimingRow(grpTiming, "Release Delay", 0, 40,   6, 118,  IDC_TRK_RELEASE,  IDC_EDT_RELEASE, IDC_SPN_RELEASE);
    _rowMicro   = MakeTimingRow(grpTiming, "Micro Delay",   0, 10,   1, 164,  IDC_TRK_MICRO,    IDC_EDT_MICRO,   IDC_SPN_MICRO);
    _rowMinIntv = MakeTimingRow(grpTiming, "Min Interval",  0,250,  70, 210,  IDC_TRK_MIN_INTV, IDC_EDT_MIN_INTV,IDC_SPN_MIN_INTV);

    // Button row — Location(0,500), Size(610,42) relative to leftPanel
    const int BX = LX, BY = LY + 500;
    _btnStartStop = MakeButton(_hwnd, "Start Hook",    BX,       BY+4, 138, 34, IDC_BTN_START_STOP);
    MakeButton(_hwnd, "Save Profile",  BX+148,   BY+4, 122, 34, IDC_BTN_SAVE);
    MakeButton(_hwnd, "Load Profile",  BX+280,   BY+4, 122, 34, IDC_BTN_LOAD);
    MakeButton(_hwnd, "Reset",         BX+412,   BY+4,  98, 34, IDC_BTN_RESET);

    // Log textbox — Location(0,552), Size(610,236) relative to leftPanel
    _txtLog = MakeEdit(_hwnd, LX, LY+552, 610, 236, IDC_TXT_LOG, true);
    LONG style = GetWindowLong(_txtLog, GWL_STYLE);
    SetWindowLong(_txtLog, GWL_STYLE, style | ES_MULTILINE | WS_VSCROLL | ES_AUTOVSCROLL);

    // ---- Right panel (x=646..) ----
    const int RX = 646; // right panel x offset (left + 610 + padding + splitter ~22px)
    const int RY = 68;

    HWND grpAdv = MakeGroup(_hwnd, "Advanced Settings", RX, RY, 482, 534);

    _chkTapHold    = MakeCheck(grpAdv, "Enable Tap/Hold",  18, 30, IDC_CHK_TAP_HOLD);

    MakeLabel(grpAdv, "Tap Threshold",    18,  64);
    _spnTapThresh  = MakeSpin(grpAdv, 190, 60, 110,  0, 400, 120, IDC_EDT_TAP_THRESH, IDC_SPN_TAP_THRESH);

    MakeLabel(grpAdv, "Fast Debounce",    18,  98);
    _spnFastDbc    = MakeSpin(grpAdv, 190, 94, 110,  0, 100,  12, IDC_EDT_FAST_DBC,   IDC_SPN_FAST_DBC);

    MakeLabel(grpAdv, "KeyUp Debounce",   18, 132);
    _spnKeyUpDbc   = MakeSpin(grpAdv, 190,128, 110,  0, 100,   8, IDC_EDT_KEYUP_DBC,  IDC_SPN_KEYUP_DBC);

    _chkPostSwitch = MakeCheck(grpAdv, "Post Edit Switch", 18, 164, IDC_CHK_POST_SWITCH);

    MakeLabel(grpAdv, "Switch Key",       18, 198);
    _cboPostKey    = MakeCombo(grpAdv, 190, 194, 170, IDC_CBO_POST_KEY);

    MakeLabel(grpAdv, "Switch Delay",     18, 232);
    _spnPostDelay  = MakeSpin(grpAdv, 190,228, 110,  0, 200,  10, IDC_EDT_POST_DELAY,  IDC_SPN_POST_DELAY);

    MakeLabel(grpAdv, "Confirm Hold",     18, 266);
    _spnConfirm    = MakeSpin(grpAdv, 190,262, 110,  0, 100,  20, IDC_EDT_CONFIRM,     IDC_SPN_CONFIRM);

    _chkAntiSpam   = MakeCheck(grpAdv, "Anti Spam",        18, 296, IDC_CHK_ANTI_SPAM);
    _chkDebug      = MakeCheck(grpAdv, "Debug Mode",      130, 296, IDC_CHK_DEBUG);

    _chkAutoTune   = MakeCheck(grpAdv, "Auto Tune Delays (Optional)", 18, 328, IDC_CHK_AUTO_TUNE);
    _chkEditVerify = MakeCheck(grpAdv, "Enable Edit Verification",    18, 360, IDC_CHK_EDIT_VERIFY);

    MakeLabel(grpAdv, "Verify X",         18, 394);
    _spnVerifyX    = MakeSpin(grpAdv, 190,390, 110,  0,10000, 960, IDC_EDT_VERIFY_X,   IDC_SPN_VERIFY_X);

    MakeLabel(grpAdv, "Verify Y",         18, 428);
    _spnVerifyY    = MakeSpin(grpAdv, 190,424, 110,  0,10000, 540, IDC_EDT_VERIFY_Y,   IDC_SPN_VERIFY_Y);

    MakeLabel(grpAdv, "Expected Color",   18, 462);
    _txtColor      = MakeEdit(grpAdv, 190, 458, 110, 23, IDC_TXT_COLOR);

    MakeLabel(grpAdv, "Verify Retries",  316, 462);
    _spnVerifyRet  = MakeSpin(grpAdv, 392,458,  72,  0,  10,   2, IDC_EDT_VERIFY_RET,  IDC_SPN_VERIFY_RET);

    // Reset-edit / double-edit support. EditPressCount = 2 fires the edit key
    // twice with EditPressGapMs between presses (Fortnite reset-edit pattern).
    MakeLabel(grpAdv, "Edit Presses",     18, 498);
    _spnEditCount  = MakeSpin(grpAdv, 145,494,  90,  1,   5,   1, IDC_EDT_EDIT_COUNT,  IDC_SPN_EDIT_COUNT);

    MakeLabel(grpAdv, "Edit Gap (ms)",   250, 498);
    _spnEditGap    = MakeSpin(grpAdv, 370,494,  90,  0, 200,  20, IDC_EDT_EDIT_GAP,    IDC_SPN_EDIT_GAP);

    // grpStatus — moved down 34px to make room for the new Edit Presses row above.
    HWND grpStatus = MakeGroup(_hwnd, "Runtime", RX, RY+544, 482, 94);

    MakeLabel(grpStatus, "State", 16, 30);
    _lblStateVal    = MakeLabel(grpStatus, "",  96, 30, 200, 20, true);  SetWindowLongPtr(_lblStateVal,    GWL_ID, IDC_LBL_STATE_VAL);
    MakeLabel(grpStatus, "Input", 16, 60);
    _lblFeedbackVal = MakeLabel(grpStatus, "",  96, 60, 200, 20, true);  SetWindowLongPtr(_lblFeedbackVal, GWL_ID, IDC_LBL_FEEDBACK_VAL);

    // Send font to all controls (non-capturing lambda converts to plain function ptr)
    EnumChildWindows(_hwnd,
        [](HWND child, LPARAM font) -> BOOL {
            SendMessage(child, WM_SETFONT, static_cast<WPARAM>(font), FALSE);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(_hFont));
    SendMessage(_hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(_hFont), FALSE);
}

// ---------------------------------------------------------------------------
// Control factory helpers
// ---------------------------------------------------------------------------
HWND MainWindow::MakeGroup(HWND parent, const char* text, int x, int y, int w, int h) {
    return CreateWindowExA(0, "BUTTON", text,
        WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
        x, y, w, h, parent, nullptr, _hInst, nullptr);
}

HWND MainWindow::MakeLabel(HWND parent, const char* text, int x, int y,
                            int w, int h, UINT id) {
    HWND hw = CreateWindowExA(0, "STATIC", text,
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        x, y, w, h, parent, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)),
        _hInst, nullptr);
    return hw;
}

HWND MainWindow::MakeCombo(HWND parent, int x, int y, int w, UINT id) {
    return CreateWindowExA(0, "COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        x, y, w, 200, parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), _hInst, nullptr);
}

HWND MainWindow::MakeCheck(HWND parent, const char* text, int x, int y, UINT id) {
    return CreateWindowExA(0, "BUTTON", text,
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
        x, y, 200, 22, parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), _hInst, nullptr);
}

HWND MainWindow::MakeButton(HWND parent, const char* text, int x, int y,
                             int w, int h, UINT id) {
    return CreateWindowExA(0, "BUTTON", text,
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        x, y, w, h, parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), _hInst, nullptr);
}

HWND MainWindow::MakeEdit(HWND parent, int x, int y, int w, int h,
                           UINT id, bool readOnly) {
    DWORD style = WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL;
    if (readOnly) style |= ES_READONLY;
    return CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
        style, x, y, w, h, parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), _hInst, nullptr);
}

// Creates TrackBar + spin-with-buddy-edit pair (one NumericUpDown + TrackBar row)
MainWindow::TimingRow MainWindow::MakeTimingRow(HWND parent, const char* caption,
    int min, int max, int value, int y,
    UINT trkId, UINT editId, UINT spnId) {

    MakeLabel(parent, caption, 18, y + 6);

    HWND hTrack = CreateWindowExA(0, TRACKBAR_CLASSA, nullptr,
        WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
        150, y, 300, 34, parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(trkId)), _hInst, nullptr);
    SendMessage(hTrack, TBM_SETRANGEMIN, FALSE, min);
    SendMessage(hTrack, TBM_SETRANGEMAX, FALSE, max);
    SendMessage(hTrack, TBM_SETPOS,      TRUE,  std::clamp(value, min, max));

    TimingRow row;
    row.hTrack = hTrack;
    row.hSpin = MakeSpin(parent, 468, y + 4, 90, min, max, value, editId, spnId);
    // Retrieve the buddy edit that MakeSpin created and bound via UDM_SETBUDDY
    row.hEdit = reinterpret_cast<HWND>(SendMessage(row.hSpin, UDM_GETBUDDY, 0, 0));
    return row;
}

// Creates spin + buddy edit; returns spin HWND. Buddy edit HWND via GetBuddy later.
HWND MainWindow::MakeSpin(HWND parent, int x, int y, int w,
                           int min, int max, int value,
                           UINT editId, UINT spnId) {
    // Create buddy edit first
    HWND hEdit = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
        WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_RIGHT,
        x, y, w - 16, 23, parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(editId)), _hInst, nullptr);

    HWND hSpin = CreateWindowExA(0, UPDOWN_CLASSA, nullptr,
        WS_CHILD | WS_VISIBLE | UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS,
        0, 0, 0, 0, parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(spnId)), _hInst, nullptr);

    SendMessage(hSpin, UDM_SETBUDDY,   reinterpret_cast<WPARAM>(hEdit), 0);
    SendMessage(hSpin, UDM_SETRANGE32, static_cast<WPARAM>(min), static_cast<LPARAM>(max));
    SendMessage(hSpin, UDM_SETPOS32,   0, static_cast<LPARAM>(std::clamp(value, min, max)));
    return hSpin;
}

// ---------------------------------------------------------------------------
// PopulateSelectors — equivalent of C# PopulateSelectors()
// ---------------------------------------------------------------------------
void MainWindow::PopulateSelectors() {
    // Key combos
    for (HWND hc : { _cboEditKey, _cboToggleKey, _cboSelectKey, _cboPostKey }) {
        for (int i = 0; i < KEY_OPTIONS_COUNT; i++)
            SendMessageA(hc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(KEY_OPTIONS[i].name));
        SendMessage(hc, CB_SETCURSEL, 0, 0);
    }
    // Select mode
    for (int i = 0; i < 2; i++)
        SendMessageA(_cboSelectMode, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(SELECT_MODE_NAMES[i]));
    SendMessage(_cboSelectMode, CB_SETCURSEL, 0, 0);
    // Mouse button
    for (int i = 0; i < 5; i++)
        SendMessageA(_cboSelectMouse, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(MOUSE_BTN_NAMES[i]));
    SendMessage(_cboSelectMouse, CB_SETCURSEL, 0, 0);
}

// ---------------------------------------------------------------------------
// LoadConfigIntoControls — equivalent of C# LoadConfigIntoControls(MacroConfig)
// ---------------------------------------------------------------------------
void MainWindow::LoadConfigIntoControls(const MacroConfig& c) {
    _suppressUpdate = true;

    SetCheck(_chkAutoTune,   c.AutoTuneDelays);
    SetCheck(_chkEditVerify, c.EnableEditVerification);

    SetSpinVal(_spnVerifyX,   std::clamp(c.VerificationPixelX,  0, 10000));
    SetSpinVal(_spnVerifyY,   std::clamp(c.VerificationPixelY,  0, 10000));
    SetWindowTextA(_txtColor, c.ExpectedEditColor.c_str());
    SetSpinVal(_spnVerifyRet, std::clamp(c.VerificationRetryLimit, 0, 10));

    SetCheck(_chkMacroEn,    c.MacroEnabled);
    SetCheck(_chkDebug,      c.DebugMode);
    SetCheck(_chkAntiSpam,   c.AntiSpamEnabled);
    SetCheck(_chkTapHold,    c.EnableTapHoldMode);
    SetCheck(_chkPostSwitch, c.PostEditSwitchEnabled);

    SetComboVK(_cboEditKey,    c.EditKey);
    SetComboVK(_cboToggleKey,  c.ToggleMacroKey);
    SendMessage(_cboSelectMode,  CB_SETCURSEL, static_cast<int>(c.Binding.Mode), 0);
    SetComboVK(_cboSelectKey,  c.Binding.KeyboardKey);
    SendMessage(_cboSelectMouse, CB_SETCURSEL, static_cast<int>(c.Binding.MouseButton), 0);
    SetComboVK(_cboPostKey,    c.PostEditSwitchKey);

    // Timing rows (set both trackbar and spin)
    auto setRow = [](TimingRow& row, int val, int mn, int mx) {
        val = std::clamp(val, mn, mx);
        SendMessage(row.hSpin,  UDM_SETPOS32, 0, static_cast<LPARAM>(val));
        SendMessage(row.hTrack, TBM_SETPOS, TRUE, static_cast<LPARAM>(val));
    };
    setRow(_rowDrag,    c.DragDelayMs,    0, 80);
    setRow(_rowLoop,    c.LoopDelayMs,    0, 20);
    setRow(_rowRelease, c.ReleaseDelayMs, 0, 40);
    setRow(_rowMicro,   c.MicroDelayMs,   0, 10);
    setRow(_rowMinIntv, c.MinIntervalMs,  0, 250);

    SetSpinVal(_spnTapThresh, std::clamp(c.TapThresholdMs,      0, 400));
    SetSpinVal(_spnFastDbc,   std::clamp(c.FastPressDebounceMs, 0, 100));
    SetSpinVal(_spnKeyUpDbc,  std::clamp(c.KeyUpDebounceMs,     0, 100));
    SetSpinVal(_spnPostDelay, std::clamp(c.PostEditSwitchDelayMs,0,200));
    SetSpinVal(_spnConfirm,   std::clamp(c.ConfirmHoldMs,       0, 100));
    SetSpinVal(_spnEditCount, std::clamp(c.EditPressCount,      1,   5));
    SetSpinVal(_spnEditGap,   std::clamp(c.EditPressGapMs,      0, 200));

    ToggleSelectInputVisibility(c.Binding.Mode);

    _suppressUpdate = false;
}

// ---------------------------------------------------------------------------
// UpdateConfigFromControls — equivalent of C# UpdateConfigFromControls()
// ---------------------------------------------------------------------------
void MainWindow::UpdateConfigFromControls() {
    const int modeIdx = static_cast<int>(SendMessage(_cboSelectMode, CB_GETCURSEL, 0, 0));
    SelectInputMode mode = (modeIdx == 1) ? SelectInputMode::Mouse : SelectInputMode::Keyboard;

    const int mouseIdx = static_cast<int>(SendMessage(_cboSelectMouse, CB_GETCURSEL, 0, 0));
    MouseButtonBind mb = static_cast<MouseButtonBind>(std::clamp(mouseIdx, 0, 4));

    char colorBuf[64] = {};
    GetWindowTextA(_txtColor, colorBuf, sizeof(colorBuf));

    MacroConfig updated;
    updated.MacroEnabled          = GetCheck(_chkMacroEn);
    updated.DebugMode             = GetCheck(_chkDebug);
    updated.AntiSpamEnabled       = GetCheck(_chkAntiSpam);
    updated.EnableTapHoldMode     = GetCheck(_chkTapHold);
    updated.DragDelayMs           = GetSpinVal(_rowDrag.hSpin);
    updated.LoopDelayMs           = GetSpinVal(_rowLoop.hSpin);
    updated.ReleaseDelayMs        = GetSpinVal(_rowRelease.hSpin);
    updated.MicroDelayMs          = GetSpinVal(_rowMicro.hSpin);
    updated.MinIntervalMs         = GetSpinVal(_rowMinIntv.hSpin);
    updated.TapThresholdMs        = GetSpinVal(_spnTapThresh);
    updated.FastPressDebounceMs   = GetSpinVal(_spnFastDbc);
    updated.KeyUpDebounceMs       = GetSpinVal(_spnKeyUpDbc);
    updated.ConfirmHoldMs         = GetSpinVal(_spnConfirm);
    updated.PostEditSwitchEnabled = GetCheck(_chkPostSwitch);
    updated.PostEditSwitchDelayMs = GetSpinVal(_spnPostDelay);
    updated.EditKey               = GetComboVK(_cboEditKey);
    updated.ToggleMacroKey        = GetComboVK(_cboToggleKey);
    updated.PostEditSwitchKey     = GetComboVK(_cboPostKey);
    updated.Binding.Mode          = mode;
    updated.Binding.KeyboardKey   = GetComboVK(_cboSelectKey);
    updated.Binding.MouseButton   = mb;
    updated.AutoTuneDelays        = GetCheck(_chkAutoTune);
    updated.EnableEditVerification= GetCheck(_chkEditVerify);
    updated.EditPressCount        = GetSpinVal(_spnEditCount);
    updated.EditPressGapMs        = GetSpinVal(_spnEditGap);
    updated.VerificationPixelX    = GetSpinVal(_spnVerifyX);
    updated.VerificationPixelY    = GetSpinVal(_spnVerifyY);
    updated.ExpectedEditColor     = colorBuf;
    updated.VerificationRetryLimit= GetSpinVal(_spnVerifyRet);

    {
        std::lock_guard<std::mutex> lk(_configSync);
        _config = updated;
    }

    _liveEditKey.store(updated.EditKey,       std::memory_order_relaxed);
    _liveToggleKey.store(updated.ToggleMacroKey, std::memory_order_relaxed);
    _liveMacroEnabled.store(updated.MacroEnabled, std::memory_order_relaxed);

    // Update binding label — equivalent of C# lblBindingValue.Text = $"..."
    char buf[256];
    snprintf(buf, sizeof(buf), "Edit: VK%02X | Select: %s | Toggle: VK%02X",
             updated.EditKey,
             mode == SelectInputMode::Keyboard ? "Keyboard" : "Mouse",
             updated.ToggleMacroKey);
    SetWindowTextA(_lblBindingVal, buf);
    SetWindowTextA(_lblMacroEnVal, updated.MacroEnabled ? "Enabled" : "Disabled");

    ToggleSelectInputVisibility(mode);
}

// ---------------------------------------------------------------------------
// ToggleSelectInputVisibility
// ---------------------------------------------------------------------------
void MainWindow::ToggleSelectInputVisibility(SelectInputMode mode) {
    const bool kb = (mode == SelectInputMode::Keyboard);
    ShowWindow(_lblSelectKey,   kb ? SW_SHOW : SW_HIDE);
    ShowWindow(_cboSelectKey,   kb ? SW_SHOW : SW_HIDE);
    ShowWindow(_lblSelectMouse, kb ? SW_HIDE : SW_SHOW);
    ShowWindow(_cboSelectMouse, kb ? SW_HIDE : SW_SHOW);
}

// ---------------------------------------------------------------------------
// GetConfigSnapshot — thread-safe config snapshot
// ---------------------------------------------------------------------------
MacroConfig MainWindow::GetConfigSnapshot() {
    std::lock_guard<std::mutex> lk(_configSync);
    return _config.Clone();
}

// ---------------------------------------------------------------------------
// AppendLog — equivalent of C# AppendLog(string)
// Thread-safe: posts to the UI thread via WM_APP_LOG.
// ---------------------------------------------------------------------------
void MainWindow::AppendLog(const std::string& message) {
    if (!_hwnd || !IsWindow(_hwnd)) return;

    // Format timestamp — [HH:mm:ss.fff]
    SYSTEMTIME st;
    GetLocalTime(&st);
    char* buf = static_cast<char*>(malloc(message.size() + 32));
    if (!buf) return;
    snprintf(buf, message.size() + 32, "[%02d:%02d:%02d.%03d] %s\r\n",
             st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
             message.c_str());

    PostMessageA(_hwnd, WM_APP_LOG, 0, reinterpret_cast<LPARAM>(buf));
}

// ---------------------------------------------------------------------------
// OnGlobalKeyChanged — equivalent of C# OnGlobalKeyChanged(Keys, bool)
// Called on the hook thread (which IS the message-loop thread for WH_KEYBOARD_LL).
// ---------------------------------------------------------------------------
void MainWindow::OnGlobalKeyChanged(DWORD key, bool isDown) {
    const DWORD toggleKey = _liveToggleKey.load(std::memory_order_relaxed);
    if (key == toggleKey) {
        if (isDown && !_toggleKeyLatch) {
            _toggleKeyLatch = true;
            PostMessage(_hwnd, WM_APP_TOGGLE, 0, 0);
        } else if (!isDown) {
            _toggleKeyLatch = false;
        }
        return;
    }

    const DWORD editKey = _liveEditKey.load(std::memory_order_relaxed);
    if (key != editKey) return;

    PostMessage(_hwnd, WM_APP_FEEDBACK, isDown ? 1 : 0, 0);

    if (!_liveMacroEnabled.load(std::memory_order_relaxed)) return;

    if (isDown)
        _engine->OnActivationKeyDown();
    else
        _engine->OnActivationKeyUp();
}

// ---------------------------------------------------------------------------
// ShouldSuppressGlobalKey
// ---------------------------------------------------------------------------
bool MainWindow::ShouldSuppressGlobalKey(DWORD key, bool /*isDown*/) {
    if (key == _liveToggleKey.load(std::memory_order_relaxed))
        return true;
    if (_liveMacroEnabled.load(std::memory_order_relaxed)
        && key == _liveEditKey.load(std::memory_order_relaxed))
        return true;
    return false;
}

// ---------------------------------------------------------------------------
// OnMacroStateChanged — posts WM_APP_STATE to the UI thread
// ---------------------------------------------------------------------------
void MainWindow::OnMacroStateChanged(MacroState state) {
    if (_hwnd && IsWindow(_hwnd))
        PostMessage(_hwnd, WM_APP_STATE, static_cast<WPARAM>(state), 0);
}

// ---------------------------------------------------------------------------
// Button handlers
// ---------------------------------------------------------------------------
void MainWindow::OnBtnStartStop() {
    try {
        if (_hookRunning) {
            _hook.Stop();
            _hookRunning = false;
            SetWindowTextA(_btnStartStop, "Start Hook");
            SetWindowTextA(_lblStatusVal, "Stopped");
            AppendLog("Global hook stopped.");
        } else {
            _hook.Start();
            _hookRunning = true;
            SetWindowTextA(_btnStartStop, "Stop Hook");
            SetWindowTextA(_lblStatusVal, "Running");
            AppendLog("Global hook started.");
        }
    } catch (const std::exception& ex) {
        MessageBoxA(_hwnd, ex.what(), "Hook Error", MB_OK | MB_ICONERROR);
    }
}

void MainWindow::OnBtnSave() {
    char filename[MAX_PATH] = "profile.json";
    std::string initDir = ConfigManager::GetProfilesDirectory();

    OPENFILENAMEA ofn = {};
    ofn.lStructSize     = sizeof(ofn);
    ofn.hwndOwner       = _hwnd;
    ofn.lpstrFilter     = "JSON files (*.json)\0*.json\0";
    ofn.lpstrFile       = filename;
    ofn.nMaxFile        = MAX_PATH;
    ofn.lpstrInitialDir = initDir.c_str();
    ofn.Flags           = OFN_OVERWRITEPROMPT;
    ofn.lpstrDefExt     = "json";

    if (!GetSaveFileNameA(&ofn)) return;

    UpdateConfigFromControls();
    try {
        ConfigManager::Save(GetConfigSnapshot(), filename);
        std::string base(filename);
        auto pos = base.rfind('\\');
        if (pos != std::string::npos) base = base.substr(pos + 1);
        AppendLog("Profile saved: " + base);
    } catch (const std::exception& ex) {
        MessageBoxA(_hwnd, ex.what(), "Save Error", MB_OK | MB_ICONERROR);
    }
}

void MainWindow::OnBtnLoad() {
    char filename[MAX_PATH] = {};
    std::string initDir = ConfigManager::GetProfilesDirectory();

    OPENFILENAMEA ofn = {};
    ofn.lStructSize     = sizeof(ofn);
    ofn.hwndOwner       = _hwnd;
    ofn.lpstrFilter     = "JSON files (*.json)\0*.json\0";
    ofn.lpstrFile       = filename;
    ofn.nMaxFile        = MAX_PATH;
    ofn.lpstrInitialDir = initDir.c_str();
    ofn.Flags           = OFN_FILEMUSTEXIST;

    if (!GetOpenFileNameA(&ofn)) return;

    try {
        MacroConfig loaded = ConfigManager::Load(filename);
        {
            std::lock_guard<std::mutex> lk(_configSync);
            _config = loaded;
        }
        LoadConfigIntoControls(loaded);
        UpdateConfigFromControls();

        std::string base(filename);
        auto pos = base.rfind('\\');
        if (pos != std::string::npos) base = base.substr(pos + 1);
        AppendLog("Profile loaded: " + base);
    } catch (const std::exception& ex) {
        MessageBoxA(_hwnd, ex.what(), "Load Error", MB_OK | MB_ICONERROR);
    }
}

void MainWindow::OnBtnReset() {
    MacroConfig defaults;
    {
        std::lock_guard<std::mutex> lk(_configSync);
        _config = defaults;
    }
    LoadConfigIntoControls(defaults);
    UpdateConfigFromControls();
    AppendLog("Configuration reset to defaults.");
}

void MainWindow::OnAnyControlChanged() {
    UpdateConfigFromControls();
}

// ---------------------------------------------------------------------------
// LoadDefaultOrSavedProfile
// ---------------------------------------------------------------------------
void MainWindow::LoadDefaultOrSavedProfile() {
    try {
        std::string path = ConfigManager::GetDefaultProfilePath();
        DWORD attr = GetFileAttributesA(path.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES) return;

        MacroConfig loaded = ConfigManager::Load(path);
        std::lock_guard<std::mutex> lk(_configSync);
        _config = loaded;
    } catch (const std::exception& ex) {
        AppendLog(std::string("Failed to load default profile: ") + ex.what());
    }
}

// ---------------------------------------------------------------------------
// OnClosing — equivalent of C# OnFormClosing
// ---------------------------------------------------------------------------
void MainWindow::OnClosing() {
    if (_hookRunning) _hook.Stop();

    try {
        UpdateConfigFromControls();
        ConfigManager::Save(GetConfigSnapshot(), ConfigManager::GetDefaultProfilePath());
    } catch (...) {
        // Ignore persistence failures on shutdown.
    }

    _hook.Dispose();
}

// ---------------------------------------------------------------------------
// Trackbar ↔ spin sync helpers
// ---------------------------------------------------------------------------
void MainWindow::SyncTrackToSpin(TimingRow& row, int newPos) {
    SendMessage(row.hSpin, UDM_SETPOS32, 0, static_cast<LPARAM>(newPos));
}

void MainWindow::SyncSpinToTrack(TimingRow& row) {
    BOOL err = FALSE;
    int val  = static_cast<int>(SendMessage(row.hSpin, UDM_GETPOS32, 0, (LPARAM)&err));
    if (err) return;
    int mn = static_cast<int>(SendMessage(row.hTrack, TBM_GETRANGEMIN, 0, 0));
    int mx = static_cast<int>(SendMessage(row.hTrack, TBM_GETRANGEMAX, 0, 0));
    val    = std::clamp(val, mn, mx);
    SendMessage(row.hTrack, TBM_SETPOS, TRUE, static_cast<LPARAM>(val));
}

MainWindow::TimingRow* MainWindow::FindRowByTrack(HWND hTrack) {
    if (_rowDrag.hTrack    == hTrack) return &_rowDrag;
    if (_rowLoop.hTrack    == hTrack) return &_rowLoop;
    if (_rowRelease.hTrack == hTrack) return &_rowRelease;
    if (_rowMicro.hTrack   == hTrack) return &_rowMicro;
    if (_rowMinIntv.hTrack == hTrack) return &_rowMinIntv;
    return nullptr;
}

MainWindow::TimingRow* MainWindow::FindRowByEdit(HWND hEdit) {
    auto buddy = [](HWND hSpin) {
        return reinterpret_cast<HWND>(SendMessage(hSpin, UDM_GETBUDDY, 0, 0));
    };
    if (buddy(_rowDrag.hSpin)    == hEdit) return &_rowDrag;
    if (buddy(_rowLoop.hSpin)    == hEdit) return &_rowLoop;
    if (buddy(_rowRelease.hSpin) == hEdit) return &_rowRelease;
    if (buddy(_rowMicro.hSpin)   == hEdit) return &_rowMicro;
    if (buddy(_rowMinIntv.hSpin) == hEdit) return &_rowMinIntv;
    return nullptr;
}

// ---------------------------------------------------------------------------
// Dark theme — WM_CTLCOLOR* handler
// ---------------------------------------------------------------------------
LRESULT MainWindow::OnCtlColor(UINT msg, HDC hdc, HWND hCtrl) {
    const UINT id = static_cast<UINT>(GetWindowLongPtr(hCtrl, GWL_ID));

    // "Value" labels use Accent colour (matching C# IsValueLabel logic)
    const bool isValueLabel = (id == IDC_LBL_STATUS_VAL
                             || id == IDC_LBL_BINDING_VAL
                             || id == IDC_LBL_MACRO_EN_VAL
                             || id == IDC_LBL_STATE_VAL
                             || id == IDC_LBL_FEEDBACK_VAL);

    SetBkMode(hdc, TRANSPARENT);

    if (msg == WM_CTLCOLORSTATIC) {
        SetTextColor(hdc, isValueLabel ? clrAccent : clrFgMuted);
        SetBkColor(hdc, clrSecondary);
        return reinterpret_cast<LRESULT>(_hbrSecondary);
    }
    if (msg == WM_CTLCOLOREDIT) {
        SetTextColor(hdc, clrFgPrimary);
        SetBkColor(hdc, clrTertiary);
        return reinterpret_cast<LRESULT>(_hbrTertiary);
    }
    if (msg == WM_CTLCOLORBTN) {
        SetTextColor(hdc, clrFgPrimary);
        SetBkColor(hdc, clrTertiary);
        return reinterpret_cast<LRESULT>(_hbrTertiary);
    }
    if (msg == WM_CTLCOLORLISTBOX) {
        SetTextColor(hdc, clrFgPrimary);
        SetBkColor(hdc, clrTertiary);
        return reinterpret_cast<LRESULT>(_hbrTertiary);
    }
    SetBkColor(hdc, clrSecondary);
    return reinterpret_cast<LRESULT>(_hbrSecondary);
}

// ---------------------------------------------------------------------------
// Control value helpers
// ---------------------------------------------------------------------------
DWORD MainWindow::GetComboVK(HWND hCombo) const {
    int idx = static_cast<int>(SendMessage(hCombo, CB_GETCURSEL, 0, 0));
    return (idx >= 0 && idx < KEY_OPTIONS_COUNT) ? KEY_OPTIONS[idx].vk : 'E';
}

void MainWindow::SetComboVK(HWND hCombo, DWORD vk) {
    SendMessage(hCombo, CB_SETCURSEL, static_cast<WPARAM>(FindKeyIndex(vk)), 0);
}

int MainWindow::GetSpinVal(HWND hSpin) const {
    BOOL err = FALSE;
    int val  = static_cast<int>(SendMessage(hSpin, UDM_GETPOS32, 0, (LPARAM)&err));
    return err ? 0 : val;
}

void MainWindow::SetSpinVal(HWND hSpin, int val) {
    SendMessage(hSpin, UDM_SETPOS32, 0, static_cast<LPARAM>(val));
}

bool MainWindow::GetCheck(HWND hChk) const {
    return SendMessage(hChk, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void MainWindow::SetCheck(HWND hChk, bool v) {
    SendMessage(hChk, BM_SETCHECK, v ? BST_CHECKED : BST_UNCHECKED, 0);
}
