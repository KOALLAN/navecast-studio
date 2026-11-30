# Prepara e compila o instalador do NaveCast Studio.
#  1) baixa o instalador OFICIAL do OBS Studio (GitHub obsproject/obs-studio) e confere o SHA-256 publicado no próprio release
#  2) baixa o plugin compilado no GitHub Actions: do commit pedido (-Commit, o do release) ou o
#     último build da branch main que deu certo
#  3) compila instalador\navecast-studio.iss com o Inno Setup (ISCC)
# Uso: powershell -ExecutionPolicy Bypass -File instalador\preparar.ps1 [-Iscc caminho\ISCC.exe] [-SemCompilar]
param(
	[string]$Iscc = "",
	[string]$Commit = "",
	[switch]$SemCompilar
)
$ErrorActionPreference = "Stop"
$aqui = $PSScriptRoot
$baixados = Join-Path $aqui "baixados"
New-Item -ItemType Directory -Force $baixados | Out-Null

# --- OBS: a versão está no .iss (#define ObsVersao) ---
$iss = Get-Content (Join-Path $aqui "navecast-studio.iss") -Raw
$obsVersao = [regex]::Match($iss, '#define ObsVersao "([^"]+)"').Groups[1].Value
$nomeObs = "OBS-Studio-$obsVersao-Windows-x64-Installer.exe"
$destObs = Join-Path $baixados $nomeObs
$release = gh api "repos/obsproject/obs-studio/releases/tags/$obsVersao" | ConvertFrom-Json
$asset = $release.assets | Where-Object { $_.name -eq $nomeObs }
if (-not $asset) { throw "O release $obsVersao do OBS não tem $nomeObs" }
$esperado = ($asset.digest -replace '^sha256:', '').ToUpper()
if (-not (Test-Path $destObs) -or ((Get-FileHash $destObs -Algorithm SHA256).Hash -ne $esperado)) {
	Write-Host "Baixando $nomeObs ..."
	Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $destObs -UseBasicParsing
}
$hash = (Get-FileHash $destObs -Algorithm SHA256).Hash
if (-not $esperado -or $hash -ne $esperado) { Remove-Item $destObs; throw "SHA-256 do instalador do OBS não confere (esperado $esperado, veio $hash)" }
# além do SHA-256 (integridade), a assinatura digital tem de ser válida e do OBS Project (autoria)
function Exigir-AssinaturaObs($arquivo) {
	$a = Get-AuthenticodeSignature $arquivo
	if ($a.Status -ne "Valid" -or $a.SignerCertificate.Subject -notmatch 'O="?OBS Project, LLC') {
		throw "Assinatura digital inválida ou de outro autor em $arquivo ($($a.Status) $($a.SignerCertificate.Subject))"
	}
	return $a
}
$assinatura = Exigir-AssinaturaObs $destObs
Write-Host "OBS $obsVersao ok: SHA-256 confere; assinatura digital: $($assinatura.Status) ($($assinatura.SignerCertificate.Subject))"

# --- OBS portátil (para quem já tem outro OBS): o .zip oficial do mesmo release, também conferido ---
$nomeZip = "OBS-Studio-$obsVersao-Windows-x64.zip"
$destZip = Join-Path $baixados $nomeZip
$assetZip = $release.assets | Where-Object { $_.name -eq $nomeZip }
if (-not $assetZip) { throw "O release $obsVersao do OBS não tem $nomeZip" }
$esperadoZip = ($assetZip.digest -replace '^sha256:', '').ToUpper()
if (-not (Test-Path $destZip) -or ((Get-FileHash $destZip -Algorithm SHA256).Hash -ne $esperadoZip)) {
	Write-Host "Baixando $nomeZip ..."
	Invoke-WebRequest -Uri $assetZip.browser_download_url -OutFile $destZip -UseBasicParsing
}
$hashZip = (Get-FileHash $destZip -Algorithm SHA256).Hash
if (-not $esperadoZip -or $hashZip -ne $esperadoZip) { Remove-Item $destZip; throw "SHA-256 do OBS portátil não confere (esperado $esperadoZip, veio $hashZip)" }
$pastaPortatil = Join-Path $baixados "obs-portatil"
Remove-Item -Recurse -Force $pastaPortatil -ErrorAction SilentlyContinue
Expand-Archive $destZip $pastaPortatil
$assinaturaExe = Exigir-AssinaturaObs (Join-Path $pastaPortatil "bin\64bit\obs64.exe")
Write-Host "OBS portátil $obsVersao ok: SHA-256 confere; obs64.exe assinado: $($assinaturaExe.Status)"

# o Inno Setup lê o script como UTF-8 só com BOM
$textoIss = [IO.File]::ReadAllText((Join-Path $aqui "navecast-studio.iss"), [Text.Encoding]::UTF8)
[IO.File]::WriteAllText((Join-Path $aqui "navecast-studio.iss"), $textoIss, (New-Object Text.UTF8Encoding $true))

# --- plugin: o build do commit do release (-Commit) ou o último da main que deu certo ---
$runs = gh run list --repo KOALLAN/navecast-studio --workflow push.yaml --branch main --status success --limit 30 --json databaseId,headSha | ConvertFrom-Json
if ($Commit) {
	$run = @($runs | Where-Object { $_.headSha -eq $Commit })
	if (-not $run) { throw "Não há build do plugin que deu certo para o commit $Commit" }
} else {
	$run = @($runs | Select-Object -First 1)
}
$tmp = Join-Path $baixados "artefato"
Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
gh run download $run[0].databaseId --repo KOALLAN/navecast-studio --dir $tmp
$zip = Get-ChildItem $tmp -Recurse -Filter "navecast-studio-*-windows-x64.zip" | Select-Object -First 1
Remove-Item -Recurse -Force (Join-Path $baixados "plugin") -ErrorAction SilentlyContinue
Expand-Archive $zip.FullName (Join-Path $baixados "plugin")
Remove-Item -Recurse -Force $tmp
Write-Host "Plugin do commit $($run[0].headSha.Substring(0,7)) (build $($run[0].databaseId))"

if ($SemCompilar) { return }
if (-not $Iscc) {
	$Iscc = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:ProgramFiles\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
}
& $Iscc (Join-Path $aqui "navecast-studio.iss")
if ($LASTEXITCODE -ne 0) { throw "ISCC falhou ($LASTEXITCODE)" }
Get-ChildItem (Join-Path $aqui "saida") | ForEach-Object { "{0}  {1:N1} MB  SHA-256 {2}" -f $_.Name, ($_.Length / 1MB), (Get-FileHash $_.FullName).Hash }
