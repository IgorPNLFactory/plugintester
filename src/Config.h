#ifndef PLUGINTESTER_CONFIG_H
#define PLUGINTESTER_CONFIG_H

#include <string>

// Application configuration loaded from a simple INI file.
struct Config
{
   //--- [s3] where plugins are uploaded
   std::string s3Bucket;              // bucket name
   std::string s3Prefix;              // key prefix to watch (e.g. "plugins/")
   std::string s3Region;              // AWS region (e.g. "eu-central-1")
   std::string s3Endpoint;            // optional custom endpoint (MinIO/localstack); empty = AWS

   //--- [mt4] target server on this machine
   std::string mt4PluginsDir;         // ...\MT4 Server\plugins
   std::string mt4ServiceName;        // Windows service name of the MT4 server
   std::string mt4ConfigPath;         // file the installer registers the plugin in (may be empty)
   std::string mt4ConfigEntryTemplate;// templated line; {plugin} is replaced with the dll filename

   //--- [installer] behaviour
   int         pollIntervalSeconds = 30;
   std::string workDir;               // temp/download + state directory
   std::string logFile;              // optional log file path
   bool        requireX86 = true;     // reject non-i386 plugins
   bool        restartService = true; // restart MT4 service after install
   bool        dryRun = false;        // validate + log only, do not copy/restart

   // Load from an INI file. Returns false on read error; missing optional
   // keys keep their defaults. Throws std::runtime_error on missing required keys.
   bool load(const std::string &path, std::string &error);

   // Human-readable dump (secrets are not stored here, so safe to print).
   std::string summary() const;
};

#endif // PLUGINTESTER_CONFIG_H
