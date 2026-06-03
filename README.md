# MT4 Plugin Auto-Installer

A Windows service-grade tool that watches an **S3 bucket** for MetaTrader 4
**server plugin** DLLs and automatically installs them into a locally-running
MT4 server.

```
   user uploads plugin.dll  ->  S3 bucket/prefix
                                     |
                                     v   (poll every N seconds)
                              plugintester.exe   (this tool, on the MT4 box)
                                     |
            +------------------------+-------------------------+
            | 1. download            | 2. validate (PE parse)  |
            | 3. stop MT4 service    | 4. copy into plugins\   |
            | 5. register in config  | 6. start MT4 service    |
            +----------------------------------------------------+
```

## How it works

1. **Poll** – every `poll_interval_seconds`, list objects under `s3://bucket/prefix`
   ending in `.dll`.
2. **Skip known** – a state file (`installed.tsv` in `work_dir`) records each
   object's key + ETag, so unchanged plugins are not reinstalled.
3. **Download** – new/changed objects are downloaded to `work_dir`.
4. **Validate** – the DLL's **PE headers and export table are parsed directly
   from disk** (see `PluginValidator`). The tool checks the file is a DLL, is
   **i386 (x86)** as MT4 requires, and exports the required plugin entry points
   (`MtSrvAbout`, `MtSrvStartup`). The DLL is **never loaded/executed**, so a
   malicious or broken plugin cannot run code in the installer, and the
   installer's own bitness does not have to match the plugin's.
5. **Install** – the MT4 Windows service is stopped (so the old DLL is
   unlocked), every staged plugin is copied into `plugins_dir`, optionally
   registered in a config file, and the service is started again.

## Requirements

- Windows, running on the **same machine** as the MT4 server.
- Run the tool **as Administrator** (required to control the Windows service).
- [AWS SDK for C++](https://github.com/aws/aws-sdk-cpp) with the `s3` component.
- CMake 3.16+ and a C++17 compiler (MSVC recommended).

## Build

The simplest way to get the AWS SDK is [vcpkg](https://github.com/microsoft/vcpkg):

```powershell
vcpkg install aws-sdk-cpp[s3]:x64-windows
```

Then configure & build (also works directly from CLion – just point the
toolchain at the vcpkg file):

```powershell
cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake
cmake --build build --config Release
```

> The installer can be built as **x64**. The plugins it deploys must still be
> **x86** – that is enforced at runtime by the validator.

## Configure

Copy `config.example.ini` to `config.ini` and edit it. Key fields:

| Section       | Key                     | Meaning                                                        |
|---------------|-------------------------|----------------------------------------------------------------|
| `s3`          | `bucket` / `prefix`     | Where plugins are uploaded.                                    |
| `s3`          | `region` / `endpoint`   | AWS region; optional custom endpoint (MinIO/LocalStack).       |
| `mt4`         | `plugins_dir`           | MT4 server `plugins\` folder.                                  |
| `mt4`         | `service_name`          | Windows service name of the MT4 server.                        |
| `mt4`         | `config_path`           | Optional file to register the plugin in (empty = copy only).   |
| `installer`   | `poll_interval_seconds` | How often to check S3.                                         |
| `installer`   | `require_x86`           | Reject non-32-bit DLLs (keep `true`).                          |
| `installer`   | `restart_service`       | Stop/start the service around the copy.                        |
| `installer`   | `dry_run`               | Validate + log only; no copy, no restart.                     |

**Credentials are never stored in the config.** The AWS SDK resolves them from
environment variables, the shared `~/.aws` profile, or an attached IAM role.
Give the tool a least-privilege, read-only policy on the bucket.

## Run

```powershell
# one-off cycle (great for testing)
.\plugintester.exe --config config.ini --once

# continuous polling
.\plugintester.exe --config config.ini
```

Stop with `Ctrl+C` (it shuts down cleanly). To run unattended, register
`plugintester.exe` itself as a Windows service (e.g. with `sc create` or NSSM).

## Important notes / limitations

- **Plugin registration format.** Stock MT4 stores its plugin settings in the
  server's own configuration, managed through the MT4 Administrator. This tool's
  `config_path` / `config_entry_template` mechanism is a **generic text
  appender** (idempotent on the DLL filename). Point it at the file your build
  actually reads, and adjust the template to that file's format. If you leave
  `config_path` empty, the tool only drops the DLL into `plugins_dir` and relies
  on the server to pick it up.
- **`MT4ServerAPI.h` is not included.** The official MetaQuotes SDK is
  proprietary. This tool does not need it: it validates plugins by parsing the
  PE export table, not by compiling against the SDK.
- **Safety.** The installer never executes uploaded DLLs. Still, only allow
  trusted users to write to the S3 prefix – anything placed there will be
  deployed to your live server.

## Source layout

| File                       | Responsibility                                             |
|----------------------------|------------------------------------------------------------|
| `src/main.cpp`             | CLI + poll loop orchestration + graceful shutdown.         |
| `src/Config.*`             | INI config loader.                                         |
| `src/Logger.*`             | Thread-safe stdout/file logger.                            |
| `src/S3Watcher.*`          | AWS SDK: list + download plugin objects.                   |
| `src/StateStore.*`         | Persist installed key+ETag to avoid reinstalls.            |
| `src/PluginValidator.*`    | Parse PE headers/exports; verify x86 + required exports.   |
| `src/PluginInstaller.*`    | Copy DLL into `plugins\`; register in config.              |
| `src/ServerController.*`   | Stop/start the MT4 Windows service via the SCM.            |
