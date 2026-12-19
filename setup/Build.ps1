[CmdletBinding()]
param(
    [string]$Packages,
    [switch]$Test,
    [switch]$SkipArtwork
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root 'dist'
if (!$Packages) { $Packages = Join-Path $dist 'packages' }
$Packages = (Resolve-Path -LiteralPath $Packages).Path
$framework = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319'
$compiler = Join-Path $framework 'csc.exe'
if (!(Test-Path -LiteralPath $compiler)) { throw 'Use Windows x64 with .NET Framework 4.8.' }
if (!$SkipArtwork) {
    & node (Join-Path $PSScriptRoot 'preview\package.cjs')
    if ($LASTEXITCODE -ne 0) { throw 'Preview packaging failed.' }
}
$flags = @('/nologo','/platform:x64','/optimize+','/codepage:65001','/warn:4',"/win32icon:$dist\app.ico",
           "/resource:$dist\bay.png,bay.png","/resource:$dist\icon.png,icon.png","/resource:$root\data\banner.png,logo.png")
foreach ($dep in 'System.Core','System.Xaml','System.Web.Extensions','System.IO.Compression','System.Windows.Forms',
                 'WPF\WindowsBase','WPF\PresentationCore','WPF\PresentationFramework') {
    $flags += "/reference:$framework\$dep.dll"
}
$digests = @{
    'larp'='96670568da388bc843266c3d0da31a5c756065734b75f6f12d9f8e829375ec5a'
    'victory-darner'='d914787520445b3dfd4941c6a31f159e79517fc7c10b1bd60131d6ee5e0e9fca'
}
foreach ($family in $digests.Keys) {
    $file = Join-Path $Packages "Kerosene-0.14.0-alpha-$family.zip"
    if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $digests[$family]) {
        throw "Package hash mismatch for $family."
    }
    $flags += "/resource:$file,$family.zip"
}
$sources = @(Get-ChildItem -LiteralPath "$PSScriptRoot\windows" -Filter '*.cs' | Sort-Object Name | Select-Object -ExpandProperty FullName)
& $compiler @flags /target:winexe /main:KeroseneSetup.Program "/out:$dist\Kerosene-Setup.exe" @sources
if ($LASTEXITCODE -ne 0) { throw 'Setup build failed.' }
if ($Test) {
    & $compiler @flags /target:exe /main:KeroseneSetup.Tests "/out:$dist\SetupTests.exe" @sources "$PSScriptRoot\tests\Tests.cs"
    if ($LASTEXITCODE -ne 0) { throw 'Test build failed.' }
    & "$dist\SetupTests.exe"
    if ($LASTEXITCODE -ne 0) { throw 'Setup tests failed.' }
    & node (Join-Path $PSScriptRoot 'preview\check.cjs')
    if ($LASTEXITCODE -ne 0) { throw 'Preview tests failed.' }
}
$hashes = foreach ($f in 'Kerosene-Setup.exe','Kerosene-Setup.html') {
    $digest = (Get-FileHash -LiteralPath (Join-Path $dist $f) -Algorithm SHA256).Hash
    $digest.ToLowerInvariant() + '  ' + $f
}
Set-Content -LiteralPath "$dist\SHA256SUMS.txt" -Value $hashes -Encoding ASCII
$hashes
