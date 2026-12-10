#pragma once
#include <string>
#include <vector>

namespace ConfigFile {

// Profile directory is fixed at %LOCALAPPDATA%\HK\rr (auto-created if missing)
const wchar_t* Directory();
const wchar_t* Path();

std::string GetConfigDirectory();
std::string GetActiveConfigName();
void SetActiveConfigName(const std::string& name);

// Lists all config file names in %LOCALAPPDATA%\HK\rr without the .json extension
std::vector<std::string> ListConfigs();

// Serializes ConfigInstance to %LOCALAPPDATA%\HK\rr\<name>.json
bool Save(const std::string& name = "");

// Reads %LOCALAPPDATA%\HK\rr\<name>.json and applies to ConfigInstance
bool Load(const std::string& name = "");

// Creates a new config file initialized with current settings
bool CreateConfig(const std::string& name);

// Renames an existing config file
bool RenameConfig(const std::string& oldName, const std::string& newName);

// Deletes a config file
bool DeleteConfig(const std::string& name);

} // namespace ConfigFile
