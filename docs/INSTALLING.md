# Installing AURUM Master

Download the installers from the repository's **Releases** page (tagged versions) or from the artifacts of the
latest **Build, test & package** workflow run (Actions tab).

## macOS (Apple Silicon and Intel, macOS 10.13+)

1. Open `AURUM-Master-<version>-macOS.dmg`.
2. Double-click **AURUM Master Installer.pkg**. It installs
   * the application to `/Applications/AURUM Master.app`
   * the plug-in to `/Library/Audio/Plug-Ins/VST3/AURUM Master.vst3`
3. Or install manually: drag the app onto *Applications* and the `.vst3` onto *VST3 Plug-Ins*.

Builds from CI are ad-hoc signed but not notarized. If macOS blocks them: right-click the app → **Open**, or
*System Settings → Privacy & Security → Open Anyway*. For the plug-in you may need
`xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/AURUM Master.vst3"`.
Rescan plug-ins in your DAW afterwards.

## Windows 10 / 11 (64-bit)

Run `AURUM-Master-<version>-Windows-x64-Setup.exe` and choose the components:
* standalone application → `C:\Program Files\VFX Audio\AURUM Master\AURUM Master.exe` (Start menu shortcut)
* VST3 plug-in → `C:\Program Files\Common Files\VST3\AURUM Master.vst3`

SmartScreen may warn about an unsigned installer (*More info → Run anyway*). Uninstall from *Apps & features*.

## Using it in a DAW

Insert AURUM Master as the **last** plug-in on the master bus (after EQ/other dynamics). The plug-in reports its
latency (≈ 10–13 ms depending on the sample rate) so the host compensates automatically. Disable Constant Gain,
Difference and Solo before bouncing, and use its dither only if nothing after it changes the audio.
