# Plan: automatic builds on GitHub, then free code signing

Goal: the "Windows protected your PC" warning goes away over time, because every
installer is built by GitHub from the public code and signed for free by the
SignPath Foundation. Along the way, releases stop depending on one PC.

Each step ends with something you can check. Nothing here changes how BandSketch
itself works.

## What GitHub needs to build BandSketch

| Piece | Where it comes from on GitHub's computer |
|---|---|
| Visual Studio C++ compiler, CMake | Already on GitHub's Windows machines |
| JUCE 9.0.7 | Downloaded from JUCE's GitHub, same version as this PC (`C:\dev\JUCE`) |
| sfizz (commit `c39a614`, develop branch) | Downloaded from sfizz's GitHub, same commit as `C:\dev\sfizz` |
| sfizz's helper libraries | Downloaded by sfizz itself while building, as on this PC |
| ASIO headers | Come with JUCE |
| Inno Setup | Installed during the build (it may already be there) |
| The piano (103 MB) and Acoustic Kit (162 MB) samples | **Not in the repo.** Put once in a "sounds" release on GitHub (step 1) |

## Steps

### 1. A home for the sound samples
- Zip the LivingRoom Upright piano and the Acoustic Kit, each with its licence
  files, into `BandSketch-sounds-1.zip` (both licences allow sharing with credit).
- Publish it as a GitHub release called `sounds-1`, ticked as **pre-release**, so it
  never becomes "latest" (the website's Download button points at the latest release).
- **Check:** the zip downloads from the release page.

### 2. Make `build-installer.ps1` work in both places
- Let it take the sounds folder and JUCE/sfizz folders as options, with today's
  paths as the defaults, so running it on this PC works exactly as now.
- **Check:** build the 1.9.0 installer on this PC as usual; it's the same as before.

### 3. The automatic build (GitHub Actions)
- A new file `.github/workflows/build.yml`. It runs when you push a version tag
  (`v1.10`…) or click **Run workflow** on the Actions tab:
  1. get BandSketch, JUCE and sfizz (pinned versions)
  2. Release build (about 15–25 minutes on GitHub's computers; free for public repos)
  3. run the check tools that don't need a sound card (DrumsCheck, PitchCheck, TunerCheck, ExportCheck, TakesCheck)
  4. download the sounds zip and make the installer
  5. attach the installer to the run, and for a tag, to a **draft** release that you publish yourself
- **Check:** install the installer GitHub made on this PC: it starts, the piano and
  Acoustic Kit play, a song opens.

### 4. Apply to the SignPath Foundation
- Requirements: open-source licence (AGPLv3 qualifies), public repo, earlier releases,
  builds on GitHub Actions (step 3), and **two-factor sign-in** on GitHub for everyone
  who can change the repo.
- Add a short **code signing policy** page to the website (who can release, that
  builds come from the public code) and the credit line SignPath asks for:
  "Free code signing provided by SignPath.io, certificate by SignPath Foundation".
- Apply on signpath.org. They review projects by hand, which can take a while.

### 5. Signing in the automatic build (after approval)
- Add SignPath's GitHub step to `build.yml`: sign `BandSketch.exe`, build the
  installer around it, then sign the installer. The SignPath token is stored as a
  GitHub secret, never in the code.
- **Check:** right-click the installer › Properties › Digital Signatures shows the signature.

### 6. Afterwards
- Update the winget listing to the first signed version.
- Change the website's "Windows protected your PC" tip once the warning has stopped appearing.

## Good to know
- The signature says **SignPath Foundation**, not BandSketch. That's how their free
  certificates work.
- Signing doesn't remove the warning on day one: Windows builds trust in a signed
  file as people download and run it. Unsigned files never get there.
- Releases change a little: instead of building on this PC, you push the tag, wait
  for the build, check the draft release and click **Publish**.
