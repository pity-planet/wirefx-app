#pragma once
#include <string>

// Names of the same effect on other units, separated by '|': "HX Scream 808|BOSS T-SCREAM".
const char* sourceNames (const std::string& blockId) noexcept;
const char* searchNamesA (const std::string& blockId) noexcept;      // NamesIconA.cpp: what players type, separated by '|'
const char* searchNamesB (const std::string& blockId) noexcept;      // NamesIconB.cpp: what players type, separated by '|'
const char* searchNamesLanes (const std::string& blockId) noexcept;      // NamesLanes.cpp: what players type, separated by '|'
const char* searchNamesWhole (const std::string& blockId) noexcept;  // StartsWanted_00b-whole-pedals.cpp: what players type, separated by '|'
const char* searchNamesD (const std::string& blockId) noexcept;      // NamesIconD.cpp: what players type, separated by '|'
const char* searchNamesWamplerB (const std::string& blockId) noexcept;   // NamesWamplerB.cpp: those of drive/registerWamplerB.cpp
const char* searchNamesWamplerA (const std::string& blockId) noexcept;   // NamesWamplerA.cpp: the same for the pedals of drive/registerWamplerA.cpp
const char* searchNamesWamplerC (const std::string& blockId) noexcept;   // NamesWamplerC.cpp: the same for the pedals of drive/registerWamplerC.cpp, two movements and an echo
const char* searchNamesWantedRoom (const std::string& blockId) noexcept; // NamesWantedRoom.cpp: the same for the pedals of reverb/registerWantedRoom.cpp and delay/registerWantedRoom.cpp
const char* searchNamesKeeley (const std::string& blockId) noexcept;     // NamesKeeley.cpp: the same for the pedals of drive/registerKeeley.cpp and fuzz/Penumbra.cpp
const char* searchNamesOctaveFilter (const std::string& blockId) noexcept;   // NamesOctaveFilter.cpp: the same for the Drop, the Ricochet and three small ones that lead to a larger one
const char* searchNamesGain06 (const std::string& blockId) noexcept;     // NamesGain06.cpp: the same for the devices of drive/registerGain06.cpp and two that are search names only
const char* searchNamesPreamps02A (const std::string& blockId) noexcept;   // NamesPreamps02A.cpp: the same for five bass preamplifiers and direct boxes
const char* searchNamesComp01B (const std::string& blockId) noexcept;    // NamesComp01B.cpp: the same for the Compulator, the dbx 165A and the 160X with its two sisters
const char* searchNamesR02Comps (const std::string& blockId) noexcept;   // NamesR02Comps.cpp: the same for the dbx 165A, the FMR RNC 1773 and the Keeley Bassist
const char* searchNamesComp01A (const std::string& blockId) noexcept;    // NamesComp01A.cpp: the same for five compressors for the bass and one for the studio
const char* searchNamesCompacts (const std::string& blockId) noexcept;   // NamesCompacts.cpp: the same for five compact pedals and one that leads to its forerunner
const char* searchNamesF02Strymon (const std::string& blockId) noexcept;   // NamesF02Strymon.cpp: the same for the five whole pedals of dsp/effects/strymon
const char* searchNamesVibes (const std::string& blockId) noexcept;       // NamesVibes.cpp: the same for vibes and choruses
const char* searchNamesChaseBliss (const std::string& blockId) noexcept;  // NamesChaseBliss.cpp: the same for five pedals of one maker
const char* searchNamesWalrus (const std::string& blockId) noexcept;   // NamesWalrus.cpp: the same for four pedals of one maker and one that leads to a larger one
const char* searchNamesR03 (const std::string& blockId) noexcept;      // NamesR03.cpp: the same for the Flashback, the Echoplex Preamp and the Clarksdale
