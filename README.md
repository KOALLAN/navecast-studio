# NaveCast Studio

Plugin da **[Estúdios Nave](https://www.estudiosnave.com.br/podcastvirtual/)** para o [OBS Studio](https://obsproject.com) (Windows).

- **Vincular ao meu estúdio:** liga o OBS à sua conta do estúdio virtual de podcast pelo navegador (você entra na sua conta no site; o OBS nunca vê a sua senha).
- **Sala do podcast:** cria na cena atual a fonte de navegador com o link do OBS do seu estúdio e mantém esse link sempre atualizado (inclusive quando a sala interna é trocada por segurança).
- **Transmissão principal:** a engrenagem ao lado de "Transmissão principal" abre as Configurações do OBS direto na aba Transmissão.
- **Várias plataformas ao mesmo tempo:** YouTube, Twitch, Kick, TikTok, Facebook e qualquer servidor RTMP.

## Instalador (Windows)

O `NaveCast-Studio-Instalador.exe` decide sozinho e explica a escolha na tela:

- **Computador sem OBS:** instala o OBS Studio 33.0.3 oficial (na pasta que a pessoa escolher) e o plugin em `ProgramData\obs-studio\plugins\navecast-studio`.
- **Computador que já tem OBS:** instala um **OBS Studio 33.0.3 portátil separado** na pasta que a pessoa escolher (padrão `%LOCALAPPDATA%\NaveCast Studio\OBS 33.0.3`), com o plugin. O OBS da pessoa (cenas, plugins e configurações) não é tocado.
- **Reinstalação:** atualiza no mesmo lugar, sem perguntar a pasta.
- **Atalhos:** "NaveCast Studio" e "Desinstalar NaveCast Studio" na área de trabalho e no menu Iniciar; também aparece em Configurações > Aplicativos instalados. A desinstalação apaga tudo o que o NaveCast criou (no portátil, a pasta inteira, com as configurações do OBS) e, se o NaveCast instalou o OBS oficial, pergunta se tira o OBS também.

Os dois OBS vêm do release oficial do projeto OBS, com o SHA-256 conferido (`instalador/preparar.ps1`).

## Como o vínculo funciona

1. O plugin pede um código de uso único ao servidor do estúdio (`POST /api/obs/vincular`).
2. O navegador abre em `/diretor/vincular?codigo=...`; você confirma na sua conta.
3. O plugin recebe um token de acesso (uma única vez). No servidor só fica o hash do token.
4. Com o token, o plugin busca o link atual da sala (`GET /api/obs/estado`). "Desvincular" apaga o token no computador e no servidor.

O token fica em `%APPDATA%\obs-studio\plugin_config\navecast-studio\navecast.json`. Nada de segredo fica neste repositório.

## Compilar

A compilação roda no GitHub Actions (`.github/workflows`), com o modelo oficial de plugins do OBS (`buildspec.json`). Para compilar no próprio computador: Visual Studio 2022, CMake 3.28+ e `cmake --preset windows-x64 && cmake --build --preset windows-x64`.

## Licença e créditos

GPL-2.0 (veja `LICENSE`).

O NaveCast Studio é baseado no **[Aitum Multistream](https://github.com/Aitum/obs-aitum-multistream)**, da equipe [Aitum](https://aitum.tv) (com Exeldro), também GPL-2.0. Obrigado pelo ótimo trabalho em código aberto.

O que mudamos: identidade visual e textos da Estúdios Nave; bloco de vínculo com o estúdio virtual e fonte "Sala do podcast" (`navecast.cpp`); atalho para as Configurações de transmissão; remoção da consulta de versão ao servidor da Aitum (ela enviava o identificador da instalação do OBS).
