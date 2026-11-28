// gkd350hultra: GKD 350H Ultra (Rockchip RK3576S) on BasedOS
//
// Brightness is the panel's PWM backlight in sysfs; volume is the ES9018K2M DAC's "Digital"
// control (0-255 in 0.5 dB steps, 255 = 0 dB), set in dB through alsa-lib. BasedOS's
// basedos-suspend puts the DAC's level back after a wake (the chip wakes at full volume).
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <errno.h>
#include <sys/stat.h>
#include <string.h>
#include <alsa/asoundlib.h>

#include "msettings.h"

///////////////////////////////////////

typedef struct SettingsV1 {
	int version; // future proofing
	int brightness;
	int colortemperature;
	int headphones;
	int speaker;
	int contrast;
	int saturation;
	int exposure;
	int unused[2]; // for future use
	// NOTE: doesn't really need to be persisted but still needs to be shared
	int jack;
	int audiosink; // AUDIO_SINK_*
} SettingsV1;

// Future format changes must update this version and the loader together.
#define SETTINGS_VERSION 1
typedef SettingsV1 Settings;
static Settings DefaultSettings = {
	.version = SETTINGS_VERSION,
	.brightness = SETTINGS_DEFAULT_BRIGHTNESS,
	.colortemperature = SETTINGS_DEFAULT_COLORTEMP,
	.headphones = SETTINGS_DEFAULT_HEADPHONE_VOLUME,
	.speaker = SETTINGS_DEFAULT_VOLUME,
	.contrast = SETTINGS_DEFAULT_CONTRAST,
	.saturation = SETTINGS_DEFAULT_SATURATION,
	.exposure = SETTINGS_DEFAULT_EXPOSURE,
	.jack = 0,
	.audiosink = AUDIO_SINK_DEFAULT,
};
static Settings* settings;

#define SHM_KEY "/SharedSettings"
static char SettingsPath[256];
static int shm_fd = -1;
static int is_host = 0;
static int shm_size = sizeof(Settings);

#define BACKLIGHT_PATH "/sys/class/backlight/backlight/brightness"
#define DAC_CARD_NAME "rockchipes9018"
#define DAC_CONTROL "Digital"

int scaleBrightness(int);
int scaleVolume(int);

int getInt(char* path) {
	int i = 0;
	FILE *file = fopen(path, "r");
	if (file!=NULL) {
		fscanf(file, "%i", &i);
		fclose(file);
	}
	return i;
}
void putFile(char* path, char* contents) {
	FILE* file = fopen(path, "w");
	if (file) {
		fputs(contents, file);
		fclose(file);
	}
}
void putInt(char* path, int value) {
	char buffer[16];
	snprintf(buffer, sizeof(buffer), "%d", value);
	putFile(path, buffer);
}

void touch(char* path) {
	close(open(path, O_RDWR|O_CREAT, 0777));
}
int exactMatch(char* str1, char* str2) {
	if (!str1 || !str2) return 0; // NULL isn't safe here
	int len1 = strlen(str1);
	if (len1!=strlen(str2)) return 0;
	return (strncmp(str1,str2,len1)==0);
}

// Accept only a complete V1 record; damaged files use defaults.
static void loadSettings(void) {
	FILE *file = fopen(SettingsPath, "rb");
	if (!file) return;

	Settings saved;
	if (fread(&saved, sizeof(saved), 1, file) == 1 &&
		saved.version == SETTINGS_VERSION && fgetc(file) == EOF && !ferror(file)) {
		memcpy(settings, &saved, sizeof(saved));
	}
	fclose(file);
}

