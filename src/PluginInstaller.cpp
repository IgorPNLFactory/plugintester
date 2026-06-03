#include "PluginInstaller.h"
#include "Logger.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

namespace fs = std::filesystem;

namespace
{
   // Replace every "{plugin}" in the template with the dll filename.
   std::string renderTemplate(const std::string &tmpl, const std::string &dllFileName)
   {
      std::string out = tmpl;
      const std::string token = "{plugin}";
      size_t pos = 0;
      while ((pos = out.find(token, pos)) != std::string::npos)
      {
         out.replace(pos, token.size(), dllFileName);
         pos += dllFileName.size();
      }
      return out;
   }
}

PluginInstaller::PluginInstaller(std::string pluginsDir,
                                 std::string configPath,
                                 std::string configEntryTemplate)
   : m_pluginsDir(std::move(pluginsDir))
   , m_configPath(std::move(configPath))
   , m_entryTemplate(std::move(configEntryTemplate))
{
}

bool PluginInstaller::copyPlugin(const std::string &srcDll,
                                 const std::string &dllFileName,
                                 std::string &errorOut)
{
   std::error_code ec;

   if (!fs::exists(m_pluginsDir, ec))
   {
      errorOut = "plugins directory does not exist: " + m_pluginsDir;
      return false;
   }

   fs::path dest    = fs::path(m_pluginsDir) / dllFileName;
   fs::path tmpDest = dest;
   tmpDest += ".tmp";

   fs::copy_file(srcDll, tmpDest, fs::copy_options::overwrite_existing, ec);
   if (ec)
   {
      errorOut = "copy to staging failed: " + ec.message();
      return false;
   }

   fs::rename(tmpDest, dest, ec);
   if (ec)
   {
      // rename can fail across edge cases; fall back to a direct overwrite.
      fs::copy_file(srcDll, dest, fs::copy_options::overwrite_existing, ec);
      fs::remove(tmpDest);
      if (ec)
      {
         errorOut = "install copy failed: " + ec.message();
         return false;
      }
   }

   Logger::instance().info("installed plugin file -> " + dest.string());
   return true;
}

bool PluginInstaller::registerInConfig(const std::string &dllFileName, std::string &errorOut)
{
   if (m_configPath.empty())
   {
      Logger::instance().info("config registration disabled (no mt4.config_path); "
                              "relying on the server to auto-load from plugins dir");
      return true;
   }

   // Read existing content (if any).
   std::string content;
   {
      std::ifstream in(m_configPath, std::ios::binary);
      if (in.is_open())
      {
         std::ostringstream ss;
         ss << in.rdbuf();
         content = ss.str();
      }
   }

   // Idempotent: if the dll filename already appears, assume it is registered.
   if (content.find(dllFileName) != std::string::npos)
   {
      Logger::instance().info("plugin already present in config: " + m_configPath);
      return true;
   }

   std::string entry = renderTemplate(m_entryTemplate, dllFileName);

   std::ofstream out(m_configPath, std::ios::binary | std::ios::app);
   if (!out.is_open())
   {
      errorOut = "cannot open config for append: " + m_configPath;
      return false;
   }
   if (!content.empty() && content.back() != '\n')
      out << '\n';
   out << entry << '\n';

   Logger::instance().info("registered plugin in config: " + m_configPath + "  (\"" + entry + "\")");
   return true;
}
