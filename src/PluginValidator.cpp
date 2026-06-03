#include "PluginValidator.h"

#include <fstream>
#include <cstdint>
#include <cstdio>
#include <algorithm>

namespace
{
   // Minimal PE constants (independent of <windows.h>).
   constexpr uint16_t DOS_MAGIC          = 0x5A4D;     // "MZ"
   constexpr uint32_t PE_SIGNATURE       = 0x00004550; // "PE\0\0"
   constexpr uint16_t MACHINE_I386       = 0x014C;
   constexpr uint16_t MACHINE_AMD64      = 0x8664;
   constexpr uint16_t MACHINE_ARM64      = 0xAA64;
   constexpr uint16_t OPT_MAGIC_PE32     = 0x010B;
   constexpr uint16_t OPT_MAGIC_PE32PLUS = 0x020B;
   constexpr uint16_t CHARACTERISTIC_DLL = 0x2000;

   // Little-endian readers with bounds checking. Return false if out of range.
   bool rd16(const std::vector<uint8_t> &b, size_t off, uint16_t &out)
   {
      if (off + 2 > b.size()) return false;
      out = static_cast<uint16_t>(b[off] | (b[off + 1] << 8));
      return true;
   }
   bool rd32(const std::vector<uint8_t> &b, size_t off, uint32_t &out)
   {
      if (off + 4 > b.size()) return false;
      out = static_cast<uint32_t>(b[off]) | (static_cast<uint32_t>(b[off + 1]) << 8) |
            (static_cast<uint32_t>(b[off + 2]) << 16) | (static_cast<uint32_t>(b[off + 3]) << 24);
      return true;
   }

   std::string machineName(uint16_t m)
   {
      switch (m)
      {
         case MACHINE_I386:  return "i386";
         case MACHINE_AMD64: return "amd64";
         case MACHINE_ARM64: return "arm64";
         default:
         {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "0x%04X", m);
            return buf;
         }
      }
   }

   // Convert an RVA to a file offset using the section table.
   bool rvaToOffset(const std::vector<uint8_t> &b, size_t sectionTable,
                    uint16_t numSections, uint32_t rva, size_t &fileOff)
   {
      for (uint16_t i = 0; i < numSections; ++i)
      {
         size_t sec = sectionTable + static_cast<size_t>(i) * 40;
         uint32_t vsize = 0, vaddr = 0, rawSize = 0, rawPtr = 0;
         if (!rd32(b, sec + 8, vsize) || !rd32(b, sec + 12, vaddr) ||
             !rd32(b, sec + 16, rawSize) || !rd32(b, sec + 20, rawPtr))
            return false;

         uint32_t span = std::max(vsize, rawSize);
         if (rva >= vaddr && rva < vaddr + span)
         {
            fileOff = rawPtr + (rva - vaddr);
            return fileOff < b.size();
         }
      }
      return false;
   }
}

const std::vector<std::string> &PluginValidator::requiredExports()
{
   // MtSrvAbout describes the plugin; MtSrvStartup is the entry the server
   // calls to hand over its interface. Both are mandatory for a usable plugin.
   static const std::vector<std::string> req = { "MtSrvAbout", "MtSrvStartup" };
   return req;
}

