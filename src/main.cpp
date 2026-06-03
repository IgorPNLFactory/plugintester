#include "Config.h"
#include "Logger.h"
#include "S3Watcher.h"
#include "StateStore.h"
#include "PluginValidator.h"
#include "PluginInstaller.h"
#include "ServerController.h"

#include <aws/core/Aws.h>

#include <atomic>
#include <csignal>
#include <chrono>
#include <thread>
#include <filesystem>
#include <vector>
#include <string>
#include <cstdio>

namespace fs = std::filesystem;

namespace
{
   std::atomic<bool> g_running{true};

   void handleSignal(int) { g_running = false; }

   // Interruptible sleep: returns early if shutdown was requested.
   void sleepInterruptible(int seconds)
   {
      for (int i = 0; i < seconds && g_running; ++i)
         std::this_thread::sleep_for(std::chrono::seconds(1));
   }

   std::string baseName(const std::string &key)
   {
      return fs::path(key).filename().string();
   }

   // A plugin that downloaded + validated and is ready to be copied in.
   struct Staged
   {
      std::string key;
      std::string etag;
      std::string localPath;   // downloaded file
      std::string dllFileName; // destination filename
   };
}

// One poll cycle: list -> download+validate new objects -> install batch.
static void runCycle(const Config &cfg,
                     S3Watcher &s3,
                     StateStore &state,
                     PluginInstaller &installer,
                     ServerController &controller)
{
   Logger &log = Logger::instance();

   std::vector<S3Watcher::ObjectInfo> objects;
   std::string err;
   if (!s3.listPlugins(objects, err))
   {
      log.error("list failed: " + err);
      return;
   }

   // Find objects we have not installed yet (new key or changed ETag).
   std::vector<Staged> staged;
   for (const auto &obj : objects)
   {
      if (state.isInstalled(obj.key, obj.etag))
         continue;

      log.info("new/changed plugin in S3: " + obj.key + " (etag=" + obj.etag +
               ", " + std::to_string(obj.size) + " bytes)");

      std::string dllFileName = baseName(obj.key);
      std::string localPath   = (fs::path(cfg.workDir) / ("download_" + dllFileName)).string();

      if (!s3.download(obj.key, localPath, err))
      {
         log.error("download failed for " + obj.key + ": " + err);
         continue;
      }

      // Validate by parsing the PE image - never executes the DLL.
      PluginValidator::Result v = PluginValidator::validate(localPath);
      if (!v.readable)
      {
         log.error("rejected " + dllFileName + ": " + v.error);
         continue;
      }
      if (!v.isDll)
      {
         log.error("rejected " + dllFileName + ": not a DLL image");
         continue;
      }
      if (cfg.requireX86 && !v.isX86)
      {
         log.error("rejected " + dllFileName + ": machine is " + v.machine +
                   " but MT4 server requires i386 (x86). Set installer.require_x86=false to override.");
         continue;
      }
      if (!v.hasRequiredExports)
      {
         std::string miss;
         for (const auto &m : v.missingExports) miss += " " + m;
         log.error("rejected " + dllFileName + ": missing required export(s):" + miss);
         continue;
      }

      log.info("validated " + dllFileName + " [machine=" + v.machine +
               ", exports=" + std::to_string(v.exports.size()) + "]");

      if (cfg.dryRun)
      {
         log.info("dry-run: would install " + dllFileName + " (not copying / not restarting)");
         continue; // do not mark installed so dry-run keeps reporting
      }

      staged.push_back({ obj.key, obj.etag, localPath, dllFileName });
   }

   if (staged.empty())
      return;

   // Copy + register all staged plugins; if requested, do it with the MT4
   // service stopped so the DLL files are not locked, then restart once.
   std::vector<bool> copied(staged.size(), false);

   auto doInstall = [&]() -> bool
   {
      bool allOk = true;
      for (size_t i = 0; i < staged.size(); ++i)
      {
         std::string e;
         if (!installer.copyPlugin(staged[i].localPath, staged[i].dllFileName, e))
         {
            Logger::instance().error("install failed for " + staged[i].dllFileName + ": " + e);
            allOk = false;
            continue;
         }
         if (!installer.registerInConfig(staged[i].dllFileName, e))
         {
            Logger::instance().error("config registration failed for " +
                                     staged[i].dllFileName + ": " + e);
            allOk = false;
            continue;
         }
         copied[i] = true;
      }
      return allOk;
   };

   std::string e;
   bool ok;
   if (cfg.restartService)
   {
      log.info("restarting MT4 service '" + cfg.mt4ServiceName + "' to apply " +
               std::to_string(staged.size()) + " plugin(s)");
      ok = controller.withServiceStopped(doInstall, e);
   }
   else
   {
      log.warn("restart_service=false: copying without stopping the service "
               "(the server may keep the old DLL loaded / locked)");
      ok = doInstall();
   }

   if (!ok)
      log.error("install cycle reported errors: " + e);

   // Mark every plugin whose file made it into place; its bytes are on disk
   // regardless of whether the restart fully succeeded.
   for (size_t i = 0; i < staged.size(); ++i)
   {
      if (copied[i])
      {
         state.markInstalled(staged[i].key, staged[i].etag);
         log.info("plugin installed and recorded: " + staged[i].dllFileName);
      }
   }
}

int main(int argc, char **argv)
{
   std::string configPath = "config.ini";
   bool once = false;
   for (int i = 1; i < argc; ++i)
   {
      std::string a = argv[i];
      if (a == "--once")            once = true;
      else if (a == "--config" && i + 1 < argc) configPath = argv[++i];
      else if (a == "-h" || a == "--help")
      {
         std::printf("MT4 plugin auto-installer\n"
                     "  usage: %s [--config <path>] [--once]\n"
                     "  --config <path>  config INI (default: config.ini)\n"
                     "  --once           run a single poll cycle then exit\n",
                     argv[0]);
         return 0;
      }
   }

   Config cfg;
   std::string err;
   if (!cfg.load(configPath, err))
   {
      std::fprintf(stderr, "config error: %s\n", err.c_str());
      return 1;
   }

   Logger &log = Logger::instance();
   if (!cfg.logFile.empty())
      log.setLogFile(cfg.logFile);

   std::error_code ec;
   fs::create_directories(cfg.workDir, ec);

   log.info("MT4 plugin auto-installer starting");
   log.info(cfg.summary());

   std::signal(SIGINT, handleSignal);
   std::signal(SIGTERM, handleSignal);

   Aws::SDKOptions options;
   Aws::InitAPI(options);
   int rc = 0;
   try
   {
      S3Watcher       s3(cfg.s3Region, cfg.s3Endpoint, cfg.s3Bucket, cfg.s3Prefix);
      StateStore      state((fs::path(cfg.workDir) / "installed.tsv").string());
      PluginInstaller installer(cfg.mt4PluginsDir, cfg.mt4ConfigPath, cfg.mt4ConfigEntryTemplate);
      ServerController controller(cfg.mt4ServiceName);

      state.load();

      do
      {
         runCycle(cfg, s3, state, installer, controller);
         if (once || !g_running)
            break;
         log.debug("sleeping " + std::to_string(cfg.pollIntervalSeconds) + "s");
         sleepInterruptible(cfg.pollIntervalSeconds);
      }
      while (g_running);
   }
   catch (const std::exception &ex)
   {
      log.error(std::string("fatal: ") + ex.what());
      rc = 2;
   }
   Aws::ShutdownAPI(options);

   log.info("MT4 plugin auto-installer stopped");
   return rc;
}
