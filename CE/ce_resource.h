/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 daizu-coder */
#ifndef CE_RESOURCE_H
#define CE_RESOURCE_H

#define IDI_MAIN 100

/* Touch-to-reveal "menu" dialog (CE/ce_res.rc's IDD_MAINMENU): plain
 * DialogBoxW + PUSHBUTTON controls, not a real HMENU - this coredll
 * genuinely does not export SetMenu (checked with nm; CreateMenu/
 * AppendMenuW/DrawMenuBar exist but SetMenu/GetMenu don't - a real
 * limitation of this CE profile, not a mistake), and the Pocket-PC-style
 * alternative (SHCreateMenuBar) is both a different visual paradigm
 * (bottom command bar, not a desktop-style dropdown) and an unverified
 * fit for this CE profile. DialogBox is proven on this exact
 * hardware already (GetOpenFileNameW, the previous CE project's own
 * settings screens).
 *
 * Layout matches an earlier prototype's IDD_MAINMENU control-for-
 * control (same rects, same 210x140 dialog size): Open ROM full width
 * (WS_GROUP - the one thing that makes Up/Down *wrap* at the first/last
 * button on this device, plain sequential move already works without
 * it), Save/Load State as a 2-up row, the three config dialogs as a
 * 3-up row (in the same left-to-right slot the earlier prototype's Misc/Sound/Keys
 * occupy - Video Cfg is this project's "Misc" analogue, it's where the
 * language toggle lives, same reasoning as IDC_VC_JAPANESE below), Exit
 * full width, and a footer hint line instead of a separate Resume
 * button/About button - resuming is just the physical Back key
 * (IDCANCEL), matching the earlier prototype exactly. */
#define IDD_MAINMENU      3000
#define IDC_MM_OPEN       3002
#define IDC_MM_EXIT       3003
#define IDC_MM_INPUT      3004
#define IDC_MM_SOUND      3005
#define IDC_MM_VIDEO      3006
#define IDC_MM_SAVESTATE  3008
#define IDC_MM_LOADSTATE  3009
#define IDC_MM_HINT       3010
#define IDC_MM_SCREENSHOT 3011
/* Main-menu mascot bitmap (ce_res.rc, icon/popsnes_mascot.bmp). */
#define IDB_MAINMENU      3012

/* Input Config dialog (CE/ce_res.rc's IDD_INPUTCONFIG): one PUSHBUTTON
 * per SNES joypad button, showing the currently-bound key - click it,
 * then press the physical key to bind (see ce_input.c). Native controls
 * again, same reasoning as IDD_MAINMENU above - a plain grid of
 * PUSHBUTTONs, so (like IDD_MAINMENU) it just needs WS_GROUP on the
 * first one for Up/Down wraparound, no per-control subclassing. No
 * Cancel button (see IDD_SOUNDCONFIG's comment on why) - only OK, and
 * the physical Back key (IDCANCEL) does the same thing OK does. No
 * Reset to Defaults button either (round 21, user request) - removed
 * along with its now-unused IDC_IC_RESET id. */
#define IDD_INPUTCONFIG   3100
#define IDC_IC_BTN_UP     3101
#define IDC_IC_BTN_DOWN   3102
#define IDC_IC_BTN_LEFT   3103
#define IDC_IC_BTN_RIGHT  3104
#define IDC_IC_BTN_SELECT 3105
#define IDC_IC_BTN_START  3106
#define IDC_IC_BTN_A      3107
#define IDC_IC_BTN_B      3108
#define IDC_IC_BTN_X      3109
#define IDC_IC_BTN_Y      3110
#define IDC_IC_BTN_L      3111
#define IDC_IC_BTN_R      3112

/* Diagonal "press two directions at once" combo buttons, left column
 * rows 4-7 below Up/Down/Left/Right (round after 22 - user request).
 * Each one remaps like any other button (press it, then press the
 * physical key that should trigger it), but at poll time drives two
 * RETRO_DEVICE_ID_JOYPAD_* directions simultaneously instead of one -
 * see ce_input.c's CeInputMapEntry.idB / CeInputPoll. */
