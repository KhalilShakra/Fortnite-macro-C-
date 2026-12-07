#pragma once
#include "Common.h"
#include "MacroConfig.h"
#include "HookManager.h"
#include "InputHandler.h"
#include "MacroEngine.h"

// Cross-thread UI update messages (equivalent of C# BeginInvoke)
#define WM_APP_LOG      (WM_APP + 0)   // lParam = heap-allocated char* (caller must free)
#define WM_APP_STATE    (WM_APP + 1)   // wParam = MacroState
#define WM_APP_FEEDBACK (WM_APP + 2)   // wParam = 1 (key down) or 0 (key up)
#define WM_APP_TOGGLE   (WM_APP + 3)   // posted to itself for toggle-key logic

// Control resource IDs
#define IDC_BTN_START_STOP    3001
#define IDC_BTN_SAVE          3002
#define IDC_BTN_LOAD          3003
#define IDC_BTN_RESET         3004

#define IDC_CBO_EDIT_KEY      4001
#define IDC_CBO_TOGGLE_KEY    4002
#define IDC_CBO_SELECT_MODE   4003
#define IDC_CBO_SELECT_KEY    4004
#define IDC_CBO_SELECT_MOUSE  4005
#define IDC_CBO_POST_KEY      4006

#define IDC_CHK_MACRO_EN      5001
#define IDC_CHK_DEBUG         5002
#define IDC_CHK_ANTI_SPAM     5003
#define IDC_CHK_TAP_HOLD      5004
#define IDC_CHK_POST_SWITCH   5005
#define IDC_CHK_AUTO_TUNE     5006
#define IDC_CHK_EDIT_VERIFY   5007

// Edit / spin pairs for each NumericUpDown
#define IDC_EDT_DRAG          6001
#define IDC_SPN_DRAG          6002
#define IDC_EDT_LOOP          6003
#define IDC_SPN_LOOP          6004
#define IDC_EDT_RELEASE       6005
#define IDC_SPN_RELEASE       6006
#define IDC_EDT_MICRO         6007
#define IDC_SPN_MICRO         6008
#define IDC_EDT_MIN_INTV      6009
#define IDC_SPN_MIN_INTV      6010
#define IDC_EDT_TAP_THRESH    6011
#define IDC_SPN_TAP_THRESH    6012
#define IDC_EDT_FAST_DBC      6013
#define IDC_SPN_FAST_DBC      6014
#define IDC_EDT_KEYUP_DBC     6015
#define IDC_SPN_KEYUP_DBC     6016
#define IDC_EDT_POST_DELAY    6017
#define IDC_SPN_POST_DELAY    6018
#define IDC_EDT_CONFIRM       6019
#define IDC_SPN_CONFIRM       6020
#define IDC_EDT_VERIFY_X      6021
#define IDC_SPN_VERIFY_X      6022
#define IDC_EDT_VERIFY_Y      6023
#define IDC_SPN_VERIFY_Y      6024
#define IDC_EDT_VERIFY_RET    6025
#define IDC_SPN_VERIFY_RET    6026
#define IDC_EDT_EDIT_COUNT    6027
#define IDC_SPN_EDIT_COUNT    6028
#define IDC_EDT_EDIT_GAP      6029
#define IDC_SPN_EDIT_GAP      6030

#define IDC_TRK_DRAG          7001
#define IDC_TRK_LOOP          7002
#define IDC_TRK_RELEASE       7003
#define IDC_TRK_MICRO         7004
#define IDC_TRK_MIN_INTV      7005

#define IDC_TXT_COLOR         8001
#define IDC_TXT_LOG           8002

// "Value" labels that should render in Accent colour
#define IDC_LBL_STATUS_VAL    9001
#define IDC_LBL_BINDING_VAL   9002
#define IDC_LBL_MACRO_EN_VAL  9003
#define IDC_LBL_STATE_VAL     9004
#define IDC_LBL_FEEDBACK_VAL  9005

// Key list entry (populates combo boxes)
struct KeyOption { const char* name; DWORD vk; };
extern const KeyOption KEY_OPTIONS[];
extern const int       KEY_OPTIONS_COUNT;

int  FindKeyIndex(DWORD vk);

// Equivalent of C# MainForm : Form
class MainWindow {
public:
    static bool RegisterWindowClass(HINSTANCE hInst);
    static MainWindow* Create(HINSTANCE hInst);

    HWND GetHwnd() const { return _hwnd; }

    // Run the Win32 message loop (equivalent of Application.Run)
    int Run();

    ~MainWindow();

private:
    // ----- core objects -----
    HWND        _hwnd   = nullptr;
    HINSTANCE   _hInst  = nullptr;
    HFONT       _hFont  = nullptr;

    MacroConfig _config;
    std::mutex  _configSync;

    InputHandler  _input;
    HookManager   _hook;
    MacroEngine*  _engine = nullptr;

    bool               _hookRunning    = false;
    bool               _toggleKeyLatch = false;
    std::atomic<DWORD> _liveEditKey   { 0x45 };   // VK_E
    std::atomic<DWORD> _liveToggleKey { 0x77 };   // VK_F8
    std::atomic<bool>  _liveMacroEnabled{ true };

