#pragma once
#include <cstdint>
#include <string>

#include <glow.h>
#include <speech.h>
#include <synth.h>

// What the screens can ask the hardware to do. All of these return at once; results arrive in Model.
namespace audio {
using core::Tone;
bool begin();
void playTrack();  // Model::fromSd and Model::track say which one
void stop();
void touched();  // a finger came down: a sound may follow
bool heard();       // something is coming out of the speaker
void tone(Tone t);  // and its flash of light on the back
bool say(core::Line l, float after = 0);  // seconds from now. False when it keeps silent: play a tone instead
void startUp();                           // the sound and the light of turning on
void ring(bool on);  // a line said just before comes first
void powerDown();  // the sound chip, right before deep sleep. begin() wakes it again
void setVolume(int percent);   // music, radio and voice notes
void setEffects(int percent);  // taps, games and other sounds of its own; an alarm is always loud enough
void startRecording();
void stopRecording();
void playNote(int index);
void deleteNote(int index);
void holdNote(bool on);        // pause it, or go on
void seekNote(float seconds);  // of the one that plays
float noteAt();                // seconds of it that were heard
void scape(int kind);  // core::Scape::Kind; it plays on until 0, music or a recording. Its volume is the music's
// The microphone, for the tools that show what it hears. What it hears stays in a small memory and is gone a moment later.
void listen(bool on);
bool latest(int16_t* out, int n);  // the last n values, HEARD_RATE per second; false until there are that many
constexpr int HEARD_RATE = core::Synth::RATE / 2, HEARD = 4096;
}  // namespace audio

namespace net {
void begin();
void startSetup();  // opens the setup page
void stopSetup();
bool busy();         // a secure connection or a capture needs the processor.
}  // namespace net

namespace storage {
bool begin();
void loadSettings();
void saveSettings();  // soon, not on every call
void flush();
void saveForecast(bool now);  // now: even if the one in flash is not old yet
void saveBattery();  // at once: only for things that happen a few times a day
void measureCard();  // now and then, into Model::cardUsed
}  // namespace storage

namespace power {
void begin();
void setBrightness(int percent);
void setNight(float part);  // 0..1: how much of that is left in the dark
void torch(bool lit);
void spark(audio::Tone t);  // the flash alone
void activity();     // the user touched something
bool screenOn();
bool ready();        // false until the press that turned it on is over
void wakeScreen();
void shortPress();
void requestOff(bool empty = false);  // empty: because of the battery, and says so
}  // namespace power
