/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 daizu-coder */

/*
 * Video Config dialog (IDD_VIDEOCONFIG in ce_res.rc) - see ce_video.h.
 *
 * Scale mode is a pure CE-frontend concern (ce_display.c's blit reads
 * CeVideoGetScaleMode() directly, no core involvement). Transparency and
 * frame skip are core features already exposed by libretro/libretro.c's
 * check_variables() through the standard libretro core-options
 * environment calls (snes9x2002_transparency, snes9x2002_frameskip - see
 * that function and libretro_core_options.h) - CE answers those
 * environment queries from ce_main.c's ce_environment() using the
 * accessors below instead of poking Settings.Transparency/etc. directly,
 * keeping this port a libretro *frontend* (core/libretro glue is not
 * touched). Frame skip's *cap* on
 * consecutive skips (CeVideoFrameSkipOverrideStatus/NotifyRendered)
 * is CE-side, not a core option - see ce_video.h for why.
 */
#include "ce_video.h"
#include "ce_log.h"
#include "ce_config.h"
#include "ce_lang.h"
#include "ce_resource.h"
#include "ce_bmpfont.h"
#include "ce_input.h"

#include <string.h>
#include <wchar.h>

static CeScaleMode s_scaleMode  = CE_SCALE_EXPAND; /* matches pre-Video-Config behaviour (always stretch-to-fill) */
static int         s_transparency = 1;             /* matches the core's own built-in default (Settings.Transparency = TRUE) */
/* Frame Skip (round 10, range widened to match the core's own cap in
 * round 11): 0 = off (never skips); 1..30 = the maximum number of
 * consecutive frames the core is allowed to skip while it's actually
 * falling behind (snes9x2002_frameskip "auto" - the core's own
 * audio-buffer-underrun signal), enforced against the core's own fixed
 * FRAMESKIP_MAX (libretro/libretro.c, 30) by
 * CeVideoFrameSkipOverrideStatus()/NotifyRendered() below - see
 * ce_video.h and ce_main.c's WinMain loop. At 30 this dial's own cap
 * and the core's internal one coincide, so OverrideStatus() never
 * actually needs to intervene - the core's own FRAMESKIP_MAX does the
 * job on its own at that setting.
 * A round 7 fixed always-skip-N cadence ("skip N after every rendered
 * frame") felt uneven; a round 9 percentage "Speed" dial on top of the
 * core's own audio-occupancy threshold made no felt difference on
 * hardware and was removed at the user's request in favour of this. */
static int         s_frameSkip  = 6;
/* Skip Mode (v1.5.0): 0 = Auto (the dial above, unchanged), 1 = Manual -
 * always skip s_frameSkipManual frames after every drawn one (Off/1..9,
 * e.g. 2 = draw 1 frame in 3) whether or not the emulation is behind.
 * Each mode keeps its own number so switching modes doesn't change what
 * the other one means. Saved as "VideoFrameSkipMode"/"VideoFrameSkipManual";
 * a config file from before v1.5.0 has neither line and stays on Auto
 * with its old number. Manual is driven from the CE side through the same
 * audio-buffer-status callback trick as Auto's cap - see
 * CeVideoFrameSkipOverrideStatus() - so the core stays on plain "auto". */
#define CE_FRAMESKIP_MODE_AUTO    0
#define CE_FRAMESKIP_MODE_MANUAL  1
#define CE_FRAMESKIP_AUTO_MAX     30
#define CE_FRAMESKIP_MANUAL_MAX   9
static int         s_frameSkipMode   = CE_FRAMESKIP_MODE_AUTO;
static int         s_frameSkipManual = 1;
static int         s_frameSkipConsecutive = 0; /* frames skipped in a row since the last real render - see CeVideoFrameSkipOverrideStatus/NotifyRendered */
static int         s_debugLog   = 0;           /* "Enable Debug Logging" checkbox - default off; drives CeLogSetEnabled() (see ce_log.h) */
/* Main menu key: VK code of a key that opens the main menu during play,
 * the same as tapping the screen (ce_main.c's WinMain loop opens it when
 * the key is released). 0 = none, the default. Takes priority over an
 * Input Config button bound to the same key (ce_input.c's CeInputPoll). */
static int         s_menuKey    = 0;

static int s_dirty = 0; /* consumed by CeVideoConsumeDirty() - see ce_video.h */

void CeVideoInit(void)
{
    int savedScaleMode;

    savedScaleMode  = CeConfigGetInt("VideoScaleMode", (int)s_scaleMode);
    switch (savedScaleMode)
    {
    case CE_SCALE_1TO1:
    case CE_SCALE_EXPAND:
    case CE_SCALE_FULLSCREEN:
    case CE_SCALE_HALFSTRETCH:
        s_scaleMode = (CeScaleMode)savedScaleMode;
        break;
    default:
        s_scaleMode = CE_SCALE_EXPAND; /* unrecognised value in an old/corrupt config file */
        break;
    }
    s_transparency  = CeConfigGetInt("VideoTransparency", s_transparency);
    s_frameSkip     = CeConfigGetInt("VideoFrameSkip", s_frameSkip);
    s_frameSkipMode = CeConfigGetInt("VideoFrameSkipMode", s_frameSkipMode);
    if (s_frameSkipMode != CE_FRAMESKIP_MODE_MANUAL)
        s_frameSkipMode = CE_FRAMESKIP_MODE_AUTO; /* missing (pre-v1.5.0 file) or unknown value */
    s_frameSkipManual = CeConfigGetInt("VideoFrameSkipManual", s_frameSkipManual);
    if (s_frameSkipManual < 0 || s_frameSkipManual > CE_FRAMESKIP_MANUAL_MAX)
        s_frameSkipManual = 1;
    s_debugLog      = CeConfigGetInt("VideoDebugLog", s_debugLog);
    s_menuKey       = CeConfigGetInt("VideoMenuKey", s_menuKey);
    if (s_menuKey < 0 || s_menuKey > 0xFF)
        s_menuKey = 0; /* not a VK code - treat as none */
    CeLogSetEnabled(s_debugLog); /* WinMain already did this right after CeConfigLoad(); keep the two in sync */

    CeLog("CeVideoInit: loaded scaleMode=%d transparency=%d frameSkip=%d frameSkipMode=%d frameSkipManual=%d debugLog=%d menuKey=0x%02X from config file",
          (int)s_scaleMode, s_transparency, s_frameSkip, s_frameSkipMode, s_frameSkipManual, s_debugLog, (unsigned)s_menuKey);
}

