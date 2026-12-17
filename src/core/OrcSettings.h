#pragma once
//
// What ORC Link reads of ORC's own settings: the DAW bridge's port. ORC is the one
// writer of its files (Rea-Sixty extension/orc/OrcConfig.h); ORC Link only reads.
//
//   <ORC folder>/rme.json   "daw": { "enabled": ..., "port": 49910, ... }
//
// The ORC folder as ORC finds it (Rea-Sixty extension/src/OrcFiles.h):
//   macOS    ~/Library/Application Support/ORC
//   Windows  %APPDATA%\ORC
//   Linux    $XDG_CONFIG_HOME/ORC (only if absolute), else ~/.config/ORC

#include <string>

namespace orclink {

// ORC's folder, empty when the system does not name one.
std::string orcFolder();

// The port in <folder>/rme.json; kDefaultPort when the file, the "daw" block or a
// usable port (1-65535) is missing, as ORC itself falls back.
int readOrcPort(const std::string& folder);

// The port ORC Link uses: the environment variable ORCLINK_PORT when it holds a
// port (for testing against daw_check, and so automated checks never reach a
// running ORC), else readOrcPort(orcFolder()).
int orcPort();

} // namespace orclink
