#pragma once

#include <Arduino.h>

// Sound events: the firmware only reports what happened, Sounds.cpp decides which file is played,
// how loud, and when to stay quiet. To add an event: one line here, one line in soundEvents[]
// (Sounds.cpp), and a Sound_Play() where it happens.
enum class SoundEvent : uint8_t {
	Startup,
	CardAccepted, // the new playlist waits for it, see Sound_HoldsPlaylist()
	Error, // unknown card, file missing, hub not reachable, ... (everything that blinks red)
	Shutdown, // only when requested by the user, never on timers
	Count
};

void Sound_Init(void);

// Requests the sound of an event. Thread-safe, returns at once. The sound is dropped if the player is
// not idle within 2 s: a story is never interrupted, not even a paused one. If several events come
// in at once, the last one wins.
void Sound_Play(SoundEvent event);

// "Card read": played at once and to its end (0.4 s), before the card's playlist is built, so it is
// heard right away even when building the playlist takes seconds. Whatever played is stopped (and its
// position saved): the new card replaces it. loop() task only.
void Sound_PlayCardAccepted(void);

// Starts a requested sound. loop() task only.
void Sound_Cyclic(void);

// True while the "card read" sound plays (at most 0.7 s): the card's playlist lets it end instead of cutting
// it. loop() task only.
bool Sound_HoldsPlaylist(void);

// File to play for an event right now, empty for none: no file set, sleep timer running or Bluetooth mode.
String Sound_GetFileToPlay(SoundEvent event);

// Files on the SD card, empty = no sound
const char *Sound_GetKey(SoundEvent event);
const char *Sound_GetDefaultFile(SoundEvent event);
String Sound_GetFile(SoundEvent event);
bool Sound_SetFile(SoundEvent event, const char *path);
