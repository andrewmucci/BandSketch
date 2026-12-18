# winget

These files list BandSketch in winget, the Windows package manager, so anyone can run:

```
winget install BandSketch
```

Each version has a folder (`1.9.0/`) with three manifest files. They're submitted to
Microsoft's list at https://github.com/microsoft/winget-pkgs, which checks and tests the
installer before it goes live.

## First time

```
winget install Microsoft.WingetCreate
wingetcreate submit "C:\dev\BandSketch\Installer\winget\1.9.0"
```

`wingetcreate` asks you to sign in to GitHub in the browser, then opens the pull request for you.

## Each new release (once the first one is accepted)

After publishing the GitHub release, run (with the new version and file name):

```
wingetcreate update andrewmucci.BandSketch --version 1.10.0 --urls "https://github.com/andrewmucci/BandSketch/releases/download/v1.10/BandSketch-1.10.0-Setup.exe|user" "https://github.com/andrewmucci/BandSketch/releases/download/v1.10/BandSketch-1.10.0-Setup.exe|machine" --submit
```

It downloads the installer, works out its checksum, and opens the pull request.
(The `|user` / `|machine` endings match the two entries in the installer file. If wingetcreate
doesn't accept them, copy the last version's folder, change the version, URLs, date and
checksum by hand, and run `wingetcreate submit` on the new folder instead.)
