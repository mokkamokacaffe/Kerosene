using System;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Markup;
using System.Windows.Automation;
using System.Reflection;
using System.Net;

[assembly:AssemblyTitle("Kerosene Setup")]
[assembly:AssemblyDescription("Community Windows installer for Kerosene")]
[assembly:AssemblyVersion("0.1.0.0")]

namespace KeroseneSetup
{
    static class Program
    {
        [STAThread]
        public static void Main()
        {
            bool first;
            using (var mutex = new Mutex(true, @"Local\KeroseneSetup-Desktop", out first))
            {
                if (!first)
                {
                    MessageBox.Show("Kerosene Setup is already open.");
                    return;
                }
                try
                {
                    ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls12;
                    var d = new Discovery(
                        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData));
                    new Application().Run(new Wizard(d));
                }
                catch (Exception e)
                {
                    MessageBox.Show(e.Message, "Kerosene Setup");
                }
            }
        }
    }

    sealed partial class Wizard : Window
    {
        const string Ink = "#F9F7FF", Muted = "#BFB9D1", Coral = "#FF5576", Gold = "#FFAE63", Mint = "#70E2BF";
        readonly StackPanel page = new StackPanel(), steps = Bar(), buttons = Bar();
        readonly ScrollViewer scroll = new ScrollViewer();
        readonly Grid shell = new Grid();
        readonly TextBlock tag = Text("", 12, true, Muted);
        readonly ControlTemplate buttonTemplate;
        Button primary;
        Button goBack;
        bool editing;
        bool busy;
        bool closeWhenIdle;
        readonly bool testing;
        CancellationTokenSource cancellation;

        static Brush Paint(string color)
        {
            return (SolidColorBrush) new BrushConverter().ConvertFromString(color);
        }
        static Brush Sunset()
        {
            return new LinearGradientBrush(Color.FromRgb(255, 124, 55), Color.FromRgb(255, 25, 109), 0);
        }
        static StackPanel Bar()
        {
            return new StackPanel { Orientation = Orientation.Horizontal,
                                    VerticalAlignment = VerticalAlignment.Center };
        }
        static TextBlock Text(string s, double size = 14, bool bold = false, string color = Ink)
        {
            return new TextBlock { Text = s,
                                   FontSize = size,
                                   Foreground = Paint(color),
                                   TextWrapping = TextWrapping.Wrap,
                                   FontWeight = bold ? FontWeights.Bold : FontWeights.Normal,
                                   VerticalAlignment = VerticalAlignment.Center };
        }
        static BitmapImage Picture(string name)
        {
            var bmp = new BitmapImage();
            using (var ms = new MemoryStream(Release.Resource(name)))
            {
                bmp.BeginInit();
                bmp.CacheOption = BitmapCacheOption.OnLoad;
                bmp.StreamSource = ms;
                bmp.EndInit();
            }
            bmp.Freeze();
            return bmp;
        }
        static Grid Columns(double w)
        {
            var g = new Grid();
            g.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(w) });
            g.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            return g;
        }
        static void Put(Grid g, UIElement e, int col = 0, int row = 0)
        {
            Grid.SetColumn(e, col);
            Grid.SetRow(e, row);
            g.Children.Add(e);
        }
        static void Row(Grid g, double size = 0)
        {
            g.RowDefinitions.Add(new RowDefinition { Height = size == 0 ? new GridLength(1, GridUnitType.Star)
                                                                        : new GridLength(size) });
        }

        public Wizard(Discovery d, bool test = false)
        {
            testing = test;
            discovery = d;
            Title = "Kerosene Setup";
            Icon = Picture("icon.png");
            FontFamily = new FontFamily("Segoe UI");
            FontSize = 14;
            Foreground = Paint(Ink);
            Background = Paint("#15131F");
            WindowStartupLocation = WindowStartupLocation.CenterScreen;
            WindowStyle = WindowStyle.None;
            ResizeMode = ResizeMode.CanMinimize;
            Width = Math.Min(970, SystemParameters.WorkArea.Width);
            Height = Math.Min(670, SystemParameters.WorkArea.Height);
            UseLayoutRounding = true;
            buttonTemplate = (ControlTemplate)XamlReader.Parse(
                @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='Button'>
                    <Border x:Name='surface' Background='{TemplateBinding Background}' CornerRadius='8'
                        BorderThickness='1' BorderBrush='{TemplateBinding BorderBrush}' Padding='{TemplateBinding Padding}'>
                        <ContentPresenter VerticalAlignment='Center' HorizontalAlignment='{TemplateBinding HorizontalContentAlignment}'/>
                    </Border>
                    <ControlTemplate.Triggers>
                        <Trigger Property='IsMouseOver' Value='True'><Setter TargetName='surface' Property='BorderBrush' Value='#FF6F8D'/></Trigger>
                        <Trigger Property='IsKeyboardFocused' Value='True'><Setter TargetName='surface' Property='BorderBrush' Value='White'/></Trigger>
                        <Trigger Property='IsPressed' Value='True'><Setter TargetName='surface' Property='Opacity' Value='0.7'/></Trigger>
                        <Trigger Property='IsEnabled' Value='False'><Setter TargetName='surface' Property='Opacity' Value='0.42'/></Trigger>
                    </ControlTemplate.Triggers>
                </ControlTemplate>");
            var display = new Border { Background = Background, BorderThickness = new Thickness(1),
                                       BorderBrush = Paint("#403A4B"), Child = shell };
            Content = display;
            Row(shell, 50);
            Row(shell);
            var header = new Grid { Background = Paint("#100F19") };
            header.MouseLeftButtonDown += (s, e) =>
            {
                if (e.ChangedButton == MouseButton.Left && e.ButtonState == MouseButtonState.Pressed)
                    DragMove();
            };
            var name = Bar();
            name.Margin = new Thickness(18, 0, 0, 0);
            name.HorizontalAlignment = HorizontalAlignment.Left;
            name.Children.Add(
                new Image { Source = Icon, Width = 24, Height = 24, Margin = new Thickness(0, 0, 9, 0) });
            name.Children.Add(Text("Kerosene Setup", 14, true));
            Put(header, name);
            var controls = Bar();
            controls.HorizontalAlignment = HorizontalAlignment.Right;
            controls.Children.Add(Text("COMMUNITY PREVIEW   ·   0.1.0    ", 11, true, Muted));
            controls.Children.Add(ButtonFor("Help", Help, false, true));
            controls.Children.Add(ButtonFor("—", () => WindowState = WindowState.Minimized, false, true));
            controls.Children.Add(ButtonFor("✕", Close, false, true));
            Put(header, controls);
            Put(shell, header);
            var main = Columns(Math.Min(358, Math.Max(0, Width - 610)));
            var side = new Grid { ClipToBounds = true,
                                  Background =
                                      new ImageBrush(Picture("bay.png")) { Stretch = Stretch.UniformToFill } };
            Put(side,
                new Image { Source = Picture("logo.png"), Stretch = Stretch.Uniform,
                            VerticalAlignment = VerticalAlignment.Top, Margin = new Thickness(32, 56, 32, 0) });
            var brand = Text("kerosene.gg", 16, true);
            brand.VerticalAlignment = VerticalAlignment.Bottom;
            brand.Margin = new Thickness(24, 0, 0, 23);
            Put(side, brand);
            tag.HorizontalAlignment = HorizontalAlignment.Right;
            tag.VerticalAlignment = VerticalAlignment.Bottom;
            tag.Margin = new Thickness(0, 0, 24, 24);
            Put(side, tag);
            Put(main, side);
            var right = new Grid { Margin = new Thickness(34, 0, 25, 0) };
            Row(right, 55);
            Row(right);
            Row(right, 73);
            Put(right, steps);
            scroll.Content = page;
            page.Margin = new Thickness(0, 1, 12, 18);
            scroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
            scroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
            Put(right, scroll, 0, 1);
            buttons.HorizontalAlignment = HorizontalAlignment.Right;
            Put(right,
                new Border { BorderBrush = Paint("#352E42"), BorderThickness = new Thickness(0, 1, 0, 0),
                             Child = buttons },
                0, 2);
            Put(main, right, 1);
            Put(shell, main, 0, 1);
            Closing += (s, e) =>
            {
                if (busy)
                {
                    e.Cancel = true;
                    Stop();
                }
                else if (editing && !closeWhenIdle && !testing &&
                         MessageBox.Show(this, "Discard your selections and close Setup?", Title,
                                         MessageBoxButton.YesNo, MessageBoxImage.Question,
                                         MessageBoxResult.No) != MessageBoxResult.Yes)
                    e.Cancel = true;
            };
            PreviewKeyDown += (s, e) =>
            {
                if (e.Key == Key.Escape)
                {
                    e.Handled = true;
                    if (busy)
                        Stop();
                    else if (goBack != null)
                        goBack.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                    else
                        Close();
                }
            };
            if (!test)
                Loaded += async (s, e) => await Scan(false);
            Welcome();
        }

        void Help()
        {
            MessageBox.Show(
                this,
                "For offline story mode on Windows x64. Close your emulator and select the folder containing its launcher.\n\n" +
                    "Place one extracted plugin per subfolder of Addons beside Setup or browse to each folder. Addons run code in your game. Only use trusted sources.\n\n" +
                    "Automatic checks notify you in Kerosene. Use Check for updates here to get a verified release from ACDevkit/Kerosene on GitHub. Workshop manages its own addon updates.\n\n" +
                    "Setup saves backups and file lists under\n" + discovery.Home +
                    "\n\nCommunity preview by mokkamokacaffe. Kerosene artwork © ACDevkit and contributors.",
                Title);
        }
        Button ButtonFor(string title, Action click, bool hot = false, bool quiet = false)
        {
            var b = new Button { Content = title,
                                 Foreground = Paint(hot ? "#100F19" : Ink),
                                 Cursor = Cursors.Hand,
                                 Template = buttonTemplate,
                                 Background = hot ? Sunset() : Paint(quiet ? "#00000000" : "#252130"),
                                 BorderBrush = Paint(hot || quiet ? "#00000000" : "#40394E"),
                                 FontWeight = FontWeights.SemiBold,
                                 Padding = new Thickness(hot ? 23 : 13, 9, hot ? 23 : 13, 10),
                                 Margin = new Thickness(0, 2, 7, 2),
                                 MinHeight = 38 };
            b.Click += (s, e) =>
            {
                try
                {
                    click();
                }
                catch (Exception ex)
                {
                    Error(ex);
                }
            };
            AutomationProperties.SetName(b, title == "✕" ? "Close Setup" : title == "—" ? "Minimise" : title);
            return b;
        }
        void Error(Exception e)
        {
            if (testing)
                throw new InvalidOperationException("Test wizard error", e);
            MessageBox.Show(this, e.Message, Title, MessageBoxButton.OK, MessageBoxImage.Warning);
        }
        void Begin(int step, string heading, string info, bool working = false)
        {
            page.Children.Clear();
            steps.Children.Clear();
            buttons.Children.Clear();
            goBack = null;
            primary = null;
            editing = step > 0 && step < 5;
            scroll.ScrollToTop();
            tag.Text = "v" + source.Tag;
            if (step == 0)
                steps.Children.Add(Text(working ? "PLEASE WAIT" : "GET STARTED", 12, true, Coral));
            else
            {
                // Addons skip licences. Uninstall also skips the addon and update options.
                int skip = mode == Mode.Remove ? (step >= 4 ? 2 : 1) : mode == Mode.Addons ? 1 : 0;
                int total = mode == Mode.Remove ? 3 : mode == Mode.Addons ? 4 : 5;
                step -= skip;
                steps.Children.Add(Text("STEP  " + step + "  OF  " + total + "     ", 12, true, Coral));
                for (int i = 1; i <= total; i++)
                    steps.Children.Add(new Border {
                        CornerRadius = new CornerRadius(2), Height = 4,
                        Width = Math.Min(80, Math.Max(10, (Math.Min(Width, 610) - 205) / total)),
                        Margin = new Thickness(0, 0, 7, 0),
                        Background = i == step ? Sunset() : Paint(i < step ? "#944259" : "#342F41")
                    });
            }
            if (IsLoaded && !testing)
                Dispatcher.BeginInvoke(System.Windows.Threading.DispatcherPriority.Input, new Action(() =>
                {
                    if (!busy && IsActive)
                        page.MoveFocus(new TraversalRequest(FocusNavigationDirection.First));
                }));
            if (heading != null)
                Add(Text(heading, 31, true), 0, 6);
            if (info != null)
                Add(Text(info, 15, false, Muted), 0, 15);
        }
        void Add(FrameworkElement c, double top = 0, double bottom = 8)
        {
            c.Margin = new Thickness(0, top, 0, bottom);
            page.Children.Add(c);
        }
        void Note(string message, string color = Muted)
        {
            Add(new Border { Padding = new Thickness(13, 10, 13, 10), CornerRadius = new CornerRadius(8),
                             Background = Paint("#241F31"), Child = Text(message, 14, false, color) },
                3);
        }
        void Next(string title, Action go, Action back = null)
        {
            buttons.Children.Add(ButtonFor("Cancel", Close, false, true));
            if (back != null)
            {
                goBack = ButtonFor("Back", back);
                buttons.Children.Add(goBack);
            }
            primary = ButtonFor(title, go, true);
            buttons.Children.Add(primary);
        }
        Button Card(string symbol, string title, string message, Action click)
        {
            var b = ButtonFor(title, click);
            b.HorizontalContentAlignment = HorizontalAlignment.Stretch;
            var g = Columns(39);
            Put(g, Text(symbol, 23, true, Coral));
            var copy = new StackPanel();
            copy.Children.Add(Text(title, 16, true));
            copy.Children.Add(Text(message, 13, false, Muted));
            Put(g, copy, 1);
            b.Content = g;
            AutomationProperties.SetHelpText(b, message);
            Add(b);
            return b;
        }
        CheckBox Choice(string label, bool? value, Action<bool?> change, bool mixed = false)
        {
            var box = new CheckBox { Content = Text(label, 14, true),
                                     Foreground = Paint(Ink),
                                     IsChecked = value,
                                     IsThreeState = mixed,
                                     Padding = new Thickness(7, 0, 0, 0),
                                     VerticalContentAlignment = VerticalAlignment.Center,
                                     HorizontalContentAlignment = HorizontalAlignment.Stretch };
            box.Click += (s, e) => change(box.IsChecked);
            AutomationProperties.SetName(box, label);
            Add(box, 7, 6);
            return box;
        }
    }
}
