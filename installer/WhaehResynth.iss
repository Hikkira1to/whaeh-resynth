; Whaeh Resynth installer (Inno Setup 6.3+)
; Called by the GitHub workflow:  ISCC.exe /DAppVersion=1.0.0 /DBuildDir=<path to ...artefacts\Release> WhaehResynth.iss

#define AppName "Whaeh Resynth"
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\build\WhaehResynth_artefacts\Release"
#endif

[Setup]
AppId={{B7C3E1A4-5D2F-4E8A-9C61-0F3A7D2B8E15}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Whaeh
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\Whaeh\Resynth
DisableDirPage=yes
DisableProgramGroupPage=yes
DefaultGroupName=Whaeh
PrivilegesRequired=admin
MinVersion=10.0
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
WizardImageFile=assets\wizard_164.bmp,assets\wizard_328.bmp
WizardSmallImageFile=assets\small_55.bmp,assets\small_110.bmp
SetupIconFile=assets\icon.ico
UninstallDisplayIcon={app}\unins000.exe
OutputDir=output
OutputBaseFilename=Whaeh-Resynth-Setup-{#AppVersion}
Compression=lzma2/ultra64
SolidCompression=yes
CloseApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
WelcomeLabel1=whaeh resynth
WelcomeLabel2=Feed it a sample, get a wavetable synth.%n%nThis will install the VST3 plugin so FL Studio (and any other DAW) can find it.%n%nClose your DAW before continuing.
FinishedHeadingLabel=Done. Go make noise.
FinishedLabel=Whaeh Resynth is installed.%n%nIn FL Studio:%n  1. Options > Manage plugins%n  2. Click "Find installed plugins"%n  3. Add > Whaeh Resynth (under Generators)%n%nDrop a .wav or .mp3 on OSC A and play.

[Components]
Name: "vst3"; Description: "VST3 plugin (FL Studio, Ableton, Reaper...)"; Types: full compact custom; Flags: fixed
Name: "standalone"; Description: "Standalone app (play it without a DAW)"; Types: full

[Files]
; VST3 on Windows is a folder bundle, copy it whole into the shared VST3 folder.
Source: "{#BuildDir}\VST3\Whaeh Resynth.vst3\*"; DestDir: "{commoncf64}\VST3\Whaeh Resynth.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3
Source: "{#BuildDir}\Standalone\Whaeh Resynth.exe"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone

[Icons]
Name: "{autoprograms}\Whaeh\Whaeh Resynth"; Filename: "{app}\Whaeh Resynth.exe"; Components: standalone
Name: "{autoprograms}\Whaeh\Uninstall Whaeh Resynth"; Filename: "{uninstallexe}"
