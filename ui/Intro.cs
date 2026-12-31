using System;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Diagnostics;
using System.Reflection;
using System.IO;
using System.IO.Compression;

partial class Vox {
    static BitmapSource IntroFrame(ZipArchiveEntry entry){
        // WPF defers decoding non-seekable ZIP streams even with OnLoad.
        using(var data=new MemoryStream((int)entry.Length)){
            using(var source=entry.Open())source.CopyTo(data);
            data.Position=0;
            var frame=BitmapFrame.Create(data,BitmapCreateOptions.None,BitmapCacheOption.OnLoad);
            frame.Freeze();
            return frame;
        }
    }
    void Intro(){
        var picture=new Image{Stretch=Stretch.UniformToFill};
        var cover=new Window{WindowStyle=WindowStyle.None,ResizeMode=ResizeMode.NoResize,
            Background=Brushes.Black,Width=448,Height=252,WindowStartupLocation=WindowStartupLocation.CenterScreen,
            ShowInTaskbar=false,Content=picture};
        var input=Assembly.GetExecutingAssembly().GetManifestResourceStream("intro.zip");
        var frames=new ZipArchive(input,ZipArchiveMode.Read);
        picture.Source=IntroFrame(frames.Entries[0]);
        var clock=new Stopwatch();
        int seen=0;
        EventHandler render=null;
        render=delegate{
            int index=(int)(clock.Elapsed.TotalSeconds*30);
            if(index>=frames.Entries.Count){cover.Close();return;}
            if(index==seen)return;
            seen=index;
            picture.Source=IntroFrame(frames.Entries[index]);
        };
        cover.Closed+=delegate{
            CompositionTarget.Rendering-=render;
            frames.Dispose();
            picture.Source=null;
            if(!quitting && win!=null)win.Show();
        };
        cover.MouseDown+=delegate{cover.Close();};
        cover.KeyDown+=delegate{cover.Close();};
        cover.Show();
        clock.Start();
        CompositionTarget.Rendering+=render;
    }
}
