#ifndef OM_TSC_MANIFEST_H
#define OM_TSC_MANIFEST_H

#include "tsc/Model.h"

namespace tsc
{
void saveSnapshot(const Snapshot& snapshot, const fs::path& path);
Snapshot loadSnapshot(const fs::path& path);
void saveModkit(const Modkit& modkit, const fs::path& path);
Modkit loadModkit(const fs::path& path);
void saveProfile(const Profile& profile, const fs::path& path);
Profile loadProfile(const fs::path& path);
void saveState(const State& state, const fs::path& path);
State loadState(const fs::path& path);
void saveInstallation(const fs::path& gameRoot, const fs::path& path);
fs::path loadInstallation(const fs::path& path);
void saveLegacyJournal(const Journal& journal, const fs::path& path);
Journal loadLegacyJournal(const fs::path& path);
}

#endif
