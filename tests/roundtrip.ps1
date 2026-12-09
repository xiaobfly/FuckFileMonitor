param(
    [string]$Exe = (Join-Path $PSScriptRoot '..\sample\FuckFileMonitor.exe'),
    [int]$TrailerSize = 80
)

$ErrorActionPreference = 'Stop'

function Invoke-Tool {
    param(
        [string]$ExePath,
        [Parameter(ValueFromRemainingArguments = $true)]
        [string[]]$Arguments
    )
    & $ExePath @Arguments | Out-Null
    return $LASTEXITCODE
}

$root = Join-Path $env:TEMP ('fm-roundtrip-' + [guid]::NewGuid().ToString('N'))
$evilId = [guid]::NewGuid().ToString('N')
New-Item -ItemType Directory -Path $root | Out-Null
try {
    $picDir = Join-Path $root 'pic'
    $volDir = Join-Path $root 'vol'
    $outDir = Join-Path $root 'out'
    $decDir = Join-Path $root 'dec'
    $badDir = Join-Path $root 'bad'
    $badOut = Join-Path $root 'badout'
    $travDir = Join-Path $root 'trav'
    $travOut = Join-Path $root 'travout'
    $badPicDir = Join-Path $root 'badpic'
    New-Item -ItemType Directory -Path $picDir, $volDir, $outDir, $decDir, $badDir, $badOut, $travDir, $travOut, $badPicDir | Out-Null

    [IO.File]::WriteAllBytes((Join-Path $picDir 'carrier.png'), [byte[]](0x89, 0x50, 0x4E, 0x47))
    $volBytes = [byte[]](0..255)
    [IO.File]::WriteAllBytes((Join-Path $volDir 'vol.7z.001'), $volBytes)

    if ((Invoke-Tool $Exe encrypt $picDir $volDir $outDir) -ne 0) {
        throw 'encrypt failed'
    }
    $outFile = Join-Path $outDir 'carrier0.png'
    if (-not (Test-Path $outFile)) {
        throw 'encrypted file missing'
    }

    if ((Invoke-Tool $Exe decrypt $picDir $outDir $decDir) -ne 0) {
        throw 'decrypt failed'
    }
    $decFile = Join-Path $decDir 'vol.7z.001'
    if (-not (Test-Path $decFile)) {
        throw 'decrypted volume missing'
    }
    if ([Convert]::ToBase64String([IO.File]::ReadAllBytes($decFile)) -ne [Convert]::ToBase64String($volBytes)) {
        throw 'round trip bytes differ'
    }

    [IO.File]::WriteAllBytes((Join-Path $badDir 'short.bin'), [byte[]](0x41))
    if ((Invoke-Tool $Exe decrypt $picDir $badDir $badOut) -ne 1) {
        throw 'short input was not rejected'
    }

    $trailer = New-Object byte[] $TrailerSize
    [Array]::Copy([BitConverter]::GetBytes([UInt64]1), 0, $trailer, 0, 8)
    [Array]::Copy([BitConverter]::GetBytes([UInt64]1), 0, $trailer, 8, 8)
    $badName = "..\..\evil-$evilId.txt"
    $nameBytes = [Text.Encoding]::ASCII.GetBytes($badName)
    for ($i = 0; $i -lt $nameBytes.Length; $i++) {
        $trailer[16 + $i] = $nameBytes[$i] -bxor [byte][char]'x'
    }
    $container = New-Object byte[] ($TrailerSize + 2)
    $container[0] = 0x41
    $container[1] = 0x42
    [Array]::Copy($trailer, 0, $container, 2, $TrailerSize)
    [IO.File]::WriteAllBytes((Join-Path $travDir 'bad.png'), $container)
    if ((Invoke-Tool $Exe decrypt $picDir $travDir $travOut) -ne 1) {
        throw 'path traversal name was not rejected'
    }
    if (Test-Path (Join-Path $root "evil-$evilId.txt")) {
        throw 'path traversal wrote inside the temp root'
    }
    if (Test-Path (Join-Path (Split-Path $root) "evil-$evilId.txt")) {
        throw 'path traversal wrote outside the output folder'
    }

    [IO.File]::WriteAllBytes((Join-Path $badPicDir 'photo'), [byte[]](0x41))
    if ((Invoke-Tool $Exe encrypt $badPicDir $volDir $outDir) -ne 1) {
        throw 'extensionless picture name was accepted'
    }

    Write-Host 'All round-trip tests passed.'
}
finally {
    Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
    Remove-Item -Force (Join-Path (Split-Path $root) "evil-$evilId.txt") -ErrorAction SilentlyContinue
}
