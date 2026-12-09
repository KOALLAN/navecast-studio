; Instalador do NaveCast Studio (Estúdios Nave)
; Decide sozinho e explica para a pessoa:
;   - computador SEM OBS Studio  -> instala o OBS Studio 33.0.3 oficial (na pasta que a pessoa escolher)
;                                   e o plugin na pasta de plugins do OBS (ProgramData)
;   - computador que JÁ TEM OBS  -> instala um OBS Studio 33.0.3 PORTÁTIL separado, com o plugin, na pasta
;                                   que a pessoa escolher (o OBS dela, com cenas, plugins e configurações,
;                                   não é tocado)
;   - reinstalação: atualiza no mesmo lugar da instalação anterior (sem perguntar a pasta)
; Atalhos na área de trabalho e no menu Iniciar: "NaveCast Studio" (abre o OBS com o plugin) e
; "Desinstalar NaveCast Studio". Também aparece em Configurações > Aplicativos instalados.
; Compilar: instalador\preparar.ps1 (baixa o OBS oficial conferindo o SHA-256, o portátil e o plugin, e compila)
; GPL-2.0 — código-fonte: https://github.com/KOALLAN/navecast-studio

#define Versao "1.4.0"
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
; a pessoa escolhe a pasta (na atualização a página some: fica no mesmo lugar)
DisableDirPage=no
; o desinstalador fica junto dos arquivos do NaveCast (no modo normal, na pasta do plugin, não na do OBS)
UninstallFilesDir={code:PastaArquivos}
; o OBS (portátil ou o instalador oficial) não entra na conta do Inno: espaço real com o uso
ExtraDiskSpaceRequired=734003200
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
UninstallDisplayIcon={code:PastaArquivos}\navecast.ico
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
pt.UninstallAppFullTitle=Desinstalar o NaveCast Studio
pt.ConfirmUninstall=Desinstalar o NaveCast Studio deste computador?%n%nSaem o plugin, os atalhos e as configurações do NaveCast Studio (o vínculo com o seu estúdio também). O seu estúdio na internet e a sua conta continuam.

[InstallDelete]
; atalhos da versão 1.3.0 (o nome mudou para "NaveCast Studio")
Type: files; Name: "{autodesktop}\NaveCast Studio (OBS {#ObsVersao}).lnk"
Type: files; Name: "{autoprograms}\NaveCast Studio (OBS {#ObsVersao}).lnk"

[Files]
; --- modo normal (sem OBS no computador): OBS oficial ({app}) + plugin na pasta de plugins do OBS ---
Source: "baixados\{#ObsInstalador}"; DestDir: "{tmp}"; Flags: deleteafterinstall; Check: InstalarObsOficial
Source: "baixados\plugin\obs-plugins\64bit\navecast-studio.dll"; DestDir: "{code:PastaPluginNormal}\bin\64bit"; Flags: ignoreversion; Check: ModoNormal
Source: "baixados\plugin\data\obs-plugins\navecast-studio\*"; DestDir: "{code:PastaPluginNormal}\data"; Flags: ignoreversion recursesubdirs createallsubdirs; Check: ModoNormal
; --- modo portátil (já tem OBS): OBS 33.0.3 portátil separado, com o plugin dentro ---
Source: "baixados\obs-portatil\*"; Excludes: "*.pdb"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Check: ModoPortatil
Source: "portable_mode.txt"; DestDir: "{app}"; Flags: ignoreversion; Check: ModoPortatil
Source: "baixados\plugin\obs-plugins\64bit\navecast-studio.dll"; DestDir: "{app}\obs-plugins\64bit"; Flags: ignoreversion; Check: ModoPortatil
Source: "baixados\plugin\data\obs-plugins\navecast-studio\*"; DestDir: "{app}\data\obs-plugins\navecast-studio"; Flags: ignoreversion recursesubdirs createallsubdirs; Check: ModoPortatil
; --- nos dois (no modo normal ficam na pasta do plugin; no portátil, na pasta do OBS portátil) ---
Source: "arte\navecast.ico"; DestDir: "{code:PastaArquivos}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{code:PastaArquivos}"; DestName: "LICENCA-GPL-2.0.txt"; Flags: ignoreversion
Source: "CREDITOS.txt"; DestDir: "{code:PastaArquivos}"; Flags: ignoreversion

