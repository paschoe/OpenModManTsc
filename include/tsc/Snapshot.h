#ifndef OM_TSC_SNAPSHOT_H
#define OM_TSC_SNAPSHOT_H

#include "tsc/Model.h"

namespace tsc
{
Snapshot takeSnapshot(const fs::path& root);
Diff diffSnapshots(const Snapshot& before, const Snapshot& after);
}

#endif