/* An earlier registry-based persistence approach (samDesired/RegFlushKey)
 * didn't survive an actual power-off on this device (user report) - now
 * goes through ce_config.c's plain config file instead, same as
 * ce_input.c/ce_audio.c. */
static void CeVideoSaveConfig(void)
{
    CeConfigSetInt("VideoScaleMode", (int)s_scaleMode);
    CeConfigSetInt("VideoTransparency", s_transparency);
    CeConfigSetInt("VideoFrameSkip", s_frameSkip);
    CeConfigSetInt("VideoFrameSkipMode", s_frameSkipMode);
    CeConfigSetInt("VideoFrameSkipManual", s_frameSkipManual);
    CeConfigSetInt("VideoDebugLog", s_debugLog);
    CeConfigSetInt("VideoMenuKey", s_menuKey);
    CeConfigSave();

    /* Apply the new logging state immediately (before the CeLog() below,
     * so turning it *on* captures this line too). */
    CeLogSetEnabled(s_debugLog);

    CeLog("CeVideoSaveConfig: saved scaleMode=%d transparency=%d frameSkip=%d frameSkipMode=%d frameSkipManual=%d debugLog=%d menuKey=0x%02X",
          (int)s_scaleMode, s_transparency, s_frameSkip, s_frameSkipMode, s_frameSkipManual, s_debugLog, (unsigned)s_menuKey);
}

CeScaleMode CeVideoGetScaleMode(void)
{
    return s_scaleMode;
}

int CeVideoGetMenuKey(void)
{
    return s_menuKey;
}

int CeVideoEnvGetVariable(const char *key, const char **outValue)
{
    if (strcmp(key, "snes9x2002_transparency") == 0)
    {
        *outValue = s_transparency ? "enabled" : "disabled";
        return 1;
    }

    if (strcmp(key, "snes9x2002_frameskip") == 0)
    {
        /* Plain "auto": skip on the core's own raw audio-underrun signal
         * (see libretro/libretro.c's retro_run()) - CeVideoFrameSkip
         * OverrideStatus()/NotifyRendered() (see ce_video.h and
         * ce_main.c's WinMain loop) cap how many of those skips can
         * happen in a row at s_frameSkip, since the core's own internal
         * cap (FRAMESKIP_MAX) is a fixed 30, not adjustable here. */
        int skipOn = (s_frameSkipMode == CE_FRAMESKIP_MODE_MANUAL) ? (s_frameSkipManual > 0) : (s_frameSkip > 0);
        /* Manual also asks for "auto": that keeps the core's
         * audio-buffer-status callback registered, and
         * CeVideoFrameSkipOverrideStatus() then tells it which frames
         * to skip. */
        *outValue = skipOn ? "auto" : "disabled";
        return 1;
    }

    return 0;
}

int CeVideoConsumeDirty(void)
{
    int wasDirty = s_dirty;
    s_dirty = 0;
    return wasDirty;
}

const char *CeVideoGetFrameSkipModeName(void)
{
    return (s_frameSkipMode == CE_FRAMESKIP_MODE_MANUAL) ? "manual" : "auto";
}

int CeVideoGetFrameSkipNumber(void)
{
    return (s_frameSkipMode == CE_FRAMESKIP_MODE_MANUAL) ? s_frameSkipManual : s_frameSkip;
}

/* Skip Mode / numbers as they were when Video Config opened - compared at
 * close to log a change (v1.5.0, so the debug log alone shows which
 * setting each stretch of perf lines ran with). */
static int s_dlgOpenFsMode, s_dlgOpenFsAuto, s_dlgOpenFsManual;

int CeVideoFrameSkipOverrideStatus(int *active, unsigned *occupancyPercent, int *underrunLikely)
{
    if (s_frameSkipMode == CE_FRAMESKIP_MODE_MANUAL)
    {
        if (s_frameSkipManual <= 0)
            return 0; /* Off - the core isn't skipping anyway */
        /* "Active and underrunning" makes the core's FRAMESKIP_AUTO skip
         * this frame; "not active" makes it draw. */
        *occupancyPercent = 0;
        if (s_frameSkipConsecutive < s_frameSkipManual)
        {
            *active = 1;
            *underrunLikely = 1;
        }
        else
        {
            *active = 0;
            *underrunLikely = 0;
        }
        return 1;
    }

    if (s_frameSkip > 0 && s_frameSkipConsecutive >= s_frameSkip)
    {
        /* Auto's cap reached - draw this one frame. */
        *active = 0;
        *occupancyPercent = 0;
        *underrunLikely = 0;
        return 1;
    }
    return 0;
}

void CeVideoFrameSkipNotifyRendered(int rendered)
{
    s_frameSkipConsecutive = rendered ? 0 : (s_frameSkipConsecutive + 1);
}

/* ------------------------------------------------------------------ */
/* Dialog                                                              */
/* ------------------------------------------------------------------ */

/* Display order for the Scale spinner (round 21, user request) - x1 =
 * CE_SCALE_1TO1 (centred, unscaled), x1.5 = CE_SCALE_FULLSCREEN (fixed
 * 3/2, 256->384), Wide = CE_SCALE_HALFSTRETCH (fixed 7/4, 256->448),
 * Full = CE_SCALE_EXPAND (stretch to the full 480). Cycles
 * with wraparound in both directions (unlike Frame Skip's 0..30 range,
 * these are 4 unordered categorical choices, not a quantity with a
 * natural minimum/maximum), same left/right-only interaction as Sound
 * Config's Bits/Quality pairs. */
static const CeScaleMode kScaleOrder[4] = {
    CE_SCALE_1TO1, CE_SCALE_FULLSCREEN, CE_SCALE_HALFSTRETCH, CE_SCALE_EXPAND
};
static const wchar_t *kScaleLabels[4] = { L"x1", L"x1.5", L"Wide", L"Full" };
#define CE_SCALE_CHOICE_COUNT 4

