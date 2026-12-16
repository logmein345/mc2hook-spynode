param([switch]$Unregister)
$ErrorActionPreference = 'Stop'
$key = 'HKCU:\Software\Classes\spynode'
if ($Unregister) {
    if (Test-Path -LiteralPath $key) {
        $commandKey = "$key\shell\open\command"
        $expected = '"' + (Join-Path $PSScriptRoot 'SpyNodeJoin.exe') + '" "%1"'
        if (!(Test-Path -LiteralPath $commandKey) -or
            (Get-Item -LiteralPath $commandKey).GetValue('') -cne $expected) {
            throw 'The protocol is owned by another installation; not removing it.'
        }
        Remove-Item -LiteralPath $key -Recurse
    }
    Write-Host 'SpyNode protocol removed.'
    return
}
$launcher = Join-Path $PSScriptRoot 'SpyNodeJoin.exe'
foreach ($file in @($launcher, (Join-Path $PSScriptRoot 'mc2.exe'), (Join-Path $PSScriptRoot 'dinput8.dll'))) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing $file" }
}
$command = '"' + $launcher + '" "%1"'
if (Test-Path -LiteralPath $key) {
    $commandKey = "$key\shell\open\command"
    if (!(Test-Path -LiteralPath $commandKey) -or
        (Get-Item -LiteralPath $commandKey).GetValue('') -cne $command) {
        throw 'SpyNode protocol already belongs to another installation. Remove that registration first.'
    }
}
New-Item -Path $key -Force | Out-Null
Set-Item -LiteralPath $key -Value 'URL:SpyNode Join Protocol'
New-ItemProperty -LiteralPath $key -Name 'URL Protocol' -Value '' -PropertyType String -Force | Out-Null
New-Item -Path "$key\shell\open\command" -Force | Out-Null
Set-Item -LiteralPath "$key\shell\open\command" -Value $command
Write-Host 'SpyNode protocol registered for this Windows user.'
