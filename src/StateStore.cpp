#include "StateStore.h"
#include "Logger.h"

#include <fstream>
#include <sstream>
#include <utility>

StateStore::StateStore(std::string path)
   : m_path(std::move(path))
{
}

void StateStore::load()
{
   m_installed.clear();

   std::ifstream in(m_path);
   if (!in.is_open())
      return; // first run

   std::string line;
   while (std::getline(in, line))
   {
      if (line.empty())
         continue;
      // Format: <etag>\t<key>  (key may contain spaces, etag never does)
      auto tab = line.find('\t');
      if (tab == std::string::npos)
         continue;
      std::string etag = line.substr(0, tab);
      std::string key  = line.substr(tab + 1);
      if (!key.empty())
         m_installed[key] = etag;
   }

   Logger::instance().info("state: loaded " + std::to_string(m_installed.size()) +
                           " installed record(s) from " + m_path);
}

bool StateStore::isInstalled(const std::string &key, const std::string &etag) const
{
   auto it = m_installed.find(key);
   return it != m_installed.end() && it->second == etag;
}

void StateStore::markInstalled(const std::string &key, const std::string &etag)
{
   m_installed[key] = etag;
   save();
}

void StateStore::save() const
{
   std::ofstream out(m_path, std::ios::out | std::ios::trunc);
   if (!out.is_open())
   {
      Logger::instance().error("state: cannot write state file: " + m_path);
      return;
   }
   for (const auto &kv : m_installed)
      out << kv.second << '\t' << kv.first << '\n';
}