static int ScaleModeToIndex(CeScaleMode m)
{
    int i;
    for (i = 0; i < CE_SCALE_CHOICE_COUNT; i++)
        if (kScaleOrder[i] == m)
            return i;
    return 0; /* fallback: x1 */
}

static void UpdateScaleLabel(HWND hDlg)
{
    SetWindowTextW(GetDlgItem(hDlg, IDC_VC_SCALE_VALUE), kScaleLabels[ScaleModeToIndex(s_scaleMode)]);
}

static void StepScaleMode(HWND hDlg, int delta)
{
    int idx = (ScaleModeToIndex(s_scaleMode) + delta + CE_SCALE_CHOICE_COUNT) % CE_SCALE_CHOICE_COUNT;
    s_scaleMode = kScaleOrder[idx];
    UpdateScaleLabel(hDlg);
}

/* The Frame Skip row shows and steps whichever number the Skip Mode row
 * has selected: Auto's 0..30 or Manual's 0..9 (0 = Off in both). */
static void UpdateFrameSkipLabel(HWND hDlg)
{
    wchar_t text[8];
    int value = (s_frameSkipMode == CE_FRAMESKIP_MODE_MANUAL) ? s_frameSkipManual : s_frameSkip;
    if (value <= 0)
        _snwprintf(text, 8, L"Off");
    else
        _snwprintf(text, 8, L"%d", value);
    SetWindowTextW(GetDlgItem(hDlg, IDC_VC_FRAMESKIP_LABEL), text);
}

static void StepFrameSkip(HWND hDlg, int delta)
{
    int *value = (s_frameSkipMode == CE_FRAMESKIP_MODE_MANUAL) ? &s_frameSkipManual : &s_frameSkip;
    int max    = (s_frameSkipMode == CE_FRAMESKIP_MODE_MANUAL) ? CE_FRAMESKIP_MANUAL_MAX : CE_FRAMESKIP_AUTO_MAX;
    int next   = *value + delta;

    if (next < 0)
        next = 0;
    if (next > max)
        next = max;
    *value = next;
    UpdateFrameSkipLabel(hDlg);
}

static void UpdateFrameSkipModeLabel(HWND hDlg)
{
    const wchar_t *text;
    if (CeLangIsJapanese())
        text = (s_frameSkipMode == CE_FRAMESKIP_MODE_MANUAL) ? L"\x624b\x52d5" /* 手動 */ : L"\x81ea\x52d5" /* 自動 */;
    else
        text = (s_frameSkipMode == CE_FRAMESKIP_MODE_MANUAL) ? L"Manual" : L"Auto";
    SetWindowTextW(GetDlgItem(hDlg, IDC_VC_FSMODE_VALUE), text);
}

/* Two-state, like the language row: "-", "+", Left and Right all flip it. */
static void ToggleFrameSkipMode(HWND hDlg)
{
    s_frameSkipMode = (s_frameSkipMode == CE_FRAMESKIP_MODE_MANUAL) ? CE_FRAMESKIP_MODE_AUTO : CE_FRAMESKIP_MODE_MANUAL;
    UpdateFrameSkipModeLabel(hDlg);
    UpdateFrameSkipLabel(hDlg);
}

/* Auto-repeat for the Frame Skip -/+ buttons (user request: stepping
 * from 0 to 30 one tap at a time is tiring). Standard WinCE PUSHBUTTON
 * controls don't auto-repeat on their own, so both buttons are
 * subclassed in WM_INITDIALOG to watch WM_LBUTTONDOWN/UP directly: press
 * starts a one-shot timer at FRAMESKIP_REPEAT_INITIAL_MS, its first fire
 * switches the same timer to the faster FRAMESKIP_REPEAT_INTERVAL_MS
 * cadence (so a quick tap doesn't also trigger a repeat), and each
 * subsequent fire steps s_frameSkip once. WM_LBUTTONUP/WM_CAPTURECHANGED
 * (capture is held by the button itself once pressed, so these always
 * reach it even if a finger drags off the button on this touch device)
 * kill the timer. The button's own BN_CLICKED (handled below, unchanged)
 * still fires once on release for a normal click - if a hold happened to
 * land exactly on a repeat tick just before release, that's at most one
 * extra step out of 0..30, not worth suppressing. Both buttons are
 * standard BUTTON-class controls, so they share one original window
 * proc address; it's re-fetched from IDC_VC_FRAMESKIP_UP each time the
 * dialog opens rather than cached process-wide. Neither button is
 * WS_TABSTOP (ce_res.rc) - touch-only, like Sound Config's own -/+
 * pairs, so VideoCtrlProc below never subclasses these two; the value
 * readout between them (IDC_VC_FRAMESKIP_LABEL) is the WS_TABSTOP
 * stand-in for physical-key adjustment, same split the earlier prototype uses for its
 * own -/+ pairs. */
#define FRAMESKIP_REPEAT_TIMER_ID     1
#define FRAMESKIP_REPEAT_INITIAL_MS   500
#define FRAMESKIP_REPEAT_INTERVAL_MS  120

static WNDPROC s_origFrameSkipBtnProc = NULL;
static int     s_frameSkipRepeatDir   = 0; /* +1 = up, -1 = down, 0 = not held */
static int     s_frameSkipRepeatFast  = 0; /* 0 until the initial-delay timer has fired once */

static LRESULT CALLBACK FrameSkipButtonSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_LBUTTONDOWN:
        s_frameSkipRepeatDir  = (GetDlgCtrlID(hwnd) == IDC_VC_FRAMESKIP_UP) ? 1 : -1;
        s_frameSkipRepeatFast = 0;
        SetTimer(hwnd, FRAMESKIP_REPEAT_TIMER_ID, FRAMESKIP_REPEAT_INITIAL_MS, NULL);
        break;

    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        KillTimer(hwnd, FRAMESKIP_REPEAT_TIMER_ID);
        s_frameSkipRepeatDir = 0;
        break;

    case WM_TIMER:
        if (wParam == FRAMESKIP_REPEAT_TIMER_ID && s_frameSkipRepeatDir != 0)
        {
            if (!s_frameSkipRepeatFast)
            {
                s_frameSkipRepeatFast = 1;
                SetTimer(hwnd, FRAMESKIP_REPEAT_TIMER_ID, FRAMESKIP_REPEAT_INTERVAL_MS, NULL);
            }

            StepFrameSkip(GetParent(hwnd), s_frameSkipRepeatDir);
        }
        break;
    }

    return CallWindowProc(s_origFrameSkipBtnProc, hwnd, msg, wParam, lParam);
}

