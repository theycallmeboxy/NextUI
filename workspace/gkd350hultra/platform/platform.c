// gkd350hultra: GKD 350H Ultra (Rockchip RK3576S) on BasedOS
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>

#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
// For the force-feedback types (rumble). The kernel names some buttons as NextUI's own enum in
// defines.h does: drop its macros so the enum applies (this file never uses the kernel's).
#include <linux/input.h>
#undef BTN_A
#undef BTN_B
#undef BTN_X
#undef BTN_Y
#undef BTN_START
#undef BTN_SELECT
#undef BTN_DPAD_UP
#undef BTN_DPAD_DOWN
#undef BTN_DPAD_LEFT
#undef BTN_DPAD_RIGHT
#undef BTN_LEFT
#undef BTN_RIGHT

#include <msettings.h>

#include "defines.h"
#include "platform.h"
#include "api.h"
#include "utils.h"

#include "scaler.h"
#include <time.h>
#include <sys/time.h>
#include <pthread.h>

#include <dirent.h>
#include <stdint.h>

int dev_has_lstick = 1;

///////////////////////////////
// Input
//
// The built-in controls are read as raw evdev, from the three devices that carry them, found by
// name (BasedOS has no udev, and the event numbers follow probe order): the pad, the rk805 power
// key and the gpio-keys volume rocker. The gsensor reports ABS_X/ABS_Y too, so it must never be
// read as the stick. SDL joysticks are for external pads only.

#define PAD_NAME	"gkd_atom_joypad"
#define POWER_NAME	"rk805 pwrkey"
#define VOLUME_NAME	"gpio-keys"

#define INPUT_SCAN_MAX 16
#define INPUT_COUNT 3
enum { INPUT_PAD, INPUT_POWER, INPUT_VOLUME };
static const char *input_names[INPUT_COUNT] = { PAD_NAME, POWER_NAME, VOLUME_NAME };
static int input_fds[INPUT_COUNT] = { -1, -1, -1 };
static uint32_t last_input_scan = 0;
static int wake_fd = -1;
// SIGTERM came in (SDL_QUIT): BasedOS is shutting down (its rcK, the Volume Up + Volume Down
// power-off) and gives every program 3 s before SIGKILL.
static int quit_by_signal = 0;
// Per input: events were dropped (SYN_DROPPED) and the rest up to the next SYN_REPORT is skipped,
// then the keys are read back as they are.
static int input_dropped[INPUT_COUNT] = { 0, 0, 0 };

// The stick reports -900..899 (measured travel about -780..760).
#define STICK_RAW_MAX 900

static int find_input(const char *name, char *path, size_t len) {
	for (int i = 0; i < INPUT_SCAN_MAX; i++) {
		char name_path[96];
		char dev_name[256] = {0};
		snprintf(name_path, sizeof(name_path), "/sys/class/input/event%i/device/name", i);
		getFile(name_path, dev_name, sizeof(dev_name));
		trimTrailingNewlines(dev_name);
		if (dev_name[0] && strcmp(dev_name, name) == 0) {
			snprintf(path, len, "/dev/input/event%i", i);
			return 1;
		}
	}
	return 0;
}

static int open_input(const char *name, int flags) {
	char path[64];
	if (!find_input(name, path, sizeof(path)))
		return -1;
	int fd = open(path, flags | O_CLOEXEC);
	if (fd >= 0)
		LOG_info("Opening input %s: %s\n", path, name);
	return fd;
}

static void scan_evdev_inputs(void) {
	uint32_t now = SDL_GetTicks();
	if (last_input_scan && now - last_input_scan < 2000)
		return;
	last_input_scan = now;

	for (int i = 0; i < INPUT_COUNT; i++) {
		if (input_fds[i] < 0)
			input_fds[i] = open_input(input_names[i], O_RDONLY | O_NONBLOCK);
	}
}

static void close_evdev_input(int i) {
	if (input_fds[i] < 0)
		return;
	close(input_fds[i]);
	input_fds[i] = -1;
}

static void apply_button_state(int btn, int id, int pressed, uint32_t tick) {
	if (btn == BTN_NONE || id < 0)
		return;

	if (!pressed) {
		if (pad.is_pressed & btn) {
			pad.is_pressed &= ~btn;
			pad.just_repeated &= ~btn;
			pad.just_released |= btn;
		}
	}
	else if ((pad.is_pressed & btn) == BTN_NONE) {
		pad.just_pressed |= btn;
		pad.just_repeated |= btn;
		pad.is_pressed |= btn;
		pad.repeat_at[id] = tick + PAD_REPEAT_DELAY;
	}
}

