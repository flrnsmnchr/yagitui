# Starts yagitui and runs "git commit" if the user left it with the key c.
#
# All arguments are passed on to "git commit":
#
#   yagitui-commit.ps1                  opens the git editor for the message
#   yagitui-commit.ps1 -m "my message"  uses the given message
#
# yagitui.exe must be in the same folder as this script.
#
# Exit code: the one of "git commit" if it was started, otherwise the one of
# yagitui (1 error, 2 script written, 3 cancelled, 4 executed without commit).

$ErrorActionPreference = 'Stop'

$ExecutedForCommit = 0

$yagitui = Join-Path $PSScriptRoot 'yagitui.exe'
if (-not (Test-Path -LiteralPath $yagitui)) {
    Write-Host "yagitui.exe was not found in $PSScriptRoot"
    exit 1
}

& $yagitui
$yagituiExitCode = $LASTEXITCODE

if ($yagituiExitCode -ne $ExecutedForCommit) {
    exit $yagituiExitCode
}

git commit @args
exit $LASTEXITCODE
