/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// LinuxOSDisplay.cpp /////////////////////////////////////////////////////////
// Linux native non-blocking OSDisplayWarningBox implementation.
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"
#include "Common/AsciiString.h"
#include "Common/OSDisplay.h"
#include "LinuxDevice/Common/LinuxOSDisplay.h"

#include <cstdio>

OSDisplayButtonType OSDisplayWarningBox(
	AsciiString p,
	AsciiString m,
	UnsignedInt buttonFlags,
	UnsignedInt otherFlags)
{
	const char *severity = "WARNING";
	if (otherFlags == OSDOF_STOPICON || otherFlags == OSDOF_ERRORICON ||
	    (otherFlags & 0x13u) == OSDOF_STOPICON || (otherFlags & 0x13u) == OSDOF_ERRORICON)
	{
		severity = "ERROR";
	}
	else if (BitTest(otherFlags, OSDOF_INFORMATIONICON))
	{
		severity = "INFO";
	}

	std::fprintf(stderr, "[Generals %s] %s: %s\n", severity, p.str(), m.str());
	std::fflush(stderr);

	if (BitTest(buttonFlags, OSDBT_OK) || buttonFlags == 0)
	{
		return OSDBT_OK;
	}
	if (BitTest(buttonFlags, OSDBT_CANCEL))
	{
		return OSDBT_CANCEL;
	}
	return OSDBT_OK;
}
