#pragma once
#include "settings.h"

#include "FileSystem.h"
#ifdef SD_MMC_1BIT_MODE
	#include "SD_MMC.h"
#else
	#include "SD.h"
#endif

extern SanitizedFS gFSystem;

#include "Playlist.h"

#include <optional>

enum class SearchDirection {
	Forward,
	Backward
};

void SdCard_Init(void);
void SdCard_Exit(void);
sdcard_type_t SdCard_GetType(void);
bool SdCard_IsMounted(void);
uint64_t SdCard_GetSize();
uint64_t SdCard_GetTotalSize();
uint64_t SdCard_GetUsedSize();
uint64_t SdCard_GetFreeSize();
void SdCard_PrintInfo();
std::optional<Playlist *> SdCard_ReturnPlaylist(const char *fileName, const uint32_t _playMode, const uint8_t _maxRecursionDepth, bool _recursionMode);

// Playlist cache: a hidden ".playlist" file in a folder lists its audio files (absolute paths, one
// per line, after a header line), so playing the folder needs one file read instead of a walk
// through the whole tree. Written by MediaHub once a card is completely synced.
constexpr const char *SdCard_PlaylistCacheHeader = "#ESPUINO-PLAYLIST 1";
String SdCard_PlaylistCachePath(const String &dir);
// Removes the cache of the folder `path` names (or that holds it) and of all its parents: call it
// whenever files are added, removed or renamed below a folder.
void SdCard_InvalidatePlaylistCache(const String &path);
const String SdCard_pickRandomSubdirectory(const char *_directory);
uint8_t SdCard_GetMaxRecursionDepth(void);
size_t SdCard_SetMaxRecursionDepth(uint8_t _maxRecursionDepth);
int16_t SdCard_findNextOrPrevDirectoryTrack(const Playlist &_playlist, size_t currentTrackIndexInPlaylist, SearchDirection direction);
std::string_view SdCard_Basepath(const char *filepath);
const String SdCard_GetVolumeLabel();
