[CmdletBinding()]
param(
    [ValidatePattern('^[A-Za-z0-9][A-Za-z0-9-]{0,63}$')]
    [string]$Name = 'huggingface-preview'
)

$ErrorActionPreference = 'Stop'
$cRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$repoRoot = [IO.Path]::GetFullPath((Join-Path $cRoot '..'))
$target = Join-Path $cRoot "dist\$Name"

if (Test-Path -LiteralPath $target) {
    throw "Refusing to overwrite existing candidate directory: $target"
}

$sourceSha = (& git -C $repoRoot rev-parse --verify HEAD).Trim()
if ($LASTEXITCODE -ne 0 -or $sourceSha -notmatch '^[0-9a-f]{40}$') {
    throw 'The source commit could not be identified.'
}
$dirty = @(& git -C $repoRoot status --porcelain=v1 --untracked-files=all)
if ($LASTEXITCODE -ne 0 -or $dirty.Count -ne 0) {
    throw 'Stage the candidate from a clean committed source tree.'
}

New-Item -ItemType Directory -Path $target | Out-Null
New-Item -ItemType Directory -Path (Join-Path $target 'c') | Out-Null
foreach ($directory in @('src','include')) {
    Copy-Item -LiteralPath (Join-Path $cRoot $directory) -Destination (Join-Path $target "c\$directory") -Recurse
}
New-Item -ItemType Directory -Path (Join-Path $target 'c\data\knowledge') -Force | Out-Null
Copy-Item -Path (Join-Path $cRoot 'data\knowledge\*') -Destination (Join-Path $target 'c\data\knowledge') -Recurse
New-Item -ItemType Directory -Path (Join-Path $target 'c\data\language') -Force | Out-Null
foreach ($file in @(
    'language-data-version.h',
    'code-identifiers.inc',
    'lexicon.inc',
    'modifiers.inc',
    'senses.inc',
    'senses-alignment.inc',
    'senses-entry-roles.inc',
    'senses-equivalence.inc',
    'senses-fine-roles.inc',
    'senses-morphology.inc',
    'senses-roles.inc',
    'senses-taxonomy.inc',
    'verb-contextual-role-profiles.inc',
    'verb-en-candidates.inc',
    'verb-inflections.inc',
    'verb-ja-candidates.inc',
    'verb-role-profiles.inc',
    'verbs.inc',
    'word-characters.inc'
)) {
    Copy-Item -LiteralPath (Join-Path $cRoot "data\language\$file") -Destination (Join-Path $target "c\data\language\$file")
}
New-Item -ItemType Directory -Path (Join-Path $target 'c\docs') | Out-Null
foreach ($file in @('USER_GUIDE_EN.md','USER_GUIDE_JA.md')) {
    Copy-Item -LiteralPath (Join-Path $cRoot "docs\$file") -Destination (Join-Path $target "c\docs\$file")
}
foreach ($file in @('README.md','NOTICE','build.cmd','build.sh')) {
    Copy-Item -LiteralPath (Join-Path $cRoot $file) -Destination (Join-Path $target "c\$file")
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Dockerfile') -Destination (Join-Path $target 'Dockerfile')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'README.md') -Destination (Join-Path $target 'README.md')
Copy-Item -LiteralPath (Join-Path $repoRoot 'LICENSE') -Destination (Join-Path $target 'LICENSE')
@"
MINIDORA_VERSION=0.1.0-dev.C90
MINIDORA_SOURCE_COMMIT=$sourceSha
SPACE_SDK=docker
APP_PORT=7860
CANDIDATE_STATUS=local-only; not published or deployed
"@ | Set-Content -LiteralPath (Join-Path $target 'SOURCE.txt') -Encoding ascii

Write-Output "Staged C17 preview candidate: $target"
Write-Output "Source commit: $sourceSha"