/* Main menu key button (IDC_VC_MENUKEY). Pressing it (tap or decide)
 * waits for a key the same way an Input Config remap button does (see
 * ce_input.c's InputBtnCtrlProc): while waiting, the next WM_KEYDOWN of
 * any key - Back (Esc), decide (Enter) and Previous included - becomes
 * the main menu key, ahead of this dialog's own navigation and close
 * keys. Unlike Input Config, the wait times out: the button counts down
 * "Press key (5)" ... "(1)" once a second and sets the key to none when
 * it reaches 0. Pressing the button again or closing the dialog while
 * waiting cancels and keeps the previous key. The timer lives on the
 * dialog window (FRAMESKIP_REPEAT_TIMER_ID is on the -/+ buttons). */
#define MENUKEY_TIMER_ID       2
#define MENUKEY_TIMEOUT_SEC    5

static int s_menuKeyWaiting   = 0; /* 1 while the button waits for a key */
static int s_menuKeySecsLeft  = 0;

/* The key just captured, until its WM_KEYUP arrives. The rest of that
 * key press must not reach the native BUTTON control afterwards. Space
 * in particular: a push button treats a Space key-up (or its WM_CHAR) as
 * a click, so without this the captured Space came back as BN_CLICKED on
 * IDC_VC_MENUKEY - which, no longer waiting, started a new wait ("Press
 * key (5)" again) instead of showing "Space" (PW-SH2/SH5 have a Space
 * key). Auto-repeat WM_KEYDOWNs of the same key are dropped too.
 *
 * PW-SH2 started from CeOpener (800x480) sends a Space press as a
 * WM_KEYDOWN with VK code 0 (scan code 0) plus WM_CHAR 0x20 - sometimes
 * hundreds of ms late - while its WM_KEYUP still carries VK_SPACE
 * (hardware log, 2026-11-14). So while waiting, a VK-0 WM_KEYDOWN is not
 * a key: it only sets s_menuKeyVk0Down, and the next WM_KEYUP with a real
 * VK code is captured instead. WM_CHAR never reaches IDC_VC_MENUKEY's
 * native proc, and for MENUKEY_IGNORE_MS after any key capture a late
 * VK-0 WM_KEYDOWN and BN_CLICKED on IDC_VC_MENUKEY are ignored. */
static int   s_menuKeySwallowVk   = 0;
static int   s_menuKeyVk0Down     = 0; /* a VK-0 WM_KEYDOWN arrived during this wait */
static int   s_menuKeyCaptured    = 0; /* a key was captured since the dialog opened */
static DWORD s_menuKeyCaptureTick = 0; /* when (valid while s_menuKeyCaptured) */
#define MENUKEY_IGNORE_MS  1000

static int MenuKeyJustCaptured(void)
{
    return s_menuKeyCaptured && GetTickCount() - s_menuKeyCaptureTick < MENUKEY_IGNORE_MS;
}

static void UpdateMenuKeyLabel(HWND hDlg)
{
    wchar_t text[32];

    if (s_menuKeyWaiting)
        _snwprintf(text, 32, L"Press key (%d)", s_menuKeySecsLeft);
    else
        wcsncpy(text, CeInputVkLabel(s_menuKey), 32);
    text[31] = L'\0';
    SetWindowTextW(GetDlgItem(hDlg, IDC_VC_MENUKEY), text);
}

static void BeginMenuKeyWait(HWND hDlg)
{
    s_menuKeyWaiting  = 1;
    s_menuKeyVk0Down  = 0;
    s_menuKeySecsLeft = MENUKEY_TIMEOUT_SEC;
    SetTimer(hDlg, MENUKEY_TIMER_ID, 1000, NULL);
    UpdateMenuKeyLabel(hDlg);
    CeLog("VideoConfig: menu key wait started (current 0x%02X)", (unsigned)s_menuKey);
}

/* Ends the wait without changing s_menuKey (cancel, or after the caller
 * has already stored the new key). */
static void EndMenuKeyWait(HWND hDlg)
{
    if (!s_menuKeyWaiting)
        return;
    KillTimer(hDlg, MENUKEY_TIMER_ID);
    s_menuKeyWaiting = 0;
    UpdateMenuKeyLabel(hDlg);
}

/* vk = 0 is the 5-second time-out. keyIsUp: captured from the WM_KEYUP
 * (the CeOpener case above), so there is no key-up left to swallow. */
static void CaptureMenuKey(HWND hDlg, int vk, int keyIsUp)
{
    if (vk != 0)
    {
        /* Captured from a key press (not the time-out) - see
         * s_menuKeySwallowVk. */
        s_menuKeySwallowVk   = keyIsUp ? 0 : vk;
        s_menuKeyCaptured    = 1;
        s_menuKeyCaptureTick = GetTickCount();
    }
    s_menuKey = vk;
    CeLog("VideoConfig: menu key set to 0x%02X%s", (unsigned)vk, keyIsUp ? " (from key-up)" : "");
    EndMenuKeyWait(hDlg);
}

static void RefreshVideoConfigLanguage(HWND hDlg);
static void ToggleLanguage(HWND hDlg);

/* Physical-key focus chain for this dialog: Scale -> Transparency ->
 * Frame Skip -> language spinner -> Enable Debug Logging -> OK, wrapping back to Scale - same technique and the same
 * reason as an earlier
 * prototype's MiscNeighbor/MiscCtrlProc (see that prototype's source):
 * this device's dialog manager doesn't reliably move focus with the
 * arrow keys between dissimilar control types, and always routes decide
 * (Enter) to the DEFPUSHBUTTON (OK) regardless of what's actually
 * focused unless a control claims WANTALLKEYS and handles it itself -
 * OK included, so it can participate in the wrap instead of being an
 * arrow-key dead end. */
