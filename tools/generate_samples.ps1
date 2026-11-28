# Generates four transparent sample PNG sprites for Vpaper Lite.
# Requires Windows PowerShell with System.Drawing (included on Windows).
param([string]$OutDir = (Join-Path $PSScriptRoot '..\assets'))

Add-Type -AssemblyName System.Drawing
$out = [System.IO.Path]::GetFullPath($OutDir)
New-Item -ItemType Directory -Force -Path $out | Out-Null

function Draw-Avatar([bool]$eyeClosed, [bool]$mouthOpen, [string]$file) {
    $bmp = New-Object System.Drawing.Bitmap(512, 512)
    $bmp.MakeTransparent() | Out-Null
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half

    $hair = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 63, 43, 88))
    $skin = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 255, 222, 195))
    $shirt = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 72, 104, 160))
    $collar = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 240, 244, 255))
    $white = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::White)
    $dark = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(255, 48, 38, 62), 5)
    $thin = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(255, 120, 78, 92), 4)
    $blush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(90, 255, 140, 160))

    # Hair behind head, shoulders, face.
    $g.FillEllipse($hair, 96, 62, 320, 366)
    $g.FillEllipse($shirt, 82, 348, 348, 196)
    $g.FillEllipse($collar, 214, 338, 84, 44)
    $g.FillEllipse($skin, 130, 108, 252, 268)

    # Fringe.
    $g.FillEllipse($hair, 118, 84, 276, 118)
    $g.FillEllipse($skin, 150, 150, 212, 156)

    # Cheeks.
    $g.FillEllipse($blush, 160, 274, 50, 26)
    $g.FillEllipse($blush, 302, 274, 50, 26)

    if ($eyeClosed) {
        $g.DrawArc($dark, 184, 224, 62, 34, 15, 150)
        $g.DrawArc($dark, 268, 224, 62, 34, 15, 150)
    } else {
        $g.FillEllipse($white, 184, 216, 62, 72)
        $g.FillEllipse($white, 268, 216, 62, 72)
        $g.FillEllipse($dark.Brush, 208, 236, 26, 36)
        $g.FillEllipse($dark.Brush, 292, 236, 26, 36)
        $g.FillEllipse($white, 216, 240, 8, 10)
        $g.FillEllipse($white, 300, 240, 8, 10)
    }

    if ($mouthOpen) {
        $mouth = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 126, 54, 70))
        $g.FillEllipse($mouth, 232, 304, 48, 62)
        $g.DrawEllipse($thin, 232, 304, 48, 62)
        $tongue = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 232, 120, 140))
        $g.FillEllipse($tongue, 244, 338, 24, 18)
    } else {
        $g.DrawArc($thin, 232, 302, 48, 32, 10, 160)
    }

    $g.Dispose()
    $bmp.Save($file, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host "Created $file"
}

Draw-Avatar $false $false (Join-Path $out 'mouth_closed_eye_open.png')
Draw-Avatar $false $true  (Join-Path $out 'mouth_open_eye_open.png')
Draw-Avatar $true  $false (Join-Path $out 'mouth_closed_eye_closed.png')
Draw-Avatar $true  $true  (Join-Path $out 'mouth_open_eye_closed.png')
