#ifndef PLUGINTESTER_PLUGINVALIDATOR_H
#define PLUGINTESTER_PLUGINVALIDATOR_H

#include <string>
#include <vector>

// Validates an MT4 server plugin DLL by parsing its PE headers and export
// table directly from disk. It never calls LoadLibrary, so it does not execute
// the DLL's DllMain and works regardless of the tool's own bitness.
class PluginValidator
{
public:
   struct Result
   {
      bool                     readable     = false; // file parsed as a PE image
      bool                     isDll        = false; // has IMAGE_FILE_DLL characteristic
      bool                     isX86        = false; // machine == i386 (required by MT4 server)
      std::string              machine;              // "i386", "amd64", "0x...."
      std::vector<std::string> exports;              // exported function names
      bool                     hasRequiredExports = false;
      std::vector<std::string> missingExports;       // required exports that were absent
      std::string              error;                // populated when readable == false

      bool ok() const { return readable && isDll && hasRequiredExports; }
   };

   // The exports a DLL must provide to be considered a loadable MT4 plugin.
   static const std::vector<std::string> &requiredExports();

   // Parse the given .dll file. requireX86 only affects ok()-style decisions in
   // callers; this method always reports the detected machine type.
   static Result validate(const std::string &dllPath);
};

#endif // PLUGINTESTER_PLUGINVALIDATOR_H