[Icons]
; nos dois modos: "NaveCast Studio" (abre o OBS com o plugin) e "Desinstalar NaveCast Studio"
Name: "{autodesktop}\NaveCast Studio"; Filename: "{app}\bin\64bit\obs64.exe"; WorkingDir: "{app}\bin\64bit"; IconFilename: "{code:PastaArquivos}\navecast.ico"; Comment: "Abrir o OBS Studio {#ObsVersao} com o NaveCast Studio"
Name: "{autodesktop}\Desinstalar NaveCast Studio"; Filename: "{uninstallexe}"; IconFilename: "{code:PastaArquivos}\navecast.ico"; Comment: "Remove o NaveCast Studio deste computador"
Name: "{autoprograms}\NaveCast Studio\NaveCast Studio"; Filename: "{app}\bin\64bit\obs64.exe"; WorkingDir: "{app}\bin\64bit"; IconFilename: "{code:PastaArquivos}\navecast.ico"; Comment: "Abrir o OBS Studio {#ObsVersao} com o NaveCast Studio"
Name: "{autoprograms}\NaveCast Studio\Desinstalar NaveCast Studio"; Filename: "{uninstallexe}"; IconFilename: "{code:PastaArquivos}\navecast.ico"; Comment: "Remove o NaveCast Studio deste computador"

[UninstallDelete]
; o que o OBS portátil cria quando é usado (cenas, perfis, logs, cache do navegador, o vínculo): é tudo do NaveCast
Type: filesandordirs; Name: "{app}\config"; Check: ModoPortatil
Type: dirifempty; Name: "{app}"; Check: ModoPortatil
Type: dirifempty; Name: "{localappdata}\NaveCast Studio"; Check: ModoPortatil
; modo normal: as configurações do plugin (o vínculo com o estúdio) dentro do OBS e o aviso de OBS instalado por nós
Type: filesandordirs; Name: "{userappdata}\obs-studio\plugin_config\navecast-studio"; Check: ModoNormal
Type: files; Name: "{code:PastaPluginNormal}\obs-instalado-pelo-navecast.txt"; Check: ModoNormal
Type: dirifempty; Name: "{code:PastaPluginNormal}"; Check: ModoNormal

