#include "BuzzerDriver.h"
#include "Config.h"

BuzzerDriver Buzzer;

const char* BUZZER_TUNE_NAMES[BUZZER_NUM_TUNES] = {
    "Soft Chime",
    "Wind Down",
    "Ripple",
    "Gentle Ping",
    "Bell Toll"
};

// Note definitions (frequency in Hz)
#define NOTE_C4  262
#define NOTE_D4  294
#define NOTE_E4  330
#define NOTE_G4  392
#define NOTE_C5  523
#define NOTE_D5  587
#define NOTE_E5  659
#define NOTE_F5  698
#define NOTE_G5  784
#define NOTE_A5  880

// Each tune is an array of {frequency, durationMs} pairs.
// A frequency of 0 means silence (rest). Total ~1 second each.

// Tune 1 - Soft Chime: Two gentle ascending notes
struct Note { int freq; int dur; };

static const Note tune1[] = {
    {NOTE_C5, 300}, {0, 60}, {NOTE_E5, 400}, {0, 60}, {NOTE_G5, 200}
};

// Tune 2 - Wind Down: Three descending notes, calming
static const Note tune2[] = {
    {NOTE_G5, 250}, {0, 40}, {NOTE_E5, 250}, {0, 40}, {NOTE_C5, 350}
};

// Tune 3 - Ripple: Four quick ascending notes, playful but calm
static const Note tune3[] = {
    {NOTE_C5, 150}, {0, 30}, {NOTE_D5, 150}, {0, 30}, {NOTE_E5, 150}, {0, 30}, {NOTE_G5, 300}
};

// Tune 4 - Gentle Ping: Sustained note, pause, short repeat
static const Note tune4[] = {
    {NOTE_E5, 350}, {0, 150}, {NOTE_E5, 180}, {0, 100}, {NOTE_E5, 120}
};

// Tune 5 - Bell Toll: Low-high-low, church-bell inspired
static const Note tune5[] = {
    {NOTE_C4, 250}, {0, 50}, {NOTE_G4, 300}, {0, 50}, {NOTE_E4, 300}
};

static const Note* tunes[] = { tune1, tune2, tune3, tune4, tune5 };
static const int tuneLengths[] = {
    sizeof(tune1) / sizeof(Note),
    sizeof(tune2) / sizeof(Note),
    sizeof(tune3) / sizeof(Note),
    sizeof(tune4) / sizeof(Note),
    sizeof(tune5) / sizeof(Note)
};

void BuzzerDriver::init() {
    // ESP32 Arduino Core 3.x LEDC API: attach pin directly, no explicit channel
    ledcAttach(BUZZER_PIN, 2000, 8); // pin, 2kHz default, 8-bit resolution
    stop();
    Serial.println("Buzzer initialized on GPIO " + String(BUZZER_PIN));
}

void BuzzerDriver::playNote(int frequency, int durationMs) {
    ledcWriteTone(BUZZER_PIN, frequency);
    delay(durationMs);
}

void BuzzerDriver::silence(int durationMs) {
    ledcWriteTone(BUZZER_PIN, 0);
    delay(durationMs);
}

void BuzzerDriver::stop() {
    ledcWriteTone(BUZZER_PIN, 0);
}

void BuzzerDriver::playTune(int tuneIndex) {
    if (tuneIndex < 1 || tuneIndex > BUZZER_NUM_TUNES) return;

    int idx = tuneIndex - 1;  // Convert to 0-based
    const Note* notes = tunes[idx];
    int count = tuneLengths[idx];

    Serial.printf("Buzzer: Playing tune %d (%s)\n", tuneIndex, BUZZER_TUNE_NAMES[idx]);

    for (int i = 0; i < count; i++) {
        if (notes[i].freq == 0) {
            silence(notes[i].dur);
        } else {
            playNote(notes[i].freq, notes[i].dur);
        }
    }

    stop();
}
