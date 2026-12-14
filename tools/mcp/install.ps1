# Builds standard_mcp and copies it out of the build folder, so rebuilding the
# engine never fails because Claude has the server open. Then registers it with
# Claude Code (and, with -Desktop, Claude Desktop).
#
#   powershell -ExecutionPolicy Bypass -File tools\mcp\install.ps1 [-Destination DIR] [-Config Debug] [-Desktop] [-NoRegister]
#
# Run it from a Developer PowerShell for VS 2026 (or anywhere cmake is on PATH),
# in the repository folder, after `cmake --preset windows` has been run once.
param(
    [string]$Destination = "$env:LOCALAPPDATA\StandardMCP",
    [string]$Config = "Debug",
    [string]$BuildDir = "",
    [switch]$Desktop,
    [switch]$NoRegister
)
$ErrorActionPreference = "Stop"
$repo = Resolve-Path (Join-Path $PSScriptRoot "..\..")
if (-not $BuildDir) { $BuildDir = Join-Path $repo "build\windows" }

Write-Host "Building standard_mcp and the editor ($Config)..."
cmake --build $BuildDir --config $Config --target standard_mcp editor --parallel
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

$exe = Join-Path $BuildDir "bin\$Config\standard_mcp.exe"
if (-not (Test-Path $exe)) { throw "Can't find $exe" }
New-Item -ItemType Directory -Force -Path $Destination | Out-Null
$target = Join-Path $Destination "standard_mcp.exe"
Copy-Item $exe $target -Force
Write-Host "Installed $target"

if ($NoRegister) { return }

# Claude Code: available in every folder (user scope).
if (Get-Command claude -ErrorAction SilentlyContinue) {
    try { & claude mcp remove --scope user standard-editor *> $null } catch { }
    & claude mcp add --scope user standard-editor -- $target
    if ($LASTEXITCODE -ne 0) { throw "claude mcp add failed" }
    Write-Host "Registered with Claude Code as 'standard-editor' (check with: claude mcp list)"
} else {
    Write-Host "Claude Code isn't on PATH. Register it later with:"
    Write-Host "  claude mcp add --scope user standard-editor -- `"$target`""
}

# Claude Desktop: add the server to claude_desktop_config.json (a backup is kept).
if ($Desktop) {
    $configPath = Join-Path $env:APPDATA "Claude\claude_desktop_config.json"
    if (Test-Path $configPath) {
        Copy-Item $configPath "$configPath.bak" -Force
        $json = Get-Content $configPath -Raw -Encoding UTF8 | ConvertFrom-Json
        if ($null -eq $json) { $json = [pscustomobject]@{} }
    } else {
        New-Item -ItemType Directory -Force -Path (Split-Path $configPath) | Out-Null
        $json = [pscustomobject]@{}
    }
    if (-not $json.PSObject.Properties['mcpServers']) { $json | Add-Member -NotePropertyName mcpServers -NotePropertyValue ([pscustomobject]@{}) }
    $json.mcpServers | Add-Member -Force -NotePropertyName 'standard-editor' -NotePropertyValue ([pscustomobject]@{ command = $target; args = @() })
    # UTF-8 without a byte order mark (Windows PowerShell's Set-Content adds one).
    [System.IO.File]::WriteAllText($configPath, ($json | ConvertTo-Json -Depth 20))
    Write-Host "Added 'standard-editor' to $configPath (restart Claude Desktop to load it)"
}