static int button_from_code(int code, int *id) {
	     if (code == CODE_UP)       { *id = BTN_ID_DPAD_UP;    return BTN_DPAD_UP; }
	else if (code == CODE_DOWN)     { *id = BTN_ID_DPAD_DOWN;  return BTN_DPAD_DOWN; }
	else if (code == CODE_LEFT)     { *id = BTN_ID_DPAD_LEFT;  return BTN_DPAD_LEFT; }
	else if (code == CODE_RIGHT)    { *id = BTN_ID_DPAD_RIGHT; return BTN_DPAD_RIGHT; }
	else if (code == CODE_A)        { *id = BTN_ID_A;          return BTN_A; }
	else if (code == CODE_B)        { *id = BTN_ID_B;          return BTN_B; }
	else if (code == CODE_X)        { *id = BTN_ID_X;          return BTN_X; }
	else if (code == CODE_Y)        { *id = BTN_ID_Y;          return BTN_Y; }
	else if (code == CODE_START)    { *id = BTN_ID_START;      return BTN_START; }
	else if (code == CODE_SELECT)   { *id = BTN_ID_SELECT;     return BTN_SELECT; }
	else if (code == CODE_MENU)     { *id = BTN_ID_MENU;       return BTN_MENU; }
	else if (code == CODE_MENU_ALT) { *id = BTN_ID_MENU;       return BTN_MENU; }
	else if (code == CODE_L1)       { *id = BTN_ID_L1;         return BTN_L1; }
	else if (code == CODE_L2)       { *id = BTN_ID_L2;         return BTN_L2; }
	else if (code == CODE_L3)       { *id = BTN_ID_L3;         return BTN_L3; }
	else if (code == CODE_R1)       { *id = BTN_ID_R1;         return BTN_R1; }
	else if (code == CODE_R2)       { *id = BTN_ID_R2;         return BTN_R2; }
	else if (code == CODE_PLUS)     { *id = BTN_ID_PLUS;       return BTN_PLUS; }
	else if (code == CODE_MINUS)    { *id = BTN_ID_MINUS;      return BTN_MINUS; }
	else if (code == CODE_POWER)    { *id = BTN_ID_POWER;      return BTN_POWER; }
	return BTN_NONE;
}

static int button_from_joy(int joy, int *id) {
	     if (joy == JOY_UP)       { *id = BTN_ID_DPAD_UP;    return BTN_DPAD_UP; }
	else if (joy == JOY_DOWN)     { *id = BTN_ID_DPAD_DOWN;  return BTN_DPAD_DOWN; }
	else if (joy == JOY_LEFT)     { *id = BTN_ID_DPAD_LEFT;  return BTN_DPAD_LEFT; }
	else if (joy == JOY_RIGHT)    { *id = BTN_ID_DPAD_RIGHT; return BTN_DPAD_RIGHT; }
	else if (joy == JOY_A)        { *id = BTN_ID_A;          return BTN_A; }
	else if (joy == JOY_B)        { *id = BTN_ID_B;          return BTN_B; }
	else if (joy == JOY_X)        { *id = BTN_ID_X;          return BTN_X; }
	else if (joy == JOY_Y)        { *id = BTN_ID_Y;          return BTN_Y; }
	else if (joy == JOY_START)    { *id = BTN_ID_START;      return BTN_START; }
	else if (joy == JOY_SELECT)   { *id = BTN_ID_SELECT;     return BTN_SELECT; }
	else if (joy == JOY_MENU)     { *id = BTN_ID_MENU;       return BTN_MENU; }
	else if (joy == JOY_MENU_ALT) { *id = BTN_ID_MENU;       return BTN_MENU; }
	else if (joy == JOY_MENU_ALT2){ *id = BTN_ID_MENU;       return BTN_MENU; }
	else if (joy == JOY_L1)       { *id = BTN_ID_L1;         return BTN_L1; }
	else if (joy == JOY_L2)       { *id = BTN_ID_L2;         return BTN_L2; }
	else if (joy == JOY_L3)       { *id = BTN_ID_L3;         return BTN_L3; }
	else if (joy == JOY_R1)       { *id = BTN_ID_R1;         return BTN_R1; }
	else if (joy == JOY_R2)       { *id = BTN_ID_R2;         return BTN_R2; }
	else if (joy == JOY_R3)       { *id = BTN_ID_R3;         return BTN_R3; }
	else if (joy == JOY_PLUS)     { *id = BTN_ID_PLUS;       return BTN_PLUS; }
	else if (joy == JOY_MINUS)    { *id = BTN_ID_MINUS;      return BTN_MINUS; }
	else if (joy == JOY_POWER)    { *id = BTN_ID_POWER;      return BTN_POWER; }
	return BTN_NONE;
}

void PLAT_initPlatform(void) {
}

static SDL_Joystick **joysticks = NULL;
static int num_joysticks = 0;