    // ----- control handles -----
    HWND _lblStatusVal   = nullptr;
    HWND _lblBindingVal  = nullptr;
    HWND _lblMacroEnVal  = nullptr;
    HWND _lblStateVal    = nullptr;
    HWND _lblFeedbackVal = nullptr;
    HWND _txtLog         = nullptr;
    HWND _btnStartStop   = nullptr;

    HWND _cboEditKey    = nullptr;
    HWND _cboToggleKey  = nullptr;
    HWND _cboSelectMode = nullptr;
    HWND _cboSelectKey  = nullptr;
    HWND _cboSelectMouse= nullptr;
    HWND _cboPostKey    = nullptr;

    HWND _chkMacroEn    = nullptr;
    HWND _chkDebug      = nullptr;
    HWND _chkAntiSpam   = nullptr;
    HWND _chkTapHold    = nullptr;
    HWND _chkPostSwitch = nullptr;
    HWND _chkAutoTune   = nullptr;
    HWND _chkEditVerify = nullptr;

    // Timing rows: each has trackbar + spin (buddy edit implicitly tracks spin)
    struct TimingRow { HWND hTrack, hSpin, hEdit; };
    TimingRow _rowDrag    {};
    TimingRow _rowLoop    {};
    TimingRow _rowRelease {};
    TimingRow _rowMicro   {};
    TimingRow _rowMinIntv {};

    // Advanced numeric spins (no trackbar companion)
    HWND _spnTapThresh = nullptr;
    HWND _spnFastDbc   = nullptr;
    HWND _spnKeyUpDbc  = nullptr;
    HWND _spnPostDelay = nullptr;
    HWND _spnConfirm   = nullptr;
    HWND _spnVerifyX   = nullptr;
    HWND _spnVerifyY   = nullptr;
    HWND _spnVerifyRet = nullptr;
    HWND _spnEditCount = nullptr;
    HWND _spnEditGap   = nullptr;

    HWND _txtColor = nullptr;

    HWND _lblSelectKey   = nullptr;  // visibility toggled by mode
    HWND _lblSelectMouse = nullptr;

    // Theme brushes
    HBRUSH _hbrPrimary   = nullptr;
    HBRUSH _hbrSecondary = nullptr;
    HBRUSH _hbrTertiary  = nullptr;

    // Suppress UpdateConfigFromControls re-entrancy during LoadConfigIntoControls
    bool _suppressUpdate = false;

    // ----- window procedure -----
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static MainWindow* FromHwnd(HWND hwnd) {
        return reinterpret_cast<MainWindow*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }

    // ----- creation -----
    bool OnCreate(HWND hwnd);
    void CreateAllControls();

    HWND MakeGroup (HWND parent, const char* text, int x, int y, int w, int h);
    HWND MakeLabel (HWND parent, const char* text, int x, int y, int w = 130, int h = 20, UINT id = 0);
    HWND MakeCombo (HWND parent, int x, int y, int w, UINT id);
    HWND MakeCheck (HWND parent, const char* text, int x, int y, UINT id);
    HWND MakeButton(HWND parent, const char* text, int x, int y, int w, int h, UINT id);
    HWND MakeEdit  (HWND parent, int x, int y, int w, int h, UINT id, bool readOnly = false);
    TimingRow MakeTimingRow(HWND parent, const char* caption,
                            int min, int max, int value, int y,
                            UINT trkId, UINT editId, UINT spnId);
    HWND MakeSpin(HWND parent, int x, int y, int w,
                  int min, int max, int value, UINT editId, UINT spnId);

    // ----- UI helpers -----
    void PopulateSelectors();
    void LoadConfigIntoControls(const MacroConfig& config);
    void UpdateConfigFromControls();
    void ToggleSelectInputVisibility(SelectInputMode mode);

    DWORD  GetComboVK(HWND hCombo) const;
    void   SetComboVK(HWND hCombo, DWORD vk);
    int    GetSpinVal(HWND hSpin) const;
    void   SetSpinVal(HWND hSpin, int val);
    bool   GetCheck(HWND hChk) const;
    void   SetCheck(HWND hChk, bool v);

    MacroConfig GetConfigSnapshot();

    // Equivalent of C# AppendLog(string)
    void AppendLog(const std::string& message);

    // ----- event handlers -----
    void OnGlobalKeyChanged(DWORD key, bool isDown);
    bool ShouldSuppressGlobalKey(DWORD key, bool isDown);
    void OnMacroStateChanged(MacroState state);

    void OnBtnStartStop();
    void OnBtnSave();
    void OnBtnLoad();
    void OnBtnReset();
    void OnAnyControlChanged();

    void LoadDefaultOrSavedProfile();

    // Equivalent of C# OnFormClosing
    void OnClosing();

    // ----- trackbar ↔ spin sync -----
    void SyncTrackToSpin(TimingRow& row, int newPos);
    void SyncSpinToTrack(TimingRow& row);
    TimingRow* FindRowByTrack(HWND hTrack);
    TimingRow* FindRowByEdit (HWND hEdit);

    // ----- theme -----
    LRESULT OnCtlColor(UINT msg, HDC hdc, HWND hCtrl);
};
