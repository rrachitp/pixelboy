# Downloads the public test ROM suites used by the accuracy tests. ROMs are never committed.
param([string]$Dest = "test-roms")
$ErrorActionPreference = "Stop"
$gbtrRev = "c240dd7d700e5c0b00a7bbba52b53e4ee67b5f15"
$mts = "mts-20240926-1737-443f6e1"
$mtsSha256 = "5CF50314CD3D42EC8F423B0A71B9AB6DBFAD2386D8D88F03687AF1B5B5BABA71"

New-Item -ItemType Directory -Force -Path $Dest | Out-Null
Push-Location $Dest
try {
  if (-not (Test-Path gb-test-roms)) {
    git init -q gb-test-roms
    git -C gb-test-roms fetch -q --depth 1 https://github.com/retrio/gb-test-roms.git $gbtrRev
    git -C gb-test-roms checkout -q FETCH_HEAD
    if ($LASTEXITCODE -ne 0) { throw "git checkout failed" }
  }
  if (-not (Test-Path mooneye)) {
    Invoke-WebRequest -Uri "https://gekkio.fi/files/mooneye-test-suite/$mts/$mts.zip" -OutFile mts.zip
    $hash = (Get-FileHash mts.zip -Algorithm SHA256).Hash
    if ($hash -ne $mtsSha256) { Remove-Item mts.zip; throw "mts.zip checksum mismatch: $hash" }
    Expand-Archive mts.zip -DestinationPath .
    Rename-Item $mts mooneye
    Remove-Item mts.zip
  }
  Write-Host "Test ROMs ready in $(Get-Location)"
} finally { Pop-Location }
