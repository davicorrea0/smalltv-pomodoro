[CmdletBinding()]
param(
    [switch]$Remover,
    [string]$Pythonw
)

$ErrorActionPreference = 'Stop'
$inicializar = [Environment]::GetFolderPath('Startup', 'DoNotVerify')
if (-not $inicializar) { throw 'A pasta Inicializar do usuario nao foi encontrada.' }
$caminhoAtalho = Join-Path $inicializar 'SmallTV Companheiro.lnk'

if ($Remover) {
    if (Test-Path -LiteralPath $caminhoAtalho -PathType Leaf) {
        Remove-Item -LiteralPath $caminhoAtalho
    }
    Write-Host 'Inicio automatico removido.'
    return
}

if (-not $Pythonw) {
    $comando = Get-Command pythonw.exe -CommandType Application -ErrorAction SilentlyContinue
    if ($comando) {
        $Pythonw = $comando.Source
    } else {
        $launcher = Get-Command py.exe -CommandType Application -ErrorAction SilentlyContinue
        if ($launcher) {
            $python = & $launcher.Source -3 -I -c 'import sys; print(sys.executable)'
            if ($LASTEXITCODE -eq 0 -and $python) {
                $Pythonw = Join-Path (Split-Path -Parent $python) 'pythonw.exe'
            }
        }
    }
}
if (-not $Pythonw -or -not (Test-Path -LiteralPath $Pythonw -PathType Leaf) -or
    [IO.Path]::GetFileName($Pythonw) -ne 'pythonw.exe') {
    throw 'Instale Python 3 para Windows ou indique o caminho completo de pythonw.exe com -Pythonw.'
}
$executavel = (Get-Item -LiteralPath $Pythonw).FullName
$script = Join-Path $PSScriptRoot 'companheiro.py'
[void][IO.Directory]::CreateDirectory($inicializar)
$shell = New-Object -ComObject WScript.Shell
$atalho = $shell.CreateShortcut($caminhoAtalho)
$atalho.TargetPath = $executavel
$atalho.Arguments = '-I -B "' + $script + '"'
$atalho.WorkingDirectory = $PSScriptRoot
$atalho.Description = 'Abre o SmallTV Companheiro na bandeja'
$atalho.Save()
Start-Process -FilePath $executavel -ArgumentList $atalho.Arguments -WorkingDirectory $PSScriptRoot -WindowStyle Hidden
Write-Host 'SmallTV Companheiro iniciado. O atalho foi criado na pasta Inicializar.'
