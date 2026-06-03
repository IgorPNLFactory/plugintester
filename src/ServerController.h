#ifndef PLUGINTESTER_SERVERCONTROLLER_H
#define PLUGINTESTER_SERVERCONTROLLER_H

#include <string>

// Controls the MT4 server Windows service via the Service Control Manager.
// Used to stop the server before swapping a plugin DLL (the running server
// keeps the DLL locked) and to start it again afterwards.
class ServerController
{
public:
   explicit ServerController(std::string serviceName);

   // Stop the service and wait until it reaches STOPPED (up to timeoutMs).
   bool stop(std::string &errorOut, unsigned timeoutMs = 60000);

   // Start the service and wait until it reaches RUNNING (up to timeoutMs).
   bool start(std::string &errorOut, unsigned timeoutMs = 60000);

   // True if the service is currently RUNNING.
   bool isRunning(std::string &errorOut);

   // Convenience: stop, run the supplied action, then start again. The action
   // returns false to signal failure (the service is still restarted).
   template <typename Fn>
   bool withServiceStopped(Fn action, std::string &errorOut)
   {
      if (!stop(errorOut))
         return false;
      bool actionOk = action();
      std::string startErr;
      bool startedOk = start(startErr);
      if (!startedOk)
      {
         errorOut = actionOk ? startErr : (errorOut + "; also: " + startErr);
         return false;
      }
      return actionOk;
   }

private:
   std::string m_serviceName;
};

#endif // PLUGINTESTER_SERVERCONTROLLER_H
