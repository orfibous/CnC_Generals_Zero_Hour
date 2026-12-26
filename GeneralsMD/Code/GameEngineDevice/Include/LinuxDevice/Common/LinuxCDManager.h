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

// LinuxCDManager.h ///////////////////////////////////////////////////////////
// Linux native CDManager stub for disk-based (Steam/EA) game installations.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __LINUXCDMANAGER_H
#define __LINUXCDMANAGER_H

#include "Common/CDManager.h"

#include <vector>

class LinuxCDDrive : public CDDriveInterface
{
public:
	LinuxCDDrive();
	virtual ~LinuxCDDrive();

	virtual void refreshInfo(void) override;
	virtual AsciiString getDiskName(void) override;
	virtual AsciiString getPath(void) override;
	virtual CD::Disk getDisk(void) override;

	void setPath(const Char *path);
	void setDiskName(const Char *name);

protected:
	AsciiString m_diskName;
	AsciiString m_drivePath;
	CD::Disk m_disk;
};

class LinuxCDManager : public CDManagerInterface
{
public:
	LinuxCDManager();
	virtual ~LinuxCDManager();

	virtual void init(void) override;
	virtual void update(void) override;
	virtual void reset(void) override;

	virtual Int driveCount(void) override;
	virtual CDDriveInterface *getDrive(Int index) override;
	virtual CDDriveInterface *newDrive(const Char *path) override;
	virtual void refreshDrives(void) override;
	virtual void destroyAllDrives(void) override;

protected:
	virtual CDDriveInterface *createDrive(void) override;

	std::vector<LinuxCDDrive *> m_drives;
};

CDManagerInterface *CreateLinuxCDManager(void);

#endif // __LINUXCDMANAGER_H
