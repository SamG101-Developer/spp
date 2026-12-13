# Spp compiler

![Tests](https://img.shields.io/badge/Tests-4133-green?logo=pytest&logoColor=ffffff)
![Tests Passing](https://img.shields.io/badge/Test%20Passing-100%25%20%284133/4133%29-cactus?logo=pytest&logoColor=ffffff)
[![License](https://img.shields.io/badge/Licence-S++-orange)](https://github.com/SamG101-Developer/spp/blob/master/LICENSE.md)
[![License Commercial](https://img.shields.io/badge/Licence-S++%20Commercial-red)](https://github.com/SamG101-Developer/spp/blob/master/LICENSE_COMMERCIAL.md)
[![Quality Gate Status](https://sonarcloud.io/api/project_badges/measure?project=SamG101-Developer_spp&metric=alert_status)](https://sonarcloud.io/summary/new_code?id=SamG101-Developer_spp)
[![Coverage](https://sonarcloud.io/api/project_badges/measure?project=SamG101-Developer_spp&metric=coverage)](https://sonarcloud.io/summary/new_code?id=SamG101-Developer_spp)
[![Bugs](https://sonarcloud.io/api/project_badges/measure?project=SamG101-Developer_spp&metric=bugs)](https://sonarcloud.io/summary/new_code?id=SamG101-Developer_spp)
[![Code Smells](https://sonarcloud.io/api/project_badges/measure?project=SamG101-Developer_spp&metric=code_smells)](https://sonarcloud.io/summary/new_code?id=SamG101-Developer_spp)
[![Reliability Rating](https://sonarcloud.io/api/project_badges/measure?project=SamG101-Developer_spp&metric=reliability_rating)](https://sonarcloud.io/summary/new_code?id=SamG101-Developer_spp)
[![Security Rating](https://sonarcloud.io/api/project_badges/measure?project=SamG101-Developer_spp&metric=security_rating)](https://sonarcloud.io/summary/new_code?id=SamG101-Developer_spp)
[![Maintainability Rating](https://sonarcloud.io/api/project_badges/measure?project=SamG101-Developer_spp&metric=sqale_rating)](https://sonarcloud.io/summary/new_code?id=SamG101-Developer_spp)
[![Vulnerabilities](https://sonarcloud.io/api/project_badges/measure?project=SamG101-Developer_spp&metric=vulnerabilities)](https://sonarcloud.io/summary/new_code?id=SamG101-Developer_spp)
[![Lines of Code](https://sonarcloud.io/api/project_badges/measure?project=SamG101-Developer_spp&metric=ncloc)](https://sonarcloud.io/summary/new_code?id=SamG101-Developer_spp)

## Repositories:

- [**S++ Compiler**](https://github.com/SamG101-Developer/spp)
- [**S++ Standard Library**](https://github.com/SamG101-Developer/SPP-STL)
- [**S++ C Functions**](https://github.com/SamG101-Developer/sppc)
- [**S++ IDEA Plugin**](https://github.com/SamG101-Developer/spp-idea)

## Installing

Download your platform's zip from the latest release, unzip it, and run `spp self install`. That copies `spp` to
`~/.spp/bin` (`%LOCALAPPDATA%\spp\bin` on Windows) and adds it to your `PATH`; open a new terminal to use it. Later,
`spp self update` moves to the newest stable release (`--pre-release` takes the newest one, pre-releases included,
and `--version 1.0.0-rc.1` installs a named one) and `spp self uninstall` removes it.

### Linux

- x64:
  ```shell
  curl -fsSLO https://github.com/SamG101-Developer/spp/releases/latest/download/spp-linux-x64.zip
  unzip spp-linux-x64.zip -d spp
  ./spp/spp self install
  ```
- arm64:
  ```shell
  curl -fsSLO https://github.com/SamG101-Developer/spp/releases/latest/download/spp-linux-arm64.zip
  unzip spp-linux-arm64.zip -d spp
  ./spp/spp self install
  ```

### Windows

- x64 (PowerShell):
  ```powershell
  Invoke-WebRequest https://github.com/SamG101-Developer/spp/releases/latest/download/spp-windows-x64.zip -OutFile spp-windows-x64.zip
  Expand-Archive spp-windows-x64.zip -DestinationPath spp
  .\spp\spp.exe self install
  ```

### macOS

- Apple silicon (arm64):
  ```shell
  curl -fsSLO https://github.com/SamG101-Developer/spp/releases/latest/download/spp-macos-arm64.zip
  unzip spp-macos-arm64.zip -d spp
  ./spp/spp self install
  ```

To check that a download came from this repository's release pipeline, run
`gh attestation verify <zip> --repo SamG101-Developer/spp`.

## Licence

S++ is free to use for open source software. If the project you compile with S++ is released under an OSI-approved
open source licence, you can build and distribute it without paying anything. Personal and educational projects that
you don't sell or distribute under restrictive terms are free too. Closed source, proprietary, or commercial software,
including software built or used inside a company, needs a [**commercial licence**](LICENSE_COMMERCIAL.md). This
applies to the programs the compiler produces, even when you don't ship the compiler itself. The
[**S++ Compiler License**](LICENSE.md) is the binding text. To buy a commercial licence, contact the address in section
5 of that file.

## Licence notice (pre-release)

The S++ Compiler is in development and hasn't reached its first official release.

- The [**S++ Compiler License**](LICENSE.md), and the [**Commercial License**](LICENSE_COMMERCIAL.md), will apply
  starting with the first official release.
- Until that time, use of the compiler is at your own discretion and no license enforcement will be applied.
- By using pre-release versions, you acknowledge that features are incomplete and subject to change.