[Run]
Filename: "{tmp}\{#ObsInstalador}"; Parameters: "/S /D={app}"; StatusMsg: "Instalando o OBS Studio {#ObsVersao} oficial... (pode levar alguns minutos)"; Check: InstalarObsOficial; Flags: waituntilterminated
; a pasta do plugin no ProgramData: só administradores e o sistema escrevem (usuários comuns só leem)
Filename: "{sys}\icacls.exe"; Parameters: """{code:PastaPluginNormal}"" /inheritance:r /grant:r *S-1-5-32-544:(OI)(CI)F *S-1-5-18:(OI)(CI)F *S-1-5-32-545:(OI)(CI)RX"; StatusMsg: "Protegendo a pasta do plugin..."; Check: ModoNormal; Flags: runhidden waituntilterminated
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
  PastaAnterior: String;     // onde o NaveCast portátil foi instalado antes ('' se não foi)
  RemoverObsTambem: Boolean; // (desinstalação) a pessoa pediu para tirar também o OBS que instalamos
  PastaObsInstalado: String;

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

function PastaPluginNormal(Param: String): String;
begin
  Result := ExpandConstant('{commonappdata}\obs-studio\plugins\navecast-studio');
end;

function EhPortatilNosso(Pasta: String): Boolean;
begin
  Result := (Pasta <> '') and FileExists(AddBackslash(Pasta) + 'portable_mode.txt') and
    FileExists(AddBackslash(Pasta) + 'bin\64bit\obs64.exe') and FileExists(AddBackslash(Pasta) + 'navecast.ico');
end;

// a pasta da instalação portátil anterior (o Inno grava no registro de desinstalação)
function PastaRegistrada(): String;
var
  P: String;
begin
  Result := '';
  if RegQueryStringValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{3F6A2C1E-8B4D-4E7A-9C21-5D0E7B9A1F42}_is1', 'Inno Setup: App Path', P) then
    Result := P;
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
  PastaAnterior := '';
  if EhPortatilNosso(PastaRegistrada()) then
    PastaAnterior := PastaRegistrada()
  else if FileExists(PastaPortatil() + '\bin\64bit\obs64.exe') then
    PastaAnterior := PastaPortatil();
  if PastaAnterior <> '' then
  begin
    Modo := MODO_PORTATIL;
    Atualizando := True;
    MotivoCurto := 'atualização do OBS portátil instalado antes';
    Motivo := 'O NaveCast Studio já foi instalado antes neste computador, num OBS Studio portátil separado. Vamos atualizar o plugin nele, no mesmo lugar. Suas cenas e configurações desse OBS continuam.';
  end
  else if FileExists(PastaPluginNormal('') + '\bin\64bit\navecast-studio.dll') then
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
      'Ele ganha atalhos próprios na área de trabalho: "NaveCast Studio" (use esse para as lives do estúdio) e "Desinstalar NaveCast Studio". O seu OBS de sempre continua abrindo pelo atalho dele.' + #13#10#13#10 +
      'Na próxima tela você escolhe a pasta onde instalar.';
  end
  else
  begin
    Modo := MODO_NORMAL;
    MotivoCurto := 'não há OBS Studio neste computador';
    Motivo := 'Não encontramos o OBS Studio no seu computador.' + #13#10#13#10 +
      'Vamos instalar o OBS Studio {#ObsVersao} oficial (de obsproject.com) e, nele, o NaveCast Studio. Depois é só abrir pelo atalho "NaveCast Studio" na área de trabalho.' + #13#10#13#10 +
      'Na próxima tela você escolhe a pasta onde o OBS Studio vai ser instalado.';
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

// {app}: no portátil, a pasta do OBS portátil; no normal, a pasta do OBS Studio oficial
function PastaDestino(Param: String): String;
begin
  if Modo = MODO_PORTATIL then
  begin
    if PastaAnterior <> '' then
      Result := PastaAnterior
    else
      Result := PastaPortatil();
  end
  else if ObsFaltando() then
    Result := ExpandConstant('{commonpf64}\obs-studio')
  else
    Result := PastaInstalacaoObs();
end;

// onde ficam o ícone, a licença e o desinstalador do NaveCast
function PastaArquivos(Param: String): String;
begin
  if Modo = MODO_PORTATIL then
    Result := ExpandConstant('{app}')
  else
    Result := PastaPluginNormal('');
end;

function ObsParaAbrir(Param: String): String;
begin
  Result := ExpandConstant('{app}') + '\bin\64bit\obs64.exe';
end;

function PastaObsParaAbrir(Param: String): String;
begin
  Result := ExtractFileDir(ObsParaAbrir(''));
end;

function TemObsParaAbrir(): Boolean;
begin
  Result := FileExists(ObsParaAbrir(''));
end;

// a pasta escolhida: vazia (ou nova), ou uma instalação portátil do NaveCast (reinstalar por cima).
// Assim a desinstalação nunca apaga arquivos que não são do NaveCast.
function PastaVazia(Pasta: String): Boolean;
var
  F: TFindRec;
begin
  Result := True;
  if FindFirst(AddBackslash(Pasta) + '*', F) then
  try
    repeat
      if (F.Name <> '.') and (F.Name <> '..') then
      begin
        Result := False;
        exit;
      end;
    until not FindNext(F);
  finally
    FindClose(F);
  end;
end;

function PodeEscrever(Pasta: String): Boolean;
var
  Teste: String;
begin
  // sobe até a primeira pasta que existe e tenta gravar um arquivo de teste nela
  while (Pasta <> '') and not DirExists(Pasta) do
  begin
    if ExtractFileDir(Pasta) = Pasta then
      break;
    Pasta := ExtractFileDir(Pasta);
  end;
  Teste := AddBackslash(Pasta) + 'navecast-teste-' + IntToStr(Random(1000000)) + '.tmp';
  Result := SaveStringToFile(Teste, 'teste', False);
  if Result then
    DeleteFile(Teste);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  Pasta: String;
begin
  Result := True;
  if CurPageID <> wpSelectDir then
    exit;
  Pasta := RemoveBackslashUnlessRoot(WizardDirValue());
  if Length(Pasta) <= 3 then
  begin
    SuppressibleMsgBox('Escolha uma pasta, não a raiz do disco (por exemplo: ' + AddBackslash(Pasta) + 'NaveCast Studio).', mbError, MB_OK, IDOK);
    Result := False;
    exit;
  end;
  if (Modo = MODO_PORTATIL) and EhPortatilNosso(Pasta) then
  begin
    Atualizando := True; // reinstalar por cima de um NaveCast portátil: o OBS dele precisa estar fechado
    exit;
  end;
  if DirExists(Pasta) and not PastaVazia(Pasta) then
  begin
    SuppressibleMsgBox('Essa pasta já tem outros arquivos. Escolha uma pasta vazia ou uma pasta nova (por exemplo: ' + AddBackslash(Pasta) + 'NaveCast Studio).', mbError, MB_OK, IDOK);
    Result := False;
    exit;
  end;
  if not PodeEscrever(Pasta) then
  begin
    SuppressibleMsgBox('O Windows não deixa instalar nessa pasta sem permissão de administrador. Escolha outra pasta (por exemplo, noutro disco, como D:\NaveCast Studio).', mbError, MB_OK, IDOK);
    Result := False;
  end;
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  // atualização: fica no mesmo lugar, sem perguntar a pasta
  Result := (PageID = wpSelectDir) and Atualizando;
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
  // modo normal com o OBS instalado por nós: o desinstalador pergunta se tira o OBS também
  if (CurStep = ssPostInstall) and InstalarObsOficial() then
    SaveStringToFile(PastaPluginNormal('') + '\obs-instalado-pelo-navecast.txt', ExpandConstant('{app}'), False);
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
  if CurPageID = wpSelectDir then
  begin
    if Modo = MODO_PORTATIL then
    begin
      WizardForm.PageDescriptionLabel.Caption := 'Onde instalar o OBS Studio {#ObsVersao} portátil com o NaveCast Studio?';
      WizardForm.SelectDirLabel.Caption := 'O OBS portátil, com o NaveCast Studio, fica todo nesta pasta (cerca de 700 MB). Para mudar, clique em Procurar.';
    end
    else
    begin
      WizardForm.PageDescriptionLabel.Caption := 'Onde instalar o OBS Studio {#ObsVersao}?';
      WizardForm.SelectDirLabel.Caption := 'O OBS Studio oficial vai ser instalado nesta pasta. O plugin NaveCast Studio vai na pasta de plugins do OBS. Para mudar, clique em Procurar.';
    end;
  end;
  if CurPageID = wpFinished then
  begin
    if Modo = MODO_PORTATIL then
      WizardForm.FinishedLabel.Caption := 'O NaveCast Studio foi instalado num OBS Studio {#ObsVersao} portátil, separado do seu OBS de sempre (que não foi alterado).' + #13#10#13#10 +
        'Abra pelo atalho "NaveCast Studio" na área de trabalho. A doca NaveCast Studio aparece à direita: clique em "Vincular ao meu estúdio" e confirme no navegador.' + #13#10#13#10 +
        'Para remover, use o atalho "Desinstalar NaveCast Studio".'
    else
      WizardForm.FinishedLabel.Caption := 'O NaveCast Studio foi instalado no OBS Studio.' + #13#10#13#10 +
        'Abra pelo atalho "NaveCast Studio" na área de trabalho: a doca NaveCast Studio aparece à direita. Clique em "Vincular ao meu estúdio" e confirme no navegador.' + #13#10#13#10 +
        'Para remover, use o atalho "Desinstalar NaveCast Studio".';
  end;
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo, MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  if Modo = MODO_PORTATIL then
  begin
    Result := 'Modo: OBS Studio {#ObsVersao} PORTÁTIL, separado' + NewLine + NewLine + 'Por quê: ' + MotivoCurto + NewLine + NewLine +
      'Onde: ' + ExpandConstant('{app}') + NewLine + NewLine +
      'Atalhos na área de trabalho: NaveCast Studio e Desinstalar NaveCast Studio';
  end
  else
  begin
    Result := 'Modo: OBS Studio instalado normalmente' + NewLine + NewLine + 'Por quê: ' + MotivoCurto + NewLine + NewLine;
    if Simulando() then
      Result := Result + '(TESTE: o instalador do OBS NÃO será executado)' + NewLine;
    if ObsFaltando() then
      Result := Result + 'OBS Studio {#ObsVersao}: será instalado (oficial) em ' + ExpandConstant('{app}') + NewLine
    else
      Result := Result + 'OBS Studio ' + ObsAtual + ': não será alterado' + NewLine;
    Result := Result + 'Plugin NaveCast Studio {#Versao}: ' + PastaPluginNormal('') + NewLine + NewLine +
      'Atalhos na área de trabalho: NaveCast Studio e Desinstalar NaveCast Studio';
  end;
end;

// ---------------- desinstalação ----------------

function InitializeUninstall(): Boolean;
begin
  Result := True;
  while ObsAberto() do
  begin
    if UninstallSilent() then
    begin
      Result := False;
      exit;
    end;
    if MsgBox('O OBS Studio está aberto. Feche o OBS (Arquivo > Sair) e clique em OK para continuar a desinstalação.', mbInformation, MB_OKCANCEL) = IDCANCEL then
    begin
      Result := False;
      exit;
    end;
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Marca: String;
  P: AnsiString;
  Codigo: Integer;
begin
  if CurUninstallStep = usUninstall then
  begin
    // o OBS Studio oficial que o NaveCast instalou (só no modo normal, num PC que não tinha OBS)
    Marca := PastaPluginNormal('') + '\obs-instalado-pelo-navecast.txt';
    RemoverObsTambem := False;
    if FileExists(Marca) and LoadStringFromFile(Marca, P) then
    begin
      PastaObsInstalado := Trim(String(P));
      if (not UninstallSilent()) and FileExists(PastaObsInstalado + '\uninstall.exe') then
        RemoverObsTambem := MsgBox('O OBS Studio foi instalado junto com o NaveCast Studio. Quer desinstalar o OBS Studio também?' + #13#10#13#10 +
          'Escolha Não se você usa o OBS para outras coisas.', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES;
    end;
  end;
  if (CurUninstallStep = usPostUninstall) and RemoverObsTambem then
    Exec(PastaObsInstalado + '\uninstall.exe', '/S', PastaObsInstalado, SW_SHOW, ewWaitUntilTerminated, Codigo);
end;
