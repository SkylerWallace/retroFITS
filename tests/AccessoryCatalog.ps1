$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$passives = Import-Csv "$root/build/passives.csv"
$schema = Get-Content -Raw "$root/retroFITS.schema.json" | ConvertFrom-Json
$ids = $schema.properties.outfits.items.properties.passives.properties.effects.items.enum
if (Compare-Object $ids $passives.Id -CaseSensitive) {
    throw 'The author schema and runtime passive IDs differ.'
}

$catalog = Import-Csv "$root/docs/PlayerEquipmentEffects.csv" | Where-Object {
    $_.'Equipment row' -like 'E_ACC_*' -and (
        $_.'Native effect types' -or $_.'Status resistance array' -ne '[]' -or
        $_.'Attribute resistance array' -ne '[]')
}
# The two opening statuses have dedicated controls and must not also merge an accessory.
$covered = @($passives | Where-Object Accessory | ForEach-Object { $_.Accessory })
if (($passives | Where-Object Id -eq 'haste').Status -ne 'BSC_Haste') {
    throw 'The Hermes Shoes effect must grant Haste.'
}
$covered += 'E_ACC_0232', 'E_ACC_0008'
$difference = Compare-Object $catalog.'Equipment row' $covered -CaseSensitive
if ($difference) {
    throw "Accessory coverage differs from the game catalog. $($difference.InputObject)"
}
Write-Output "Verified $($covered.Count) accessory effects and $($ids.Count) schema IDs."