PluginValidator::Result PluginValidator::validate(const std::string &dllPath)
{
   Result r;

   std::ifstream in(dllPath, std::ios::binary | std::ios::ate);
   if (!in.is_open())
   {
      r.error = "cannot open file: " + dllPath;
      return r;
   }

   std::streamsize size = in.tellg();
   if (size <= 0 || size > (256 * 1024 * 1024))
   {
      r.error = "unexpected file size";
      return r;
   }
   in.seekg(0, std::ios::beg);

   std::vector<uint8_t> b(static_cast<size_t>(size));
   if (!in.read(reinterpret_cast<char *>(b.data()), size))
   {
      r.error = "failed to read file";
      return r;
   }

   uint16_t dosMagic = 0;
   if (!rd16(b, 0, dosMagic) || dosMagic != DOS_MAGIC)
   {
      r.error = "not a PE/DOS image (missing MZ)";
      return r;
   }

   uint32_t peOff = 0;
   if (!rd32(b, 0x3C, peOff))
   {
      r.error = "truncated DOS header";
      return r;
   }

   uint32_t peSig = 0;
   if (!rd32(b, peOff, peSig) || peSig != PE_SIGNATURE)
   {
      r.error = "missing PE signature";
      return r;
   }

   // IMAGE_FILE_HEADER begins right after the 4-byte signature.
   size_t fileHeader = peOff + 4;
   uint16_t machine = 0, numSections = 0, optSize = 0, characteristics = 0;
   if (!rd16(b, fileHeader + 0, machine) ||
       !rd16(b, fileHeader + 2, numSections) ||
       !rd16(b, fileHeader + 16, optSize) ||
       !rd16(b, fileHeader + 18, characteristics))
   {
      r.error = "truncated file header";
      return r;
   }

   r.readable = true;
   r.machine  = machineName(machine);
   r.isX86    = (machine == MACHINE_I386);
   r.isDll    = (characteristics & CHARACTERISTIC_DLL) != 0;

   // Optional header -> locate the export data directory.
   size_t optHeader = fileHeader + 20;
   uint16_t optMagic = 0;
   if (!rd16(b, optHeader, optMagic))
   {
      r.error = "truncated optional header";
      return r;
   }

   size_t dataDirOff;
   if (optMagic == OPT_MAGIC_PE32)        dataDirOff = optHeader + 96;
   else if (optMagic == OPT_MAGIC_PE32PLUS) dataDirOff = optHeader + 112;
   else { r.error = "unknown optional header magic"; return r; }

   uint32_t exportRva = 0, exportSize = 0;
   if (!rd32(b, dataDirOff + 0, exportRva) || !rd32(b, dataDirOff + 4, exportSize))
   {
      r.error = "truncated data directory";
      return r;
   }

   size_t sectionTable = optHeader + optSize;

   // No export directory at all -> no exported functions.
   if (exportRva != 0 && exportSize != 0)
   {
      size_t expOff = 0;
      if (rvaToOffset(b, sectionTable, numSections, exportRva, expOff))
      {
         uint32_t numberOfNames = 0, addressOfNamesRva = 0;
         if (rd32(b, expOff + 24, numberOfNames) &&
             rd32(b, expOff + 32, addressOfNamesRva))
         {
            size_t namesOff = 0;
            if (rvaToOffset(b, sectionTable, numSections, addressOfNamesRva, namesOff))
            {
               for (uint32_t i = 0; i < numberOfNames && i < 65535; ++i)
               {
                  uint32_t nameRva = 0;
                  if (!rd32(b, namesOff + static_cast<size_t>(i) * 4, nameRva))
                     break;
                  size_t strOff = 0;
                  if (!rvaToOffset(b, sectionTable, numSections, nameRva, strOff))
                     continue;

                  std::string name;
                  while (strOff < b.size() && b[strOff] != 0)
                     name.push_back(static_cast<char>(b[strOff++]));
                  if (!name.empty())
                     r.exports.push_back(name);
               }
            }
         }
      }
   }

   // Check required exports (allow MSVC's decorated "_Name@N" forms too).
   for (const auto &req : requiredExports())
   {
      bool found = false;
      for (const auto &e : r.exports)
      {
         if (e == req)                                   { found = true; break; }
         if (e.size() > req.size() + 1 && e[0] == '_' &&
             e.compare(1, req.size(), req) == 0 &&
             e[req.size() + 1] == '@')                    { found = true; break; }
      }
      if (!found)
         r.missingExports.push_back(req);
   }
   r.hasRequiredExports = r.missingExports.empty();

   return r;
}
