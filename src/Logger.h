#ifndef PLUGINTESTER_LOGGER_H
#define PLUGINTESTER_LOGGER_H

#include <string>
#include <mutex>
#include <fstream>

// Minimal thread-safe logger that writes to stdout and (optionally) a file.
class Logger
{
public:
   enum class Level { Debug, Info, Warn, Error };

   static Logger &instance();

   // Open an additional log file. Safe to call once at startup.
   void setLogFile(const std::string &path);

   // Messages below this level are dropped.
   void setMinLevel(Level level) { m_minLevel = level; }

   void log(Level level, const std::string &msg);

   void debug(const std::string &msg) { log(Level::Debug, msg); }
   void info (const std::string &msg) { log(Level::Info,  msg); }
   void warn (const std::string &msg) { log(Level::Warn,  msg); }
   void error(const std::string &msg) { log(Level::Error, msg); }

private:
   Logger() = default;
   static const char *levelName(Level level);
   static std::string timestamp();

   std::mutex    m_mutex;
   std::ofstream m_file;
   Level         m_minLevel = Level::Info;
};

#endif // PLUGINTESTER_LOGGER_H
