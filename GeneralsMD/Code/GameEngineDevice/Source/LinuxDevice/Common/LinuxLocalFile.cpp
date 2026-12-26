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

// LinuxLocalFile.cpp /////////////////////////////////////////////////////////
// Linux native LocalFile implementation using POSIX I/O.
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"
#include "LinuxDevice/Common/LinuxLocalFile.h"

#include <algorithm>
#include <string>
#include <sys/stat.h>

LinuxLocalFile::LinuxLocalFile()
	: LocalFile()
{
}

LinuxLocalFile::~LinuxLocalFile()
{
}

Bool LinuxLocalFile::open(const Char *filename, Int access)
{
	if (filename == NULL || filename[0] == '\0')
	{
		return FALSE;
	}

	std::string normalized(filename);
	std::replace(normalized.begin(), normalized.end(), '\\', '/');

	struct stat st;
	if (::stat(normalized.c_str(), &st) == 0)
	{
		// POSIX open() can succeed on directories with O_RDONLY; reject them to match Win32 semantics.
		if (S_ISDIR(st.st_mode))
		{
			return FALSE;
		}
		if (BitTest(access, File::ONLYNEW))
		{
			return FALSE;
		}
	}

	return LocalFile::open(normalized.c_str(), access);
}
