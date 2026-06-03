#include "Logger.h"

#include <iostream>
#include <chrono>
#include <ctime>
#include <cstdio>

Logger &Logger::instance()
{
   static Logger inst;
   return inst;
}

void Logger::setLogFile(const std::string &path)
{
   std::lock_guard<std::mutex> lock(m_mutex);
   m_file.open(path, std::ios::out | std::ios::app);
   if (!m_file.is_open())
      std::cerr << "[logger] failed to open log file: " << path << std::endl;
}

const char *Logger::levelName(Level level)
{
   switch (level)
   {
      case Level::Debug: return "DEBUG";
      case Level::Info:  return "INFO ";
      case Level::Warn:  return "WARN ";
      case Level::Error: return "ERROR";
   }
   return "?????";
}

std::string Logger::timestamp()
{
   using namespace std::chrono;
   auto now   = system_clock::now();
   auto t     = system_clock::to_time_t(now);
   auto ms    = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;

   std::tm tm{};
#if defined(_WIN32)
   localtime_s(&tm, &t);
#else
   localtime_r(&t, &tm);
#endif

   char buf[32];
   std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d.%03d",
                 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                 tm.tm_hour, tm.tm_min, tm.tm_sec, static_cast<int>(ms.count()));
   return buf;
}

void Logger::log(Level level, const std::string &msg)
{
   if (level < m_minLevel)
      return;

   std::string line = "[" + timestamp() + "] [" + levelName(level) + "] " + msg;

   std::lock_guard<std::mutex> lock(m_mutex);
   if (level == Level::Error)
      std::cerr << line << std::endl;
   else
      std::cout << line << std::endl;

   if (m_file.is_open())
      m_file << line << std::endl;
}
