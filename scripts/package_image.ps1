param([string]$BuildDir = '.')
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$build = [IO.Path]::GetFullPath($BuildDir)
$profile = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $root 'ra6m3_project.json') | ConvertFrom-Json
[xml]$project = [IO.File]::ReadAllText((Join-Path $root '.project'))
$name = [string]$project.projectDescription.name
$elf = Join-Path $build ($name+'.elf')
$tool = (Get-Command llvm-objcopy -ErrorAction SilentlyContinue).Source
if (!$tool) {
    $tool = 'C:/Renesas/e2_studio/toolchains/llvm_arm/ATfE-22.1.0-Windows-x86_64/bin/llvm-objcopy.exe'
}
if (!(Test-Path -LiteralPath $elf) -or !(Test-Path -LiteralPath $tool)) { throw 'Selected ELF/LLVM objcopy is missing.' }
function Invoke-Objcopy([string[]]$Arguments) {
    & $tool @Arguments
    if ($LASTEXITCODE) { throw ('LLVM objcopy failed: '+$LASTEXITCODE) }
}
function Write-AppHex([byte[]]$Bytes,[string]$Path) {
    $lines=New-Object Text.StringBuilder
    $upper=-1
    for($at=0;$at -lt $Bytes.Length;$at+=16) {
        $address=0x10000+$at
        $nextUpper=$address -shr 16
        if($nextUpper -ne $upper) {
            $upper=$nextUpper
            $check=(-(2+4+($upper -shr 8)+($upper -band 255))) -band 255
            [void]$lines.AppendLine((':02000004{0:X4}{1:X2}' -f $upper,$check))
        }
        $size=[Math]::Min(16,$Bytes.Length-$at)
        $low=$address -band 65535
        $sum=$size+($low -shr 8)+($low -band 255)
        [void]$lines.Append((':{0:X2}{1:X4}00' -f $size,$low))
        for($index=0;$index -lt $size;$index++) {
            $value=$Bytes[$at+$index]
            $sum+=$value
            [void]$lines.Append($value.ToString('X2'))
        }
        [void]$lines.AppendLine(((-$sum) -band 255).ToString('X2'))
    }
    [void]$lines.AppendLine(':00000001FF')
    [IO.File]::WriteAllText($Path,$lines.ToString(),[Text.Encoding]::ASCII)
}
if ($profile.role -eq 'App') {
    if (!('Ra6m3ImageCrc' -as [type])) {
        Add-Type -TypeDefinition @'
public static class Ra6m3ImageCrc {
    public static byte[] Padded(byte[] source, int size) {
        byte[] bytes=new byte[size];
        for(int i=0;i<size;i++) bytes[i]=255;
        System.Array.Copy(source,bytes,source.Length-4);
        return bytes;
    }
    public static uint Calculate(byte[] bytes, int size) {
        uint crc=0xFFFFFFFFu;
        for(int i=0;i<size;i++) {
            crc^=bytes[i];
            for(int bit=0;bit<8;bit++) crc=(crc>>1)^((crc&1u)!=0?0xEDB88320u:0u);
        }
        return crc^0xFFFFFFFFu;
    }
}
'@
    }
    $bin = Join-Path $build ($name+'_update.bin')
    Invoke-Objcopy @('-O','binary','--gap-fill=0xFF',$elf,$bin)
    $bytes = [IO.File]::ReadAllBytes($bin)
    if ($bytes.Length -lt 0x608 -or $bytes.Length -gt 0x1E8000 -or ($bytes.Length -band 3)) {
        throw 'App size is outside the A3V1 contract.'
    }
    if ([BitConverter]::ToUInt32($bytes,0x200) -ne 0x31563341 -or
        [BitConverter]::ToUInt32($bytes,0x21C) -ne 0 -or
        [BitConverter]::ToUInt32($bytes,0) -ne [BitConverter]::ToUInt32($bytes,0x400) -or
        [BitConverter]::ToUInt32($bytes,4) -ne [BitConverter]::ToUInt32($bytes,0x404)) {
        throw 'App prefix or A3V1 descriptor is not linked correctly.'
    }
    [Array]::Copy([BitConverter]::GetBytes([uint32]$bytes.Length),0,$bytes,0x118,4)
    $crc = [Ra6m3ImageCrc]::Calculate($bytes,$bytes.Length-4)
    [Array]::Copy([BitConverter]::GetBytes($crc),0,$bytes,$bytes.Length-4,4)
    [IO.File]::WriteAllBytes($bin,$bytes)
    $header = Join-Path $build ($name+'.package-header.bin')
    $trailer = Join-Path $build ($name+'.package-crc.bin')
    [IO.File]::WriteAllBytes($header,[byte[]]$bytes[0..1023])
    [IO.File]::WriteAllBytes($trailer,[BitConverter]::GetBytes($crc))
    Invoke-Objcopy @('--update-section',('.app_header='+$header),'--update-section',('.app_crc='+$trailer),$elf)
    $testRoot = Join-Path $root 'test_bins/auto'
    [void][IO.Directory]::CreateDirectory($testRoot)
    foreach ($size in @(65536,131072,262144,524288,1048576,1998848)) {
        if ($size -lt $bytes.Length) { continue }
        $test = [Ra6m3ImageCrc]::Padded($bytes,$size)
        [Array]::Copy([BitConverter]::GetBytes([uint32]$size),0,$test,0x118,4)
        $testCrc = [Ra6m3ImageCrc]::Calculate($test,$size-4)
        [Array]::Copy([BitConverter]::GetBytes($testCrc),0,$test,$size-4,4)
        $testPath = Join-Path $testRoot ($name+'_test_FF_app'+($size/1024).ToString('0000')+'KiB.bin')
        [IO.File]::WriteAllBytes($testPath,$test)
    }
    Write-Output ('A3V1 App BIN: '+$bytes.Length+' bytes; CRC32=0x'+$crc.ToString('X8'))
    Write-AppHex -Bytes $bytes -Path (Join-Path $build ($name+'.hex'))
} else {
    Invoke-Objcopy @('-O','ihex',$elf,(Join-Path $build ($name+'.hex')))
}
Invoke-Objcopy @('-O','srec',$elf,(Join-Path $build ($name+'.srec')))