static int is_builtin_pad(const char *name) {
	return name && strcmp(name, PAD_NAME) == 0;
}

void PLAT_initInput(void) {
	for (int i = 0; i < INPUT_COUNT; i++)
		input_fds[i] = -1;
	last_input_scan = 0;

	if(SDL_InitSubSystem(SDL_INIT_JOYSTICK) < 0)
		LOG_error("Failed initializing joysticks: %s\n", SDL_GetError());
	SDL_JoystickEventState(SDL_ENABLE);
	int total = SDL_NumJoysticks();
	if (total > 0) {
		joysticks = (SDL_Joystick **)malloc(sizeof(SDL_Joystick *) * total);
		for (int i = 0; i < total; i++) {
			const char *name = SDL_JoystickNameForIndex(i);
			if (is_builtin_pad(name)) {
				LOG_info("Skipping built-in joystick %d: %s (handled via evdev)\n", i, name);
				continue;
			}
			SDL_Joystick *joy = SDL_JoystickOpen(i);
			if (!joy) {
				LOG_error("Failed to open joystick %d: %s\n", i, SDL_GetError());
				continue;
			}
			joysticks[num_joysticks++] = joy;
			LOG_info("Opening joystick %d: %s\n", i, SDL_JoystickName(joy));
		}
	}
	scan_evdev_inputs();
}

void PLAT_quitInput(void) {
	for (int i = 0; i < INPUT_COUNT; i++)
		close_evdev_input(i);

	if (joysticks) {
		for (int i = 0; i < num_joysticks; i++) {
			if (SDL_JoystickGetAttached(joysticks[i])) {
				LOG_info("Closing joystick %d: %s\n", i, SDL_JoystickName(joysticks[i]));
				SDL_JoystickClose(joysticks[i]);
			}
		}
		free(joysticks);
		joysticks = NULL;
		num_joysticks = 0;
	}
	if (wake_fd >= 0) {
		close(wake_fd);
		wake_fd = -1;
	}
	SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
}

static void poll_sdl_input(uint32_t tick) {
	SDL_Event event;
	while (SDL_PollEvent(&event)) {
		int btn = BTN_NONE;
		int pressed = 0;
		int id = -1;

		if (event.type == SDL_JOYBUTTONDOWN || event.type == SDL_JOYBUTTONUP) {
			pressed = event.type == SDL_JOYBUTTONDOWN;
			btn = button_from_joy(event.jbutton.button, &id);
		}
		else if (event.type == SDL_JOYHATMOTION) {
			int hat = event.jhat.value;
			apply_button_state(BTN_DPAD_UP, BTN_ID_DPAD_UP, hat & SDL_HAT_UP, tick);
			apply_button_state(BTN_DPAD_DOWN, BTN_ID_DPAD_DOWN, hat & SDL_HAT_DOWN, tick);
			apply_button_state(BTN_DPAD_LEFT, BTN_ID_DPAD_LEFT, hat & SDL_HAT_LEFT, tick);
			apply_button_state(BTN_DPAD_RIGHT, BTN_ID_DPAD_RIGHT, hat & SDL_HAT_RIGHT, tick);
			continue;
		}
		else if (event.type == SDL_JOYAXISMOTION) {
			int axis = event.jaxis.axis;
			int val = event.jaxis.value;
			if (axis == AXIS_LX) {
				pad.laxis.x = val;
				PAD_setAnalog(BTN_ID_ANALOG_LEFT, BTN_ID_ANALOG_RIGHT, val, tick + PAD_REPEAT_DELAY);
			}
			else if (axis == AXIS_LY) {
				pad.laxis.y = val;
				PAD_setAnalog(BTN_ID_ANALOG_UP, BTN_ID_ANALOG_DOWN, val, tick + PAD_REPEAT_DELAY);
			}
			continue;
		}
		else if (event.type == SDL_QUIT) {
			// The power-off button's way (PWR_update: the program's before_sleep, then
			// PWR_powerOff), so minarch saves first: the game's save, its RTC, the auto state.
			// PLAT_powerOff then skips its pause, inside BasedOS's 3 s.
			quit_by_signal = 1;
			pad.is_pressed &= ~BTN_POWEROFF;
			pad.just_released |= BTN_POWEROFF;
			continue;
		}
		else if (event.type == SDL_JOYDEVICEADDED || event.type == SDL_JOYDEVICEREMOVED) {
			PAD_update(&event);
			continue;
		}

		apply_button_state(btn, id, pressed, tick);
	}
}

static int scale_stick(int value) {
	if (value > STICK_RAW_MAX) value = STICK_RAW_MAX;
	if (value < -STICK_RAW_MAX) value = -STICK_RAW_MAX;
	return (value * 32767) / STICK_RAW_MAX;
}

