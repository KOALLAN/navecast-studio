; Instalador do NaveCast Studio (Estúdios Nave)
; Coloca no computador o OBS Studio oficial (se faltar ou estiver antigo) e o plugin NaveCast Studio.
; Compilar: ISCC.exe instalador\navecast-studio.iss   (antes: instalador\preparar.ps1 baixa o OBS e o plugin)
; GPL-2.0 — código-fonte: https://github.com/KOALLAN/navecast-studio

#define Versao "1.0.0"
#define ObsVersao "33.0.3"
#define ObsInstalador "OBS-Studio-" + ObsVersao + "-Windows-x64-Installer.exe"

[Setup]
AppId={{3F6A2C1E-8B4D-4E7A-9C21-5D0E7B9A1F42}
AppName=NaveCast Studio
AppVersion={#Versao}
AppVerName=NaveCast Studio {#Versao}
AppPublisher=Estúdios Nave
AppPublisherURL=https://www.estudiosnave.com.br/podcastvirtual/
AppSupportURL=mailto:duvidas@estudiosnave.com.br
AppCopyright=© Estúdios Nave — GPL-2.0
VersionInfoCompany=Estudios Nave
VersionInfoDescription=Instalador do NaveCast Studio (OBS Studio + plugin)
VersionInfoProductName=NaveCast Studio
VersionInfoVersion={#Versao}
DefaultDirName={commonappdata}\obs-studio\plugins\navecast-studio
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyMemo=no
DisableWelcomePage=no
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=saida
OutputBaseFilename=NaveCast-Studio-Instalador-{#Versao}
SetupIconFile=arte\navecast.ico
UninstallDisplayIcon={app}\navecast.ico
UninstallDisplayName=NaveCast Studio (plugin do OBS)
Compression=lzma2/max
SolidCompression=no
WizardStyle=modern dark windows11 hidebevels
WizardBackColor=#07130e
WizardSizePercent=110
WizardImageFile=arte\lateral.png
WizardSmallImageFile=arte\canto.png
WizardImageStretch=yes
CloseApplications=no

[Languages]
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Messages]
pt.WelcomeLabel1=Bem-vindo ao NaveCast Studio
pt.WelcomeLabel2=Este instalador prepara o seu computador para o estúdio virtual de podcast da Estúdios Nave:%n%n• OBS Studio {#ObsVersao} (oficial, de obsproject.com), se o seu OBS faltar ou estiver mais antigo%n• Plugin NaveCast Studio: vincula o OBS ao seu estúdio, cria a fonte "Sala do podcast" e transmite para várias plataformas%n%nFeche o OBS Studio antes de continuar.
pt.FinishedHeadingLabel=Tudo pronto!
pt.FinishedLabel=O NaveCast Studio foi instalado.%n%nAbra o OBS Studio: a doca NaveCast Studio aparece à direita. Clique em "Vincular ao meu estúdio" e confirme no navegador.
pt.ReadyLabel2a=Clique em Instalar para continuar.

[Files]
Source: "baixados\{#ObsInstalador}"; DestDir: "{tmp}"; Flags: deleteafterinstall; Check: PrecisaDoObs
Source: "baixados\plugin\obs-plugins\64bit\navecast-studio.dll"; DestDir: "{app}\bin\64bit"; Flags: ignoreversion
Source: "baixados\plugin\data\obs-plugins\navecast-studio\*"; DestDir: "{app}\data"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "arte\navecast.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENCA-GPL-2.0.txt"; Flags: ignoreversion
Source: "CREDITOS.txt"; DestDir: "{app}"; Flags: ignoreversion

[Run]
Filename: "{tmp}\{#ObsInstalador}"; Parameters: "/S"; StatusMsg: "Instalando o OBS Studio {#ObsVersao}... (pode levar alguns minutos)"; Check: PrecisaDoObs; Flags: waituntilterminated
Filename: "{code:CaminhoObs}"; WorkingDir: "{code:PastaObs}"; Description: "Abrir o OBS Studio agora"; Flags: postinstall nowait skipifsilent runasoriginaluser; Check: TemObs

[Code]
var
  ObsAtual: String;

function PastaInstalacaoObs(): String;
var
  P: String;
begin
  Result := ExpandConstant('{commonpf64}\obs-studio');
  if RegQueryStringValue(HKLM64, 'SOFTWARE\OBS Studio', '', P) and (P <> '') then
    Result := P
  else if RegQueryStringValue(HKLM32, 'SOFTWARE\OBS Studio', '', P) and (P <> '') then
    Result := P;
end;

function CaminhoObs(Param: String): String;
begin
  Result := PastaInstalacaoObs() + '\bin\64bit\obs64.exe';
end;

function PastaObs(Param: String): String;
begin
  Result := PastaInstalacaoObs() + '\bin\64bit';
end;

function TemObs(): Boolean;
begin
  Result := FileExists(CaminhoObs(''));
end;

// versão do obs64.exe instalado ('' se não tiver)
function VersaoObs(): String;
var
  V: String;
begin
  Result := '';
  if TemObs() and GetVersionNumbersString(CaminhoObs(''), V) then
    Result := V;
end;

// compara "33.0.3" com "33.0.3.0" etc.: -1, 0 ou 1
function ComparaVersao(A, B: String): Integer;
var
  NA, NB, PA, PB: Integer;
begin
  Result := 0;
  while (Result = 0) and ((A <> '') or (B <> '')) do
  begin
    PA := Pos('.', A);
    PB := Pos('.', B);
    if PA = 0 then begin NA := StrToIntDef(A, 0); A := ''; end else begin NA := StrToIntDef(Copy(A, 1, PA - 1), 0); A := Copy(A, PA + 1, 99); end;
    if PB = 0 then begin NB := StrToIntDef(B, 0); B := ''; end else begin NB := StrToIntDef(Copy(B, 1, PB - 1), 0); B := Copy(B, PB + 1, 99); end;
    if NA < NB then Result := -1
    else if NA > NB then Result := 1;
  end;
end;

function PrecisaDoObs(): Boolean;
begin
  Result := (ObsAtual = '') or (ComparaVersao(ObsAtual, '{#ObsVersao}') < 0);
end;

function InitializeSetup(): Boolean;
begin
  ObsAtual := VersaoObs();
  Result := True;
end;

function ObsAberto(): Boolean;
var
  Codigo: Integer;
begin
  Result := Exec(ExpandConstant('{cmd}'), '/C tasklist /FI "IMAGENAME eq obs64.exe" /NH | find /I "obs64.exe" >NUL', '', SW_HIDE, ewWaitUntilTerminated, Codigo) and (Codigo = 0);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if ObsAberto() then
    Result := 'O OBS Studio está aberto. Feche o OBS (Arquivo > Sair) e clique em Voltar e depois em Instalar de novo.';
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo, MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  if ObsAtual = '' then
    Result := 'OBS Studio: será instalado (versão {#ObsVersao}, oficial)'
  else if PrecisaDoObs() then
    Result := 'OBS Studio: será atualizado da versão ' + ObsAtual + ' para a {#ObsVersao} (suas cenas e configurações continuam)'
  else
    Result := 'OBS Studio: já instalado (versão ' + ObsAtual + '), nada muda nele';
  Result := Result + NewLine + NewLine + 'Plugin NaveCast Studio {#Versao}: será instalado' + NewLine + Space + ExpandConstant('{app}');
end;
