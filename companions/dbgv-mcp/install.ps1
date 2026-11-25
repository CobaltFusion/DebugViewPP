param(
    [ValidateSet('user', 'project', 'local')][string]$Scope = 'user',
    [string]$Name = 'dbgv',
    [switch]$Uninstall
)
# Registers (or removes) the DebugView++ MCP server in Claude Code with the claude CLI itself, from this repository.
#   user    : ~/.claude.json, every project, no approval prompt (default)
#   project : .mcp.json at the root of the repository, shared by everyone who clones it (Claude Code asks each user to approve it)
#   local   : this project only, only for you
# It is safe to run again: an existing entry of the same name is replaced.
$ErrorActionPreference = 'Stop'
$server = Join-Path $PSScriptRoot 'server.py'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path

foreach ($tool in 'claude', 'uv') {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) { throw "$tool was not found in PATH" }
}

# the entry is removed from whichever scope holds it, a missing entry is not an error
$present = (claude mcp get $Name 2>&1 | Out-String) -notmatch 'No MCP server named'
if ($present) {
    claude mcp remove $Name | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "claude mcp remove failed ($LASTEXITCODE)" }
}
if ($Uninstall) { 'removed'; return }

if (-not (Test-Path (Join-Path $repo 'bin\Release\DebugViewConsole.exe'))) {
    Write-Warning 'bin\Release\DebugViewConsole.exe is missing: build the repository, or set DBGV_BIN_DIR for the server (the registration still works)'
}

# project scope: a path relative to the project, expanded by Claude Code when it starts the server
$serverArg = if ($Scope -eq 'project') { '${CLAUDE_PROJECT_DIR:-.}/companions/dbgv-mcp/server.py' } else { $server }
claude mcp add --scope $Scope --transport stdio $Name -- uv run --script $serverArg | Out-Host
if ($LASTEXITCODE -ne 0) { throw "claude mcp add failed ($LASTEXITCODE)" }

# claude mcp get connects to the server (a project entry shows 'Pending approval' until it is approved in a Claude Code session)
$state = claude mcp get $Name 2>&1 | Out-String
$state | Out-Host
if ($state -match 'Failed') { throw "the server is registered but does not connect: see above" }
"registered '$Name' (scope $Scope)"
