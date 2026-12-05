param([string]$BuildDir = '.')
$ErrorActionPreference = 'Stop'
$build = [IO.Path]::GetFullPath($BuildDir)
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
& (Join-Path $PSScriptRoot 'validate_configuration.ps1') -ProjectRoot $root
$profile = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $root 'ra6m3_project.json') | ConvertFrom-Json
$inputPath = Join-Path $build 'fsp_gen.lld'
if (!(Test-Path -LiteralPath $inputPath)) { throw 'Generate FSP Project Content before building.' }
$text = [IO.File]::ReadAllText($inputPath).Replace("`r`n","`n")
function ProjectionLine([string]$Anchor) {
    return '(?m)^[\t ]*'+[regex]::Escape($Anchor)+'[\t ]*(?=\n|\z)'
}
function ReplaceProjection([string]$Source,[string]$Pattern,[string]$Replacement) {
    $found = [regex]::Matches($Source,$Pattern)
    if ($found.Count -ne 1) { throw ('Unsupported FSP linker projection: expected one '+$Pattern) }
    # Literal insertion preserves linker $$ symbols and replacement text.
    return $Source.Remove($found[0].Index,$found[0].Length).Insert($found[0].Index,$Replacement)
}
foreach ($anchor in @('KEEP(*(.fixed_vectors))', '*bsp_linker.?*(.rodata.*)',
                       '*(.ram_from_flash)', '*(.ram_code_from_flash)')) {
    if ([regex]::Matches($text,(ProjectionLine $anchor)).Count -ne 1) {
        throw ('Unsupported FSP linker projection: expected one '+$anchor)
    }
}
if ([regex]::Matches($text,[regex]::Escape('.flash.endof ALIGN(.,512)')).Count -ne 1) {
    throw 'Unsupported FSP linker projection: expected one .flash.endof ALIGN(.,512)'
}
$memory = "INCLUDE memory_regions.lld`nRAM_LENGTH = 0x9FFE0;`n"
if ($profile.role -eq 'App') {
    $memory += "FLASH_START = 0x10600;`nFLASH_LENGTH = 0x1E7A00;`nFLASH_GAP_START = 0x10400;`nFLASH_GAP_LENGTH = 0x200;`n"
    $text = ReplaceProjection $text '(?m)^[\t ]*RAM[\t ]+\(rwx\)' ('  APP_HEADER (rx) : ORIGIN = 0x10000, LENGTH = 0x400'+"`n  RAM (rwx)")
    $header = @'
  .app_header 0x10000 :
  {
    FILL(0xFFFFFFFF)
    KEEP(*(.app_prefix))
    . = ADDR(.app_header) + 0x100;
    KEEP(*(.app_metadata))
    . = ADDR(.app_header) + 0x200;
    KEEP(*(.app_descriptor))
    . = ADDR(.app_header) + 0x400;
  } > APP_HEADER
'@
    $text = ReplaceProjection $text '(?m)^[\t ]*SECTIONS[\t ]*\n[\t ]*\{' ('SECTIONS'+"`n{`n"+$header)
    $vectors = @'
  KEEP(*(.application_vectors))
  ASSERT(. <= __flash_vectors$$Base + 448, "A3V1 ICU vector overflow")
  FILL(0x00000000)
  . = __flash_vectors$$Base + 448;
'@
    $text = ReplaceProjection $text (ProjectionLine 'KEEP(*(.application_vectors))') $vectors
    # Do not allow generated BSP init tables to occupy the A3V1 vector gap.
    $pattern = '(?s)(__flash_readonly_gap\$\$\s*:.*?\})\s*> FLASH_GAP'
    if ([regex]::Matches($text,$pattern).Count -ne 1) { throw 'Readonly-gap anchor changed.' }
    $text = [regex]::Replace($text,$pattern,'$1 > FLASH')
    $options = [regex]::Matches($text,'(?m)^[\t ]*/\*{5} OPTION_SETTING_OFS0')
    if ($options.Count -ne 1) { throw 'Option-section anchor changed.' }
    $index = $options[0].Index
    $text = $text.Insert($index, "  .app_crc ALIGN(.,4) : { LONG(0xFFFFFFFF) } > FLASH`n")
    $text += "`nASSERT(ADDR(.app_header) == 0x10000, `"A3V1 header moved`")`n"
    $text += "ASSERT(ADDR(__flash_vectors`$`$) == 0x10400, `"A3V1 vectors moved`")`n"
    $text += "ASSERT(ADDR(.app_crc)+4 <= 0x1F8000, `"App overlaps reserved block`")`n"
} elseif ($profile.role -eq 'Boot') {
    $memory += "FLASH_LENGTH = 0xFBC0;`n"
    # FSP's Code Flash PE functions already use .ram_from_flash. Active IRQ
    # closures also execute from RAM, allowing IIC clock service during erase.
    $ram = @'
  *(.ram_from_flash)
  *r_iic_slave.o(.text* .rodata*)
  *r_sci_uart.o(.text* .rodata*)
  *r_gpt.o(.text* .rodata*)
  *ra6m3_i2c.o(.text* .rodata*)
  *ra6m3_uart.o(.text* .rodata*)
  *ra6m3_board.o(.text* .rodata*)
  *isp_i2c_mailbox.o(.text* .rodata*)
  *hal_data.o(.rodata*)
  *memcpy*.o(.text* .rodata*)
  *memset*.o(.text* .rodata*)
  *bzero*.o(.text* .rodata*)
  *(.text.tmr_1ms_IRQ .text.tick_counter .text.get_tick)
  . = ALIGN(4);
  LONG(0xBF00BF00) LONG(0xBF00BF00) LONG(0xBF00BF00)
'@
    $text = ReplaceProjection $text (ProjectionLine '*(.ram_from_flash)') $ram
    $text += "`nASSERT(__ddsc_FLASH_END <= 0x10000, `"Boot exceeds 64 KiB`")`n"
}
$text += "`nASSERT(__ddsc_RAM_END <= 0x2007FFE0, `"RAM overlaps handoff reservation`")`n"
[IO.File]::WriteAllText((Join-Path $build 'isp_layout.lld'),$memory+$text,(New-Object Text.UTF8Encoding($false)))
