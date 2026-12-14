// SPDX-License-Identifier: GPL-3.0-or-later
// YR functions no unit in the tree defines, written from gamemd.exe itself.
#include "always.h"
#include "globals.h"
#include "ini.h"
#include "infatype.h"
#include "unittype.h"
#include "airctype.h"
#include "builtype.h"
#include "techtype.h"

// INIClass::GetTechnoType(char const * section, char const * entry) const
// (gamemd.exe 0x00476EB0, 186 bytes): read the entry as a string and return the first
// techno type of that name - infantry, then units, aircraft and buildings, each through its
// class's From_Name and static type array:
//   476eb0: buffer[128]; INIClass::Get_String(section, entry, "", buffer, 128)
//   476eda: InfantryTypeClass::From_Name(buffer) != -1 -> InfantryTypes[index]
//   476efb: UnitTypeClass::From_Name(buffer)     != -1 -> UnitTypes[index]
//   476f1c: AircraftTypeClass::From_Name(buffer) != -1 -> AircraftTypes[index]
//   476f3d: BuildingTypeClass::From_Name(buffer) != -1 -> BuildingTypes[index]
//   (else NULL)
TechnoTypeClass * INIClass::GetTechnoType(char const * section, char const * entry) const
{
	char buffer[128];

	Get_String(section, entry, "", buffer, sizeof(buffer));

	int index;
	if ((index = InfantryTypeClass::From_Name(buffer)) != INFANTRY_NONE) {
		return(InfantryTypes[index]);
	}
	if ((index = UnitTypeClass::From_Name(buffer)) != UNIT_NONE) {
		return(UnitTypes[index]);
	}
	if ((index = AircraftTypeClass::From_Name(buffer)) != AIRCRAFT_NONE) {
		return(AircraftTypes[index]);
	}
	if ((index = BuildingTypeClass::From_Name(buffer)) != STRUCT_NONE) {
		return(BuildingTypes[index]);
	}
	return(NULL);
}

// INIClass::GetSection(char const *): grphmenu.cpp and wolpersonainformation.cpp call it;
// gamemd 0x00526810 is the tree's INIClass::Find_Section (ini.cpp:435). Forward (Find_Section
// never calls GetSection, so no recursion).
INIClass::INISection * INIClass::GetSection(char const * section)
{
	return Find_Section(section);
}
