#ifndef PLUGINTESTER_PLUGININSTALLER_H
#define PLUGINTESTER_PLUGININSTALLER_H

#include <string>

// Places a validated plugin DLL into the MT4 server's plugins directory and
// (optionally) registers it in the server config so the server loads it on
// startup. File copy and config edits only - service control lives in
// ServerController.
class PluginInstaller
{
public:
   PluginInstaller(std::string pluginsDir,
                   std::string configPath,
                   std::string configEntryTemplate);

   // Copy srcDll into <pluginsDir>/<dllFileName>, replacing any existing file.
   // Writes to a temporary name first, then renames, to avoid leaving a
   // half-written DLL if the process dies mid-copy.
   bool copyPlugin(const std::string &srcDll,
                   const std::string &dllFileName,
                   std::string &errorOut);

   // Ensure the plugin is referenced in the server config. Idempotent: if the
   // filename already appears in the file, nothing changes. No-op (returns
   // true) when configPath is empty.
   bool registerInConfig(const std::string &dllFileName, std::string &errorOut);

private:
   std::string m_pluginsDir;
   std::string m_configPath;
   std::string m_entryTemplate;
};

#endif // PLUGINTESTER_PLUGININSTALLER_H
