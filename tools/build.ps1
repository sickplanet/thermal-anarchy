param(
  [ValidateSet("doit_esp32_devkit_v1")][string]$Board = "doit_esp32_devkit_v1",
  [ValidateSet("Central","Room","Server","CentralServer")][string]$Profile = "",
  [string]$PinConfig = "",
  [string]$Port = "",
  [switch]$Wizard,
  [switch]$Flash,
  [switch]$UploadLittleFs,
  [int]$TimeoutSeconds = 600
)

$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if($Wizard -or [string]::IsNullOrWhiteSpace($Profile)){
  Write-Host "ThermalAnarchy firmware wizard" -ForegroundColor Cyan
  $profileChoice = Read-Host "Profile [Central/Room/Server/CentralServer] (default Central)"
  if([string]::IsNullOrWhiteSpace($profileChoice)){ $profileChoice="Central" }
  if($profileChoice -notin @("Central","Room","Server","CentralServer")){ throw "Invalid profile: $profileChoice" }
  $Profile=$profileChoice
  $portInput=Read-Host "COM port (leave blank to build only)"
  if($portInput){ $Port=$portInput.Trim(); $Flash=$true }
  $PinInput=Read-Host "Pin config JSON (leave blank for board default)"
  if($PinInput){ $PinConfig=$PinInput }
  $uploadFsInput=Read-Host "Upload LittleFS web assets? [y/N]"
  $UploadLittleFs=$uploadFsInput -match '^[yY]'
} elseif([string]::IsNullOrWhiteSpace($Profile)){
  throw "Specify -Profile or use -Wizard."
}

if([string]::IsNullOrWhiteSpace($Port)){
  $ports=[System.IO.Ports.SerialPort]::GetPortNames()
  if($ports.Count){ Write-Host ("Detected ports: "+($ports -join ", ")) }
}
$profileDefine = switch ($Profile) {
  "Central" { "-DHC_PROFILE_CENTRAL" }
  "Room" { "-DHC_PROFILE_ROOM" }
  "Server" { "-DHC_PROFILE_SERVER" }
  "CentralServer" { "-DHC_PROFILE_CENTRAL_SERVER" }
}
$fqbn = switch($Board){
  "doit_esp32_devkit_v1"{"esp32:esp32:esp32doit-devkit-v1"}
}
$arduinoCli = Get-Command arduino-cli -ErrorAction SilentlyContinue
if (-not $arduinoCli) { throw "arduino-cli is required; install it and add it to PATH." }

$sketch = Join-Path $root "firmware\ThermalAnarchy"
$documents = [Environment]::GetFolderPath("MyDocuments")
$buildRoot = Join-Path $documents "ThermalAnarchy-build"
$buildDir = Join-Path $buildRoot $Profile
$buildCache = Join-Path $buildRoot "cache"
New-Item -ItemType Directory -Force -Path $buildDir,$buildCache | Out-Null
$partition = Join-Path $sketch "partitions.csv"
$libraries = Join-Path $root "libraries"
$pinDefines = ""
if ($PinConfig) {
  $resolvedPinConfig = Resolve-Path $PinConfig -ErrorAction Stop
  $json = Get-Content $resolvedPinConfig -Raw | ConvertFrom-Json
  if ($json.schema -ne 1 -or -not $json.pins) { throw "Invalid pin configuration schema: $resolvedPinConfig" }
  $pinDefines = "-DHC_CUSTOM_PIN_CONFIG=1"
}

