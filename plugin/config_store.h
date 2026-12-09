// The plugin's configuration file.
//
// The host tells the plugin where its plugin directory is; the plugin keeps its own
// configuration there and never touches the upstream app's registry settings.
#pragma once

#include "slot_model.h"

#include <string>

namespace wdbm {

// The path of the configuration file inside the host's plugin directory.
std::wstring ConfigFilePath(const std::wstring& config_dir);

// The directory of the plugin DLL. It is the fallback when the host did not tell the
// plugin where its plugin directory is.
std::wstring PluginModuleDirectory();

// Reads the bindings from the file. existed says whether the file was there. A missing
// file is not an error: the caller keeps the built-in default. A damaged file is read as
// far as it can be read.
bool LoadBindings(const std::wstring& path, SlotBindings& out, bool& existed);

// Writes the bindings to the file.
bool SaveBindings(const std::wstring& path, const SlotBindings& bindings);

}  // namespace wdbm