#define WM_SETVIDEOFOCUS (WM_APP + 202)

static int VideoNeighborDown(int id)
{
    switch (id)
    {
    case IDC_VC_SCALE_VALUE:       return IDC_VC_TRANSPARENCY;
    case IDC_VC_TRANSPARENCY:      return IDC_VC_FSMODE_VALUE;
    case IDC_VC_FSMODE_VALUE:      return IDC_VC_FRAMESKIP_LABEL;
    case IDC_VC_FRAMESKIP_LABEL:   return IDC_VC_JAPANESE;
    case IDC_VC_JAPANESE:          return IDC_VC_DEBUGLOG;
    case IDC_VC_DEBUGLOG:          return IDC_VC_MENUKEY;
    case IDC_VC_MENUKEY:           return IDOK;
    case IDOK:                     return IDC_VC_SCALE_VALUE;
    }
    return id;
}

static int VideoNeighborUp(int id)
{
    switch (id)
    {
    case IDC_VC_SCALE_VALUE:       return IDOK;
    case IDC_VC_TRANSPARENCY:      return IDC_VC_SCALE_VALUE;
    case IDC_VC_FSMODE_VALUE:      return IDC_VC_TRANSPARENCY;
    case IDC_VC_FRAMESKIP_LABEL:   return IDC_VC_FSMODE_VALUE;
    case IDC_VC_JAPANESE:          return IDC_VC_FRAMESKIP_LABEL;
    case IDC_VC_DEBUGLOG:          return IDC_VC_JAPANESE;
    case IDC_VC_MENUKEY:           return IDC_VC_DEBUGLOG;
    case IDOK:                     return IDC_VC_MENUKEY;
    }
    return id;
}

static WNDPROC s_pVideoOrigProc = NULL;

/* Subclasses the Scale value readout, Transparency, the Frame Skip value
 * readout, the language spinner, Enable Debug Logging
 * and OK - claims every key
 * unconditionally (DLGC_WANTARROWS | DLGC_WANTALLKEYS), same blanket
 * approach as the earlier prototype's MiscCtrlProc/SoundCtrlProc for the reasons given
 * in VideoNeighborDown's comment above. Unclaimed keys still fall
 * through to the native BUTTON control via CallWindowProc at the
 * bottom. */
static LRESULT CALLBACK VideoCtrlProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    int id = GetDlgCtrlID(hWnd);

    if (message == WM_GETDLGCODE)
    {
        return DLGC_WANTARROWS | DLGC_WANTALLKEYS;
    }

    /* The rest of the key press that was just captured as the main menu
     * key, and the CeOpener VK-0 press - see s_menuKeySwallowVk. */
    if (message == WM_CHAR &&
        (id == IDC_VC_MENUKEY || s_menuKeyWaiting || s_menuKeySwallowVk != 0 || MenuKeyJustCaptured()))
        return 0;
    if (s_menuKeySwallowVk != 0)
    {
        if (message == WM_KEYUP && (int)wParam == s_menuKeySwallowVk)
        {
            s_menuKeySwallowVk = 0;
            return 0;
        }
        if (message == WM_KEYDOWN && (int)wParam == s_menuKeySwallowVk && !s_menuKeyWaiting)
            return 0; /* auto-repeat */
    }
    if (message == WM_KEYDOWN && wParam == 0 && !s_menuKeyWaiting && MenuKeyJustCaptured())
        return 0; /* the late CeOpener VK-0 press of the key just captured */

    if (s_menuKeyWaiting && message == WM_KEYUP && s_menuKeyVk0Down && wParam != 0)
    {
        /* CeOpener: the press came as VK 0, the release has the real key. */
        CaptureMenuKey(GetParent(hWnd), (int)wParam, 1);
        if (id != IDC_VC_MENUKEY)
            SetFocus(GetDlgItem(GetParent(hWnd), IDC_VC_MENUKEY));
        return 0;
    }

    if (message == WM_KEYDOWN)
    {
        /* Waiting for the main menu key: any key at all is the new key,
         * before navigation and Back/decide - same priority as Input
         * Config's InputBtnCtrlProc. Checked on every subclassed control,
         * not only IDC_VC_MENUKEY, so a key can't close the dialog or move
         * on while the countdown is showing even if focus went elsewhere. */
        if (s_menuKeyWaiting)
        {
            if (wParam == 0)
            {
                /* Not a key - wait for its WM_KEYUP (see above). */
                s_menuKeyVk0Down = 1;
                return 0;
            }
            CaptureMenuKey(GetParent(hWnd), (int)wParam, 0);
            if (id != IDC_VC_MENUKEY)
                SetFocus(GetDlgItem(GetParent(hWnd), IDC_VC_MENUKEY));
            return 0;
        }

        switch (wParam)
        {
        case VK_UP:
            SetFocus(GetDlgItem(GetParent(hWnd), VideoNeighborUp(id)));
            return 0;

        case VK_DOWN:
            SetFocus(GetDlgItem(GetParent(hWnd), VideoNeighborDown(id)));
            return 0;

        case VK_LEFT:
        case VK_RIGHT:
            if (id == IDC_VC_SCALE_VALUE)
            {
                StepScaleMode(GetParent(hWnd), (wParam == VK_LEFT) ? -1 : 1);
            }
            else if (id == IDC_VC_FSMODE_VALUE)
            {
                ToggleFrameSkipMode(GetParent(hWnd));
            }
            else if (id == IDC_VC_FRAMESKIP_LABEL)
            {
                StepFrameSkip(GetParent(hWnd), (wParam == VK_LEFT) ? -1 : 1);
            }
            else if (id == IDC_VC_JAPANESE)
            {
                /* Two-state toggle - Left and Right both just flip it,
                 * same reasoning as ToggleLanguage's own comment. */
                ToggleLanguage(GetParent(hWnd));
            }
            return 0;

        case VK_RETURN:
            if (id == IDC_VC_SCALE_VALUE || id == IDC_VC_FSMODE_VALUE || id == IDC_VC_FRAMESKIP_LABEL || id == IDC_VC_JAPANESE)
            {
                /* Spinner, not a toggle - decide just moves on, same as
                 * Sound Config's own value spinners. */
                SetFocus(GetDlgItem(GetParent(hWnd), VideoNeighborDown(id)));
            }
            else if (id == IDC_VC_TRANSPARENCY)
            {
                /* Explicit bool flip + InvalidateRect, not BM_GETCHECK/
                 * BM_SETCHECK - see VideoConfigDlgProc's WM_DRAWITEM case
                 * below for why those stopped working once this control
                 * gained BS_OWNERDRAW (ce_res.rc). */
                s_transparency = !s_transparency;
                InvalidateRect(hWnd, NULL, TRUE);
            }
            else if (id == IDC_VC_DEBUGLOG)
            {
                /* Same explicit-bool + InvalidateRect treatment as
                 * Transparency above (BS_OWNERDRAW checkbox) - persisted
                 * to disk and applied to CeLogSetEnabled() by the OK
                 * handler (CeVideoSaveConfig). */
                s_debugLog = !s_debugLog;
                InvalidateRect(hWnd, NULL, TRUE);
            }
            else if (id == IDC_VC_MENUKEY)
            {
                /* Not waiting (handled above) - decide starts the wait,
                 * the same as a tap (see WM_COMMAND below). */
                BeginMenuKeyWait(GetParent(hWnd));
            }
            else if (id == IDOK)
            {
                /* IDOK is subclassed too now (for the Up/Down wrap), so
                 * its own decide press has to be forwarded explicitly
                 * instead of falling through with no effect. */
                SendMessage(GetParent(hWnd), WM_COMMAND, MAKEWPARAM(IDOK, BN_CLICKED), (LPARAM)hWnd);
            }
            return 0;

        case VK_ESCAPE:
            /* Claiming WANTALLKEYS above means this control, not the
             * dialog manager, now sees the physical Back key too -
             * without this it would silently do nothing while focus was
             * on one of these controls, instead of committing and
             * closing like OK does (see IDOK/IDCANCEL below). */
            SendMessage(GetParent(hWnd), WM_COMMAND, MAKEWPARAM(IDCANCEL, 0), (LPARAM)hWnd);
            return 0;
        }
    }

    return CallWindowProc(s_pVideoOrigProc, hWnd, message, wParam, lParam);
}