// resync_keys <input>: after dropped events, every mapped key as the device has it now (a release
// that was dropped would leave a button held), and the stick's position.
static void resync_keys(int i, uint32_t tick) {
	unsigned long bits[(KEY_CNT + 8 * sizeof(unsigned long) - 1) / (8 * sizeof(unsigned long))] = {0};
	if (ioctl(input_fds[i], EVIOCGKEY(sizeof(bits)), bits) < 0)
		return;
	int held[BTN_ID_COUNT] = {0}, seen[BTN_ID_COUNT] = {0};
	for (int code = 0; code < KEY_CNT; code++) {
		int id = -1;
		int btn = button_from_code(code, &id);
		if (btn == BTN_NONE || id < 0)
			continue;
		seen[id] = 1;
		if (bits[code / (8 * sizeof(unsigned long))] & (1UL << (code % (8 * sizeof(unsigned long)))))
			held[id] = 1;
	}
	for (int id = 0; id < BTN_ID_COUNT; id++)
		if (seen[id])
			apply_button_state(1 << id, id, held[id], tick);
	if (i == INPUT_PAD) {
		struct input_absinfo abs;
		if (ioctl(input_fds[i], EVIOCGABS(ABS_X), &abs) == 0) {
			pad.laxis.x = scale_stick(abs.value);
			PAD_setAnalog(BTN_ID_ANALOG_LEFT, BTN_ID_ANALOG_RIGHT, pad.laxis.x, tick + PAD_REPEAT_DELAY);
		}
		if (ioctl(input_fds[i], EVIOCGABS(ABS_Y), &abs) == 0) {
			pad.laxis.y = scale_stick(abs.value);
			PAD_setAnalog(BTN_ID_ANALOG_UP, BTN_ID_ANALOG_DOWN, pad.laxis.y, tick + PAD_REPEAT_DELAY);
		}
	}
}

static void poll_evdev_input(uint32_t tick) {
	struct input_event event;

	for (int i = 0; i < INPUT_COUNT; i++) {
		int input = input_fds[i];
		if (input < 0)
			continue;

		errno = 0;
		while (read(input, &event, sizeof(event)) == sizeof(event)) {
			int btn = BTN_NONE;
			int id = -1;

			// The kernel's buffer overflowed (the UI busy for a while, the stick reporting): what
			// follows up to the next report is partial, so it's skipped and the state read back.
			if (event.type == EV_SYN && event.code == SYN_DROPPED) {
				input_dropped[i] = 1;
				continue;
			}
			if (input_dropped[i]) {
				if (event.type == EV_SYN && event.code == SYN_REPORT) {
					input_dropped[i] = 0;
					resync_keys(i, tick);
				}
				continue;
			}

			if (event.type == EV_KEY) {
				if (event.value > 1)
					continue;
				btn = button_from_code(event.code, &id);
				apply_button_state(btn, id, event.value, tick);
			}
			else if (event.type == EV_ABS && i == INPUT_PAD) {
				if (event.code == ABS_X) {
					pad.laxis.x = scale_stick(event.value);
					PAD_setAnalog(BTN_ID_ANALOG_LEFT, BTN_ID_ANALOG_RIGHT, pad.laxis.x, tick + PAD_REPEAT_DELAY);
				}
				else if (event.code == ABS_Y) {
					pad.laxis.y = scale_stick(event.value);
					PAD_setAnalog(BTN_ID_ANALOG_UP, BTN_ID_ANALOG_DOWN, pad.laxis.y, tick + PAD_REPEAT_DELAY);
				}
			}
		}

		if (errno && errno != EAGAIN && errno != EWOULDBLOCK)
			close_evdev_input(i);
	}
}

// wake_fd is a second, independent open of the power key, read by PLAT_shouldWake. It is kept
// drained while awake, or the release of the press that started the sleep would still be queued
// when PWR_waitForWake starts polling, and the device would wake straight back up.
static void drain_wake_fd(void) {
	if (wake_fd < 0)
		wake_fd = open_input(POWER_NAME, O_RDONLY | O_NONBLOCK);
	if (wake_fd < 0) return;

	struct input_event event;
	errno = 0;
	while (read(wake_fd, &event, sizeof(event)) == sizeof(event));
	if (errno && errno != EAGAIN && errno != EWOULDBLOCK) {
		close(wake_fd);
		wake_fd = -1;
	}
}

