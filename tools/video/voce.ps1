# La voce del video: legge build/video/say.json e scrive un WAV per ogni battuta, con la voce italiana di Windows.
param([string]$dir = "build/video", [string]$only = "")
Add-Type -AssemblyName System.Speech
$dir = (Resolve-Path $dir).Path
$items = [System.IO.File]::ReadAllText("$dir\say.json", [System.Text.Encoding]::UTF8) | ConvertFrom-Json
$fmt = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(48000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono)
$s = New-Object System.Speech.Synthesis.SpeechSynthesizer
$s.SelectVoice("Microsoft Elsa Desktop")
foreach ($q in $items) {
  $id = $q[0]; $text = $q[5]; if ($only -and $only -ne $id) { continue }
  $x = [System.Security.SecurityElement]::Escape($text)
  $ssml = "<speak version='1.0' xmlns='http://www.w3.org/2001/10/synthesis' xml:lang='it-IT'><prosody rate='+9%' pitch='+3%'>$x</prosody></speak>"
  $s.SetOutputToWaveFile("$dir\voce_$id.wav", $fmt); $s.SpeakSsml($ssml); $s.SetOutputToNull()
}
$s.Dispose()
"voci: " + (Get-ChildItem "$dir\voce_*.wav").Count
