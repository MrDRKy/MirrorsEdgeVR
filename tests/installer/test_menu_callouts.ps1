$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\..\tools\VrTutorialText.ps1')
$inputText = "[TdButtonCallouts]`r`nAccept=<StringAliasMap:Accept>SELECT`r`nBack=<StringAliasMap:Cancel>BACK`r`n[TdTutorialMessages]`r`nHint=<StringAliasMap:Accept>KEEP`r`n"
$expected = "[TdButtonCallouts]`r`nAccept=SELECT`r`nBack=BACK`r`n[TdTutorialMessages]`r`nHint=<StringAliasMap:Accept>KEEP`r`n"
$actual = Convert-VrMenuCallouts $inputText
if ($actual -cne $expected) { throw 'Menu icon removal changed text or another section' }
if ((Convert-VrMenuCallouts $actual) -cne $expected) { throw 'Menu icon removal is not idempotent' }
Write-Host 'Menu callouts: passed'
