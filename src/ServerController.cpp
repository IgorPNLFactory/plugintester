#include "ServerController.h"
#include "Logger.h"

#include <utility>

#if defined(_WIN32)
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>

namespace
{
   std::string lastErrorText()
   {
      DWORD err = GetLastError();
      if (err == 0)
         return "no error";
      LPSTR buf = nullptr;
      DWORD len = FormatMessageA(
         FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
         nullptr, err, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
         reinterpret_cast<LPSTR>(&buf), 0, nullptr);
      std::string msg = (len && buf) ? std::string(buf, len) : "error";
      if (buf) LocalFree(buf);
      // trim trailing CR/LF
      while (!msg.empty() && (msg.back() == '\n' || msg.back() == '\r'))
         msg.pop_back();
      return "(" + std::to_string(err) + ") " + msg;
   }

   // RAII wrapper for service/manager handles.
   struct ScHandle
   {
      SC_HANDLE h = nullptr;
      ScHandle() = default;
      explicit ScHandle(SC_HANDLE handle) : h(handle) {}
      ~ScHandle() { if (h) CloseServiceHandle(h); }
      ScHandle(const ScHandle &) = delete;
      ScHandle &operator=(const ScHandle &) = delete;
      explicit operator bool() const { return h != nullptr; }
   };

   bool queryState(SC_HANDLE svc, DWORD &state, std::string &errorOut)
   {
      SERVICE_STATUS_PROCESS ssp{};
      DWORD needed = 0;
      if (!QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO,
                                reinterpret_cast<LPBYTE>(&ssp), sizeof(ssp), &needed))
      {
         errorOut = "QueryServiceStatusEx failed: " + lastErrorText();
         return false;
      }
      state = ssp.dwCurrentState;
      return true;
   }
}
#endif // _WIN32

ServerController::ServerController(std::string serviceName)
   : m_serviceName(std::move(serviceName))
{
}

#if defined(_WIN32)

bool ServerController::stop(std::string &errorOut, unsigned timeoutMs)
{
   ScHandle scm(OpenSCManagerA(nullptr, nullptr, SC_MANAGER_CONNECT));
   if (!scm)
   {
      errorOut = "OpenSCManager failed (run as Administrator?): " + lastErrorText();
      return false;
   }

   ScHandle svc(OpenServiceA(scm.h, m_serviceName.c_str(),
                             SERVICE_STOP | SERVICE_QUERY_STATUS));
   if (!svc)
   {
      errorOut = "OpenService('" + m_serviceName + "') failed: " + lastErrorText();
      return false;
   }

   DWORD state = 0;
   if (!queryState(svc.h, state, errorOut))
      return false;
   if (state == SERVICE_STOPPED)
   {
      Logger::instance().info("service '" + m_serviceName + "' already stopped");
      return true;
   }

   SERVICE_STATUS status{};
   if (state != SERVICE_STOP_PENDING)
   {
      if (!ControlService(svc.h, SERVICE_CONTROL_STOP, &status))
      {
         errorOut = "ControlService(STOP) failed: " + lastErrorText();
         return false;
      }
      Logger::instance().info("stopping service '" + m_serviceName + "'...");
   }

   DWORD waited = 0;
   const DWORD step = 500;
   while (waited < timeoutMs)
   {
      if (!queryState(svc.h, state, errorOut))
         return false;
      if (state == SERVICE_STOPPED)
      {
         Logger::instance().info("service '" + m_serviceName + "' stopped");
         return true;
      }
      Sleep(step);
      waited += step;
   }

   errorOut = "timed out waiting for service to stop";
   return false;
}

bool ServerController::start(std::string &errorOut, unsigned timeoutMs)
{
   ScHandle scm(OpenSCManagerA(nullptr, nullptr, SC_MANAGER_CONNECT));
   if (!scm)
   {
      errorOut = "OpenSCManager failed (run as Administrator?): " + lastErrorText();
      return false;
   }

   ScHandle svc(OpenServiceA(scm.h, m_serviceName.c_str(),
                             SERVICE_START | SERVICE_QUERY_STATUS));
   if (!svc)
   {
      errorOut = "OpenService('" + m_serviceName + "') failed: " + lastErrorText();
      return false;
   }

   DWORD state = 0;
   if (!queryState(svc.h, state, errorOut))
      return false;
   if (state == SERVICE_RUNNING)
   {
      Logger::instance().info("service '" + m_serviceName + "' already running");
      return true;
   }

   if (state != SERVICE_START_PENDING)
   {
      if (!StartServiceA(svc.h, 0, nullptr))
      {
         errorOut = "StartService failed: " + lastErrorText();
         return false;
      }
      Logger::instance().info("starting service '" + m_serviceName + "'...");
   }

   DWORD waited = 0;
   const DWORD step = 500;
   while (waited < timeoutMs)
   {
      if (!queryState(svc.h, state, errorOut))
         return false;
      if (state == SERVICE_RUNNING)
      {
         Logger::instance().info("service '" + m_serviceName + "' running");
         return true;
      }
      Sleep(step);
      waited += step;
   }

   errorOut = "timed out waiting for service to start";
   return false;
}

bool ServerController::isRunning(std::string &errorOut)
{
   ScHandle scm(OpenSCManagerA(nullptr, nullptr, SC_MANAGER_CONNECT));
   if (!scm)
   {
      errorOut = "OpenSCManager failed: " + lastErrorText();
      return false;
   }
   ScHandle svc(OpenServiceA(scm.h, m_serviceName.c_str(), SERVICE_QUERY_STATUS));
   if (!svc)
   {
      errorOut = "OpenService('" + m_serviceName + "') failed: " + lastErrorText();
      return false;
   }
   DWORD state = 0;
   if (!queryState(svc.h, state, errorOut))
      return false;
   return state == SERVICE_RUNNING;
}

#else // !_WIN32 -- non-Windows stubs so the project still compiles for dev

bool ServerController::stop(std::string &errorOut, unsigned)
{
   errorOut = "service control is only available on Windows";
   return false;
}
bool ServerController::start(std::string &errorOut, unsigned)
{
   errorOut = "service control is only available on Windows";
   return false;
}
bool ServerController::isRunning(std::string &errorOut)
{
   errorOut = "service control is only available on Windows";
   return false;
}

#endif // _WIN32
