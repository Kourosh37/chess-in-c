param(
    [Parameter(Mandatory=$true)][string]$Installer,
    [Parameter(Mandatory=$true)][string]$StorageTests,
    [Parameter(Mandatory=$true)][string]$TestRoot,
    [switch]$TestUI
)
$ErrorActionPreference = 'Stop'
$installerPath = (Resolve-Path -LiteralPath $Installer).Path
$testsPath = (Resolve-Path -LiteralPath $StorageTests).Path
$base = [IO.Path]::GetFullPath($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($TestRoot))
$runRoot = Join-Path $base ([Guid]::NewGuid().ToString('N'))
$installDir = Join-Path $runRoot 'installed Chess'
$launchDir = Join-Path $runRoot 'unrelated working directory'
$configDir = Join-Path $runRoot 'user preferences'
$previousConfig = $env:CHESS_CONFIG_DIR
$group = 'Chess smoke ' + [IO.Path]::GetFileName($runRoot)
$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\ChessProject_is1'
if (Test-Path -LiteralPath $uninstallKey) {
    throw 'A per-user Chess installation already exists. Use a clean test account to avoid replacing its registration.'
}
New-Item -ItemType Directory -Path $launchDir -Force | Out-Null
$env:CHESS_CONFIG_DIR = $configDir
$installed = $false
$completed = $false

function Run-SettingsTest([string]$Mode, [int]$Theme = 2) {
    Push-Location -LiteralPath $launchDir
    try {
        & $testsPath $Mode $Theme
        if ($LASTEXITCODE -ne 0) { throw "Settings test failed: $Mode" }
    } finally { Pop-Location }
}

function Install-Chess {
    $arguments = @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER',
        ('/DIR="' + $installDir + '"'), ('/GROUP="' + $group + '"'), '/TASKS=""',
        ('/LOG="' + (Join-Path $runRoot 'install.log') + '"'))
    $process = Start-Process -FilePath $installerPath -ArgumentList $arguments -WindowStyle Hidden -PassThru
    $processHandle = $process.Handle
    if (-not $process.WaitForExit(60000)) { throw 'Installer did not finish within 60 seconds.' }
    if ($process.ExitCode -ne 0) { throw "Installer failed: $($process.ExitCode)" }
    if ((Get-ItemPropertyValue -Path $uninstallKey -Name DisplayName) -notlike 'Chess37*') {
        throw 'Installer did not register the Chess37 display name.'
    }
    if (-not (Test-Path -LiteralPath (Join-Path $installDir 'chess_app.exe'))) { throw 'Installed executable missing.' }
    foreach ($required in @('qt.conf', 'Qt6Core.dll', 'plugins\platforms\qwindows.dll', 'qml\QtQuick\Controls\qmldir')) {
        if (-not (Test-Path -LiteralPath (Join-Path $installDir $required))) {
            throw "Deployed Qt file missing: $required"
        }
    }
    if (-not (Test-Path -LiteralPath (Join-Path $installDir 'LICENSE'))) { throw 'Packaged license missing.' }
    if (Test-Path -LiteralPath (Join-Path $installDir 'settings.dat')) { throw 'Package contains user settings.' }
}

function Run-InstalledGame([string] $Mode = '--smoke-test') {
    $game = Start-Process -FilePath (Join-Path $installDir 'chess_app.exe') -WorkingDirectory $launchDir `
        -ArgumentList $Mode -PassThru `
        -RedirectStandardOutput (Join-Path $runRoot 'game.log') `
        -RedirectStandardError (Join-Path $runRoot 'game.err')
    $gameHandle = $game.Handle
    try {
        if (-not $game.WaitForExit(15000)) { throw 'Installed game did not close.' }
        if ($game.ExitCode -ne 0) {
            $stderr = Get-Content -LiteralPath (Join-Path $runRoot 'game.err') -Raw
            throw "Installed game failed: $($game.ExitCode). $stderr"
        }
    } finally {
        if (-not $game.HasExited) { Stop-Process -Id $game.Id }
    }
}

try {
    Run-SettingsTest 'write'
    $installed = $true
    Install-Chess
    Run-InstalledGame
    Run-InstalledGame '--lan-tls-smoke-test'
    Run-SettingsTest 'check' 2
    $expected = 2
    if ($TestUI) {
        $originalAcl = Get-Acl -LiteralPath $installDir
        try {
            $restrictedAcl = Get-Acl -LiteralPath $installDir
            $identity = [Security.Principal.WindowsIdentity]::GetCurrent().User
            $inherit = [Security.AccessControl.InheritanceFlags]::ContainerInherit -bor [Security.AccessControl.InheritanceFlags]::ObjectInherit
            $deny = New-Object Security.AccessControl.FileSystemAccessRule($identity, [Security.AccessControl.FileSystemRights]::Write, $inherit, [Security.AccessControl.PropagationFlags]::None, [Security.AccessControl.AccessControlType]::Deny)
            $restrictedAcl.AddAccessRule($deny)
            Set-Acl -LiteralPath $installDir -AclObject $restrictedAcl
            try {
                [IO.File]::WriteAllText((Join-Path $installDir 'must-not-be-writable.txt'), 'test')
                throw 'Install directory was expected to reject writes.'
            } catch [UnauthorizedAccessException] { Write-Output 'Install directory rejects writes as expected.' }
            Run-InstalledGame
            Run-SettingsTest 'check' 2
        } finally { Set-Acl -LiteralPath $installDir -AclObject $originalAcl }
    }
    Install-Chess # Upgrade/reinstall must not replace per-user settings.
    Run-SettingsTest 'check' $expected
    Run-InstalledGame
    $completed = $true
} finally {
    try {
        if ($installed) {
            $resolvedInstall = [IO.Path]::GetFullPath($installDir)
            $expectedPrefix = [IO.Path]::GetFullPath($runRoot).TrimEnd('\') + '\'
            if (-not $resolvedInstall.StartsWith($expectedPrefix, [StringComparison]::OrdinalIgnoreCase)) {
                throw "Refusing to uninstall outside test directory: $resolvedInstall"
            }
            $uninstaller = Join-Path $resolvedInstall 'unins000.exe'
            if (Test-Path -LiteralPath $uninstaller) {
                $process = Start-Process -FilePath $uninstaller -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -WindowStyle Hidden -PassThru
                $processHandle = $process.Handle
                if (-not $process.WaitForExit(60000) -or $process.ExitCode -ne 0) { throw 'Test uninstall failed.' }
            }
        }
    } finally {
        $env:CHESS_CONFIG_DIR = $previousConfig
    }
}
if ($completed) {
    $env:CHESS_CONFIG_DIR = $configDir
    try { Run-SettingsTest 'check' $expected } finally { $env:CHESS_CONFIG_DIR = $previousConfig }
    if (Test-Path -LiteralPath $uninstallKey) { throw 'Test uninstall left its registration behind.' }
    Write-Output "Install, reinstall, persistence and uninstall checks passed. Fixtures: $runRoot"
}
