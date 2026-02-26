#ifndef BUZZER_DRIVER_H
#define BUZZER_DRIVER_H

#include <Arduino.h>

// Tune names for UI display
#define BUZZER_NUM_TUNES 5
extern const char* BUZZER_TUNE_NAMES[BUZZER_NUM_TUNES];

class BuzzerDriver {
public:
    void init();
    void playTune(int tuneIndex);  // 1-5, 0 = no sound
    void stop();

private:
    void playNote(int frequency, int durationMs);
    void silence(int durationMs);
};

extern BuzzerDriver Buzzer;

#endif
