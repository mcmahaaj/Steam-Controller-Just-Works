# Code signing policy

**Status: planned. Releases are not signed yet.** This is the policy that will apply once signing is set up.

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).

## What gets signed
Only files built from this repository by GitHub Actions (`.github/workflows/release.yml`):
`SCJustWorks.exe` and `SCJustWorks-Setup.exe`. Third-party files we bundle unmodified
(`SDL3.dll`, `ViGEmBus_Setup.exe`) are not signed by us; ViGEmBus ships signed by its authors.

## Team roles
- Committers and reviewers: [mcmahaaj](https://github.com/mcmahaaj)
- Approvers (every release is approved by hand before signing): [mcmahaaj](https://github.com/mcmahaaj)

All team members use multi-factor authentication on GitHub.

## Privacy policy
This program will not transfer any information to other networked systems unless specifically
requested by the user or the person installing or operating it, with one exception:
it checks `https://api.github.com/repos/mcmahaaj/Steam-Controller-Just-Works/releases/latest`
every few hours and downloads new versions of itself from GitHub Releases. That request contains
no personal information. You can see it in the log (`%LOCALAPPDATA%\SCJustWorks\log.txt`).

## System changes
The installer installs the app for the current user, adds it to "Start with Windows",
and installs the ViGEmBus virtual controller driver (asks for permission first).
Everything except the shared ViGEmBus driver is removed by the uninstaller
(Settings > Apps > Steam Controller Just Works > Uninstall).
