#ifndef PLUGINTESTER_STATESTORE_H
#define PLUGINTESTER_STATESTORE_H

#include <string>
#include <unordered_map>

// Persists which S3 objects have already been installed so the poll loop does
// not reinstall an unchanged plugin on every cycle. Keyed by S3 object key;
// the stored value is the object's ETag (changes whenever the content changes).
class StateStore
{
public:
   explicit StateStore(std::string path);

   // Load existing state from disk. Missing file is treated as empty state.
   void load();

   // Returns true if this key was already installed with the same ETag.
   bool isInstalled(const std::string &key, const std::string &etag) const;

   // Record a successful install and persist immediately.
   void markInstalled(const std::string &key, const std::string &etag);

private:
   void save() const;

   std::string                                  m_path;
   std::unordered_map<std::string, std::string> m_installed; // key -> etag
};

#endif // PLUGINTESTER_STATESTORE_H
