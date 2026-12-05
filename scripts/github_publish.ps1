# Project-local, exact-scope updater. No build, device operation or repository creation.
param([switch]$CheckLocal,[switch]$DryRun,[switch]$Yes,
      [string]$RulesSha256='', [string]$Message='Update validated RA6M3 example')
$ErrorActionPreference='Stop'
function Invoke-ProjectProcess([string]$Program,[string[]]$Arguments,[int[]]$Allowed=@(0)) {
    $info=New-Object Diagnostics.ProcessStartInfo
    $info.FileName=(Get-Command $Program -CommandType Application -ErrorAction Stop|Select-Object -First 1).Source
    $info.Arguments=($Arguments|ForEach-Object {'"'+[regex]::Replace([regex]::Replace($_,'(\\*)"','$1$1\"'),'(\\+)$','$1$1')+'"'}) -join ' '
    $info.UseShellExecute=$false; $info.CreateNoWindow=$true
    $info.RedirectStandardOutput=$true; $info.RedirectStandardError=$true
    $info.StandardOutputEncoding=New-Object Text.UTF8Encoding($false)
    $info.StandardErrorEncoding=New-Object Text.UTF8Encoding($false)
    $info.EnvironmentVariables['GIT_TERMINAL_PROMPT']='0'
    $info.EnvironmentVariables['GCM_INTERACTIVE']='Never'
    $process=New-Object Diagnostics.Process; $process.StartInfo=$info
    try {
        [void]$process.Start()
        $out=$process.StandardOutput.ReadToEndAsync(); $err=$process.StandardError.ReadToEndAsync()
        $process.WaitForExit()
        if($process.ExitCode -notin $Allowed){throw ($Program+' failed: '+$err.Result+$out.Result)}
        return $out.Result.TrimEnd()
    } finally {$process.Dispose()}
}
function Get-ProjectHash([string]$File) {
    $bytes=[IO.File]::ReadAllBytes($File)
    if([IO.Path]::GetExtension($File) -notin @('.hex','.bin','.pdf')){
        $encoding=New-Object Text.UTF8Encoding($false,$true)
        $bytes=$encoding.GetBytes($encoding.GetString($bytes).Replace("`r`n","`n"))
    }
    return Get-FirstPublicationHash $bytes
}
try {
    if(@($CheckLocal,$DryRun,$Yes|Where-Object {$_}).Count -gt 1){throw 'Select local check, preview or publication separately'}
    if([string]::IsNullOrWhiteSpace($Message)){throw 'Commit message is required'}
    $root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..')).TrimEnd('\')
    . (Join-Path $PSScriptRoot 'first_publication_review.ps1')
    $configPath=Join-Path $PSScriptRoot 'github_repository.json'
    $config=Get-Content -LiteralPath $configPath -Raw -Encoding UTF8|ConvertFrom-Json
    $name=Split-Path -Leaf $root
    if($name -cnotin @('Sample_Project_RA6M3_UART_Transfer','Sample_Project_RA6M3_ISP_Boot_loader_UART','Sample_Project_RA6M3_ISP_Boot_loader_UART_app',
                      'Sample_Project_RA6M3_Xmodem_Transfer','Sample_Project_RA6M3_ISP_Boot_loader_Xmodem','Sample_Project_RA6M3_ISP_Boot_loader_Xmodem_app') -or
       $config.repository -cne ('released/'+$name) -or $config.visibility -cne 'PUBLIC' -or $config.branch -cne 'main'){
        throw 'Unexpected project/destination; only the selected UART/Xmodem triplets are supported'
    }
    $files=@($config.files)
    if(!$files.Count -or @($files|Sort-Object -Unique).Count -ne $files.Count){throw 'Exact file list must be nonempty and unique'}
    $lines=@(); $firmware=@()
    [string[]]$orderedFiles=$files
    [Array]::Sort($orderedFiles,[StringComparer]::Ordinal)
    foreach($relative in $orderedFiles){
        if($relative -isnot [string] -or $relative -match '(^/|[\\:]|(?:^|/)\.\.(?:/|$)|^docs/internal/|\.log$|^github_push\.bat$|^AGENTS\.md$|\.launch$|\.jlink$)'){
            throw ('Refused public path: '+$relative)
        }
        $file=[IO.Path]::GetFullPath((Join-Path $root $relative))
        if(!$file.StartsWith($root+'\',[StringComparison]::OrdinalIgnoreCase) -or !(Test-Path -LiteralPath $file -PathType Leaf)){throw ('Missing/redirected file: '+$relative)}
        $cursor=$file
        while($cursor.Length -ge $root.Length){
            if((Get-Item -LiteralPath $cursor -Force).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Public source must not traverse a link'}
            if($cursor -ieq $root){break}; $cursor=[IO.Path]::GetDirectoryName($cursor)
        }
        $line=$relative+' '+(Get-ProjectHash $file)
        $lines+=$line
        if($relative -match '^(src/|ra/|ra_gen/|ra_cfg/|Debug/|test_bins/)|^(\.project|\.cproject|configuration.xml|ra6m3_project.json|makefile.targets)$'){$firmware+=$line}
    }
    $snapshot=Get-FirstPublicationTextHash ($lines -join "`n")
    $firmwareHash=Get-FirstPublicationTextHash ($firmware -join "`n")
    if($firmwareHash -cne $config.board_accepted_firmware_sha256){throw 'Current source/images differ from the board-accepted firmware binding'}
    Write-Output ('SNAPSHOT '+$snapshot+'; FIRMWARE '+$firmwareHash+'; FILES '+$files.Count)
    if($CheckLocal){Write-Output 'LOCAL CHECK PASS: no Git/network/device mutations';exit 0}
    if(!$config.publication_enabled){throw 'Repository creation/visibility is pending authorization; no publication'}
    function Git([string[]]$Arguments,[int[]]$Allowed=@(0)){return Invoke-ProjectProcess 'git' (@('-C',$root,'-c','core.quotepath=false','-c','core.whitespace=blank-at-eol,blank-at-eof,space-before-tab,cr-at-eol')+$Arguments) $Allowed}
    if(!(Test-Path -LiteralPath (Join-Path $root '.git') -PathType Container)){throw 'Initialize only this reviewed project after explicit setup authorization'}
    if((Git @('rev-parse','--show-toplevel')).Replace('/','\') -ine $root -or (Git @('branch','--show-current')) -cne 'main'){throw 'Wrong Git root or branch'}
    if((Git @('remote','get-url','origin')) -cne ('https://github.com/'+$config.repository+'.git') -or
       (Git @('remote','get-url','--push','origin')) -cne ('https://github.com/'+$config.repository+'.git')){throw 'Wrong fetch/push destination'}
    if(Git @('diff','--cached','--name-only')){throw 'Existing staged work preserved'}
    foreach($marker in @('index.lock','MERGE_HEAD','CHERRY_PICK_HEAD','rebase-merge','rebase-apply')){
        if(Test-Path -LiteralPath (Join-Path $root ('.git/'+$marker))){throw 'Active Git operation preserved'}
    }
    $identity=Invoke-ProjectProcess 'gh' @('api',('repos/'+$config.repository))|ConvertFrom-Json
    if($identity.full_name -cne $config.repository -or $identity.private -or $identity.archived -or $identity.default_branch -cne 'main'){throw 'Live PUBLIC/main identity differs'}
    $refs=Git @('ls-remote','origin')
    $initial=![bool]$refs
    $head=Git @('rev-parse','--verify','HEAD') @(0,128)
    $review=$null
    if($initial){
        if($head){throw 'Existing outgoing history requires separate initial-scope review'}
        $review=Assert-FirstPublicationReview -Root $root -Domain mcu -Repository $config.repository -Visibility public -Branch main -SnapshotSha256 $snapshot -RulesSha256 $RulesSha256 -FirmwareRelated $true
    } else {
        $remote=Git @('ls-remote','origin','refs/heads/main')
        if(!$head -or ($remote -split '\s+')[0] -cne $head){throw 'Remote/HEAD differ; preserve work and reconcile before publishing'}
        foreach($tracked in ((Git @('ls-files')) -split "`n")){if($tracked.TrimEnd("`r") -cnotin $files){throw 'Tracked file outside the exact reviewed scope'}}
    }
    if($DryRun){Write-Output 'DRY RUN PASS: no stage/commit/push';exit 0}
    if(!$Yes -and (Read-Host 'Commit/push this exact reviewed project? Type PUSH') -cne 'PUSH'){Write-Output 'CANCELED';exit 0}
    # Recheck every selected worktree input immediately before staging.
    foreach($line in $lines){$relative=$line.Substring(0,$line.Length-65);if(($relative+' '+(Get-ProjectHash (Join-Path $root $relative))) -cne $line){throw 'Reviewed input changed'}}
    if($review){Assert-FirstPublicationSeal $review}
    [void](Git (@('add','--')+$files))
    $format=Git @('diff','--cached','--check') @(0,2)
    if($format){
        if(!$initial){throw ('New whitespace/conflict diagnostic: '+$format)}
        $accepted=0
        foreach($diagnostic in ($format -split "`n")){
            $diagnostic=$diagnostic.TrimEnd("`r")
            if(!$diagnostic -or $diagnostic.StartsWith('+')){continue}
            if($diagnostic -cnotmatch '^(.+):[0-9]+: (trailing whitespace|new blank line at EOF)\.$'){throw ('Unreviewed format diagnostic: '+$diagnostic)}
            $relative=$Matches[1]
            $binding=$config.reviewed_initial_whitespace.PSObject.Properties[$relative]
            if(!$binding -or $binding.Value -cne (Get-ProjectHash (Join-Path $root $relative))){throw ('Initial whitespace source was not reviewed: '+$relative)}
            $accepted++
        }
        Write-Output ('Reviewed initial SDK/template whitespace diagnostics: '+$accepted+'; unchanged source hashes verified')
    }
    foreach($staged in ((Git @('diff','--cached','--name-only')) -split "`n")){if($staged -and $staged.TrimEnd("`r") -cnotin $files){throw 'Staged file outside exact scope'}}
    $blobs=@{}
    foreach($relative in $files){
        $expected=Git @('hash-object',('--path='+$relative),'--',$relative)
        $actual=Git @('rev-parse',(':'+$relative))
        if($actual -cne $expected){throw ('Index/worktree mismatch: '+$relative)}
        $blobs[$relative]=$actual
    }
    if(!(Git @('diff','--cached','--name-only'))){Write-Output 'UNCHANGED';exit 0}
    if($review){Assert-FirstPublicationSeal $review}
    [void](Git @('commit','-m',$Message))
    $candidate=Git @('rev-parse','HEAD')
    $tree=@((Git @('ls-tree','-r','--name-only',$candidate)) -split "`n"|ForEach-Object {$_.TrimEnd("`r")})
    if(@(Compare-Object ($files|Sort-Object) ($tree|Sort-Object)).Count){throw 'Committed tree differs from exact scope'}
    foreach($relative in $files){if((Git @('rev-parse',($candidate+':'+$relative))) -cne $blobs[$relative]){throw 'Committed content differs from reviewed index'}}
    if($review){Assert-FirstPublicationHead $review (Git @('rev-parse','HEAD')) $candidate;Assert-FirstPublicationSeal $review}
    if((Git @('ls-remote','origin')) -cne $refs){throw 'Remote changed; local commit retained'}
    if((Git @('rev-parse','HEAD')) -cne $candidate){throw 'HEAD changed; reviewed candidate was not pushed'}
    [void](Git @('push','-u','origin','main'))
    if(((Git @('ls-remote','origin','refs/heads/main')) -split '\s+')[0] -cne $candidate){throw 'Push response unconfirmed; reconcile remote before another write'}
    Write-Output ('PUSH VERIFIED '+$config.repository+' '+$candidate)
    exit 0
} catch {Write-Error $_.Exception.Message -ErrorAction Continue;exit 1}