/* Every LTEXT label in this dialog - hidden and repainted via
 * CeBmpFontPaintLabel() (see VideoConfigDlgProc's WM_PAINT below) now
 * that WM_SETFONT is gone. The four scale-mode captions (x1/x1.5/Wide/
 * Full) live on the WS_TABSTOP value spinner instead of a separate
 * LTEXT, so they're not in this list - see UpdateScaleLabel. */
static const int kVideoLabelIds[] = {
    IDC_VC_LBL_SCALE, IDC_VC_LBL_FSMODE, IDC_VC_LBL_FRAMESKIP, IDC_VC_LBL_MENUKEY,
};
#define CE_VIDEO_LABEL_COUNT (sizeof(kVideoLabelIds) / sizeof(kVideoLabelIds[0]))

/* One-shot at WM_INITDIALOG, and again right after the language spinner
 * is toggled so this still-open dialog reflects the change immediately
 * instead of only the next time it's reopened. The "Scale:" caption and
 * the four scale-mode captions (x1/x1.5/Wide/Full) are deliberately
 * left untranslated even in Japanese mode - see ce_resource.h's comment
 * on IDC_VC_LBL_FRAMESKIP; IDC_VC_JAPANESE's own value text ("English"/
 * "日本語") is handled by UpdateLanguageLabel(), not here. Buttons/
 * checkboxes draw their own text via WM_DRAWITEM
 * (CeBmpFontDrawOwnerButton()/CeBmpFontDrawOwnerCheckbox()) now, so
 * this only needs to set text and hide the labels above. */
static void ApplyVideoConfigLanguage(HWND hDlg)
{
    unsigned i;

    if (CeLangIsJapanese())
    {
        SetDlgItemTextW(hDlg, IDC_VC_TRANSPARENCY,   L"\x900f\x904e\x30a8\x30d5\x30a7\x30af\x30c8"); /* 透過エフェクト */
        SetDlgItemTextW(hDlg, IDC_VC_LBL_FSMODE,     L"\x30b9\x30ad\x30c3\x30d7\x306e\x65b9\x6cd5\x3a"); /* スキップの方法: */
        SetDlgItemTextW(hDlg, IDC_VC_LBL_FRAMESKIP,  L"\x30d5\x30ec\x30fc\x30e0\x30b9\x30ad\x30c3\x30d7\x3a"); /* フレームスキップ: */
        SetDlgItemTextW(hDlg, IDC_VC_DEBUGLOG,       L"\x30c7\x30d0\x30c3\x30b0\x30ed\x30b0\x3092\x6709\x52b9\x306b\x3059\x308b"); /* デバッグログを有効にする */
        SetDlgItemTextW(hDlg, IDC_VC_LBL_MENUKEY,    L"\x30e1\x30a4\x30f3\x30e1\x30cb\x30e5\x30fc\x30ad\x30fc\x3a"); /* メインメニューキー: */
        SetDlgItemTextW(hDlg, IDOK,     L"\x6c7a\x5b9a");                            /* 決定 */
    }
    else
    {
        SetDlgItemTextW(hDlg, IDC_VC_TRANSPARENCY,   L"Transparency Effects");
        SetDlgItemTextW(hDlg, IDC_VC_LBL_FSMODE,     L"Skip Mode:");
        SetDlgItemTextW(hDlg, IDC_VC_LBL_FRAMESKIP,  L"Frame Skip:");
        SetDlgItemTextW(hDlg, IDC_VC_DEBUGLOG,       L"Enable Debug Logging");
        SetDlgItemTextW(hDlg, IDC_VC_LBL_MENUKEY,    L"Main Menu Key:");
        SetDlgItemTextW(hDlg, IDOK,     L"OK");
    }

    for (i = 0; i < CE_VIDEO_LABEL_COUNT; i++)
        ShowWindow(GetDlgItem(hDlg, kVideoLabelIds[i]), SW_HIDE);

    InvalidateRect(hDlg, NULL, TRUE);
}

