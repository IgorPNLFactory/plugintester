#include "S3Watcher.h"
#include "Logger.h"

#include <aws/core/Aws.h>
#include <aws/core/client/ClientConfiguration.h>
#include <aws/core/auth/AWSAuthSigner.h>
#include <aws/s3/S3Client.h>
#include <aws/s3/model/ListObjectsV2Request.h>
#include <aws/s3/model/GetObjectRequest.h>

#include <fstream>
#include <algorithm>
#include <cctype>
#include <utility>

namespace
{
   bool endsWithCI(const std::string &s, const std::string &suffix)
   {
      if (s.size() < suffix.size())
         return false;
      return std::equal(suffix.rbegin(), suffix.rend(), s.rbegin(),
                        [](char a, char b)
                        {
                           return std::tolower(static_cast<unsigned char>(a)) ==
                                  std::tolower(static_cast<unsigned char>(b));
                        });
   }

   std::string stripQuotes(std::string s)
   {
      if (s.size() >= 2 && s.front() == '"' && s.back() == '"')
         s = s.substr(1, s.size() - 2);
      return s;
   }
}

S3Watcher::S3Watcher(std::string region,
                     std::string endpoint,
                     std::string bucket,
                     std::string prefix)
   : m_bucket(std::move(bucket))
   , m_prefix(std::move(prefix))
{
   Aws::Client::ClientConfiguration cfg;
   if (!region.empty())
      cfg.region = region;

   bool useVirtualAddressing = true;
   if (!endpoint.empty())
   {
      // Custom endpoint (MinIO / LocalStack) needs path-style addressing.
      cfg.endpointOverride   = endpoint;
      useVirtualAddressing   = false;
   }

   m_client = std::make_shared<Aws::S3::S3Client>(
      cfg,
      Aws::Client::AWSAuthV4Signer::PayloadSigningPolicy::Never,
      useVirtualAddressing);
}

S3Watcher::~S3Watcher() = default;

bool S3Watcher::listPlugins(std::vector<ObjectInfo> &out, std::string &errorOut)
{
   out.clear();

   Aws::String continuation;
   do
   {
      Aws::S3::Model::ListObjectsV2Request req;
      req.SetBucket(m_bucket);
      if (!m_prefix.empty())
         req.SetPrefix(m_prefix);
      if (!continuation.empty())
         req.SetContinuationToken(continuation);

      auto outcome = m_client->ListObjectsV2(req);
      if (!outcome.IsSuccess())
      {
         errorOut = "ListObjectsV2 failed: " +
                    outcome.GetError().GetExceptionName() + " - " +
                    outcome.GetError().GetMessage();
         return false;
      }

      const auto &result = outcome.GetResult();
      for (const auto &obj : result.GetContents())
      {
         std::string key = obj.GetKey();
         if (!endsWithCI(key, ".dll"))
            continue; // only plugin DLLs

         ObjectInfo info;
         info.key  = key;
         info.etag = stripQuotes(obj.GetETag());
         info.size = static_cast<long long>(obj.GetSize());
         out.push_back(std::move(info));
      }

      continuation = result.GetIsTruncated() ? result.GetNextContinuationToken() : "";
   }
   while (!continuation.empty());

   return true;
}

bool S3Watcher::download(const std::string &key, const std::string &localPath, std::string &errorOut)
{
   Aws::S3::Model::GetObjectRequest req;
   req.SetBucket(m_bucket);
   req.SetKey(key);

   auto outcome = m_client->GetObject(req);
   if (!outcome.IsSuccess())
   {
      errorOut = "GetObject failed: " +
                 outcome.GetError().GetExceptionName() + " - " +
                 outcome.GetError().GetMessage();
      return false;
   }

   std::ofstream file(localPath, std::ios::binary | std::ios::trunc);
   if (!file.is_open())
   {
      errorOut = "cannot open local file for write: " + localPath;
      return false;
   }

   file << outcome.GetResult().GetBody().rdbuf();
   if (!file.good())
   {
      errorOut = "failed while writing: " + localPath;
      return false;
   }
   return true;
}
