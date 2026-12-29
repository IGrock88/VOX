# PowerShell 7, Windows, Microsoft Irina Desktop
$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot/.."
Add-Type -AssemblyName System.Speech
$voice = [System.Speech.Synthesis.SpeechSynthesizer]::new()
$format = [System.Speech.AudioFormat.SpeechAudioFormatInfo]::new(16000,16,1)
$cases = [ordered]@{
    short = 'Сегодня хорошая погода. Давай встретимся в парке после работы.'
    long = 'Проверь, пожалуйста, как работает отправка чеков после восстановления соединения. Сначала отключи интернет и создай три чека. Затем включи интернет и подожди пять минут. Убедись, что каждый чек отправлен только один раз. Если появится ошибка, запиши время и покажи мне результат проверки.'
    terms = 'Открой проект Юнити в редакторе кода. Проверь Гитхаб, Докер и Блендер. Установи лимит пятьдесят запросов за минуту.'
    silence = ''
}
try {
    $voice.SelectVoice('Microsoft Irina Desktop')
    foreach ($key in $cases.Keys) {
        $voice.SetOutputToWaveFile("$pwd\.local\$key.wav",$format)
        if ($cases[$key]) { $voice.Speak($cases[$key]) }
        else {
            $pause = [System.Speech.Synthesis.PromptBuilder]::new()
            $pause.AppendBreak([timespan]::FromSeconds(3))
            $voice.Speak($pause)
        }
        $voice.SetOutputToNull()
    }
} finally { $voice.Dispose() }