/* IDC_VC_JAPANESE's own value readout (round 25 - was a fixed "English"
 * CHECKBOX caption, see ce_resource.h). Now that this button is
 * BS_OWNERDRAW and draws with the Shinonome bitmap font (ce_bmpfont.c,
 * baked into the binary - no load-failure case to guard against any
 * more), it shows the actual language name in both languages instead of
 * romaji. Deliberately left alone by ApplyVideoConfigLanguage - a value
 * readout like the Scale/Frame Skip spinners, not a translated label. */
static void UpdateLanguageLabel(HWND hDlg)
{
    SetWindowTextW(GetDlgItem(hDlg, IDC_VC_JAPANESE),
                   CeLangIsJapanese() ? L"\x65e5\x672c\x8a9e" /* 日本語 */ : L"English");
}

/* Re-run every time the language spinner is toggled ("-"/"+" tap or
 * decide/Left/Right path, all below) - also refreshes IDC_VC_JAPANESE's
 * own value text via UpdateLanguageLabel(). No TrueType font
 * load-failure fallback to account for any more (the bitmap font never
 * fails to load - see ce_lang.h). */
static void RefreshVideoConfigLanguage(HWND hDlg)
{
    UpdateLanguageLabel(hDlg);
    UpdateFrameSkipModeLabel(hDlg); /* 自動/手動 vs. Auto/Manual */
    ApplyVideoConfigLanguage(hDlg);
}

/* Shared by the WM_COMMAND MINUS/PLUS handlers and VideoCtrlProc's
 * physical-key Left/Right path - a two-state toggle has no real "-" vs.
 * "+" direction, so both simply flip it, same as Frame Skip's Up/Down
 * naturally clamping instead of wrapping at the ends of its own range. */
static void ToggleLanguage(HWND hDlg)
{
    CeLangSetJapanese(!CeLangIsJapanese());
    RefreshVideoConfigLanguage(hDlg);
}

