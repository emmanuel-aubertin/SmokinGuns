/*
===========================================================================
Copyright (C) 2015 Unvanquished Developers

This file is part of Daemon. Adapted for Smokin' Guns in 2026 (one bind
team: SG has no per-team key bindings).

Daemon is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 3 of the License,
or (at your option) any later version.

Daemon is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Daemon; if not, see <http://www.gnu.org/licenses/>.

===========================================================================
*/

#ifndef CG_KEY_NAME_H_
#define CG_KEY_NAME_H_

#include "common/KeyIdentification.h"

std::string CG_KeyDisplayName(Keyboard::Key key);

int CG_CurrentBindTeam();

#endif // CG_KEY_NAME_H_
