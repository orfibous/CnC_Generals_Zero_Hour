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

// LinuxLocalFile.h ///////////////////////////////////////////////////////////
// Linux native LocalFile implementation using POSIX I/O.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __LINUXLOCALFILE_H
#define __LINUXLOCALFILE_H

#include "Common/LocalFile.h"

class LinuxLocalFile : public LocalFile
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(LinuxLocalFile, "LinuxLocalFile")

public:
	LinuxLocalFile();

	virtual Bool open(const Char *filename, Int access = 0);
};

#endif // __LINUXLOCALFILE_H