static INT_PTR CALLBACK VideoConfigDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_INITDIALOG:
    {
        UpdateScaleLabel(hDlg);
        UpdateFrameSkipLabel(hDlg);
        s_dlgOpenFsMode   = s_frameSkipMode;
        s_dlgOpenFsAuto   = s_frameSkip;
        s_dlgOpenFsManual = s_frameSkipManual;
        s_menuKeyWaiting   = 0;
        s_menuKeySwallowVk = 0;
        s_menuKeyVk0Down   = 0;
        s_menuKeyCaptured  = 0;
        UpdateMenuKeyLabel(hDlg);
        RefreshVideoConfigLanguage(hDlg);

        s_frameSkipRepeatDir = 0;
        s_origFrameSkipBtnProc = (WNDPROC)GetWindowLongPtrW(GetDlgItem(hDlg, IDC_VC_FRAMESKIP_UP), GWLP_WNDPROC);
        SetWindowLongPtrW(GetDlgItem(hDlg, IDC_VC_FRAMESKIP_UP), GWLP_WNDPROC, (LONG_PTR)FrameSkipButtonSubclassProc);
        SetWindowLongPtrW(GetDlgItem(hDlg, IDC_VC_FRAMESKIP_DOWN), GWLP_WNDPROC, (LONG_PTR)FrameSkipButtonSubclassProc);

        s_pVideoOrigProc = (WNDPROC)GetWindowLongPtrW(GetDlgItem(hDlg, IDOK), GWLP_WNDPROC);
        SetWindowLongPtrW(GetDlgItem(hDlg, IDC_VC_SCALE_VALUE),       GWLP_WNDPROC, (LONG_PTR)VideoCtrlProc);
        SetWindowLongPtrW(GetDlgItem(hDlg, IDC_VC_TRANSPARENCY),      GWLP_WNDPROC, (LONG_PTR)VideoCtrlProc);
        SetWindowLongPtrW(GetDlgItem(hDlg, IDC_VC_FSMODE_VALUE),      GWLP_WNDPROC, (LONG_PTR)VideoCtrlProc);
        SetWindowLongPtrW(GetDlgItem(hDlg, IDC_VC_FRAMESKIP_LABEL),   GWLP_WNDPROC, (LONG_PTR)VideoCtrlProc);
        SetWindowLongPtrW(GetDlgItem(hDlg, IDC_VC_JAPANESE),          GWLP_WNDPROC, (LONG_PTR)VideoCtrlProc);
        SetWindowLongPtrW(GetDlgItem(hDlg, IDC_VC_DEBUGLOG),          GWLP_WNDPROC, (LONG_PTR)VideoCtrlProc);
        SetWindowLongPtrW(GetDlgItem(hDlg, IDC_VC_MENUKEY),           GWLP_WNDPROC, (LONG_PTR)VideoCtrlProc);
        SetWindowLongPtrW(GetDlgItem(hDlg, IDOK),                     GWLP_WNDPROC, (LONG_PTR)VideoCtrlProc);

        /* Belt-and-suspenders initial focus, same pattern as every other
         * dialog in this port (ce_fileopen.c's WM_SETLISTFOCUS is the
         * first/most-documented instance): a synchronous SetFocus() from
         * WM_INITDIALOG alone doesn't always stick on this device. */
        SetActiveWindow(hDlg);
        SetFocus(GetDlgItem(hDlg, IDC_VC_SCALE_VALUE));
        PostMessage(hDlg, WM_SETVIDEOFOCUS, 0, 0);
        return FALSE;
    }

    case WM_ACTIVATE:
        if (LOWORD(wParam) != WA_INACTIVE)
        {
            SetFocus(GetDlgItem(hDlg, IDC_VC_SCALE_VALUE));
            PostMessage(hDlg, WM_SETVIDEOFOCUS, 0, 0);
        }
        break;

    case WM_SETVIDEOFOCUS:
        SetFocus(GetDlgItem(hDlg, IDC_VC_SCALE_VALUE));
        break;

    case WM_DRAWITEM:
    {
        const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lParam;
        if (dis->CtlID == IDC_VC_TRANSPARENCY)
            CeBmpFontDrawOwnerCheckbox(dis, s_transparency);
        else if (dis->CtlID == IDC_VC_DEBUGLOG)
            CeBmpFontDrawOwnerCheckbox(dis, s_debugLog);
        else
            CeBmpFontDrawOwnerButton(dis);
        return TRUE;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc;
        unsigned i;

        hdc = BeginPaint(hDlg, &ps);
        for (i = 0; i < CE_VIDEO_LABEL_COUNT; i++)
            CeBmpFontPaintLabel(hdc, hDlg, kVideoLabelIds[i]);
        EndPaint(hDlg, &ps);
        return TRUE;
    }

    case WM_TIMER:
        if (wParam == MENUKEY_TIMER_ID && s_menuKeyWaiting)
        {
            if (--s_menuKeySecsLeft <= 0)
            {
                /* No key within 5 seconds: none. */
                CeLog("VideoConfig: menu key wait timed out - set to none");
                CaptureMenuKey(hDlg, 0, 0);
            }
            else
            {
                UpdateMenuKeyLabel(hDlg);
            }
            return TRUE;
        }
        break;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_VC_SCALE_MINUS:
            StepScaleMode(hDlg, -1);
            return TRUE;

        case IDC_VC_SCALE_PLUS:
            StepScaleMode(hDlg, 1);
            return TRUE;

        case IDC_VC_TRANSPARENCY:
            /* Explicit bool flip + InvalidateRect, not BM_GETCHECK/
             * BM_SETCHECK/CheckDlgButton - this control is BS_OWNERDRAW
             * now (ce_res.rc), which collapses its BS_CHECKBOX identity
             * (a known BS_OWNERDRAW+CHECKBOX pitfall), so
             * s_transparency is the sole source of truth and
             * WM_DRAWITEM (above) draws its check mark directly from it. */
            s_transparency = !s_transparency;
            InvalidateRect(GetDlgItem(hDlg, IDC_VC_TRANSPARENCY), NULL, TRUE);
            return TRUE;

        case IDC_VC_LANG_MINUS:
        case IDC_VC_LANG_PLUS:
            /* Same control on both IDs - a two-state spinner has no real
             * "-" vs. "+" direction, both just flip it (see
             * ToggleLanguage). IDC_VC_JAPANESE itself - the value
             * readout in between - has no case here, same as
             * IDC_VC_SCALE_VALUE: tapping the readout does nothing, only
             * "-"/"+" (or Left/Right when it has focus, see
             * VideoCtrlProc) change it. */
            ToggleLanguage(hDlg);
            return TRUE;

        case IDC_VC_DEBUGLOG:
            /* Explicit bool flip + InvalidateRect, same as Transparency
             * (BS_OWNERDRAW checkbox). Persisted / applied to
             * CeLogSetEnabled() by the IDOK handler below. */
            s_debugLog = !s_debugLog;
            InvalidateRect(GetDlgItem(hDlg, IDC_VC_DEBUGLOG), NULL, TRUE);
            return TRUE;

        case IDC_VC_MENUKEY:
            /* A click that is really the key just captured (still held,
             * shortly after) - see s_menuKeySwallowVk. */
            if (MenuKeyJustCaptured())
            {
                CeLog("VideoConfig: ignored a click within %dms of capturing 0x%02X", MENUKEY_IGNORE_MS, (unsigned)s_menuKey);
                return TRUE;
            }
            /* Tap: start waiting, or - if already waiting - cancel and
             * keep the previous key (Input Config's re-tap-to-cancel). */
            if (s_menuKeyWaiting)
            {
                CeLog("VideoConfig: menu key wait cancelled - kept 0x%02X", (unsigned)s_menuKey);
                EndMenuKeyWait(hDlg);
            }
            else
            {
                BeginMenuKeyWait(hDlg);
            }
            return TRUE;

        case IDC_VC_FSMODE_MINUS:
        case IDC_VC_FSMODE_PLUS:
            /* Two-state - both flip it, same as the language row. The
             * readout itself (IDC_VC_FSMODE_VALUE) does nothing on a tap. */
            ToggleFrameSkipMode(hDlg);
            return TRUE;

        case IDC_VC_FRAMESKIP_DOWN:
            StepFrameSkip(hDlg, -1);
            return TRUE;

        case IDC_VC_FRAMESKIP_UP:
            StepFrameSkip(hDlg, 1);
            return TRUE;

        case IDOK:
        case IDCANCEL:
            /* Physical Back (IDCANCEL) acts the same as touching OK
             * here - this device has no meaningful "discard changes"
             * gesture, only "go back", so both commit and close (same
             * philosophy as every settings dialog in an earlier
             * prototype). Scale mode is already applied
             * live (ce_display.c reads it straight from module state); this just persists everything to disk and
             * pokes the core to re-poll its two options. */
            /* Closing while the main menu key countdown is showing
             * cancels it and keeps the previous key. */
            EndMenuKeyWait(hDlg);
            if (s_frameSkipMode != s_dlgOpenFsMode || s_frameSkip != s_dlgOpenFsAuto ||
                s_frameSkipManual != s_dlgOpenFsManual)
            {
                /* Like every CeLog() line, written only with the debug log on. */
                CeLog("VideoConfig: frame skip changed: %s %d -> %s %d (auto=%d manual=%d, 0 = Off)",
                      (s_dlgOpenFsMode == CE_FRAMESKIP_MODE_MANUAL) ? "manual" : "auto",
                      (s_dlgOpenFsMode == CE_FRAMESKIP_MODE_MANUAL) ? s_dlgOpenFsManual : s_dlgOpenFsAuto,
                      CeVideoGetFrameSkipModeName(), CeVideoGetFrameSkipNumber(),
                      s_frameSkip, s_frameSkipManual);
            }
            CeVideoSaveConfig();
            s_dirty = 1;
            EndDialog(hDlg, LOWORD(wParam));
            return TRUE;
        }
        return FALSE;

    default:
        return FALSE;
    }
    return FALSE;
}

void CeShowVideoConfigDialog(HWND owner)
{
    DialogBoxW((HINSTANCE)GetWindowLongPtrW(owner, GWLP_HINSTANCE), MAKEINTRESOURCEW(IDD_VIDEOCONFIG),
               owner, VideoConfigDlgProc);
}
