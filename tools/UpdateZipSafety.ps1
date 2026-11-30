function Test-MevrZipEntries([IO.Compression.ZipArchive]$Archive) {
    $paths = New-Object 'System.Collections.Generic.Dictionary[string,string]' ([StringComparer]::OrdinalIgnoreCase)
    [long]$total=0
    if ($Archive.Entries.Count -gt 2048) { throw 'Archive contains too many entries.' }
    foreach ($entry in $Archive.Entries) {
        $raw=[string]$entry.FullName
        if (-not $raw -or $raw.StartsWith('/') -or $raw.StartsWith('\') -or $raw.Contains(':')) { throw 'Archive has an absolute or invalid path.' }
        $name=$raw.Replace('\','/')
        $isDirectory=$name.EndsWith('/')
        if ($isDirectory) { $name=$name.Substring(0,$name.Length-1) }
        $segments=$name.Split('/')
        if ($segments.Count -gt 32 -or $name.Length -gt 240) { throw 'Archive path is too long.' }
        foreach ($segment in $segments) {
            if (-not $segment -or $segment -eq '.' -or $segment -eq '..' -or $segment.EndsWith(' ') -or $segment.EndsWith('.') -or $segment -match '[<>"|?*\x00-\x1f]' -or $segment -match '^(?i:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$)') { throw 'Archive has an unsafe path component.' }
        }
        if ($segments[0] -ieq 'previous' -or ($segments.Count -ge 2 -and $segments[0] -ieq 'build' -and $segments[1] -ieq 'installed-vr')) { throw 'Archive targets protected user data.' }
        $unixMode=($entry.ExternalAttributes -shr 16) -band 0xF000
        if ($unixMode -eq 0xA000 -or ($entry.ExternalAttributes -band 0x400) -ne 0) { throw 'Archive links and reparse points are forbidden.' }
        if ($paths.ContainsKey($name)) { throw 'Archive contains duplicate paths.' }
        $paths.Add($name, $(if ($isDirectory) { 'directory' } else { 'file' }))
        if (-not $isDirectory) { $total += $entry.Length; if ($entry.Length -gt 536870912 -or $total -gt 1073741824) { throw 'Archive is too large.' } }
    }
    foreach ($path in $paths.Keys) {
        $parts=$path.Split('/')
        for ($i=1; $i -lt $parts.Length; $i++) {
            $parent=($parts[0..($i-1)] -join '/')
            if ($paths.ContainsKey($parent) -and $paths[$parent] -eq 'file') { throw 'Archive has a file/directory collision.' }
        }
    }
}
