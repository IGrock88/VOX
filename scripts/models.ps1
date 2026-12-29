$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot/.."
$revision = 'c2e03f26442ab2e4b9e14c3919a85eede2f86d84'
$hashes = @{
    'en-ru-uk.tzf' = '5215D4E6C90B9C119F1267862D83833BA5B6EA9C28C5DF4EBEFE4265E26F2F53'
    'silero_vad.onnx' = '4F4FD094F7D05A852D037C5C190C91FD2C0B87047F4F788DA63AD7322E7FBC13'
}
New-Item -ItemType Directory -Force .local | Out-Null
foreach ($name in $hashes.Keys) {
    $path = "$pwd\.local\$name"
    if (!(Test-Path "$path.gz")) {
        curl.exe --retry 4 -fsSL "https://raw.githubusercontent.com/dkaraush/tinyasr/$revision/models/$name.gz" -o "$path.download"
        if ($LASTEXITCODE -or (Get-FileHash "$path.download").Hash -ne $hashes[$name]) { throw "Download failed: $name" }
        Move-Item "$path.download" "$path.gz"
    }
    if ((Get-FileHash "$path.gz").Hash -ne $hashes[$name]) { throw "Invalid hash: $name.gz" }
    $reader = [IO.Compression.GZipStream]::new([IO.File]::OpenRead("$path.gz"),[IO.Compression.CompressionMode]::Decompress)
    try {
        $writer = [IO.File]::Create("$path.tmp")
        try { $reader.CopyTo($writer) } finally { $writer.Dispose() }
    } finally { $reader.Dispose() }
    Move-Item "$path.tmp" $path -Force
}
