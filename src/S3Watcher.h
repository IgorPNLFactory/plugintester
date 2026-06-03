#ifndef PLUGINTESTER_S3WATCHER_H
#define PLUGINTESTER_S3WATCHER_H

#include <string>
#include <vector>
#include <memory>

namespace Aws { namespace S3 { class S3Client; } }

// Lists and downloads plugin objects from an S3 bucket/prefix using the
// AWS SDK for C++. Credentials are resolved by the SDK's default provider
// chain (env vars, shared profile, IAM role, etc.) - this class never
// stores secrets.
class S3Watcher
{
public:
   struct ObjectInfo
   {
      std::string key;   // full object key
      std::string etag;  // content fingerprint (quotes stripped)
      long long   size = 0;
   };

   S3Watcher(std::string region,
             std::string endpoint,
             std::string bucket,
             std::string prefix);
   ~S3Watcher();

   // List objects under the configured prefix that look like plugins (.dll).
   // Returns false on an API error (errorOut populated).
   bool listPlugins(std::vector<ObjectInfo> &out, std::string &errorOut);

   // Download an object to a local path. Returns false on error.
   bool download(const std::string &key, const std::string &localPath, std::string &errorOut);

private:
   std::string                            m_bucket;
   std::string                            m_prefix;
   std::shared_ptr<Aws::S3::S3Client>     m_client;
};

#endif // PLUGINTESTER_S3WATCHER_H