#define IDC_IC_BTN_UPRIGHT   3113
#define IDC_IC_BTN_RIGHTDOWN 3114
#define IDC_IC_BTN_DOWNLEFT  3115
#define IDC_IC_BTN_LEFTUP    3116

/* Row captions on the left column (Up/Down/Left/Right) and the right
 * column's Select/Start (now at the bottom of that column, round after
 * 22 - user request) - these were anonymous (-1) LTEXTs until the Japanese
 * UI toggle needed to address them individually via SetDlgItemTextW.
 * A/B/X/Y/L/R stay untranslated even in Japanese mode - single-letter
 * SNES button names (same call the earlier prototype made for its own A/B labels). The
 * four diagonal combo captions ("Up R"/"R Down"/"Down L"/"L Up") ARE
 * translated, to 右上/右下/左下/左上 (user request - see
 * ApplyInputConfigLanguage in ce_input.c). All of these need real IDs
 * (below) now that the bitmap-font port hides *every* LTEXT and
 * repaints it via CeBmpFontPaintLabel(),
 * not just the translated subset (WM_SETFONT could reach an anonymous
 * -1 LTEXT; GetDlgItem(hDlg, -1) cannot). */
#define IDC_IC_LBL_UP     3120
#define IDC_IC_LBL_DOWN   3121
#define IDC_IC_LBL_LEFT   3122
#define IDC_IC_LBL_RIGHT  3123
#define IDC_IC_LBL_SELECT 3124
#define IDC_IC_LBL_START  3125
#define IDC_IC_LBL_A          3126
#define IDC_IC_LBL_B          3127
#define IDC_IC_LBL_X          3128
#define IDC_IC_LBL_Y          3129
#define IDC_IC_LBL_L          3130
#define IDC_IC_LBL_R          3131
#define IDC_IC_LBL_UPRIGHT    3132
#define IDC_IC_LBL_RIGHTDOWN  3133
#define IDC_IC_LBL_DOWNLEFT   3134
#define IDC_IC_LBL_LEFTUP     3135

/* Sound Config dialog (CE/ce_res.rc's IDD_SOUNDCONFIG) - see
 * ce_audio.c. Volume/Rate/Bits/Quality are all "-/value/+" spinners now
 * (ported from an earlier prototype's own Sound Settings dialog),
 * not a COMBOBOX + RADIOBUTTON pairs: the value lives on a WS_TABSTOP
 * PUSHBUTTON in the middle so it gets a native focus rectangle and
 * participates in the same physical-key Up/Down/Left/Right loop as
 * every other control here (see SoundConfigDlgProc's WM_GETDLGCODE
 * subclassing) - the "-"/"+" buttons on either side are touch-only
 * (no WS_TABSTOP), matching the earlier prototype's IDC_FRAMESKIP_MINUS/PLUS. No
 * Cancel button: this device has no meaningful "discard changes"
 * gesture, only "go back" - the physical Back key (IDCANCEL) commits
 * and closes exactly like OK does, same as every settings dialog in
 * the earlier prototype (see SoundConfigDlgProc's IDOK/IDCANCEL handling). */
#define IDD_SOUNDCONFIG      3200
#define IDC_SC_VOLUME_MINUS  3202
#define IDC_SC_VOLUME_VALUE  3203
#define IDC_SC_VOLUME_PLUS   3220
#define IDC_SC_RATE_MINUS    3221
#define IDC_SC_RATE_VALUE    3222
#define IDC_SC_RATE_PLUS     3223
#define IDC_SC_BITS_MINUS    3224
#define IDC_SC_BITS_VALUE    3225
#define IDC_SC_BITS_PLUS     3226
#define IDC_SC_QUALITY_MINUS 3227
#define IDC_SC_QUALITY_VALUE 3228
#define IDC_SC_QUALITY_PLUS  3229
/* Audio ring buffer size (mono frames) - same "-/value/+" spinner style
 * as the four above. Steps through kBufferChoices[] in ce_audio.c
 * (2048/4096/8192/16384 = ~64/128/256/512 ms at ~32 kHz); persisted as
 * "SoundBuffer". Bigger = more latency but rides out this device's
 * retro_run() timing spikes without crackle. */
