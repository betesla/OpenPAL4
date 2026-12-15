param(
    [Parameter(Mandatory=$true)][string]$Jobs,
    [Parameter(Mandatory=$true)][string]$Output,
    [int]$Limit=0
)
# Windows PowerShell 5.1 projects the public Windows OCR API. One image at a
# time avoids competing with game builds and software rendering regressions.
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Runtime.WindowsRuntime
[Windows.Media.Ocr.OcrEngine,Windows.Foundation,ContentType=WindowsRuntime] | Out-Null
[Windows.Globalization.Language,Windows.Foundation,ContentType=WindowsRuntime] | Out-Null
[Windows.Storage.StorageFile,Windows.Foundation,ContentType=WindowsRuntime] | Out-Null
[Windows.Storage.FileAccessMode,Windows.Foundation,ContentType=WindowsRuntime] | Out-Null
[Windows.Storage.Streams.IRandomAccessStream,Windows.Foundation,ContentType=WindowsRuntime] | Out-Null
[Windows.Graphics.Imaging.BitmapDecoder,Windows.Foundation,ContentType=WindowsRuntime] | Out-Null
[Windows.Graphics.Imaging.SoftwareBitmap,Windows.Foundation,ContentType=WindowsRuntime] | Out-Null
[Windows.Media.Ocr.OcrResult,Windows.Foundation,ContentType=WindowsRuntime] | Out-Null
$asTaskGeneric=@([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
    $_.Name -eq 'AsTask' -and $_.IsGenericMethodDefinition -and $_.GetParameters().Length -eq 1 -and
    $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'
})[0]
function Await-OcrOperation($Operation,[Type]$ResultType){
    $task=$asTaskGeneric.MakeGenericMethod($ResultType).Invoke($null,@($Operation))
    $task.Wait()
    $task.Result
}
$engine=[Windows.Media.Ocr.OcrEngine]::TryCreateFromLanguage([Windows.Globalization.Language]::new('zh-Hans-CN'))
if(-not $engine){throw 'Install the Windows Simplified Chinese OCR language first'}
$items=Get-Content -LiteralPath $Jobs -Raw -Encoding UTF8 | ConvertFrom-Json
if($Limit -gt 0){$items=@($items | Select-Object -First $Limit)}
$writer=[IO.StreamWriter]::new([IO.Path]::GetFullPath($Output),$false,[Text.UTF8Encoding]::new($false))
$writer.AutoFlush=$true
$done=0;$textImages=0
try {
    foreach($item in $items){
        $stream=$null;$bitmap=$null
        try {
            $file=Await-OcrOperation ([Windows.Storage.StorageFile]::GetFileFromPathAsync($item.path)) ([Windows.Storage.StorageFile])
            $stream=Await-OcrOperation ($file.OpenAsync([Windows.Storage.FileAccessMode]::Read)) ([Windows.Storage.Streams.IRandomAccessStream])
            $decoder=Await-OcrOperation ([Windows.Graphics.Imaging.BitmapDecoder]::CreateAsync($stream)) ([Windows.Graphics.Imaging.BitmapDecoder])
            $bitmap=Await-OcrOperation ($decoder.GetSoftwareBitmapAsync()) ([Windows.Graphics.Imaging.SoftwareBitmap])
            $result=Await-OcrOperation ($engine.RecognizeAsync($bitmap)) ([Windows.Media.Ocr.OcrResult])
            $lines=@(foreach($line in $result.Lines){
                $words=@(foreach($word in $line.Words){$r=$word.BoundingRect;[ordered]@{text=$word.Text;x=$r.X;y=$r.Y;width=$r.Width;height=$r.Height}})
                [ordered]@{text=$line.Text;words=$words}
            })
            $row=[ordered]@{id=$item.id;source=$item.source;scale=$item.scale;text=$result.Text;lines=$lines;reviewed=$false}
            if($result.Text.Trim().Length){++$textImages}
            $writer.WriteLine(($row | ConvertTo-Json -Depth 8 -Compress))
        } catch {
            $failure=[ordered]@{id=$item.id;source=$item.source;error=$_.Exception.GetBaseException().Message;reviewed=$false}
            $writer.WriteLine(($failure | ConvertTo-Json -Depth 4 -Compress))
            Write-Output "failed=$($item.id)"
        } finally {
            if($bitmap){$bitmap.Dispose()}
            if($stream){$stream.Dispose()}
        }
        ++$done
        if($done % 25 -eq 0){Write-Output "processed=$done total=$($items.Count) text_images=$textImages"}
    }
} finally {$writer.Dispose()}
[ordered]@{status='completed';processed=$done;text_images=$textImages;recognizer='Windows.Media.Ocr zh-Hans-CN';reviewed=$false} |
    ConvertTo-Json | Set-Content -LiteralPath ($Output+'.summary.json') -Encoding UTF8
Write-Output "completed=$done text_images=$textImages"
