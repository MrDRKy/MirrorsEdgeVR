$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$path=Join-Path $root 'tools\Update-MirrorEdgeVR.ps1'
$tokens=$null; $errors=$null
$ast=[System.Management.Automation.Language.Parser]::ParseFile($path,[ref]$tokens,[ref]$errors)
foreach($name in 'Parse-Version','Compare-Version','Get-MevrReleases') {
 $fn=$ast.Find({param($n) $n -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $name},$true)
 if(-not $fn) { throw "Missing release discovery function: $name" }; . ([scriptblock]::Create($fn.Extent.Text))
}
function Log([string]$Message) {}
function Invoke-RestMethod {
 param($Uri,$Headers,$TimeoutSec,$ErrorAction)
 if ($Uri -match '/releases\?') { Write-Output -NoEnumerate @(@{tag_name='v0.1.0-beta';draft=$false}); return }
 if ($Uri -match '/tags\?') { Write-Output -NoEnumerate @(@{name='v0.1.2-beta'},@{name='v0.1.1-beta'}); return }
 if ($Uri -match '/releases/tags/v0.1.2-beta$') { throw 'not found' }
 if ($Uri -match '/releases/tags/v0.1.1-beta$') { return @{tag_name='v0.1.1-beta';draft=$false} }
 throw "Unexpected URL $Uri"
}
$all=@(Get-MevrReleases 'owner/repo' (Parse-Version '0.1.0-beta'))
if (-not @($all | Where-Object { $_.tag_name -eq 'v0.1.1-beta' }).Count) { throw 'Published release missing when release list omits it' }
Write-Host 'PASS missing release found through tags; non-release tag skipped'