$extraFlags = "$profileDefine $pinDefines"
$args = @("compile", "--fqbn", $fqbn, "--libraries", $libraries, "--jobs", "32", "--build-cache-path", $buildCache, "--build-property", "build.extra_flags=$extraFlags", "--build-property", "build.partitions=heater_control", "--build-property", "upload.maximum_size=1572864", "--build-path", $buildDir, $sketch)
Write-Host ("arduino-cli " + ($args -join " "))
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
$process = Start-Process -FilePath $arduinoCli.Source -ArgumentList $args -RedirectStandardOutput (Join-Path $buildDir "build.stdout.log") -RedirectStandardError (Join-Path $buildDir "build.stderr.log") -NoNewWindow -PassThru
if (-not $process.WaitForExit($TimeoutSeconds * 1000)) {
  $process.Kill()
  throw "arduino-cli timed out after $TimeoutSeconds seconds."
}
if (Test-Path (Join-Path $buildDir "build.stdout.log")) { Get-Content (Join-Path $buildDir "build.stdout.log") }
if (Test-Path (Join-Path $buildDir "build.stderr.log")) { Get-Content (Join-Path $buildDir "build.stderr.log") }
if ($process.ExitCode -ne 0) { throw "Build failed with exit code $($process.ExitCode)." }
$warningLimit = 1400000
$hardLimit = 1572864
$bins = Get-ChildItem $buildDir -Filter "*.bin" -File -Recurse -ErrorAction SilentlyContinue
foreach ($bin in $bins) {
  $size = $bin.Length
  if ($size -gt $hardLimit) {
    throw "Binary $($bin.Name) is $size bytes; exceeds 1.5 MiB OTA slot ($hardLimit bytes)."
  }
  if ($size -gt $warningLimit) {
    Write-Warning "Binary $($bin.Name) is $size bytes; exceeds review warning threshold $warningLimit bytes."
  } else {
    Write-Host "Binary $($bin.Name): $size bytes."
  }
}

if(-not $Flash -and -not $Wizard){
  $flashChoice=Read-Host "Build complete. Flash $Profile now? [y/N]"
  if($flashChoice -match '^[yY]'){
    $Port=Read-Host "COM port"
    $Flash=$true
  }
}

if($Flash){
  if([string]::IsNullOrWhiteSpace($Port)){ throw "A COM port is required when -Flash is used." }
  $firmwareBin=Get-ChildItem $buildDir -Filter "ThermalAnarchy.ino.bin" -File -Recurse -ErrorAction Stop | Select-Object -First 1
  Write-Host "Hold BOOT on the $Profile board connected to $Port, tap RESET once if needed, then keep BOOT held." -ForegroundColor Yellow
  $continue=Read-Host "Press ENTER to start upload, or type cancel"
  if($continue -match '^cancel$'){ throw "Upload cancelled." }
  $uploadArgs=@("upload","-p",$Port,"--fqbn",$fqbn,"--input-dir",$buildDir)
  & $arduinoCli.Source @uploadArgs
  if($LASTEXITCODE -ne 0){ throw "Upload failed." }
  Write-Host "Firmware flash verified." -ForegroundColor Green
}

if($UploadLittleFs -and $Profile -in @("Server","CentralServer")){
  if([string]::IsNullOrWhiteSpace($Port)){ throw "A COM port is required for LittleFS upload." }
  $mklittlefs=Get-ChildItem "$env:LOCALAPPDATA\Arduino15\packages\esp32\tools\mklittlefs" -Filter "mklittlefs.exe" -Recurse | Sort-Object FullName -Descending | Select-Object -First 1
  $esptool=Get-ChildItem "$env:LOCALAPPDATA\Arduino15\packages\esp32\tools\esptool_py" -Filter "esptool.exe" -Recurse | Sort-Object FullName -Descending | Select-Object -First 1
  if(-not $mklittlefs -or -not $esptool){ throw "mklittlefs or esptool not found." }
  $littleFsBin=Join-Path $buildDir "littlefs.bin"
  & $mklittlefs.FullName "-c" (Join-Path $root "firmware\ThermalAnarchy\data") "-b" "4096" "-p" "256" "-s" "983040" $littleFsBin
  if($LASTEXITCODE -ne 0){ throw "LittleFS image creation failed." }
  Write-Host "Hold BOOT on $Port and tap RESET once for LittleFS upload." -ForegroundColor Yellow
  $fsContinue=Read-Host "Press ENTER to upload LittleFS"
  & $esptool.FullName "--chip","esp32","--port",$Port,"--baud","921600","write-flash","-z","0x310000",$littleFsBin
  if($LASTEXITCODE -ne 0){ throw "LittleFS upload failed." }
  Write-Host "LittleFS web assets uploaded." -ForegroundColor Green
}
