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
        var terms=RuleEditor(prefs.Terms,"Словарь");
        var replacements=RuleEditor(prefs.Replacements,"Автозамены");
        var dictionary=Option("Подсказывать термины TinyASR",prefs.UseDictionary);
        var fillers=Option("Убирать звуки пауз · эм, э-э, ммм",prefs.Fillers);
        var repeats=Option("Убирать повторы слов и фраз до 5 слов",prefs.Repetitions);
        var commands=Option("Голосовые команды",prefs.Commands);
        var substitutions=Option("Автозамены",prefs.Substitutions);
        var rules=Card(fillers,repeats,Rule(),commands,
            Text("«Новая строка», «новый абзац», «открыть скобку», «закрыть скобку». Переносы строк работают через буфер обмена.",12,Dim),
            Rule(),substitutions,Text("Одна замена в строке. Например, опен спек = OpenSpec",12,Dim),replacements);
        Action<bool> update=on=>{
            rules.IsEnabled=on;
            rules.Opacity=on?1:0.55;
            replacements.IsEnabled=on && substitutions.IsChecked==true;
        };
        var mode=Choose(new[]{"Дословно","По правилам"}.ToList(),prefs.UseRules?1:0,i=>update(i==1));
        substitutions.Checked+=delegate{update(mode.SelectedIndex==1);};
        substitutions.Unchecked+=delegate{update(mode.SelectedIndex==1);};
        update(prefs.UseRules);
        var save=Btn("Сохранить",()=>{
            var words=NormalizeRules(terms.Text,true);
            var pairs=NormalizeRules(replacements.Text,false);
            if(words==null || pairs==null){
                Say(words==null?"Словарь: термины или имя.exe = термины. До 100 строк.":"Замены: фраза = замена. До 100 строк.");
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
        content.Children.Add(Row("Настройки диктовки",save,"Изменения применятся после сохранения."));
        Label("Словарь");
        content.Children.Add(Card(dictionary,Text("Общие термины укажите отдельной строкой. Для приложения укажите имя файла. Например, chrome.exe = GitHub OpenSpec",12,Dim),terms));
        Label("После распознавания");
        content.Children.Add(Card(Row("Режим",mode,"Оригинал остаётся в истории, если она включена.")));
        content.Children.Add(rules);
    }
}
