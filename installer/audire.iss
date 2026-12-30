; Instalador do Audire para Windows (Inno Setup 6).
; O GitHub Actions passa /DVersao=... e /DOrigem=... (pasta com Audire.vst3).
#ifndef Versao
  #define Versao "0.0.0"
#endif
#ifndef Origem
  #define Origem "..\pronto"
#endif

[Setup]
AppId={{7B0B6C52-6E0E-4B0B-9C55-0E7A1D2F4A61}
AppName=Audire
AppVersion={#Versao}
AppVerName=Audire {#Versao}
AppPublisher=gxs
AppPublisherURL=https://github.com/gxs-dsp/audire
AppSupportURL=https://github.com/gxs-dsp/audire/issues
VersionInfoVersion={#Versao}
DefaultDirName={autopf}\gxs\Audire
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableWelcomePage=no
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern dark
WizardImageFile=lateral.bmp
WizardSmallImageFile=topo.bmp
SetupIconFile=audire.ico
UninstallDisplayIcon={app}\audire.ico
UninstallDisplayName=Audire
ShowLanguageDialog=auto
OutputDir=.
OutputBaseFilename=Audire-{#Versao}-Windows

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Messages]
en.FinishedLabelNoIcons=Audire is installed.%n%nOpen your DAW, rescan plugins and add Audire to the master channel.
pt.FinishedLabelNoIcons=O Audire foi instalado.%n%nAbra a sua DAW, procure plugins novos e coloque o Audire no master.

[InstallDelete]
; Tira a versao anterior inteira antes de copiar a nova.
Type: filesandordirs; Name: "{commoncf64}\VST3\Audire.vst3"

[Files]
Source: "{#Origem}\Audire.vst3\*"; DestDir: "{commoncf64}\VST3\Audire.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "audire.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Audire.vst3"
