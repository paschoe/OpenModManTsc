/*
  This file is part of Open Mod Manager.

  Open Mod Manager is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  Open Mod Manager is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with Open Mod Manager.  If not, see <http://www.gnu.org/licenses/>.
*/
#ifndef OMMODHUBBASE_H
#define OMMODHUBBASE_H

#include "OmBase.h"

#include "OmModChanBase.h"

/// \brief Mod Hub context interface.
///
/// Abstract interface describing the Mod Hub services that OmModPset
/// consumes. OmModHub implements this interface so domain classes can be
/// compiled and tested on platforms where the full OmModHub is not yet
/// ported.
///
class OmModHubBase
{
  public:

    virtual ~OmModHubBase() {}

    /// \brief Get Mod Hub home directory.
    virtual const OmWString& home() const = 0;

    /// \brief Find Mod Channel by UUID.
    virtual OmModChanBase* findChannel(const OmWString& uuid) const = 0;

    /// \brief Escalate log.
    virtual void escalateLog(unsigned level, const OmWString& origin, const OmWString& detail) const = 0;
};

#endif // OMMODHUBBASE_H
