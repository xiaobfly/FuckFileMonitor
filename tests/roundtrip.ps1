param(
    [string]$Exe = (Join-Path $PSScriptRoot '..\sample\FuckFileMonitor.exe')
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function Invoke-Tool {
    param(
        [string]$ExePath,
        [Parameter(ValueFromRemainingArguments = $true)]
        [string[]]$Arguments
    )
    & $ExePath @Arguments | Out-Null
    return $LASTEXITCODE
}

function New-Carrier {
    param(
        [string]$Path,
        [int]$Width,
        [int]$Height
    )
    $bitmap = New-Object System.Drawing.Bitmap -ArgumentList @($Width, $Height)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    try {
        $graphics.Clear([System.Drawing.Color]::FromArgb(255, 40, 80, 120))
        $bitmap.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    }
    finally {
        $graphics.Dispose()
        $bitmap.Dispose()
    }
}

function Assert-SameBytes {
    param(
        [string]$Left,
        [string]$Right
    )
    $leftBytes = [IO.File]::ReadAllBytes($Left)
    $rightBytes = [IO.File]::ReadAllBytes($Right)
    if ([Convert]::ToBase64String($leftBytes) -ne [Convert]::ToBase64String($rightBytes)) {
        throw "bytes differ: $Left vs $Right"
    }
}

function Save-PngCopy {
    param(
        [string]$Source,
        [string]$Destination
    )
    $bitmap = [System.Drawing.Bitmap]::FromFile($Source)
    try {
        $bitmap.Save($Destination, [System.Drawing.Imaging.ImageFormat]::Png)
    }
    finally {
        $bitmap.Dispose()
    }
}

function New-FlippedPng {
    param(
        [string]$Source,
        [string]$Destination,
        [int]$X,
        [int]$Y,
        [string]$Channel
    )
    $bitmap = [System.Drawing.Bitmap]::FromFile($Source)
    try {
        $color = $bitmap.GetPixel($X, $Y)
        $red = $color.R
        $green = $color.G
        $blue = $color.B
        if ($Channel -eq 'R') {
            $red = $red -bxor 1
        }
        elseif ($Channel -eq 'G') {
            $green = $green -bxor 1
        }
        else {
            $blue = $blue -bxor 1
        }
        $bitmap.SetPixel($X, $Y, [System.Drawing.Color]::FromArgb($color.A, $red, $green, $blue))
        $bitmap.Save($Destination, [System.Drawing.Imaging.ImageFormat]::Png)
    }
    finally {
        $bitmap.Dispose()
    }
}

$root = Join-Path $env:TEMP ('fm-lsb-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
try {
    $carrierDir = Join-Path $root 'pic'
    $volDir = Join-Path $root 'vol'
    $outDir = Join-Path $root 'out'
    $decDir = Join-Path $root 'dec'
    $oneDir = Join-Path $root 'onevol'
    $oneOut = Join-Path $root 'oneout'
    $oneDec = Join-Path $root 'onedec'
    $missingDir = Join-Path $root 'missing'
    $missingOut = Join-Path $root 'missingout'
    $dupDir = Join-Path $root 'dup'
    $dupOut = Join-Path $root 'dupout'
    $shortDir = Join-Path $root 'short'
    $shortOut = Join-Path $root 'shortout'
    $evilDir = Join-Path $root 'evil'
    $evilOut = Join-Path $root 'evilout'
    $noExtDir = Join-Path $root 'noext'
    $noExtOut = Join-Path $root 'noextout'
    $tinyPic = Join-Path $root 'tiny'
    $tinyVol = Join-Path $root 'tinyvol'
    $tinyOut = Join-Path $root 'tinyout'
    $controlDir = Join-Path $root 'control'
    $controlOut = Join-Path $root 'controlout'
    $badMagicDir = Join-Path $root 'badmagic'
    $badMagicOut = Join-Path $root 'badmagicout'
    $badCrcDir = Join-Path $root 'badcrc'
    $badCrcOut = Join-Path $root 'badcrcout'
    $twoVolDir = Join-Path $root 'twovol'
    $twoVolOut = Join-Path $root 'twovolout'
    $twoVolDec = Join-Path $root 'twovoldec'
    $orderDir = Join-Path $root 'order'
    $orderOut = Join-Path $root 'orderout'
    $clashPic = Join-Path $root 'clashpic'
    $clashVol = Join-Path $root 'clashvol'
    $clashOut = Join-Path $root 'clashout'
    New-Item -ItemType Directory -Path $carrierDir, $volDir, $outDir, $decDir,
        $oneDir, $oneOut, $oneDec, $missingDir, $missingOut, $dupDir, $dupOut,
        $shortDir, $shortOut, $evilDir, $evilOut, $noExtDir, $noExtOut,
        $tinyPic, $tinyVol, $tinyOut, $controlDir, $controlOut, $badMagicDir,
        $badMagicOut, $badCrcDir, $badCrcOut, $twoVolDir, $twoVolOut, $twoVolDec,
        $orderDir, $orderOut, $clashPic, $clashVol, $clashOut | Out-Null

    New-Carrier -Path (Join-Path $carrierDir 'carrier.png') -Width 512 -Height 512
    $volumeBytes = New-Object byte[] 150000
    $random = New-Object System.Random -ArgumentList 20240601
    $random.NextBytes($volumeBytes)
    $volumePath = Join-Path $volDir 'vol.7z.001'
    [IO.File]::WriteAllBytes($volumePath, $volumeBytes)

    if ((Invoke-Tool $Exe encrypt $carrierDir $volDir $outDir) -ne 0) {
        throw 'encrypt failed'
    }
    $outputs = @(Get-ChildItem -Path $outDir -File | Sort-Object Name)
    if ($outputs.Count -ne 2) {
        throw "expected 2 shards, got $($outputs.Count)"
    }
    if ($outputs[0].Name -ne 'carrier0.png' -or $outputs[1].Name -ne 'carrier1.png') {
        throw "unexpected shard names: $($outputs[0].Name), $($outputs[1].Name)"
    }

    if ((Invoke-Tool $Exe decrypt $carrierDir $outDir $decDir) -ne 0) {
        throw 'decrypt failed'
    }
    Assert-SameBytes -Left $volumePath -Right (Join-Path $decDir 'vol.7z.001')

    foreach ($output in $outputs) {
        $image = [System.Drawing.Image]::FromFile($output.FullName)
        try {
            if ($image.Width -ne 512 -or $image.Height -ne 512) {
                throw "unexpected image size for $($output.Name)"
            }
        }
        finally {
            $image.Dispose()
        }
        $hex = [BitConverter]::ToString([IO.File]::ReadAllBytes($output.FullName))
        if ($hex.Contains('37-7A-BC-AF-27-1C')) {
            throw "7z signature found in $($output.Name)"
        }
    }

    [IO.File]::WriteAllBytes((Join-Path $oneDir 'vol1.7z.001'), [byte[]](0x5A))
    if ((Invoke-Tool $Exe encrypt $carrierDir $oneDir $oneOut) -ne 0) {
        throw 'one byte volume encrypt failed'
    }
    if (@(Get-ChildItem -Path $oneOut -File).Count -ne 1) {
        throw 'expected a single shard for a one byte volume'
    }
    if ((Invoke-Tool $Exe decrypt $carrierDir $oneOut $oneDec) -ne 0) {
        throw 'one byte volume decrypt failed'
    }
    Assert-SameBytes -Left (Join-Path $oneDir 'vol1.7z.001') -Right (Join-Path $oneDec 'vol1.7z.001')

    Copy-Item (Join-Path $outDir 'carrier0.png') $missingDir
    if ((Invoke-Tool $Exe decrypt $carrierDir $missingDir $missingOut) -ne 1) {
        throw 'missing shard was not rejected'
    }

    Copy-Item (Join-Path $outDir 'carrier0.png') (Join-Path $dupDir 'a.png')
    Copy-Item (Join-Path $outDir 'carrier0.png') (Join-Path $dupDir 'b.png')
    if ((Invoke-Tool $Exe decrypt $carrierDir $dupDir $dupOut) -ne 1) {
        throw 'duplicate shard was not rejected'
    }

    [IO.File]::WriteAllBytes((Join-Path $shortDir 'short.bin'), [byte[]](0x41))
    if ((Invoke-Tool $Exe decrypt $carrierDir $shortDir $shortOut) -ne 1) {
        throw 'one byte container was not rejected'
    }

    [IO.File]::WriteAllBytes((Join-Path $evilDir '..evil.bin'), [byte[]](0x42, 0x43))
    if ((Invoke-Tool $Exe encrypt $carrierDir $evilDir $evilOut) -ne 1) {
        throw 'invalid volume name was accepted'
    }
    if (@(Get-ChildItem -Path $evilOut -File).Count -ne 0) {
        throw 'invalid volume name left output files'
    }

    Copy-Item (Join-Path $carrierDir 'carrier.png') (Join-Path $noExtDir 'carrier')
    if ((Invoke-Tool $Exe encrypt $noExtDir $volDir $noExtOut) -ne 1) {
        throw 'extensionless carrier was accepted'
    }
    if (@(Get-ChildItem -Path $noExtOut -File).Count -ne 0) {
        throw 'extensionless carrier left output files'
    }

    New-Carrier -Path (Join-Path $tinyPic 'small.png') -Width 8 -Height 8
    [IO.File]::WriteAllBytes((Join-Path $tinyVol 'vol.7z.001'), (New-Object byte[] 100))
    if ((Invoke-Tool $Exe encrypt $tinyPic $tinyVol $tinyOut) -ne 1) {
        throw 'tiny carrier was accepted'
    }
    if (@(Get-ChildItem -Path $tinyOut -File).Count -ne 0) {
        throw 'tiny carrier left output files'
    }

    Save-PngCopy -Source (Join-Path $oneOut 'carrier0.png') -Destination (Join-Path $controlDir 'control.png')
    if ((Invoke-Tool $Exe decrypt $carrierDir $controlDir $controlOut) -ne 0) {
        throw 'gdi+ png copy broke the container'
    }
    Assert-SameBytes -Left (Join-Path $oneDir 'vol1.7z.001') -Right (Join-Path $controlOut 'vol1.7z.001')

    New-FlippedPng -Source (Join-Path $oneOut 'carrier0.png') -Destination (Join-Path $badMagicDir 'magic.png') -X 0 -Y 0 -Channel R
    if ((Invoke-Tool $Exe decrypt $carrierDir $badMagicDir $badMagicOut) -ne 1) {
        throw 'wrong magic was not rejected'
    }
    if (@(Get-ChildItem -Path $badMagicOut -File).Count -ne 0) {
        throw 'wrong magic wrote a volume'
    }

    New-FlippedPng -Source (Join-Path $oneOut 'carrier0.png') -Destination (Join-Path $badCrcDir 'crc.png') -X 288 -Y 0 -Channel R
    if ((Invoke-Tool $Exe decrypt $carrierDir $badCrcDir $badCrcOut) -ne 1) {
        throw 'crc mismatch was not rejected'
    }
    if (@(Get-ChildItem -Path $badCrcOut -File).Count -ne 0) {
        throw 'crc mismatch wrote a volume'
    }

    [IO.File]::WriteAllBytes((Join-Path $twoVolDir 'v1.7z.001'), [byte[]](0x31))
    [IO.File]::WriteAllBytes((Join-Path $twoVolDir 'v2.7z.001'), [byte[]](0x32))
    if ((Invoke-Tool $Exe encrypt $carrierDir $twoVolDir $twoVolOut) -ne 0) {
        throw 'two volume encrypt failed'
    }
    if (@(Get-ChildItem -Path $twoVolOut -File).Count -ne 2) {
        throw 'expected two images for two volumes'
    }
    if ((Invoke-Tool $Exe decrypt $carrierDir $twoVolOut $twoVolDec) -ne 0) {
        throw 'two volume decrypt failed'
    }
    Assert-SameBytes -Left (Join-Path $twoVolDir 'v1.7z.001') -Right (Join-Path $twoVolDec 'v1.7z.001')
    Assert-SameBytes -Left (Join-Path $twoVolDir 'v2.7z.001') -Right (Join-Path $twoVolDec 'v2.7z.001')

    Copy-Item (Join-Path $outDir 'carrier1.png') (Join-Path $orderDir 'a.png')
    Copy-Item (Join-Path $outDir 'carrier0.png') (Join-Path $orderDir 'b.png')
    if ((Invoke-Tool $Exe decrypt $carrierDir $orderDir $orderOut) -ne 0) {
        throw 'out of order shards failed'
    }
    Assert-SameBytes -Left $volumePath -Right (Join-Path $orderOut 'vol.7z.001')

    foreach ($name in 'a', 'a1', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j') {
        New-Carrier -Path (Join-Path $clashPic ($name + '.png')) -Width 512 -Height 512
    }
    $clashBytes = New-Object byte[] 1200000
    $random.NextBytes($clashBytes)
    [IO.File]::WriteAllBytes((Join-Path $clashVol 'v.7z.001'), $clashBytes)
    if ((Invoke-Tool $Exe encrypt $clashPic $clashVol $clashOut) -ne 1) {
        throw 'output name collision was not rejected'
    }
    if (@(Get-ChildItem -Path $clashOut -File).Count -ne 0) {
        throw 'output name collision left output files'
    }

    Write-Host 'All LSB round-trip tests passed.'
}
finally {
    Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
}
