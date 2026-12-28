#pragma once
#include <string>

inline constexpr const char* kOwnMaker = "yhk.";
const char* ownNameOf (const std::string& effectId) noexcept;          // null: it follows a real device
