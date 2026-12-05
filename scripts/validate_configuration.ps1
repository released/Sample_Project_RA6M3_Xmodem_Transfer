param([string]$ProjectRoot = (Join-Path $PSScriptRoot '..'))
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath($ProjectRoot)
$profile=Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $root 'ra6m3_project.json') | ConvertFrom-Json
[xml]$config=[IO.File]::ReadAllText((Join-Path $root 'configuration.xml'))
$header=[IO.File]::ReadAllText((Join-Path $root 'src/isp_project_config.h'))
$hal=[IO.File]::ReadAllText((Join-Path $root 'ra_gen/hal_data.c'))
$pins=[IO.File]::ReadAllText((Join-Path $root 'ra_gen/pin_data.c'))
$clock=[IO.File]::ReadAllText((Join-Path $root 'ra_gen/bsp_clock_cfg.h'))
function Number([string]$Name) {
    $match=[regex]::Match($header,'(?m)^#define\s+'+$Name+'\s+\((0x[0-9A-Fa-f]+|[0-9]+)[UuLl]*\)')
    if(!$match.Success){throw ('Expected explicit numeric link setting: '+$Name)}
    $value=$match.Groups[1].Value
    if($value.StartsWith('0x')){return [Convert]::ToUInt32($value.Substring(2),16)}
    return [uint32]$value
}
function Property($Module,[string]$Name) {
    $entries=@($Module.property | Where-Object id -eq $Name)
    if($entries.Count -ne 1){throw ('Missing FSP property: '+$Name)}
    return [string]$entries[0].value
}
if($profile.target -cne 'R7FA6M3AH3CFC' -or $profile.fsp -cne '6.7.0' -or
   $profile.role -cnotin @('Boot','App','Transfer') -or $profile.bus -cnotin @('UART','I2C','Xmodem')){
    throw 'Unsupported RA6M3 project profile.'
}
foreach($setting in @('BSP_CFG_XTAL_HZ\s+\(24000000\)',
    'BSP_CFG_PLL_SOURCE\s+\(BSP_CLOCKS_SOURCE_CLOCK_MAIN_OSC\)',
    'BSP_CFG_CLOCK_SOURCE\s+\(BSP_CLOCKS_SOURCE_CLOCK_PLL\)',
    'BSP_CFG_PLL_DIV\s+\(BSP_CLOCKS_PLL_DIV_2\)','BSP_CFG_PLL_MUL\s+BSP_CLOCKS_PLL_MUL\(20U,0U\)',
    'BSP_CFG_ICLK_DIV\s+\(BSP_CLOCKS_SYS_CLOCK_DIV_2\)',
    'BSP_CFG_PCLKA_DIV\s+\(BSP_CLOCKS_SYS_CLOCK_DIV_2\)',
    'BSP_CFG_PCLKB_DIV\s+\(BSP_CLOCKS_SYS_CLOCK_DIV_4\)',
    'BSP_CFG_PCLKD_DIV\s+\(BSP_CLOCKS_SYS_CLOCK_DIV_2\)',
    'BSP_CFG_FCLK_DIV\s+\(BSP_CLOCKS_SYS_CLOCK_DIV_4\)')){
    if($clock -notmatch $setting){throw 'The selected 120MHz clock profile changed; review timer/UART/Flash together.'}
}
$rate=Number 'ISP_BUS_RATE'
$moduleName=if($profile.bus -eq 'I2C'){'g_i2c_data'}else{'g_uart_data'}
$nameProperty=if($profile.bus -eq 'I2C'){'module.driver.i2c_slave.name'}else{'module.driver.uart.name'}
$modules=@($config.raConfiguration.raModuleConfiguration.module | Where-Object {
    @($_.property | Where-Object { $_.id -eq $nameProperty -and $_.value -eq $moduleName }).Count -eq 1
})
if($modules.Count -ne 1){throw 'The selected FSP data module is missing or duplicated.'}
$module=$modules[0]
if($profile.bus -eq 'I2C'){
    $address=Number 'ISP_I2C_ADDRESS'
    if($address -lt 8 -or $address -gt 0x77 -or $rate -notin @(100000,400000) -or
       (Number 'ISP_LINK_PARAMETER_0') -ne $rate -or (Number 'ISP_LINK_PARAMETER_1') -ne $address -or
       (Number 'ISP_POLICY_UART_BAUD') -ne 0 -or
       (Property $module 'module.driver.i2c_slave.channel') -ne '2'){
        throw 'IIC2 metadata/rate/address settings disagree.'
    }
    $configuredAddress=Property $module 'module.driver.i2c_slave.slave'
    $configuredAddress=if($configuredAddress.StartsWith('0x')){[Convert]::ToUInt32($configuredAddress.Substring(2),16)}else{[uint32]$configuredAddress}
    $expectedRate=if($rate -eq 100000){'module.driver.i2c_slave.rate.rate_standard'}else{'module.driver.i2c_slave.rate.rate_fast'}
    if($configuredAddress -ne $address -or (Property $module 'module.driver.i2c_slave.rate') -cne $expectedRate -or
       (Property $module 'module.driver.i2c_slave.scl_low_hold_wait_enable') -cne 'module.driver.i2c_slave.scl_low_hold_wait_enable.enabled'){
        throw 'FSP IIC2 settings disagree; update configuration and Generate Project Content.'
    }
    if($hal -notmatch ('(?s)g_i2c_data_cfg\s*=.*?\.slave\s*=\s*'+[regex]::Escape(('0x{0:X}' -f $address))+'\s*,')){
        throw 'Generated IIC2 address is stale.'
    }
    $generatedRate=if($rate -eq 100000){'I2C_SLAVE_RATE_STANDARD'}else{'I2C_SLAVE_RATE_FAST'}
    if($hal -notmatch ('\.rate\s*=\s*'+$generatedRate+'\s*,') -or
       $hal -notmatch '\.clock_stretching_enable\s*=\s*true'){
        throw 'Generated IIC2 timing/stretching settings are stale.'
    }
    $required=@('05_PIN_11','05_PIN_12')
}else{
    if($rate -lt 300 -or $rate -gt 2000000 -or (Number 'ISP_POLICY_UART_BAUD') -ne $rate -or
       (Number 'ISP_LINK_PARAMETER_0') -ne 0 -or (Number 'ISP_LINK_PARAMETER_1') -ne 0 -or
       (Property $module 'module.driver.uart.channel') -ne '8' -or
       (Property $module 'module.driver.uart.baud') -ne [string]$rate){
        throw 'SCI8 FSP baud and image/live link contract disagree.'
    }
    $match=[regex]::Match($hal,'(?s)g_uart_data_baud_setting\s*=\s*\{(.*?)\};')
    if(!$match.Success){throw 'Generated SCI8 baud settings are missing.'}
    $baud=$match.Groups[1].Value
    $settings=@{}
    foreach($field in @('abcse','abcs','bgdm','brme','cks','brr','mddr')){
        $value=[regex]::Match($baud,'\.'+$field+'\s*=\s*(?:\(uint8_t\)\s*)?(true|false|[0-9]+)')
        if(!$value.Success){throw ('Unknown generated baud syntax: '+$field)}
        $literal=$value.Groups[1].Value
        $settings[$field]=if($literal -eq 'true'){1}elseif($literal -eq 'false'){0}else{[int]$literal}
    }
    $divisor=if($settings.abcse){6.0}else{32.0/[Math]::Pow(2,$settings.abcs+$settings.bgdm)}
    $divisor*=[Math]::Pow(4,$settings.cks)*($settings.brr+1)
    $actual=120000000.0/$divisor
    if($settings.brme){$actual*=($settings.mddr -band 255)/256.0}
    if([Math]::Abs($actual-$rate)*100.0 -gt $rate*2.0){throw 'Generated SCI8 registers disagree with the requested baud by more than2%.'}
    $required=@('01_PIN_04','01_PIN_05')
}
foreach($pin in @('06_PIN_13','06_PIN_14','04_PIN_03')+$required){
    if(!$pins.Contains('BSP_IO_PORT_'+$pin)){throw ('Generated board pin missing: '+$pin)}
}
if($pins -match '\.pin\s*=\s*BSP_IO_PORT_02_PIN_01'){throw 'P201/MD must remain reserved for the boot strap.'}
Write-Output ('RA6M3 configuration valid: '+$profile.bus+' '+$profile.role)
