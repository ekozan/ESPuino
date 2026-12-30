#include <Arduino.h>
#include "settings.h"

#include "Sounds.h"

#include "AudioPlayer.h"
#include "System.h"

#include <atomic>

// Default files, set in settings-override.h. Not defined = no sound until one is chosen.
#ifndef JINGLE_STARTUP
	#define JINGLE_STARTUP ""
#endif
#ifndef JINGLE_CARD
	#define JINGLE_CARD ""
#endif
#ifndef JINGLE_ERROR
	#define JINGLE_ERROR ""
#endif
#ifndef JINGLE_SHUTDOWN
	#define JINGLE_SHUTDOWN ""
#endif

struct SoundEventInfo {
	const char *key; // name in the settings JSON
	const char *nvsKey; // at most 15 characters
	const char *defaultFile;
};

// Same order as SoundEvent
// clang-format off
static constexpr SoundEventInfo soundEvents[] = {
	{"startup", "sndStartup", JINGLE_STARTUP},
	{"card", "sndCard", JINGLE_CARD},
	{"error", "sndError", JINGLE_ERROR},
	{"shutdown", "sndShutdown", JINGLE_SHUTDOWN},
};
// clang-format on
static constexpr size_t soundEventCount = static_cast<size_t>(SoundEvent::Count);
static_assert(sizeof(soundEvents) / sizeof(soundEvents[0]) == soundEventCount, "soundEvents[] must have one line per SoundEvent");

static constexpr uint8_t noSoundPending = 0xFF;
static constexpr uint32_t soundMaxWaitMs = 2000;
static std::atomic<uint8_t> Sound_Pending {noSoundPending};
static std::atomic<uint32_t> Sound_PendingSinceMs {0};
// Whether an event has a file at all. Kept here because Sound_Play() is called from tasks whose stack
// is too small for a look into NVS.
static std::atomic<bool> Sound_HasFile[soundEventCount];

static constexpr uint32_t cardSoundMaxHoldMs = 700;
static bool Sound_CardSoundStarted = false; // loop() task only
static uint32_t Sound_CardSoundStartedMs = 0;

static const SoundEventInfo &Sound_Info(SoundEvent event) {
	return soundEvents[static_cast<size_t>(event)];
}

void Sound_Init(void) {
	for (size_t i = 0; i < soundEventCount; i++) {
		Sound_HasFile[i] = !Sound_GetFile(static_cast<SoundEvent>(i)).isEmpty();
	}
}

void Sound_Play(SoundEvent event) {
	if (!Sound_HasFile[static_cast<size_t>(event)]) {
		return; // must not push out another event that does have a sound
	}
	Sound_PendingSinceMs = millis();
	Sound_Pending = static_cast<uint8_t>(event);
}

void Sound_Cyclic(void) {
	const uint8_t pending = Sound_Pending;
	if (pending == noSoundPending) {
		return;
	}
	const bool expired = (millis() - Sound_PendingSinceMs) > soundMaxWaitMs;
	if (!expired && !AudioPlayer_IsIdleForSound()) {
		return;
	}
	uint8_t expected = pending;
	if (!Sound_Pending.compare_exchange_strong(expected, noSoundPending)) {
		return; // a newer event came in: next round
	}
	if (expired) {
		return;
	}

	const SoundEvent event = static_cast<SoundEvent>(pending);
	const String file = Sound_GetFileToPlay(event);
	if (file.isEmpty()) {
		return;
	}
	// Never louder than the initial volume, even after listening loud. Right after boot the current volume
	// is the boot volume, which has its own limit.
	const uint8_t volume = AudioPlayer_GetCurrentVolume();
	const bool started = AudioPlayer_StartSound(file.c_str(), event == SoundEvent::Startup ? volume : std::min(volume, AudioPlayer_GetInitVolume()));
	Sound_CardSoundStarted = started && event == SoundEvent::CardAccepted;
	Sound_CardSoundStartedMs = millis();
}

void Sound_PlayCardAccepted(void) {
	if (!Sound_HasFile[static_cast<size_t>(SoundEvent::CardAccepted)]) {
		return;
	}
	const String file = Sound_GetFileToPlay(SoundEvent::CardAccepted);
	if (!file.isEmpty()) {
		AudioPlayer_PlayCardSoundNow(file.c_str());
	}
}

bool Sound_HoldsPlaylist(void) {
	return Sound_CardSoundStarted && AudioPlayer_IsSoundPlaying() && (millis() - Sound_CardSoundStartedMs) < cardSoundMaxHoldMs;
}

String Sound_GetFileToPlay(SoundEvent event) {
	// With the sleep timer running somebody is falling asleep
	if (System_GetOperationMode() != OPMODE_NORMAL || System_IsSleepTimerEnabled()) {
		return String();
	}
	return Sound_GetFile(event);
}

const char *Sound_GetKey(SoundEvent event) {
	return Sound_Info(event).key;
}

const char *Sound_GetDefaultFile(SoundEvent event) {
	return Sound_Info(event).defaultFile;
}

String Sound_GetFile(SoundEvent event) {
	const SoundEventInfo &info = Sound_Info(event);
	return gPrefsSettings.isKey(info.nvsKey) ? gPrefsSettings.getString(info.nvsKey, "") : String(info.defaultFile);
}

bool Sound_SetFile(SoundEvent event, const char *path) {
	if (path == nullptr || strlen(path) > 254 || (path[0] != '\0' && path[0] != '/')) {
		return false;
	}
	if (Sound_GetFile(event) != path) {
		const char *nvsKey = Sound_Info(event).nvsKey;
		gPrefsSettings.putString(nvsKey, path); // returns the length, so 0 for "no sound": look instead
		if (!gPrefsSettings.isKey(nvsKey) || Sound_GetFile(event) != path) {
			return false;
		}
	}
	Sound_HasFile[static_cast<size_t>(event)] = path[0] != '\0';
	return true;
}
