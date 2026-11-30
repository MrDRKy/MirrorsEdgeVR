function Assert-MevrTransactionPath([string]$Path,[string[]]$AllowedRoots) {
    $full=[IO.Path]::GetFullPath($Path)
    $ok=$false
    foreach ($root in $AllowedRoots) {
        $r=[IO.Path]::GetFullPath($root).TrimEnd('\','/') + [IO.Path]::DirectorySeparatorChar
        if ($full.StartsWith($r,[StringComparison]::OrdinalIgnoreCase)) { $ok=$true; break }
    }
    if (-not $ok) { throw "Transaction target is outside approved roots: $full" }
    $p=$full
    while ($p) {
        if (Test-Path -LiteralPath $p) { $item=Get-Item -LiteralPath $p -Force; if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw "Transaction path contains a link: $p" } }
        $parent=Split-Path -Parent $p; if ($parent -eq $p) { break }; $p=$parent
    }
    return $full
}
function Start-MevrTransaction([string]$JournalDirectory,[string[]]$AllowedRoots,[string[]]$Paths) {
    $journal=[IO.Path]::GetFullPath($JournalDirectory)
    New-Item -ItemType Directory -Force $journal | Out-Null
    $manifest=Join-Path $journal 'journal.json'
    if (Test-Path -LiteralPath $manifest) { throw 'A transaction already exists.' }
    if (Test-Path -LiteralPath (Join-Path $journal 'backup')) { throw 'Transaction snapshot directory is not empty.' }
    $records=New-Object 'System.Collections.Generic.List[object]'
    $seen=New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach ($path in $Paths) {
        $target=Assert-MevrTransactionPath $path $AllowedRoots
        if (-not $seen.Add($target)) { throw "Duplicate transaction target: $target" }
        if ($target.StartsWith($journal.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Transaction cannot snapshot itself.' }
        $number=$records.Count; $backup=Join-Path $journal "backup\$number"
        $restoreTemp=Join-Path (Split-Path $target -Parent) ('.mevr-restore-'+(Split-Path $journal -Leaf)+'-'+$number)
        if (Test-Path -LiteralPath $restoreTemp) { throw 'Recovery staging path already exists.' }
        $record=[ordered]@{ target=$target; existed=$false; directory=$false; files=@() }
        if (Test-Path -LiteralPath $target) {
            $item=Get-Item -LiteralPath $target -Force; $record.existed=$true; $record.directory=$item.PSIsContainer
            New-Item -ItemType Directory -Force (Split-Path $backup -Parent) | Out-Null
            if ($item.PSIsContainer) {
                $links=@(Get-ChildItem -LiteralPath $target -Force -Recurse | Where-Object { ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0 })
                if ($links.Count) { throw 'Cannot snapshot a directory containing links.' }
                Copy-Item -LiteralPath $target -Destination $backup -Recurse -Force
                $record.files=@(Get-ChildItem -LiteralPath $backup -File -Force -Recurse | ForEach-Object { @{ name=$_.FullName.Substring($backup.Length).TrimStart('\','/'); sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash } })
            } else { Copy-Item -LiteralPath $target -Destination $backup -Force; $record.files=@(@{ name=''; sha256=(Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash }) }
        }
        $records.Add($record)
    }
    $data=@{ format=1; restored=$false; records=@($records.ToArray()) } | ConvertTo-Json -Depth 8
    $pending=Join-Path $journal 'journal.new'; [IO.File]::WriteAllText($pending,$data,[Text.UTF8Encoding]::new($false)); [IO.File]::Move($pending,$manifest)
}
function Restore-MevrTransaction([string]$JournalDirectory,[string[]]$AllowedRoots) {
    $journal=[IO.Path]::GetFullPath($JournalDirectory); $manifest=Join-Path $journal 'journal.json'
    if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) { throw 'Transaction journal is missing.' }
    $data=Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
    if ($data.format -ne 1) { throw 'Unsupported transaction journal.' }
    if ($data.restored) { return }
    for ($i=0; $i -lt $data.records.Count; $i++) {
        $record=$data.records[$i]; $null=Assert-MevrTransactionPath $record.target $AllowedRoots
        $backup=Join-Path $journal "backup\$i"
        if ($record.existed -and -not (Test-Path -LiteralPath $backup)) { throw 'Transaction backup is missing.' }
        foreach ($f in $record.files) {
            if ($f.name -and ([IO.Path]::IsPathRooted($f.name) -or $f.name -match '(^|[\\/])\.\.([\\/]|$)' -or $f.name.Contains(':'))) { throw 'Invalid backup manifest path.' }
            $snapshot=if ($f.name) { Join-Path $backup $f.name } else { $backup }
            if (-not (Test-Path -LiteralPath $snapshot -PathType Leaf) -or (Get-FileHash -LiteralPath $snapshot -Algorithm SHA256).Hash -ne $f.sha256) { throw 'Transaction backup failed verification.' }
        }
    }
    for ($i=0; $i -lt $data.records.Count; $i++) {
        $record=$data.records[$i]; $target=Assert-MevrTransactionPath $record.target $AllowedRoots; $backup=Join-Path $journal "backup\$i"
        if ($record.existed -and -not $record.directory) {
            New-Item -ItemType Directory -Force (Split-Path $target -Parent) | Out-Null
            $incoming=Join-Path (Split-Path $target -Parent) ('.mevr-restore-'+(Split-Path $journal -Leaf)+'-'+$i)
            try {
                if (Test-Path -LiteralPath $incoming) { Remove-Item -LiteralPath $incoming -Force }
                Copy-Item -LiteralPath $backup -Destination $incoming
                if ($env:MEVR_TEST_RECOVERY_BARRIER) {
                    $testRoot=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')+'\'
                    foreach ($p in $target,$journal,$env:MEVR_TEST_RECOVERY_BARRIER) { if (-not [IO.Path]::GetFullPath($p).StartsWith($testRoot,[StringComparison]::OrdinalIgnoreCase)) { throw 'Recovery test paths must be isolated.' } }
                    [IO.File]::WriteAllText($env:MEVR_TEST_RECOVERY_BARRIER,'ready'); Start-Sleep -Seconds 30
                }
                if (Test-Path -LiteralPath $target -PathType Leaf) {
                    $replace=[IO.File].GetMethod('Replace',[type[]]@([string],[string],[string]))
                    $null=$replace.Invoke($null,@([string]$incoming,[string]$target,$null))
                } else { [IO.File]::Move($incoming,$target) }
            } finally { if (Test-Path -LiteralPath $incoming) { Remove-Item -LiteralPath $incoming -Force } }
        } else {
            if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }
            if ($record.existed) { New-Item -ItemType Directory -Force (Split-Path $target -Parent) | Out-Null; Copy-Item -LiteralPath $backup -Destination $target -Recurse -Force }
        }
    }
    $data.restored=$true; $pending=Join-Path $journal 'journal.new'
    [IO.File]::WriteAllText($pending,($data | ConvertTo-Json -Depth 8),[Text.UTF8Encoding]::new($false))
    [IO.File]::Replace($pending,$manifest,(Join-Path $journal 'journal.bak'))
    Clear-MevrCompletedBackup $journal
}
function Clear-MevrCompletedBackup([string]$JournalDirectory) {
    try {
        $journal=[IO.Path]::GetFullPath($JournalDirectory).TrimEnd('\','/')
        $backup=[IO.Path]::GetFullPath((Join-Path $journal 'backup'))
        if ((Split-Path $backup -Parent) -ine $journal -or (Split-Path $backup -Leaf) -ne 'backup') { throw 'Unsafe backup cleanup path.' }
        if (Test-Path -LiteralPath $backup) { $item=Get-Item -LiteralPath $backup -Force; if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw 'Backup is a link.' }; Remove-Item -LiteralPath $backup -Recurse -Force }
    } catch { Write-Warning "Could not remove completed update backup: $($_.Exception.Message)" }
}
function Complete-MevrTransaction([string]$JournalDirectory) {
    $manifest=Join-Path $JournalDirectory 'journal.json'
    $data=Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
    $data.restored=$true; $pending=Join-Path $JournalDirectory 'journal.new'
    [IO.File]::WriteAllText($pending,($data | ConvertTo-Json -Depth 8),[Text.UTF8Encoding]::new($false))
    [IO.File]::Replace($pending,$manifest,(Join-Path $JournalDirectory 'journal.bak'))
    Clear-MevrCompletedBackup $JournalDirectory
}
