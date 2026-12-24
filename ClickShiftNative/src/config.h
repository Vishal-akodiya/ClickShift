#pragma once
#include "types.h"

namespace cs::ConfigStore {

std::wstring GetConfigDir();
std::wstring GetConfigPath();
void CapturePcBaseline(AppConfig& cfg);
AppConfig Load();
void Save(const AppConfig& cfg);

} // namespace cs::ConfigStore