void PLAT_pollInput(void) {
	pad.just_pressed = BTN_NONE;
	pad.just_released = BTN_NONE;
	pad.just_repeated = BTN_NONE;

	uint32_t tick = SDL_GetTicks();
	for (int i = 0; i < BTN_ID_COUNT; i++) {
		int btn = 1 << i;
		if ((pad.is_pressed & btn) && (tick >= pad.repeat_at[i])) {
			pad.just_repeated |= btn;
			pad.repeat_at[i] += PAD_REPEAT_INTERVAL;
		}
	}

	scan_evdev_inputs();
	poll_sdl_input(tick);
	poll_evdev_input(tick);

	drain_wake_fd();
}

void PLAT_updateInput(const SDL_Event *event) {
	switch (event->type) {
	case SDL_JOYDEVICEADDED: {
		int device_index = event->jdevice.which;
		const char *name = SDL_JoystickNameForIndex(device_index);
		if (is_builtin_pad(name)) {
			LOG_info("Skipping built-in joystick %d: %s (handled via evdev)\n", device_index, name);
			break;
		}
		SDL_Joystick *new_joy = SDL_JoystickOpen(device_index);
		if (new_joy) {
			joysticks = realloc(joysticks, sizeof(SDL_Joystick *) * (num_joysticks + 1));
			joysticks[num_joysticks++] = new_joy;
			LOG_info("Joystick added at index %d: %s\n", device_index, SDL_JoystickName(new_joy));
		} else {
			LOG_error("Failed to open added joystick at index %d: %s\n", device_index, SDL_GetError());
		}
		break;
	}

	case SDL_JOYDEVICEREMOVED: {
		SDL_JoystickID removed_id = event->jdevice.which;
		for (int i = 0; i < num_joysticks; ++i) {
			if (SDL_JoystickInstanceID(joysticks[i]) == removed_id) {
				LOG_info("Joystick removed: %s\n", SDL_JoystickName(joysticks[i]));
				SDL_JoystickClose(joysticks[i]);
				for (int j = i; j < num_joysticks - 1; ++j)
					joysticks[j] = joysticks[j + 1];
				num_joysticks--;
				if (num_joysticks == 0) {
					free(joysticks);
					joysticks = NULL;
				} else {
					joysticks = realloc(joysticks, sizeof(SDL_Joystick *) * num_joysticks);
				}
				break;
			}
		}
		break;
	}

	default:
		break;
	}
}

int PLAT_shouldWake(void) {
	if (wake_fd < 0)
		wake_fd = open_input(POWER_NAME, O_RDONLY | O_NONBLOCK);
	if (wake_fd < 0) return 0;

	struct input_event event;
	int should_wake = 0;
	errno = 0;
	while (read(wake_fd, &event, sizeof(event)) == sizeof(event)) {
		if (event.type == EV_KEY && event.code == CODE_POWER && event.value == 0)
			should_wake = 1;
	}
	if (errno && errno != EAGAIN && errno != EWOULDBLOCK) {
		close(wake_fd);
		wake_fd = -1;
	}
	// Presses made while the screen was off must not act once it's back on: drop what queued up.
	if (should_wake) {
		for (int i = 0; i < INPUT_COUNT; i++) {
			if (input_fds[i] < 0)
				continue;
			while (read(input_fds[i], &event, sizeof(event)) == sizeof(event));
		}
	}
	return should_wake;
}

///////////////////////////////
// Power, battery and display

#define BATTERY_PATH	"/sys/class/power_supply/battery"
#define CHARGER_PATH	"/sys/class/power_supply/bq25890-charger"
#define BACKLIGHT_PATH	"/sys/class/backlight/backlight"

void PLAT_getBatteryStatus(int* is_charging, int* charge) {
	PLAT_getBatteryStatusFine(is_charging, charge);

	// worry less about battery and more about the game you're playing
	     if (*charge>80) *charge = 100;
	else if (*charge>60) *charge =  80;
	else if (*charge>40) *charge =  60;
	else if (*charge>20) *charge =  40;
	else if (*charge>10) *charge =  20;
	else           		 *charge =  10;
}

void PLAT_getBatteryStatusFine(int *is_charging, int *charge) {
	if (is_charging) {
		char status[32] = {0};
		getFile(BATTERY_PATH "/status", status, sizeof(status));
		*is_charging = getInt(CHARGER_PATH "/online") == 1 &&
			(prefixMatch("Charging", status) || prefixMatch("Full", status));
	}
	if (charge)
		*charge = getInt(BATTERY_PATH "/capacity");
}

int PLAT_isUSBConnected(void) {
	// The USB-C port is host-capable (tcpm); "configured" on a UDC means a computer enumerated
	// the device, as opposed to it only being plugged into power.
	DIR *dir = opendir("/sys/class/udc");
	if (!dir)
		return 0;

	int connected = 0;
	struct dirent *entry;
	while ((entry = readdir(dir)) != NULL) {
		if (entry->d_name[0] == '.')
			continue;
		char path[512];
		char state[32] = {0};
		snprintf(path, sizeof(path), "/sys/class/udc/%s/state", entry->d_name);
		getFile(path, state, sizeof(state));
		if (strncmp(state, "configured", 10) == 0) {
			connected = 1;
			break;
		}
	}
	closedir(dir);
	return connected;
}

