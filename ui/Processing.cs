using System;
using System.Collections.Generic;
using System.Linq;
using System.Windows;
using System.Windows.Controls;

partial class Vox {
    static TextBox RuleEditor(string value,string label){
        var box=new TextBox{Text=value,AcceptsReturn=true,Height=76,MaxLength=4000,
            VerticalScrollBarVisibility=ScrollBarVisibility.Auto,TextWrapping=TextWrapping.Wrap,
            Margin=new Thickness(0,6,0,4)};
        System.Windows.Automation.AutomationProperties.SetName(box,label);
        return box;
    }

    static string NormalizeRules(string text,bool dictionary){
        var result=new List<string>();
        foreach(var line in text.Replace("\r","").Split('\n')){
            if(String.IsNullOrWhiteSpace(line))continue;
            var parts=line.Split('=').Select(s=>s.Trim()).ToArray();
            if(parts.Any(String.IsNullOrEmpty) || parts.Length>2 || (!dictionary && parts.Length!=2) ||
                line.Any(Char.IsControl) || result.Count>=100)return null;
            if(dictionary && parts.Length==2 && !parts[0].EndsWith(".exe",StringComparison.OrdinalIgnoreCase))return null;
            result.Add(String.Join("=",parts));
        }
        return String.Join("\n",result);
    }

    void Processing(){
        var terms=RuleEditor(prefs.Terms,Ui.T("Dictionary","Словарь"));
        var replacements=RuleEditor(prefs.Replacements,Ui.T("Replacements","Автозамены"));
        var dictionary=Option(Ui.T("Suggest terms to TinyASR","Подсказывать термины TinyASR"),prefs.UseDictionary);
        var fillers=Option(Ui.T("Remove hesitation sounds","Убирать звуки пауз · эм, э-э, ммм"),prefs.Fillers);
        var repeats=Option(Ui.T("Remove repeated words and phrases of up to 5 words","Убирать повторы слов и фраз до 5 слов"),prefs.Repetitions);
        var commands=Option(Ui.T("Voice commands","Голосовые команды"),prefs.Commands);
        var substitutions=Option(Ui.T("Replacements","Автозамены"),prefs.Substitutions);
        var rules=Card(fillers,repeats,Rule(),commands,
            Text(Ui.T("Russian commands include “новая строка”, “новый абзац”, “открыть скобку” and “закрыть скобку”. Line breaks require clipboard paste.","«Новая строка», «новый абзац», «открыть скобку», «закрыть скобку». Переносы строк работают через буфер обмена."),12,Dim),
            Rule(),substitutions,Text(Ui.T("One replacement per line. For example, open spec = OpenSpec","Одна замена в строке. Например, опен спек = OpenSpec"),12,Dim),replacements);
        Action<bool> update=on=>{
            rules.IsEnabled=on;
            rules.Opacity=on?1:0.55;
            replacements.IsEnabled=on && substitutions.IsChecked==true;
        };
        var mode=Choose(new[]{Ui.T("Verbatim","Дословно"),Ui.T("Apply rules","По правилам")}.ToList(),prefs.UseRules?1:0,i=>update(i==1));
        substitutions.Checked+=delegate{update(mode.SelectedIndex==1);};
        substitutions.Unchecked+=delegate{update(mode.SelectedIndex==1);};
        update(prefs.UseRules);
        var save=Btn(Ui.T("Save","Сохранить"),()=>{
            var words=NormalizeRules(terms.Text,true);
            var pairs=NormalizeRules(replacements.Text,false);
            if(words==null || pairs==null){
                Say(words==null?Ui.T("Enter terms or app.exe = terms. Up to 100 lines.","Словарь: термины или имя.exe = термины. До 100 строк."):Ui.T("Enter phrase = replacement. Up to 100 lines.","Замены: фраза = замена. До 100 строк."));
                return;
            }
            var next=prefs.Clone();
            next.UseDictionary=dictionary.IsChecked==true;
            next.Terms=words;
            next.UseRules=mode.SelectedIndex==1;
            next.Fillers=fillers.IsChecked==true;
            next.Repetitions=repeats.IsChecked==true;
            next.Commands=commands.IsChecked==true;
            next.Substitutions=substitutions.IsChecked==true;
            next.Replacements=pairs;
            Apply(next);
        },true);
        content.Children.Add(Row(Ui.T("Dictation settings","Настройки диктовки"),save,Ui.T("Save to apply your changes.","Изменения применятся после сохранения.")));
        Label(Ui.T("Dictionary","Словарь"));
        content.Children.Add(Card(dictionary,Text(Ui.T("Enter general terms on separate lines. For app-specific terms, add the executable name. For example, chrome.exe = GitHub OpenSpec","Общие термины укажите отдельной строкой. Для приложения укажите имя файла. Например, chrome.exe = GitHub OpenSpec"),12,Dim),terms));
        Label(Ui.T("After transcription","После распознавания"));
        content.Children.Add(Card(Row(Ui.T("Mode","Режим"),mode,Ui.T("History keeps the original if enabled.","Оригинал остаётся в истории, если она включена."))));
        content.Children.Add(rules);
    }
}