#define IDC_SC_BUFFER_MINUS  3230
#define IDC_SC_BUFFER_VALUE  3231
#define IDC_SC_BUFFER_PLUS   3232

/* Static captions - were anonymous (-1) LTEXTs, need real IDs for the
 * Japanese UI toggle to address them individually. */
#define IDC_SC_LBL_VOLUME    3210
#define IDC_SC_LBL_RATE      3211
#define IDC_SC_LBL_BITS      3212
#define IDC_SC_LBL_QUALITY   3213
#define IDC_SC_LBL_BUFFER    3214

/* Video Config dialog (CE/ce_res.rc's IDD_VIDEOCONFIG) - see
 * ce_video.c. Scale mode (1:1 / Full Screen 1:1 / Expand half / Expand -
 * see CeScaleMode in ce_video.h) is consumed directly by ce_display.c's
 * blit; transparency + frame skip are forwarded to the core via the
 * standard libretro core-options environment calls
 * (snes9x2002_transparency / snes9x2002_frameskip*) rather than poking
 * Settings.* directly, keeping ce_video.c a frontend, not a core patch.
 * Scale is a "-/value/+" spinner (round 21, replacing a 2x2 radio-button
 * grid, user request) cycling through 4 states (displayed as
 * x1/x1.5/Wide/Full - see ce_video.c's kScaleOrder/kScaleLabels), same
 * "-/value/+" pattern as Sound Config's Volume/Rate/Bits/Quality and
 * this dialog's own Frame Skip row below - the value lives on a
 * WS_TABSTOP PUSHBUTTON so it gets a native focus rectangle and a place
 * in the physical-key Up/Down/Left/Right loop; "-"/"+" are touch-only
 * (no WS_TABSTOP). Frame Skip is the same pattern -
 * IDC_VC_FRAMESKIP_LABEL was an inert LTEXT before, now a WS_TABSTOP
 * PUSHBUTTON so it has a place in the physical-key focus loop. No
 * Cancel button - see IDD_SOUNDCONFIG's comment above. */
#define IDD_VIDEOCONFIG          3300
#define IDC_VC_SCALE_MINUS       3301
#define IDC_VC_SCALE_VALUE       3302
#define IDC_VC_SCALE_PLUS        3303
#define IDC_VC_TRANSPARENCY      3305
#define IDC_VC_FRAMESKIP_LABEL   3306
#define IDC_VC_FRAMESKIP_DOWN    3307
#define IDC_VC_FRAMESKIP_UP      3308

/* Static "Frame Skip:" and "Scale:" captions - were anonymous (-1)
 * LTEXTs, distinct from IDC_VC_FRAMESKIP_LABEL above (the live numeric
 * readout). Both are deliberately left untranslated even in Japanese
 * mode - technical mode names, same call the earlier prototype made for its own
 * output-rate radios (11KHz/22KHz/44KHz) - but still need real IDs now
 * that every LTEXT is hidden and repainted via CeBmpFontPaintLabel(),
 * not just the translated subset (see IDC_IC_LBL_A and friends above
 * for the same reasoning). */
#define IDC_VC_LBL_FRAMESKIP     3309
#define IDC_VC_LBL_SCALE         3312

/* Japanese/English UI toggle (see ce_lang.h) - lives here rather than a
 * new dialog because this one already has exactly this UI pattern, and
 * is this project's closest analogue to the earlier prototype's Misc dialog (which
 * houses the same toggle). Was a fixed
 * "English" CHECKBOX; now a "-"/value/"+" spinner (IDC_VC_JAPANESE is
 * the value readout, IDC_VC_LANG_MINUS/PLUS the touch buttons) showing
 * the actual current language name in both languages ("English" /
 * "日本語"), ported from the reference template
 * - same pattern as this dialog's own Scale and Frame Skip spinners.
 * Kept as IDC_VC_JAPANESE (not renamed) because the underlying setting
 * is still "is Japanese". */
#define IDC_VC_JAPANESE          3310
#define IDC_VC_LANG_MINUS        3313
#define IDC_VC_LANG_PLUS         3314

