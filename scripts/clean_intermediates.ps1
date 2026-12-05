param([switch]$Preview)
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..')).TrimEnd('\')
$buildRoots = @('Debug','Release') | ForEach-Object {
    [IO.Path]::GetFullPath((Join-Path $projectRoot $_))
}
foreach ($build in $buildRoots) {
    if ([IO.Path]::GetDirectoryName($build) -ne $projectRoot) { throw 'Invalid build root.' }

# Preflight every ancestor and descendant before deleting any compiler files.
$ancestor = $build
while ($ancestor) {
    if (Test-Path -LiteralPath $ancestor) {
        if (((Get-Item -LiteralPath $ancestor -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
            throw "Refusing to traverse a reparse point: $ancestor"
        }
    }
    $ancestor = [IO.Path]::GetDirectoryName($ancestor)
}
}
$pending = [Collections.Generic.Stack[string]]::new()
foreach ($build in $buildRoots) {
    if (Test-Path -LiteralPath $build) { $pending.Push($build) }
}
$files = @()
$directories = @()
while ($pending.Count) {
    $item = Get-Item -LiteralPath $pending.Pop() -Force
    if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
        throw "Refusing to traverse a reparse point: $($item.FullName)"
    }
    if ($item.PSIsContainer) {
        $directories += $item
        foreach ($child in Get-ChildItem -LiteralPath $item.FullName -Force) {
            $pending.Push($child.FullName)
        }
    } else { $files += $item }
}

# LLVM compiler objects only. Formal images, maps and unknowns are retained.
$extensions = @('.o','.d','.su')
$removed = 0
[long]$bytes = 0
foreach ($file in $files) {
    $extension = $file.Extension.ToLowerInvariant()
    $known = $extension -in $extensions
    if ($known) {
        $bytes += $file.Length
        if (!$Preview) { Remove-Item -LiteralPath $file.FullName -Force }
        $removed++
    }
}
[pscustomobject]@{ Preview=[bool]$Preview; Files=$removed; Bytes=$bytes }
