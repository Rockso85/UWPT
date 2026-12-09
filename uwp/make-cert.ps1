# The dev-mode signing certificate the console trusts. Same shape as the Soulbrandt and
# Surreal ports: a self-signed CN=PTPCDev, exported to dist/PTPCDev.cer for the console
# (Device Portal > Certificates) and PTPCDev.pfx for signtool (password "ptpc").
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$pfx = Join-Path $root "PTPCDev.pfx"
$cer = Join-Path $root "PTPCDev.cer"
$password = "ptpc"

if (Test-Path $pfx) {
    Write-Host "PTPCDev.pfx already exists: delete it to make a new identity"
} else {
    $cert = New-SelfSignedCertificate -Type Custom -Subject "CN=PTPCDev" `
        -KeyUsage DigitalSignature -FriendlyName "P.T. PTPCDev" `
        -CertStoreLocation "Cert:\CurrentUser\My" `
        -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.3", "2.5.29.19={text}")
    $secure = ConvertTo-SecureString -String $password -Force -AsPlainText
    Export-PfxCertificate -Cert $cert -FilePath $pfx -Password $secure | Out-Null
    Export-Certificate -Cert $cert -FilePath $cer | Out-Null
    Write-Host "made $pfx and $cer"
}
