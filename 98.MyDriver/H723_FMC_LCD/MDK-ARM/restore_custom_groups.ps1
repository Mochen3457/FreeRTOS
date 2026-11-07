<#
    restore_custom_groups.ps1

    CubeMX rewrites <project>.uvprojx from its own model, so every group and
    include path that was added by hand (BSP, LVGL_*, Middlewares) disappears
    and the build fails with "Undefined symbol ...".

    This script re-injects those hand-made groups and include paths from a
    known-good "recipe" copy of the project file, and leaves every other byte
    of the freshly generated file untouched.

    Usage - no arguments needed, everything is resolved next to this script:

        powershell -ExecutionPolicy Bypass -File restore_custom_groups.ps1

    Optional arguments:

        -Recipe <path to *.uvprojx.recipe>
        -Target <path to the freshly generated *.uvprojx>

    Refresh the recipe whenever you intentionally change the project
    structure (new source folder, new file added by hand):

        copy H723_LCD.uvprojx H723_LCD.uvprojx.recipe
#>
param(
    [string]$Recipe = '',
    [string]$Target = ''
)

$ErrorActionPreference = 'Stop'

# Groups that CubeMX owns; never copied from the recipe.
# Everything else in the recipe is treated as "hand made".
$managedPrefixes = @('Application/', 'Drivers/', '::CMSIS')

# ---------------- 0. resolve paths relative to this script ----------------
$here = $PSScriptRoot
if ([string]::IsNullOrEmpty($here)) { $here = (Get-Location).Path }

if ([string]::IsNullOrEmpty($Recipe)) {
    $found = @(Get-ChildItem -LiteralPath $here -Filter '*.uvprojx.recipe' -File)
    if ($found.Count -eq 0) {
        throw "no *.uvprojx.recipe next to this script. Create one with: copy H723_LCD.uvprojx H723_LCD.uvprojx.recipe"
    }
    $Recipe = $found[0].FullName
}

if ([string]::IsNullOrEmpty($Target)) {
    $found = @(Get-ChildItem -LiteralPath $here -Filter '*.uvprojx' -File)
    if ($found.Count -eq 0) { throw "no *.uvprojx found next to this script" }
    if ($found.Count -gt 1) {
        throw "several *.uvprojx found, please pass -Target. Candidates: $($found.Name -join ', ')"
    }
    $Target = $found[0].FullName
}

if (-not (Test-Path -LiteralPath $Recipe)) { throw "recipe not found : $Recipe" }
if (-not (Test-Path -LiteralPath $Target)) { throw "target not found : $Target" }

$recipePath = (Resolve-Path -LiteralPath $Recipe).ProviderPath
$targetPath = (Resolve-Path -LiteralPath $Target).ProviderPath

[xml]$recipeXml = Get-Content -Raw -LiteralPath $recipePath
[xml]$targetXml = Get-Content -Raw -LiteralPath $targetPath

# ---------------- 1. which groups are missing ----------------
$targetNames = @($targetXml.SelectNodes('//Target/Groups/Group') |
                 ForEach-Object { [string]$_.GroupName })

$missingGroupXml = @()
$addedGroups = @()

foreach ($g in $recipeXml.SelectNodes('//Target/Groups/Group')) {
    $name = [string]$g.GroupName

    $isManaged = $false
    foreach ($prefix in $managedPrefixes) {
        if ($name.StartsWith($prefix)) { $isManaged = $true; break }
    }
    if ($isManaged) { continue }

    if ($targetNames -contains $name) { continue }

    $missingGroupXml += $g.OuterXml
    $addedGroups += $name
}

# ---------------- 2. which include paths are missing ----------------
$incXPath = '//Target/TargetOption/TargetArmAds/Cads/VariousControls/IncludePath'
$rIncNode = $recipeXml.SelectSingleNode($incXPath)
$tIncNode = $targetXml.SelectSingleNode($incXPath)
if (($null -eq $rIncNode) -or ($null -eq $tIncNode)) {
    throw "IncludePath node not found (is this really a Keil MDK project file?)"
}

$oldInclude = [string]$tIncNode.InnerText
$targetIncList = @($oldInclude.Split(';') | Where-Object { $_.Trim() -ne '' })

$addedInc = @()
foreach ($p in ($rIncNode.InnerText.Split(';') | Where-Object { $_.Trim() -ne '' })) {
    if ($targetIncList -notcontains $p) { $addedInc += $p }
}
$newInclude = (@($targetIncList) + $addedInc) -join ';'

# ---------------- 3. patch the file as text ----------------
$text = Get-Content -Raw -LiteralPath $targetPath

if ($missingGroupXml.Count -gt 0) {
    $idx = $text.LastIndexOf('</Groups>')
    if ($idx -lt 0) { throw "</Groups> not found in target - unexpected project layout" }
    $text = $text.Substring(0, $idx) + ($missingGroupXml -join '') + $text.Substring($idx)
}

if ($addedInc.Count -gt 0) {
    $needle = '>' + $oldInclude + '</IncludePath>'
    if ($text.Contains($needle)) {
        $text = $text.Replace($needle, '>' + $newInclude + '</IncludePath>')
    }
    else {
        Write-Warning "include path block not found verbatim; include paths were NOT patched"
        $addedInc = @()
    }
}

$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText($targetPath, $text, $utf8NoBom)

# ---------------- 4. report ----------------
Write-Host ""
Write-Host "recipe : $recipePath"
Write-Host "target : $targetPath"
if ($addedGroups.Count -gt 0) {
    Write-Host ("groups restored ({0}) : {1}" -f $addedGroups.Count, ($addedGroups -join ', '))
} else {
    Write-Host "groups restored       : none (already present)"
}
if ($addedInc.Count -gt 0) {
    Write-Host ("include paths added ({0}) : {1}" -f $addedInc.Count, ($addedInc -join ' | '))
} else {
    Write-Host "include paths added   : none (already present)"
}

$verify = [xml](Get-Content -Raw -LiteralPath $targetPath)
Write-Host ("now: {0} groups, {1} files" -f `
    $verify.SelectNodes('//Target/Groups/Group').Count,
    $verify.SelectNodes('//Target/Groups/Group/Files/File').Count)
Write-Host "done."
