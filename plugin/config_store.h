// The plugin's configuration file.
//
// The host tells the plugin where its plugin directory is; the plugin keeps its own
// configuration there and never touches the upstream app's registry settings.
#pragma once

#include "plugin_config.h"

#include <string>

namespace wdbm {

// The path of the configuration file inside the host's plugin directory.
std::wstring ConfigFilePath(const std::wstring& config_dir);

// The directory of the plugin DLL. It is the fallback when the host did not tell the
// plugin where its plugin directory is.
std::wstring PluginModuleDirectory();

// Reads the configuration from the file. The return value says whether the file held a
// recognizable configuration: only then does the configuration replace the built-in
// default. existed says whether the file was there at all. A missing file is not an
// error. A damaged file is read as far as it can be read.
bool LoadConfigFile(const std::wstring& path, PluginConfig& out, bool& existed);

// Writes the configuration to the file.
bool SaveConfigFile(const std::wstring& path, const PluginConfig& config);

}  // namespace wdbm
