#pragma once
// Wahs, envelope and stepped filters, equalisers, vowels, body and instrument voicings.

namespace mr
{
class Registry;
void registerFilter (Registry&);
void registerFilterSweeps (Registry&);    // blocks 21 to 39, called by registerFilter
void registerFilterVoicings (Registry&);  // blocks 40 to 58, called by registerFilter
} // namespace mr
