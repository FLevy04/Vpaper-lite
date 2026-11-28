<#
.SYNOPSIS
    Creates a self-signed Authenticode code-signing certificate for Vpaper Lite.

.DESCRIPTION
    A build is "from an unknown publisher" because the executable carries no
    Authenticode signature. This script creates a code-signing certificate, so
    build.bat can sign the exe and Windows shows a real publisher name instead
    of "unknown".

    IMPORTANT LIMITS - a self-signed certificate only helps on machines where
    the certificate is trusted:
      * Your own PC (if you pass -Trust) stops showing "unknown publisher".
      * Other people's PCs still do, and SmartScreen reputation is not granted.
    Publishing to others requires a certificate from a real authority (an OV or
    EV code-signing certificate). EV certificates are trusted by SmartScreen
    immediately; OV certificates earn reputation over downloads.

.PARAMETER Subject
    Certificate subject. Put your own name/organisation here.

.PARAMETER OutDir
    Folder for the exported .pfx (private key, keep it secret) and .cer.

.PARAMETER Password
    Password for the .pfx file. Required when exporting.

.PARAMETER Trust
    Also install the certificate into CurrentUser\Root and
    CurrentUser\TrustedPublisher so this machine accepts the signature.

.PARAMETER Remove
    Delete the certificate and files created by a previous run.

.EXAMPLE
    .\make-signing-cert.ps1 -Password (Read-Host -AsSecureString) -Trust
#>
[CmdletBinding()]
param(
    [string]$Subject = 'CN=QuartiaStation, O=QuartiaStation',
    [string]$OutDir  = (Join-Path $PSScriptRoot '..\signing'),
    [System.Security.SecureString]$Password,
    [switch]$Trust,
    [switch]$Remove
)

$ErrorActionPreference = 'Stop'
$OutDir = [System.IO.Path]::GetFullPath($OutDir)
$pfxPath = Join-Path $OutDir 'vpaperlite.pfx'
$cerPath = Join-Path $OutDir 'vpaperlite.cer'
$marker  = Join-Path $OutDir 'certificate-thumbprint.txt'

if ($Remove) {
    if (Test-Path $marker) {
        $tp = (Get-Content $marker -Raw).Trim()
        foreach ($store in 'My', 'Root', 'TrustedPublisher') {
            Get-ChildItem "Cert:\CurrentUser\$store" |
                Where-Object { $_.Thumbprint -eq $tp } |
                ForEach-Object { Remove-Item $_.PSPath -Force }
        }
        Write-Host "Removed certificate $tp from the user certificate stores."
    }
    foreach ($f in $pfxPath, $cerPath, $marker) {
        if (Test-Path $f) { Remove-Item $f -Force }
    }
    Write-Host "Deleted exported signing files in $OutDir."
    return
}

if (-not (Get-Command New-SelfSignedCertificate -ErrorAction SilentlyContinue)) {
    throw 'New-SelfSignedCertificate is unavailable. Run this in Windows PowerShell 5.1.'
}
if (-not $Password) {
    throw 'Pass -Password. Example: -Password (Read-Host -AsSecureString)'
}

if (Test-Path $marker) {
    $existing = (Get-Content $marker -Raw).Trim()
    if (Get-ChildItem Cert:\CurrentUser\My | Where-Object { $_.Thumbprint -eq $existing }) {
        throw "A Vpaper Lite signing certificate already exists ($existing). Run with -Remove first to replace it."
    }
}

if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Path $OutDir | Out-Null }

$cert = New-SelfSignedCertificate `
    -Type CodeSigningCert `
    -Subject $Subject `
    -FriendlyName 'Vpaper Lite code signing' `
    -CertStoreLocation 'Cert:\CurrentUser\My' `
    -KeyUsage DigitalSignature `
    -KeyExportPolicy Exportable `
    -KeyLength 2048 `
    -HashAlgorithm SHA256 `
    -NotAfter (Get-Date).AddYears(3) `
    -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.3')

Export-PfxCertificate -Cert $cert -FilePath $pfxPath -Password $Password | Out-Null
Export-Certificate  -Cert $cert -FilePath $cerPath -Type CERT | Out-Null
$cert.Thumbprint | Set-Content -Path $marker -Encoding ASCII

if ($Trust) {
    # Import-Certificate opens a confirmation UI for the Root store, which fails
    # in non-interactive sessions ("UI is not allowed in this operation"), so the
    # certificate is added through the store API instead.
    $cer = New-Object System.Security.Cryptography.X509Certificates.X509Certificate2($cerPath)
    foreach ($storeName in 'Root', 'TrustedPublisher') {
        $store = New-Object System.Security.Cryptography.X509Certificates.X509Store($storeName, 'CurrentUser')
        $store.Open('ReadWrite')
        $store.Add($cer)
        $store.Close()
    }
    Write-Host 'Certificate installed into CurrentUser\Root and CurrentUser\TrustedPublisher.'
}

Write-Host ''
Write-Host "Certificate created: $($cert.Thumbprint)"
Write-Host "  private key (.pfx, keep secret): $pfxPath"
Write-Host "  public cert (.cer):              $cerPath"
Write-Host ''
Write-Host 'Sign the build with:'
Write-Host "  set VPAPER_SIGN_SHA1=$($cert.Thumbprint)"
Write-Host '  build.bat'
Write-Host ''
if (-not $Trust) {
    Write-Host 'Without -Trust this machine will still call the signature untrusted.'
}
