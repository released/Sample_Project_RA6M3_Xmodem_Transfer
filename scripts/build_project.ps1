param([string]$E2Root = $env:RA6M3_E2_ROOT,
      [string]$Workspace)
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
if ($projectRoot.Contains('#')) { throw 'The installed e2 studio launcher does not safely resolve # in workspace paths.' }
[xml]$project = [IO.File]::ReadAllText((Join-Path $projectRoot '.project'))
[xml]$config = [IO.File]::ReadAllText((Join-Path $projectRoot 'configuration.xml'))
$name = [string]$project.projectDescription.name
$fsp = @($config.raConfiguration.generalSettings.option | Where-Object key -eq '#FSPVersion#')
if ($fsp.Count -ne 1 -or $fsp[0].value -cne '6.7.0') { throw 'This project requires official FSP 6.7.0.' }
if ([string]::IsNullOrWhiteSpace($E2Root)) {
    $E2Root = 'C:\Renesas\e2_studio'
}
$E2Root = [IO.Path]::GetFullPath($E2Root)
$launcher = Join-Path $E2Root 'eclipse\e2studioc.exe'
$pack = Join-Path $E2Root 'internal\projectgen\ra\packs\Renesas.RA.6.7.0.pack'
if (!(Test-Path -LiteralPath $launcher -PathType Leaf) -or
    !(Test-Path -LiteralPath $pack -PathType Leaf)) {
    throw 'FSP 6.7.0 SDK not found. Select its installed directory with -E2Root or RA6M3_E2_ROOT.'
}
# Use the installed e2 studio builder. Never attach a debugger or invoke Clean.
if ([string]::IsNullOrWhiteSpace($Workspace)) { $Workspace = Join-Path ([IO.Path]::GetDirectoryName($projectRoot)) ('.e2build-'+$name) }
$Workspace = [IO.Path]::GetFullPath($Workspace)
if ($Workspace.Contains('#')) { throw 'The installed e2 studio launcher does not safely resolve # in workspace paths.' }
# HeadlessBuilder treats a forward-slash drive path as a URI with scheme D.
$importUri = ([uri]$projectRoot).AbsoluteUri
$arguments = @('-nosplash', '--launcher.suppressErrors', '-data', $Workspace,
    '-application', 'org.eclipse.cdt.managedbuilder.core.headlessbuild', '-no-indexer', '-no-indexer',
    '-import', $importUri, '-build', ($name+'/Debug'))
$quoted = @($arguments | ForEach-Object { '"'+$_+'"' })
$process = Start-Process -FilePath $launcher -ArgumentList $quoted -NoNewWindow -PassThru
$handle = $process.Handle
try {
    $process.WaitForExit()
    $process.Refresh()
    $result = $process.ExitCode
}
finally { $process.Dispose() }
if ($result -ne 0) { exit $result }
$elf = Join-Path $projectRoot ('Debug\'+$name+'.elf')
if (!(Test-Path -LiteralPath $elf -PathType Leaf)) { throw 'The builder did not produce the selected ELF.' }
exit 0
