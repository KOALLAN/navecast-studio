; Instalador do NaveCast Studio (Estúdios Nave)
; Decide sozinho e explica para a pessoa:
;   - computador SEM OBS Studio  -> instala o OBS Studio 33.0.3 oficial e o plugin nele
;   - computador que JÁ TEM OBS  -> instala um OBS Studio 33.0.3 PORTÁTIL separado, com o plugin
;                                   (o OBS da pessoa, com cenas, plugins e configurações, não é tocado)
;   - reinstalação: atualiza no mesmo lugar da instalação anterior
; Compilar: instalador\preparar.ps1 (baixa o OBS oficial conferindo o SHA-256, o portátil e o plugin, e compila)
; GPL-2.0 — código-fonte: https://github.com/KOALLAN/navecast-studio

#define Versao "1.2.0"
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
DefaultDirName={code:PastaDestino}
UsePreviousAppDir=no
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyMemo=no
DisableWelcomePage=no
; começa SEM administrador: o modo portátil (já tem OBS) fica todo na pasta do usuário, sem nada
; elevado; o modo normal (instalar o OBS oficial) se reabre como administrador (/ALLUSERS)
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=commandline
UsedUserAreasWarning=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=saida
OutputBaseFilename=NaveCast-Studio-Instalador
SetupIconFile=arte\navecast.ico
UninstallDisplayIcon={app}\navecast.ico
UninstallDisplayName=NaveCast Studio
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
pt.WelcomeLabel2=Este instalador prepara o seu computador para o estúdio virtual de podcast da Estúdios Nave: o OBS Studio {#ObsVersao} com o plugin NaveCast Studio, que vincula o OBS ao seu estúdio, cria a fonte "Sala do podcast", transmite para várias plataformas e traz um assistente que testa a sua internet e o seu PC e configura a live (com a taxa ideal de cada plataforma) e a gravação.%n%nNa próxima tela, mostramos o que vamos instalar no seu computador e por quê.
pt.FinishedHeadingLabel=Tudo pronto!
pt.ReadyLabel2a=Clique em Instalar para continuar.

[Files]
; --- modo normal (sem OBS no computador): OBS oficial + plugin na pasta de plugins do OBS ---
Source: "baixados\{#ObsInstalador}"; DestDir: "{tmp}"; Flags: deleteafterinstall; Check: InstalarObsOficial
Source: "baixados\plugin\obs-plugins\64bit\navecast-studio.dll"; DestDir: "{app}\bin\64bit"; Flags: ignoreversion; Check: ModoNormal
Source: "baixados\plugin\data\obs-plugins\navecast-studio\*"; DestDir: "{app}\data"; Flags: ignoreversion recursesubdirs createallsubdirs; Check: ModoNormal
; --- modo portátil (já tem OBS): OBS 33.0.3 portátil separado, com o plugin dentro ---
Source: "baixados\obs-portatil\*"; Excludes: "*.pdb"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Check: ModoPortatil
Source: "portable_mode.txt"; DestDir: "{app}"; Flags: ignoreversion; Check: ModoPortatil
Source: "baixados\plugin\obs-plugins\64bit\navecast-studio.dll"; DestDir: "{app}\obs-plugins\64bit"; Flags: ignoreversion; Check: ModoPortatil
Source: "baixados\plugin\data\obs-plugins\navecast-studio\*"; DestDir: "{app}\data\obs-plugins\navecast-studio"; Flags: ignoreversion recursesubdirs createallsubdirs; Check: ModoPortatil
; --- nos dois ---
Source: "arte\navecast.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENCA-GPL-2.0.txt"; Flags: ignoreversion
Source: "CREDITOS.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
; o OBS portátil ganha atalhos próprios (o OBS instalado normalmente já cria os dele)
Name: "{autodesktop}\NaveCast Studio (OBS {#ObsVersao})"; Filename: "{app}\bin\64bit\obs64.exe"; WorkingDir: "{app}\bin\64bit"; IconFilename: "{app}\navecast.ico"; Comment: "OBS Studio {#ObsVersao} com o NaveCast Studio (separado do seu outro OBS)"; Check: ModoPortatil
Name: "{autoprograms}\NaveCast Studio (OBS {#ObsVersao})"; Filename: "{app}\bin\64bit\obs64.exe"; WorkingDir: "{app}\bin\64bit"; IconFilename: "{app}\navecast.ico"; Comment: "OBS Studio {#ObsVersao} com o NaveCast Studio (separado do seu outro OBS)"; Check: ModoPortatil

[Run]
Filename: "{tmp}\{#ObsInstalador}"; Parameters: "/S"; StatusMsg: "Instalando o OBS Studio {#ObsVersao} oficial... (pode levar alguns minutos)"; Check: InstalarObsOficial; Flags: waituntilterminated
; a pasta do plugin no ProgramData: só administradores e o sistema escrevem (usuários comuns só leem)
Filename: "{sys}\icacls.exe"; Parameters: """{app}"" /inheritance:r /grant:r *S-1-5-32-544:(OI)(CI)F *S-1-5-18:(OI)(CI)F *S-1-5-32-545:(OI)(CI)RX"; StatusMsg: "Protegendo a pasta do plugin..."; Check: ModoNormal; Flags: runhidden waituntilterminated
Filename: "{code:ObsParaAbrir}"; WorkingDir: "{code:PastaObsParaAbrir}"; Description: "Abrir o OBS Studio com o NaveCast Studio agora"; Flags: postinstall nowait skipifsilent runasoriginaluser; Check: TemObsParaAbrir

[Code]
const
  MODO_NORMAL = 1;     // sem OBS: instala o OBS oficial e o plugin nele
  MODO_PORTATIL = 2;   // já tem OBS: OBS portátil separado com o plugin
var
  Modo: Integer;
  Motivo: String;      // o porquê, mostrado para a pessoa
  MotivoCurto: String; // o porquê em uma linha (resumo antes de instalar)
  ObsAtual: String;    // versão do OBS instalado ('' se não tiver)
  Atualizando: Boolean;
  PaginaEscolha: TOutputMsgWizardPage;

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

function ExeObsInstalado(): String;
begin
  Result := PastaInstalacaoObs() + '\bin\64bit\obs64.exe';
end;

function PastaPortatil(): String;
begin
  Result := ExpandConstant('{localappdata}\NaveCast Studio\OBS {#ObsVersao}');
end;

function PastaPluginNormal(): String;
begin
  Result := ExpandConstant('{commonappdata}\obs-studio\plugins\navecast-studio');
end;

function VersaoObsInstalado(): String;
var
  V: String;
begin
  Result := '';
  if FileExists(ExeObsInstalado()) and GetVersionNumbersString(ExeObsInstalado(), V) then
  begin
    Result := V;
    // "33.0.3.0" -> "33.0.3"
    if (Length(Result) > 2) and (Copy(Result, Length(Result) - 1, 2) = '.0') then
      Result := Copy(Result, 1, Length(Result) - 2);
  end;
end;

function Simulando(): Boolean;
begin
  // só para testes: /SIMULAR=semobs age como num computador sem OBS, mas NÃO roda o instalador do OBS
  Result := CompareText(ExpandConstant('{param:SIMULAR|}'), 'semobs') = 0;
end;

procedure Decidir();
begin
  ObsAtual := VersaoObsInstalado();
  Atualizando := False;
  if Simulando() then
  begin
    ObsAtual := '';
    Modo := MODO_NORMAL;
    MotivoCurto := 'não há OBS Studio neste computador';
    Motivo := 'Não encontramos o OBS Studio no seu computador.' + #13#10#13#10 +
      'Vamos instalar o OBS Studio {#ObsVersao} oficial (de obsproject.com) e, nele, o NaveCast Studio. Depois é só abrir o OBS pelo atalho "OBS Studio".';
    exit;
  end;
  if FileExists(PastaPortatil() + '\bin\64bit\obs64.exe') then
  begin
    Modo := MODO_PORTATIL;
    Atualizando := True;
    MotivoCurto := 'atualização do OBS portátil instalado antes';
    Motivo := 'O NaveCast Studio já foi instalado antes neste computador, num OBS Studio portátil separado. Vamos atualizar o plugin nele, no mesmo lugar. Suas cenas e configurações desse OBS continuam.';
  end
  else if FileExists(PastaPluginNormal() + '\bin\64bit\navecast-studio.dll') then
  begin
    Modo := MODO_NORMAL;
    Atualizando := True;
    MotivoCurto := 'atualização do plugin no OBS deste computador';
    Motivo := 'O NaveCast Studio já foi instalado antes no OBS Studio deste computador. Vamos só atualizar o plugin, no mesmo lugar. O OBS e as suas cenas não mudam.';
  end
  else if ObsAtual <> '' then
  begin
    Modo := MODO_PORTATIL;
    MotivoCurto := 'já existe o OBS Studio ' + ObsAtual + ' neste computador, e ele não será alterado';
    Motivo := 'Encontramos o OBS Studio ' + ObsAtual + ' instalado no seu computador.' + #13#10#13#10 +
      'Para não mexer nele (suas cenas, plugins e configurações continuam exatamente como estão), vamos instalar um OBS Studio {#ObsVersao} PORTÁTIL, separado, já com o NaveCast Studio.' + #13#10#13#10 +
      'Ele ganha um atalho próprio na área de trabalho: "NaveCast Studio (OBS {#ObsVersao})". Use esse atalho para as lives do estúdio. O seu OBS de sempre continua abrindo pelo atalho dele.';
  end
  else
  begin
    Modo := MODO_NORMAL;
    MotivoCurto := 'não há OBS Studio neste computador';
    Motivo := 'Não encontramos o OBS Studio no seu computador.' + #13#10#13#10 +
      'Vamos instalar o OBS Studio {#ObsVersao} oficial (de obsproject.com) e, nele, o NaveCast Studio. Depois é só abrir o OBS pelo atalho "OBS Studio".';
  end;
end;

function ModoNormal(): Boolean;
begin
  Result := Modo = MODO_NORMAL;
end;

function ModoPortatil(): Boolean;
begin
  Result := Modo = MODO_PORTATIL;
end;

// computador sem OBS: o OBS oficial entra junto
function ObsFaltando(): Boolean;
begin
  Result := (Modo = MODO_NORMAL) and (ObsAtual = '');
end;

function InstalarObsOficial(): Boolean;
begin
  Result := ObsFaltando() and not Simulando();
end;

function PastaDestino(Param: String): String;
begin
  if Modo = MODO_PORTATIL then
    Result := PastaPortatil()
  else
    Result := PastaPluginNormal();
end;

function ObsParaAbrir(Param: String): String;
begin
  if Modo = MODO_PORTATIL then
    Result := PastaPortatil() + '\bin\64bit\obs64.exe'
  else
    Result := ExeObsInstalado();
end;

function PastaObsParaAbrir(Param: String): String;
begin
  Result := ExtractFileDir(ObsParaAbrir(''));
end;

function TemObsParaAbrir(): Boolean;
begin
  Result := FileExists(ObsParaAbrir(''));
end;

function InitializeSetup(): Boolean;
var
  Codigo: Integer;
begin
  Decidir();
  // fica no registro da instalação (/LOG), para o suporte saber o que foi decidido
  Log('NaveCast: modo=' + IntToStr(Modo) + ' (1=normal, 2=portátil); OBS encontrado=' + ObsAtual + '; motivo: ' + MotivoCurto + '; administrador=' + IntToStr(Ord(IsAdminInstallMode())));
  Result := True;
  // modo normal (instala o OBS oficial e o plugin no ProgramData): precisa de administrador.
  // O instalador começou sem: abre de novo como administrador e este para aqui.
  if (Modo = MODO_NORMAL) and not IsAdminInstallMode() then
  begin
    Result := False;
    if not ShellExec('runas', ExpandConstant('{srcexe}'), '/ALLUSERS ' + GetCmdTail(), '', SW_SHOW, ewNoWait, Codigo) then
      MsgBox('Para instalar o OBS Studio é preciso a permissão de administrador do Windows. Abra o instalador de novo e clique em Sim quando o Windows perguntar.', mbError, MB_OK);
  end;
end;

procedure InitializeWizard();
var
  Titulo: String;
begin
  if Modo = MODO_PORTATIL then
    Titulo := 'OBS Studio {#ObsVersao} portátil, separado do seu OBS'
  else if ObsFaltando() then
    Titulo := 'OBS Studio {#ObsVersao} oficial + NaveCast Studio'
  else
    Titulo := 'Atualizar o NaveCast Studio';
  PaginaEscolha := CreateOutputMsgPage(wpWelcome, 'O que vamos instalar', Titulo, Motivo);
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
  // só precisa fechar o OBS quando o plugin vai ser trocado dentro dele (atualização);
  // no portátil novo, o OBS da pessoa pode continuar aberto
  if Atualizando and ObsAberto() then
    Result := 'O OBS Studio está aberto. Feche o OBS (Arquivo > Sair) e clique em Voltar e depois em Instalar de novo.';
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssInstall then
  begin
    if Modo = MODO_PORTATIL then
      WizardForm.StatusLabel.Caption := 'Instalando o OBS Studio {#ObsVersao} portátil (separado do seu OBS) e o NaveCast Studio...'
    else
      WizardForm.StatusLabel.Caption := 'Instalando o NaveCast Studio...';
  end;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = wpFinished then
  begin
    if Modo = MODO_PORTATIL then
      WizardForm.FinishedLabel.Caption := 'O NaveCast Studio foi instalado num OBS Studio {#ObsVersao} portátil, separado do seu OBS de sempre (que não foi alterado).' + #13#10#13#10 +
        'Abra pelo atalho "NaveCast Studio (OBS {#ObsVersao})" na área de trabalho. A doca NaveCast Studio aparece à direita: clique em "Vincular ao meu estúdio" e confirme no navegador.'
    else
      WizardForm.FinishedLabel.Caption := 'O NaveCast Studio foi instalado no OBS Studio.' + #13#10#13#10 +
        'Abra o OBS Studio: a doca NaveCast Studio aparece à direita. Clique em "Vincular ao meu estúdio" e confirme no navegador.';
  end;
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo, MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  if Modo = MODO_PORTATIL then
  begin
    Result := 'Modo: OBS Studio {#ObsVersao} PORTÁTIL, separado' + NewLine + NewLine + 'Por quê: ' + MotivoCurto + NewLine + NewLine +
      'Onde: ' + PastaPortatil();
  end
  else
  begin
    Result := 'Modo: OBS Studio instalado normalmente' + NewLine + NewLine + 'Por quê: ' + MotivoCurto + NewLine + NewLine;
    if Simulando() then
      Result := Result + '(TESTE: o instalador do OBS NÃO será executado)' + NewLine;
    if ObsFaltando() then
      Result := Result + 'OBS Studio {#ObsVersao}: será instalado (oficial)' + NewLine
    else
      Result := Result + 'OBS Studio ' + ObsAtual + ': não será alterado' + NewLine;
    Result := Result + 'Plugin NaveCast Studio {#Versao}: ' + PastaPluginNormal();
  end;
end;
