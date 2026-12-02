$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$tables = Get-ChildItem (Join-Path $root "firmware") -Filter "partitions.csv" -Recurse
$reference = Get-Content (Join-Path $root "firmware\HeatingControl\partitions.csv")
$failed = $false

foreach ($table in $tables) {
  $content = Get-Content $table.FullName
  $nonComment = $content | Where-Object { $_ -and $_ -notmatch "^#" }
  if ($nonComment.Count -ne 5) {
    Write-Error "Invalid partition row count: $($table.FullName)"
    $failed = $true
  }
  if (($content -join "`n") -ne ($reference -join "`n")) {
    Write-Error "Partition table differs from unified layout: $($table.FullName)"
    $failed = $true
  }
}
if ($failed) { exit 1 }
Write-Host "Unified partition layout validated."