/* "Enable Debug Logging" - bottom row of Video Config, same BS_OWNERDRAW
 * checkbox treatment as Transparency Effects above.
 * Persisted as "VideoDebugLog" (default 0/off); drives CeLogSetEnabled()
 * (see ce_log.h) so popsnes_debug.log is only written when it's on. */
#define IDC_VC_DEBUGLOG          3315

/* Main menu key (one row under Debug Logging): IDC_VC_LBL_MENUKEY is
 * the caption, painted by WM_PAINT like the other LTEXT labels;
 * IDC_VC_MENUKEY shows the bound key's name and, when pressed, waits
 * for a key the same way an Input Config remap button does, showing
 * "Press key (N)" and falling back to "None" after 5 seconds with no
 * key. Persisted as "VideoMenuKey" (VK code, 0 = none, the default) -
 * see ce_video.c. */
#define IDC_VC_LBL_MENUKEY       3316
#define IDC_VC_MENUKEY           3317

/* Skip Mode row (v1.5.0, above Frame Skip): "Skip Mode:"/"スキップの方法:"
 * caption, "-" / value readout (Auto/Manual, 自動/手動) / "+" - a
 * two-state spinner like the language row. The Frame Skip row below
 * steps the selected mode's own number - see ce_video.c. */
#define IDC_VC_LBL_FSMODE        3318
#define IDC_VC_FSMODE_MINUS      3319
#define IDC_VC_FSMODE_VALUE      3320
#define IDC_VC_FSMODE_PLUS       3321

/* Custom ROM picker (CE/ce_res.rc's IDD_FILEOPEN, CE/ce_fileopen.c) -
 * replaces GetOpenFileNameW(), which has no way to show Japanese folder/
 * file names (see ce_fileopen.c). Ported from an earlier prototype's
 * own IDD_FILEOPEN/DLGFileOpen. */
#define IDD_FILEOPEN      3400
#define IDC_FO_PATH       3401
#define IDC_FO_LIST       3402
/* "<<" / ">>" touch buttons - same page jump as the Left/Right keys
 * (ce_fileopen.c's PageFileList()). */
#define IDC_FO_PREV       3403
#define IDC_FO_NEXT       3404

/* Small Japanese-capable message dialog (CE/ce_res.rc's IDD_MSGBOX,
 * CeShowMsgBox()/MsgBoxDlgProc() in ce_main.c) - replaces MessageBoxW()
 * for the user-facing result strings that can be Japanese ("State
 * saved.", the non-ASCII ROM path guard, ...). MessageBoxW() draws with
 * the OS's own system font, which the Shinonome bitmap-font port can't
 * reach, so a Japanese string passed to it would render as tofu boxes;
 * the remaining MessageBoxW() call sites in ce_main.c are English-only
 * internal/failure messages and stay plain MessageBoxW(). Text is
 * word-wrapped over up to CE_MSGBOX_MAX_LINES lines by WrapMsgBoxLines(). */
#define IDD_MSGBOX        3500
#define IDC_MB_TEXT       3501

/* Yes/No confirmation dialog (CE/ce_res.rc's IDD_CONFIRM, ce_main.c's
 * CeConfirm()/ConfirmDlgProc()) - user request: Save State asks
 * "セーブしますか？" first. Copied verbatim from the gnuboy CE port.
 * Two BS_OWNERDRAW buttons (はい/いいえ) with custom Yes/No control IDs
 * rather than IDYES/IDNO so nothing depends on those being present in
 * this toolchain's winuser.h. Same Shinonome bitmap-font self-drawn
 * design as IDD_MSGBOX. */
#define IDD_CONFIRM       3520
#define IDC_CF_TEXT       3521
#define IDC_CF_YES        3522
#define IDC_CF_NO         3523

/* Load State's warning when the load would change the in-game save
 * (CE/ce_res.rc's IDD_CONFIRM_LONG, ce_main.c's CeConfirmSramRollback()/
 * SramRollbackDlgProc()). Reuses IDD_CONFIRM's control IDs above. */
#define IDD_CONFIRM_LONG  3524

#endif
