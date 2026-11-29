$ErrorActionPreference = "Stop"

Write-Host "Building Docker builder image (first run may take a few minutes)..." -ForegroundColor Cyan
docker build -t vita-browser-builder .

Write-Host "Compiling vita_browser.vpk..." -ForegroundColor Cyan
docker run --rm -v "${PWD}:/project" vita-browser-builder

if (Test-Path "build/vita_browser.vpk") {
    Write-Host "SUCCESS! VPK created at: $((Resolve-Path 'build/vita_browser.vpk').Path)" -ForegroundColor Green
} else {
    Write-Error "Build finished, but build/vita_browser.vpk was not found."
}
