#include "Config.h"

#include <fstream>
#include <sstream>
#include <map>
#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace
{
   std::string trim(const std::string &s)
   {
      size_t b = 0, e = s.size();
      while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
      while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
      return s.substr(b, e - b);
   }

   bool toBool(const std::string &v, bool def)
   {
      std::string s = v;
      std::transform(s.begin(), s.end(), s.begin(),
                     [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      if (s == "1" || s == "true" || s == "yes" || s == "on")  return true;
      if (s == "0" || s == "false" || s == "no" || s == "off") return false;
      return def;
   }
}

bool Config::load(const std::string &path, std::string &error)
{
   std::ifstream in(path);
   if (!in.is_open())
   {
      error = "cannot open config file: " + path;
      return false;
   }

   // Parse "section.key" -> value.
   std::map<std::string, std::string> kv;
   std::string section, line;
   while (std::getline(in, line))
   {
      line = trim(line);
      if (line.empty() || line[0] == '#' || line[0] == ';')
         continue;

      if (line.front() == '[' && line.back() == ']')
      {
         section = trim(line.substr(1, line.size() - 2));
         std::transform(section.begin(), section.end(), section.begin(),
                        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
         continue;
      }

      auto eq = line.find('=');
      if (eq == std::string::npos)
         continue;

      std::string key = trim(line.substr(0, eq));
      std::string val = trim(line.substr(eq + 1));
      std::transform(key.begin(), key.end(), key.begin(),
                     [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      kv[section + "." + key] = val;
   }

   auto get = [&](const char *k, const std::string &def = "") -> std::string
   {
      auto it = kv.find(k);
      return it == kv.end() ? def : it->second;
   };

   s3Bucket   = get("s3.bucket");
   s3Prefix   = get("s3.prefix");
   s3Region   = get("s3.region");
   s3Endpoint = get("s3.endpoint");

   mt4PluginsDir          = get("mt4.plugins_dir");
   mt4ServiceName         = get("mt4.service_name");
   mt4ConfigPath          = get("mt4.config_path");
   mt4ConfigEntryTemplate = get("mt4.config_entry_template", "{plugin}");

   pollIntervalSeconds = std::atoi(get("installer.poll_interval_seconds", "30").c_str());
   if (pollIntervalSeconds < 1) pollIntervalSeconds = 1;
   workDir        = get("installer.work_dir", "./plugintester-data");
   logFile        = get("installer.log_file");
   requireX86     = toBool(get("installer.require_x86", "true"), true);
   restartService = toBool(get("installer.restart_service", "true"), true);
   dryRun         = toBool(get("installer.dry_run", "false"), false);

   // Required keys.
   std::ostringstream missing;
   if (s3Bucket.empty())      missing << " s3.bucket";
   if (s3Region.empty())      missing << " s3.region";
   if (mt4PluginsDir.empty()) missing << " mt4.plugins_dir";
   if (restartService && mt4ServiceName.empty()) missing << " mt4.service_name";

   if (!missing.str().empty())
   {
      error = "missing required config keys:" + missing.str();
      return false;
   }
   return true;
}

std::string Config::summary() const
{
   std::ostringstream os;
   os << "config:\n"
      << "  s3:        s3://" << s3Bucket << "/" << s3Prefix
      << " (region=" << s3Region
      << (s3Endpoint.empty() ? "" : ", endpoint=" + s3Endpoint) << ")\n"
      << "  plugins:   " << mt4PluginsDir << "\n"
      << "  service:   " << mt4ServiceName << "\n"
      << "  config:    " << (mt4ConfigPath.empty() ? "(registration disabled)" : mt4ConfigPath) << "\n"
      << "  interval:  " << pollIntervalSeconds << "s\n"
      << "  workDir:   " << workDir << "\n"
      << "  requireX86=" << (requireX86 ? "yes" : "no")
      << " restart=" << (restartService ? "yes" : "no")
      << " dryRun=" << (dryRun ? "yes" : "no");
   return os.str();
}
