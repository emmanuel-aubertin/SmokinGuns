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

#include "common/Common.h"
#include "cg_key_name.h"
#include "shared/client/cg_api.h"

using Keyboard::Key;

std::string CG_KeyDisplayName(Key key) {
    switch (key.kind()) {
    case Key::Kind::SCANCODE:
    {
        for (auto& functionKey : Keyboard::leftRightFunctionKeys) {
            if (functionKey.scancode == key.AsScancode()) {
                return functionKey.name;
            }
        }
        int character = trap_Key_GetCharForScancode(key.AsScancode());
        if (character) {
            return Keyboard::CharToString(character);
        } else {
            return Str::Format("0x%02x", key.AsScancode());
        }
    }
    case Key::Kind::KEYNUM:
        return Keyboard::KeynumToString(key.AsKeynum());
    case Key::Kind::UNICODE_CHAR:
        return "[Character]" + Keyboard::CharToString(key.AsCharacter());
    default:
        return "???";
    }
}

// Smokin' Guns uses the default bindings for everyone
int CG_CurrentBindTeam() {
    return 0;
}
