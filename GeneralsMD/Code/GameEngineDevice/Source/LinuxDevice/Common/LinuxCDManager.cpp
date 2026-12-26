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

// LinuxCDManager.cpp /////////////////////////////////////////////////////////
// Linux native CDManager stub for disk-based (Steam/EA) game installations.
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"
#include "Common/GameMemory.h"
#include "LinuxDevice/Common/LinuxCDManager.h"

CDManagerInterface *CreateLinuxCDManager(void)
{
	return NEW LinuxCDManager;
}

CDManagerInterface *CreateCDManager(void)
{
	return CreateLinuxCDManager();
}

//=============================================================================
// LinuxCDDrive
//=============================================================================

LinuxCDDrive::LinuxCDDrive()
	: m_diskName("GENERALSZH")
	, m_drivePath()
	, m_disk(CD::DISK_1)
{
}

LinuxCDDrive::~LinuxCDDrive()
{
}

void LinuxCDDrive::refreshInfo(void)
{
	m_disk = CD::DISK_1;
}

AsciiString LinuxCDDrive::getDiskName(void)
{
	return m_diskName;
}

AsciiString LinuxCDDrive::getPath(void)
{
	return m_drivePath;
}

CD::Disk LinuxCDDrive::getDisk(void)
{
	return m_disk;
}

void LinuxCDDrive::setPath(const Char *path)
{
	m_drivePath = (path != NULL) ? path : "";
}

void LinuxCDDrive::setDiskName(const Char *name)
{
	m_diskName = (name != NULL) ? name : "";
}

//=============================================================================
// LinuxCDManager
//=============================================================================

LinuxCDManager::LinuxCDManager()
{
}

LinuxCDManager::~LinuxCDManager()
{
	destroyAllDrives();
}

void LinuxCDManager::init(void)
{
	// Modern Steam/EA installations keep all .big archives on local storage.
	destroyAllDrives();
}

void LinuxCDManager::update(void)
{
	// No optical media polling required on Linux.
}

void LinuxCDManager::reset(void)
{
}

Int LinuxCDManager::driveCount(void)
{
	return static_cast<Int>(m_drives.size());
}

CDDriveInterface *LinuxCDManager::getDrive(Int index)
{
	if (index < 0 || static_cast<std::size_t>(index) >= m_drives.size())
	{
		return NULL;
	}
	return m_drives[static_cast<std::size_t>(index)];
}

CDDriveInterface *LinuxCDManager::newDrive(const Char *path)
{
	LinuxCDDrive *drive = static_cast<LinuxCDDrive *>(createDrive());
	if (drive != NULL)
	{
		drive->setPath(path);
		m_drives.push_back(drive);
	}
	return drive;
}

void LinuxCDManager::refreshDrives(void)
{
	for (LinuxCDDrive *drive : m_drives)
	{
		if (drive != NULL)
		{
			drive->refreshInfo();
		}
	}
}

void LinuxCDManager::destroyAllDrives(void)
{
	for (LinuxCDDrive *drive : m_drives)
	{
		delete drive;
	}
	m_drives.clear();
}

CDDriveInterface *LinuxCDManager::createDrive(void)
{
	return NEW LinuxCDDrive;
}
