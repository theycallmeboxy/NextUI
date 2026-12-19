// gkd350hultra: GKD 350H Ultra (Rockchip RK3576S) on BasedOS

#ifndef PLATFORM_H
#define PLATFORM_H

///////////////////////////////

#ifdef SDL
#	include "sdl.h"
#endif

///////////////////////////////

extern int dev_has_lstick;

///////////////////////////////

#define BUTTON_UP		BUTTON_NA
#define BUTTON_DOWN		BUTTON_NA
#define BUTTON_LEFT		BUTTON_NA
#define BUTTON_RIGHT	BUTTON_NA

#define BUTTON_SELECT	BUTTON_NA
#define BUTTON_START	BUTTON_NA

#define BUTTON_A		BUTTON_NA
#define BUTTON_B		BUTTON_NA
#define BUTTON_X		BUTTON_NA
#define BUTTON_Y		BUTTON_NA

#define BUTTON_L1		BUTTON_NA
#define BUTTON_R1		BUTTON_NA
#define BUTTON_L2		BUTTON_NA
#define BUTTON_R2		BUTTON_NA
#define BUTTON_L3		BUTTON_NA
#define BUTTON_R3		BUTTON_NA
#define BUTTON_L4		BUTTON_NA
#define BUTTON_R4		BUTTON_NA

#define BUTTON_MENU		BUTTON_NA
#define BUTTON_MENU_ALT	BUTTON_NA
#define	BUTTON_POWER	116
#define	BUTTON_PLUS		BUTTON_NA
#define	BUTTON_MINUS	BUTTON_NA

///////////////////////////////

// Raw evdev codes. The pad (gkd_atom_joypad) reports the d-pad as BTN_DPAD_* keys and the face
// buttons by position (BTN_EAST is the button printed A); the power key is the rk805 pwrkey and
// the volume rocker is gpio-keys. Checked on the unit 2026-11-16.
#define CODE_UP			544
#define CODE_DOWN		545
#define CODE_LEFT		546
#define CODE_RIGHT		547

#define CODE_SELECT		314
#define CODE_START		315

#define CODE_A			305
#define CODE_B			304
#define CODE_X			307
#define CODE_Y			308

#define CODE_L1			310
#define CODE_R1			311
#define CODE_L2			312
#define CODE_R2			313
#define CODE_L4			CODE_NA
#define CODE_R4			CODE_NA
#define CODE_L3			317
#define CODE_R3			CODE_NA

#define CODE_MENU		316		// BTN_MODE, printed "Menu"
#define CODE_MENU_ALT	704		// BTN_TRIGGER_HAPPY1, printed "Home"
#define CODE_POWER		116

#define CODE_PLUS		115
#define CODE_MINUS		114

///////////////////////////////
// External (Bluetooth or USB) pads through SDL; the built-in pad is read as evdev.
#define JOY_UP			JOY_NA
#define JOY_DOWN		JOY_NA
#define JOY_LEFT		JOY_NA
#define JOY_RIGHT		JOY_NA

#define JOY_SELECT		6
#define JOY_START		7

#define JOY_A			0
#define JOY_B			1
#define JOY_X			3
#define JOY_Y			2

#define JOY_L1			4
#define JOY_R1			5
#define JOY_L2			10
#define JOY_R2			11
#define JOY_L4			JOY_NA
#define JOY_R4			JOY_NA
#define JOY_L3			9
#define JOY_R3			12

#define JOY_MENU		8
#define JOY_POWER		JOY_NA
#define JOY_PLUS		16
#define JOY_MINUS		15

///////////////////////////////
// USER-ASSIGNABLE BUTTONS
// The Home button is the one spare; it opens the menu for now (CODE_MENU_ALT).
#define BTN_FN1			BTN_NONE
#define BTN_FN2			BTN_NONE
#define BTN_FN3			BTN_NONE
#define BTN_FN1_NAME	""
#define BTN_FN2_NAME	""
#define BTN_FN3_NAME	""

///////////////////////////////

#define AXIS_L2			AXIS_NA
#define AXIS_R2			AXIS_NA

#define AXIS_LX			0
#define AXIS_LY			1
#define AXIS_RX			AXIS_NA
#define AXIS_RY			AXIS_NA

///////////////////////////////

#define BTN_RESUME			BTN_X
#define BTN_SLEEP 			BTN_POWER
#define BTN_WAKE 			BTN_POWER
#define BTN_MOD_VOLUME 		BTN_NONE
#define BTN_MOD_BRIGHTNESS 	BTN_MENU
// No colour temperature on this panel (SetRawColortemp does nothing, Settings hides it): no
// modifier for it, so Select is just Select.
#define BTN_MOD_COLORTEMP 	BTN_NONE
#define BTN_MOD_PLUS 		BTN_PLUS
#define BTN_MOD_MINUS 		BTN_MINUS

///////////////////////////////

// No HDMI port (HAS_HDMI stays undefined), no LEDs (MAX_LIGHTS stays 0).

// The panel is 1440x1600 portrait, mounted landscape: one DRM rotation library BasedOS preloads
// into every program (libbasedos_drm_rotate.so) turns it, so SDL programs see 1600x1440 upright.
// The scale: 400x360 UI units (a 720p device at 2x is 640x360), the same physical size as a
// TrimUI Brick's at 3x. Checked on the unit 2026-11-29.
#define FIXED_SCALE 	4
#define FIXED_WIDTH		1600
#define FIXED_HEIGHT	1440
#define FIXED_BPP		2
#define FIXED_DEPTH		(FIXED_BPP * 8)
#define FIXED_PITCH		(FIXED_WIDTH * FIXED_BPP)
#define FIXED_SIZE		(FIXED_PITCH * FIXED_HEIGHT)

///////////////////////////////

#define MAIN_ROW_COUNT 10
#define QUICK_SWITCHER_COUNT 3
#define PADDING 10

///////////////////////////////

#define SDCARD_PATH "/mnt/SDCARD"
#define MUTE_VOLUME_RAW 0

#define SCREEN_FPS 60.0

///////////////////////////////

#endif