void PLAT_enableBacklight(int enable) {
	if (enable) {
		putInt(BACKLIGHT_PATH "/bl_power", 0);
		SetBrightness(GetBrightness());
	}
	else {
		SetRawBrightness(0);
		putInt(BACKLIGHT_PATH "/bl_power", 4); // FB_BLANK_POWERDOWN
	}
}

void PLAT_powerOff(int reboot) {
	// Asked by BasedOS's shutdown (SIGTERM): no pulse and no pause, which would use up the 3 s it
	// gives before SIGKILL; it powers off by itself.
	if (CFG_getHaptics() && !quit_by_signal) {
		VIB_singlePulse(VIB_bootStrength, VIB_bootDuration_ms);
	}
	system("rm -f /tmp/nextui_exec && sync");
	if (!quit_by_signal)
		sleep(2);

	SetRawVolume(MUTE_VOLUME_RAW);
	PLAT_enableBacklight(0);
	SND_quit();
	VIB_quit();
	PWR_quit();
	GFX_quit();

	// MinUI.pak's launch.sh powers off (or reboots) through BasedOS once this exits.
	if (reboot > 0)
		touch("/tmp/reboot");
	else
		touch("/tmp/poweroff");
	sync();
	exit(0);
}

int PLAT_supportsDeepSleep(void) { return 1; }

void PLAT_getCPUTemp() {
	perf.cpu_temp = getInt("/sys/class/thermal/thermal_zone0/temp")/1000; // soc-thermal
}

void PLAT_getCPUSpeed() {
	// The A72 cluster (policy4) runs everything; the A53s are parked.
	perf.cpu_speed = getInt("/sys/devices/system/cpu/cpufreq/policy4/scaling_cur_freq")/1000;
}

void PLAT_getGPUTemp() {
	perf.gpu_temp = getInt("/sys/class/thermal/thermal_zone5/temp")/1000; // gpu-thermal
}

void PLAT_getGPUSpeed() {
	perf.gpu_speed = getInt("/sys/class/devfreq/27800000.gpu/cur_freq") / 1000000; // MHz
}

void PLAT_setCPUSpeed(int speed) {
	const char* mode;
	switch (speed) {
		case CPU_SPEED_AUTO: mode = "auto"; break;
		case CPU_SPEED_PERFORMANCE: mode = "performance"; break;
		case CPU_SPEED_POWERSAVE: mode = "powersave"; break;
		default: return;
	}

	const char* system_path = getenv("SYSTEM_PATH");
	if (!system_path) {
		LOG_info("WARNING: SYSTEM_PATH not set, cannot run governor script\n");
		return;
	}
	char cmd[512];
	int n = snprintf(cmd, sizeof(cmd), "sh \"%s/bin/governor.sh\" \"%s\"", system_path, mode);
	if (n < 0 || n >= (int)sizeof(cmd)) {
		LOG_info("WARNING: SYSTEM_PATH too long for governor script path\n");
		return;
	}
	int ret = system(cmd);
	if (ret != 0) LOG_info("WARNING: governor script exited with status %d for mode '%s'\n", ret, mode);
}

///////////////////////////////
// Rumble: the pad's own force-feedback motor (FF_RUMBLE on its evdev node).

static int rumble_fd = -1;
static int rumble_id = -1;
static int rumble_strength = 0;

void PLAT_setRumble(int strength) {
	if (strength == rumble_strength)
		return;
	rumble_strength = strength;

	if (rumble_fd < 0)
		rumble_fd = open_input(PAD_NAME, O_RDWR);
	if (rumble_fd < 0)
		return;

	struct input_event play = { .type = EV_FF };
	if (rumble_id >= 0) {
		play.code = rumble_id;
		play.value = 0;
		write(rumble_fd, &play, sizeof(play));
	}
	if (!strength)
		return;

	struct ff_effect effect = {0};
	effect.type = FF_RUMBLE;
	effect.id = rumble_id;
	effect.u.rumble.strong_magnitude = strength;
	effect.u.rumble.weak_magnitude = strength;
	effect.replay.length = 0; // memless force feedback: 0 plays until stopped
	if (ioctl(rumble_fd, EVIOCSFF, &effect) < 0) {
		LOG_error("PLAT_setRumble: EVIOCSFF failed: %s\n", strerror(errno));
		// the pad may have gone (ENODEV): open it afresh next time
		close(rumble_fd);
		rumble_fd = -1;
		rumble_id = -1;
		return;
	}
	rumble_id = effect.id;
	play.code = rumble_id;
	play.value = 1;
	write(rumble_fd, &play, sizeof(play));
}