void InitSettings(void) {
	snprintf(SettingsPath, sizeof(SettingsPath), "%s/msettings.bin", getenv("USERDATA_PATH"));

	shm_fd = shm_open(SHM_KEY, O_RDWR | O_CREAT | O_EXCL, 0644); // see if it exists
	if (shm_fd==-1 && errno==EEXIST) { // already exists
		shm_fd = shm_open(SHM_KEY, O_RDWR, 0644);
		settings = mmap(NULL, shm_size, PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
	}
	else { // host (keymon)
		is_host = 1;
		ftruncate(shm_fd, shm_size);
		settings = mmap(NULL, shm_size, PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);

		memcpy(settings, &DefaultSettings, shm_size);
		loadSettings();
	}

	SetVolume(GetVolume());
	SetBrightness(GetBrightness());
}
int InitializedSettings(void) {
	return (settings != NULL);
}
void QuitSettings(void) {
	munmap(settings, shm_size);
	if (is_host) shm_unlink(SHM_KEY);
}
static inline void SaveSettings(void) {
	int fd = open(SettingsPath, O_CREAT|O_WRONLY|O_TRUNC, 0644);
	if (fd>=0) {
		write(fd, settings, shm_size);
		close(fd);
		sync();
	}
}

///////// Getters exposed in public API

int GetBrightness(void) { // 0-10
	return settings->brightness;
}
int GetColortemp(void) { // 0-40
	return settings->colortemperature;
}
int GetVolume(void) { // 0-20
	if (!settings) // minarch mutes before InitSettings
		return SETTINGS_DEFAULT_VOLUME;
	if(settings->jack || settings->audiosink != AUDIO_SINK_DEFAULT)
		return settings->headphones;

	return settings->speaker;
}
int GetContrast(void) {
	return settings->contrast;
}
int GetSaturation(void) {
	return settings->saturation;
}
int GetExposure(void) {
	return settings->exposure;
}
// No display calibration on this panel yet.
int GetDisplayCalEnabled(void) { return 0; }
int GetDisplayCalRedGain(void) { return 100; }
int GetDisplayCalGreenGain(void) { return 100; }
int GetDisplayCalBlueGain(void) { return 100; }

int GetJack(void) {
	return settings->jack;
}
// monitored and set by thread in audiomon
int GetAudioSink(void) {
	if (!settings) // minarch mutes before InitSettings
		return AUDIO_SINK_DEFAULT;
	return settings->audiosink;
}

int GetHDMI(void) {
	return 0;
}
void SetHDMI(int value) {
	(void)value;
}

///////// Setters exposed in public API

void SetBrightness(int value) {
	SetRawBrightness(scaleBrightness(value));
	settings->brightness = value;
	SaveSettings();
}
void SetColortemp(int value) {
	settings->colortemperature = value;
	SaveSettings();
}
void SetContrast(int value) {
	settings->contrast = value;
	SaveSettings();
}
void SetSaturation(int value) {
	settings->saturation = value;
	SaveSettings();
}
void SetExposure(int value) {
	settings->exposure = value;
	SaveSettings();
}
void SetDisplayCalEnabled(int value) { (void)value; }
void SetDisplayCalRedGain(int value) { (void)value; }
void SetDisplayCalGreenGain(int value) { (void)value; }
void SetDisplayCalBlueGain(int value) { (void)value; }

void SetVolume(int value) { // 0-20
	SetRawVolume(scaleVolume(value));
	if (settings->jack || settings->audiosink != AUDIO_SINK_DEFAULT)
		settings->headphones = value;
	else
		settings->speaker = value;
	SaveSettings();
}
void SetJack(int value) {
	settings->jack = value;
	SetVolume(GetVolume());
}
// monitored and set by thread in audiomon
void SetAudioSink(int value) {
	settings->audiosink = value;
	SetVolume(GetVolume());
}

///////// Platform specific scaling

int scaleVolume(int value) {
	return value * 5; // scale 0-20 to 0-100
}

// spruce's levels for this panel (raw 0-255); 0 would turn the backlight off.
int scaleBrightness(int value) {
	static const int raw[] = { 5, 25, 50, 75, 100, 125, 150, 175, 200, 225, 255 };
	if (value < 0) value = 0;
	if (value > 10) value = 10;
	return raw[value];
}

///////// Platform specific, unscaled accessors

void SetRawBrightness(int val) { // 0-255
	putInt(BACKLIGHT_PATH, val);
}
void SetRawColortemp(int val) { (void)val; }
void SetRawContrast(int val) { (void)val; }
void SetRawSaturation(int val) { (void)val; }
void SetRawExposure(int val) { (void)val; }
void SetRawDisplayCal(int enabled, int red_gain, int green_gain, int blue_gain) {
	(void)enabled; (void)red_gain; (void)green_gain; (void)blue_gain;
}

// The card whose /proc/asound id is <id>, or with want_other, the first card that isn't.
static int find_card(const char *id, int want_other) {
	int card = -1;
	while (snd_card_next(&card) == 0 && card >= 0) {
		char path[64];
		char card_id[64] = {0};
		snprintf(path, sizeof(path), "/proc/asound/card%d/id", card);
		FILE *f = fopen(path, "r");
		if (f) {
			fgets(card_id, sizeof(card_id), f);
			fclose(f);
		}
		card_id[strcspn(card_id, "\n")] = 0;
		int is_id = strcmp(card_id, id) == 0;
		if (is_id != want_other)
			return card;
	}
	return -1;
}

static snd_mixer_t *open_mixer(int card) {
	char name[16];
	snd_mixer_t *mixer = NULL;
	snprintf(name, sizeof(name), "hw:%d", card);
	if (snd_mixer_open(&mixer, 0) < 0)
		return NULL;
	if (snd_mixer_attach(mixer, name) < 0 || snd_mixer_selem_register(mixer, NULL, NULL) < 0 ||
		snd_mixer_load(mixer) < 0) {
		snd_mixer_close(mixer);
		return NULL;
	}
	return mixer;
}

// 0-100 to dB: a 50 dB span in a perceptual curve (half the slider is about -15 dB); 0 mutes.
static long volume_to_centidb(int val) {
	double x = val / 100.0;
	return (long)(-5000.0 * (1.0 - x) * (1.0 - x));
}

void SetRawVolume(int val) { // 0-100
	if (val < 0) val = 0;
	if (val > 100) val = 100;

	if (GetAudioSink() == AUDIO_SINK_USBDAC) {
		// USB DAC: the first card that isn't the built-in one, its first playback volume
		int card = find_card(DAC_CARD_NAME, 1);
		snd_mixer_t *mixer = card >= 0 ? open_mixer(card) : NULL;
		if (!mixer) {
			fprintf(stderr, "SetRawVolume: no USB audio mixer\n");
			return;
		}
		for (snd_mixer_elem_t *e = snd_mixer_first_elem(mixer); e; e = snd_mixer_elem_next(e)) {
			if (!snd_mixer_selem_has_playback_volume(e))
				continue;
			long min, max;
			snd_mixer_selem_get_playback_volume_range(e, &min, &max);
			snd_mixer_selem_set_playback_volume_all(e, min + (val * (max - min)) / 100);
			break;
		}
		snd_mixer_close(mixer);
		return;
	}

	// Built-in DAC (speaker and headphones share it); Bluetooth is not wired up yet.
	int card = find_card(DAC_CARD_NAME, 0);
	snd_mixer_t *mixer = open_mixer(card >= 0 ? card : 0);
	if (!mixer) {
		fprintf(stderr, "SetRawVolume: no mixer for %s\n", DAC_CARD_NAME);
		return;
	}
	snd_mixer_selem_id_t *sid;
	snd_mixer_selem_id_alloca(&sid);
	snd_mixer_selem_id_set_name(sid, DAC_CONTROL);
	snd_mixer_elem_t *e = snd_mixer_find_selem(mixer, sid);
	if (e) {
		if (val == 0) {
			long min, max;
			snd_mixer_selem_get_playback_volume_range(e, &min, &max);
			snd_mixer_selem_set_playback_volume_all(e, min);
		}
		else {
			snd_mixer_selem_set_playback_dB_all(e, volume_to_centidb(val), 1);
		}
	}
	else {
		fprintf(stderr, "SetRawVolume: no '%s' control\n", DAC_CONTROL);
	}
	snd_mixer_close(mixer);
}
