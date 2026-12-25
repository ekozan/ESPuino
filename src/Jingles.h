#pragma once

// Copies the jingles built into the firmware (jingles/*.mp3) to /jingles/ on the SD card when
// they are missing there. Files already on the card are kept: they may be your own sounds.
void Jingles_InstallToSd(void);