///////////////////////////////
// Sound

int PLAT_pickSampleRate(int requested, int max) {
	// bluetooth: allow limiting the maximum to improve compatibility
	// NOTE: called from SND_init before InitSettings, so msettings shared
	// memory (GetAudioSink) must not be touched here
	if(PLAT_bluetoothConnected())
		return MIN(requested, CFG_getBluetoothSamplingrateLimit());

	return MIN(requested, max);
}

// minarch mutes before it has loaded the settings (InitSettings): muting needs none, and an
// unmute then waits for InitSettings, which sets the saved volume itself.
void PLAT_overrideMute(int mute) {
	if (mute)
		SetRawVolume(0);
	else if (InitializedSettings())
		SetRawVolume(GetVolume() * 5);
}

///////////////////////////////
// About

char* PLAT_getModel(void) {
	return "GKD 350H Ultra";
}

void PLAT_getOsVersionInfo(char* output_str, size_t max_len) {
	char os_release[256] = {0};
	char kernel[128] = {0};
	FILE *fp = popen(". /etc/basedos-release 2>/dev/null; printf '%s %s' \"$BASEDOS_NAME\" \"$BASEDOS_BUILD\"", "r");
	if (fp) {
		fgets(os_release, sizeof(os_release), fp);
		pclose(fp);
	}
	getFile("/proc/sys/kernel/osrelease", kernel, sizeof(kernel));
	trimTrailingNewlines(os_release);
	trimTrailingNewlines(kernel);
	// No build (an empty BASEDOS_BUILD) leaves a trailing space; nothing read at all, "BasedOS".
	size_t n = strlen(os_release);
	while (n > 0 && os_release[n - 1] == ' ')
		os_release[--n] = '\0';
	snprintf(output_str, max_len, "%s%s%s", os_release[0] && os_release[0] != ' ' ? os_release : "BasedOS",
		kernel[0] ? " / Linux " : "", kernel);
}

///////////////////////////////
// Network

static struct WIFI_connection connection = {
	.valid = false,
	.freq = -1,
	.link_speed = -1,
	.noise = -1,
	.rssi = -1,
	.ip = {0},
	.ssid = {0},
};

static inline void connection_reset(struct WIFI_connection *connection_info) {
	connection_info->valid = false;
	connection_info->freq = -1;
	connection_info->link_speed = -1;
	connection_info->noise = -1;
	connection_info->rssi = -1;
	*connection_info->ip = '\0';
	*connection_info->ssid = '\0';
}

static bool bluetoothConnected = false;

void PLAT_getNetworkStatus(int* is_online) {
	if(WIFI_enabled())
		WIFI_connectionInfo(&connection);
	else
		connection_reset(&connection);

	if(is_online)
		*is_online = (connection.valid && connection.ssid[0] != '\0');

	if(BT_enabled())
		bluetoothConnected = PLAT_bluetoothConnected();
	else
		bluetoothConnected = false;
}

bool PLAT_btIsConnected(void) {
	return bluetoothConnected;
}

ConnectionStrength PLAT_connectionStrength(void) {
	if(!WIFI_enabled() || !connection.valid || connection.rssi == -1)
		return SIGNAL_STRENGTH_OFF;
	else if (connection.rssi == 0)
		return SIGNAL_STRENGTH_DISCONNECTED;
	else if (connection.rssi >= -60)
		return SIGNAL_STRENGTH_HIGH;
	else if (connection.rssi >= -70)
		return SIGNAL_STRENGTH_MED;
	else
		return SIGNAL_STRENGTH_LOW;
}

///////////////////////////////
// Clock and time zones
//
// BasedOS has no timedatectl and no zoneinfo. NextUI ships the zone database in
// $SYSTEM_PATH/zoneinfo (TZDIR, set by launch.sh, points glibc at it); the chosen zone is kept in
// $USERDATA_PATH/timezone and applied as TZ (launch.sh reads it again before each program it
// starts). Network time is BusyBox's ntpd, on unless $USERDATA_PATH/ntp says 0; each time it
// steps the clock, bin/ntp-event writes the RTC.

int PLAT_setDateTime(int y, int m, int d, int h, int i, int s) {
	char cmd[512];
	snprintf(cmd, sizeof(cmd), "date -s '%d-%d-%d %d:%d:%d'; hwclock -u -w", y,m,d,h,i,s);
	system(cmd);
	return 0;
}

#define MAX_LINE_LENGTH 200

static const char *zone_dir(void) {
	const char *dir = getenv("TZDIR");
	return dir && dir[0] ? dir : "/usr/share/zoneinfo";
}

