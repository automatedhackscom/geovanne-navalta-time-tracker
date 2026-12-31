#pragma once

// Shared Win32 control, command, timer, tray, and hotkey IDs
namespace geo_ids {

constexpr int IDI_APP_ICON = 101;

// Timers
constexpr unsigned int TMR_UI_TICK        = 1001;
constexpr unsigned int TMR_CHECKPOINT     = 1002;
constexpr unsigned int TMR_IDLE_POLL      = 1003;
constexpr unsigned int TMR_ACTIVITY_POLL  = 1004;
constexpr unsigned int TMR_SCREENSHOT     = 1005;
constexpr unsigned int TMR_AUTO_BACKUP    = 1006;
constexpr unsigned int TMR_POMODORO       = 1007;
constexpr unsigned int TMR_REMINDERS      = 1008;

// Custom messages
constexpr unsigned int WM_TRAY_ICON       = 0x8001; // WM_APP + 1
constexpr unsigned int WM_SCREENSHOT_DONE = 0x8002; // WM_APP + 2
constexpr unsigned int WM_FLOATING_CMD    = 0x8003; // WM_APP + 3

// Global hotkeys
constexpr int HK_START_STOP   = 1;
constexpr int HK_PAUSE_RESUME = 2;
constexpr int HK_QUICK_LAUNCH = 3;
constexpr int HK_SHOW_HIDE    = 4;

// Tray menu commands
constexpr int IDM_TRAY_OPEN     = 2001;
constexpr int IDM_TRAY_START    = 2002;
constexpr int IDM_TRAY_PAUSE    = 2003;
constexpr int IDM_TRAY_RESUME   = 2004;
constexpr int IDM_TRAY_BREAK    = 2005;
constexpr int IDM_TRAY_STOP     = 2006;
constexpr int IDM_TRAY_FLOATING = 2007;
constexpr int IDM_TRAY_LAUNCHER = 2008;
constexpr int IDM_TRAY_SETTINGS = 2009;
constexpr int IDM_TRAY_EXIT     = 2010;

// Sidebar navigation pages (16 views)
constexpr int NAV_DASHBOARD   = 0;
constexpr int NAV_TRACKER     = 1;
constexpr int NAV_TIMESHEETS  = 2;
constexpr int NAV_EMPLOYEES   = 3;
constexpr int NAV_CLIENTS     = 4;
constexpr int NAV_PROJECTS    = 5;
constexpr int NAV_TASKS       = 6;
constexpr int NAV_ACTIVITY    = 7;
constexpr int NAV_SCREENSHOTS = 8;
constexpr int NAV_EARNINGS    = 9;
constexpr int NAV_ATTENDANCE  = 10;
constexpr int NAV_REPORTS     = 11;
constexpr int NAV_INVOICES    = 12;
constexpr int NAV_BACKUP      = 13;
constexpr int NAV_SETTINGS    = 14;
constexpr int NAV_ABOUT       = 15;
constexpr int NAV_COUNT       = 16;

constexpr int IDC_NAV_BASE = 3000;

// Tracker controls
constexpr int IDC_BTN_START       = 4001;
constexpr int IDC_BTN_PAUSE       = 4002;
constexpr int IDC_BTN_RESUME      = 4003;
constexpr int IDC_BTN_PAID_BREAK  = 4004;
constexpr int IDC_BTN_UNPAID_BRK  = 4005;
constexpr int IDC_BTN_STOP        = 4006;
constexpr int IDC_BTN_QUICK_LAUNCH= 4007;
constexpr int IDC_BTN_FLOATING    = 4008;
constexpr int IDC_BTN_POMODORO    = 4009;
constexpr int IDC_BTN_CLOCK_IN    = 4010;
constexpr int IDC_BTN_CLOCK_OUT   = 4011;
constexpr int IDC_BTN_THEME       = 4012;

constexpr int IDC_CMB_EMPLOYEE    = 4101;
constexpr int IDC_CMB_CLIENT      = 4102;
constexpr int IDC_CMB_PROJECT     = 4103;
constexpr int IDC_CMB_TASK        = 4104;
constexpr int IDC_CMB_TEMPLATE    = 4105;
constexpr int IDC_EDIT_NOTES      = 4106;
constexpr int IDC_EDIT_TAGS       = 4107;
constexpr int IDC_CHK_BILLABLE    = 4108;

// Generic action buttons per page
constexpr int IDC_BTN_ADD         = 4201;
constexpr int IDC_BTN_EDIT        = 4202;
constexpr int IDC_BTN_DELETE      = 4203;
constexpr int IDC_BTN_ARCHIVE     = 4204;
constexpr int IDC_BTN_REFRESH     = 4205;
constexpr int IDC_BTN_EXPORT_CSV  = 4206;
constexpr int IDC_BTN_EXPORT_JSON = 4207;
constexpr int IDC_BTN_EXPORT_TXT  = 4208;
constexpr int IDC_BTN_EXPORT_HTML = 4209;
constexpr int IDC_BTN_PRINT       = 4210;
constexpr int IDC_BTN_BACKUP_NOW  = 4211;
constexpr int IDC_BTN_RESTORE     = 4212;
constexpr int IDC_BTN_IMPORT_CSV  = 4213;
constexpr int IDC_BTN_IMPORT_JSON = 4214;
constexpr int IDC_BTN_SAVE_SET    = 4215;
constexpr int IDC_BTN_CONSENT_ACT = 4216;
constexpr int IDC_BTN_CONSENT_SCR = 4217;
constexpr int IDC_BTN_SPLIT       = 4218;
constexpr int IDC_BTN_MERGE       = 4219;
constexpr int IDC_BTN_APPROVE     = 4220;
constexpr int IDC_BTN_EOD_REPORT  = 4221;
constexpr int IDC_BTN_PAY_INV     = 4222;
constexpr int IDC_BTN_SAVE_TMPL   = 4223;
constexpr int IDC_BTN_DEL_DATA    = 4224;
constexpr int IDC_BTN_CLEAN_STORE = 4225;
constexpr int IDC_BTN_EXP_SET     = 4226;
constexpr int IDC_BTN_IMP_SET     = 4227;
constexpr int IDC_EDIT_SEARCH     = 4228;
constexpr int IDC_LIST_MAIN       = 4229;
constexpr int IDC_CMB_FILTER_RNG  = 4230;
constexpr int IDC_BTN_FAVORITE    = 4231;
constexpr int IDC_BTN_COMPLETE    = 4232;
constexpr int IDC_BTN_CALENDAR    = 4233;
constexpr int IDC_BTN_HEALTH      = 4234;

// Floating timer controls
constexpr int IDC_FLT_PAUSE_RES   = 5001;
constexpr int IDC_FLT_STOP        = 5002;
constexpr int IDC_FLT_OPEN        = 5003;

} // namespace geo_ids
