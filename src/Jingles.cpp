#include <Arduino.h>
#include "settings.h"

#include "Jingles.h"

#include "Log.h"
#include "SdCard.h"

#if defined(JINGLE_STARTUP) || defined(JINGLE_SHUTDOWN) || defined(JINGLE_CARD) || defined(JINGLE_DOWNLOAD)
	#define JINGLES_EMBEDDED
	#include "jingles_data.h"
#endif

void Jingles_InstallToSd(void) {
#ifdef JINGLES_EMBEDDED
	if (!SdCard_IsMounted()) {
		return;
	}
	static constexpr const char *dir = "/jingles";
	bool dirChecked = false;
	for (size_t i = 0; i < embeddedJingleCount; i++) {
		const EmbeddedJingle &jingle = embeddedJingles[i];
		const String path = String(dir) + "/" + jingle.name;
		if (gFSystem.exists(path)) {
			continue;
		}
		if (!dirChecked) {
			dirChecked = true;
			if (!gFSystem.exists(dir)) {
				gFSystem.mkdir(dir);
			}
		}
		const String tmpPath = path + ".tmp";
		File f = gFSystem.open(tmpPath, FILE_WRITE, true);
		if (!f) {
			Log_Printf(LOGLEVEL_ERROR, "Jingle could not be written: %s", path.c_str());
			continue;
		}
		const size_t written = f.write(jingle.data, jingle.size);
		f.close();
		if (written != jingle.size || !gFSystem.rename(tmpPath, path)) {
			gFSystem.remove(tmpPath);
			Log_Printf(LOGLEVEL_ERROR, "Jingle could not be written: %s", path.c_str());
			continue;
		}
		Log_Printf(LOGLEVEL_NOTICE, "Jingle installed on the SD card: %s", path.c_str());
	}
#endif
}