// $USERDATA_PATH/<name>, or "" when USERDATA_PATH isn't set.
static void userdata_file(const char *name, char *path, size_t len) {
	const char *userdata = getenv("USERDATA_PATH");
	if (userdata && userdata[0])
		snprintf(path, len, "%s/%s", userdata, name);
	else
		path[0] = '\0';
}

static char cached_timezones[MAX_TIMEZONES][MAX_TZ_LENGTH];
static int cached_tz_count = -1;

static int compare_timezones(const void *a, const void *b) {
	return strcmp((const char *)a, (const char *)b);
}

void PLAT_initTimezones() {
	if (cached_tz_count != -1)
		return;
	cached_tz_count = 0;

	char tab[512];
	snprintf(tab, sizeof(tab), "%s/zone.tab", zone_dir());
	FILE *file = fopen(tab, "r");
	if (!file) {
		LOG_info("No time zones: %s missing\n", tab);
		return;
	}

	char line[MAX_LINE_LENGTH];
	while (fgets(line, sizeof(line), file)) {
		if (line[0] == '#' || strlen(line) < 3)
			continue;
		char *token = strtok(line, "\t"); // country code
		if (!token) continue;
		token = strtok(NULL, "\t"); // coordinates
		if (!token) continue;
		token = strtok(NULL, "\t\n"); // zone
		if (!token) continue;

		int duplicate = 0;
		for (int i = 0; i < cached_tz_count; i++) {
			if (strcmp(cached_timezones[i], token) == 0) {
				duplicate = 1;
				break;
			}
		}
		if (!duplicate && cached_tz_count < MAX_TIMEZONES) {
			strncpy(cached_timezones[cached_tz_count], token, MAX_TZ_LENGTH - 1);
			cached_timezones[cached_tz_count][MAX_TZ_LENGTH - 1] = '\0';
			cached_tz_count++;
		}
	}
	fclose(file);
	qsort(cached_timezones, cached_tz_count, MAX_TZ_LENGTH, compare_timezones);
}

void PLAT_getTimezones(char timezones[MAX_TIMEZONES][MAX_TZ_LENGTH], int *tz_count) {
	if (cached_tz_count == -1) {
		LOG_warn("Error: Timezones not initialized. Call PLAT_initTimezones first.\n");
		*tz_count = 0;
		return;
	}
	memcpy(timezones, cached_timezones, sizeof(cached_timezones));
	*tz_count = cached_tz_count;
}

char *PLAT_getCurrentTimezone() {
	char *output = (char *)calloc(1, 256);
	if (!output)
		return NULL;
	const char *tz = getenv("TZ");
	snprintf(output, 256, "%s", tz && tz[0] ? tz : "UTC");
	return output;
}

void PLAT_setCurrentTimezone(const char* tz) {
	if (cached_tz_count == -1) {
		LOG_warn("Error: Timezones not initialized. Call PLAT_initTimezones first.\n");
		return;
	}
	// Every program sets the zone again as it starts (GFX_init): the card is written only when it
	// changes, and the default (UTC, with no zone chosen) isn't written as a choice.
	char path[512];
	userdata_file("timezone", path, sizeof(path));
	if (path[0] && tz && strcmp(tz, "UTC") != 0) {
		char was[256] = {0};
		if (exists(path))
			getFile(path, was, sizeof(was));
		trimTrailingNewlines(was);
		if (strcmp(was, tz) != 0) {
			FILE *f = fopen(path, "w");
			if (f) {
				fprintf(f, "%s\n", tz);
				fclose(f);
			}
		}
	}
	setenv("TZ", tz, 1);
	tzset();
}

bool PLAT_getNetworkTimeSync(void) {
	char path[512];
	userdata_file("ntp", path, sizeof(path));
	return !path[0] || !exists(path) || getInt(path) != 0;
}

void PLAT_setNetworkTimeSync(bool on) {
	char path[512];
	userdata_file("ntp", path, sizeof(path));
	if (path[0])
		putInt(path, on ? 1 : 0);

	const char* system_path = getenv("SYSTEM_PATH");
	char cmd[512];
	system("killall ntpd 2>/dev/null");
	if (on && system_path) {
		snprintf(cmd, sizeof(cmd), "ntpd -p pool.ntp.org -S \"%s/bin/ntp-event\"", system_path);
		system(cmd);
	}
}

/////////////////////////

// We use the generic video implementation here
#include "generic_video.c"

/////////////////////////

// We use the generic wifi implementation here
#define WIFI_SOCK_DIR "/tmp/wifi/sockets"
#include "generic_wifi.c"

/////////////////////////

// We use the generic bluetooth implementation here
#include "generic_bt.c"
