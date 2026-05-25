using System;
using System.IO;
using System.Threading.Tasks;
using Windows.Graphics.Imaging;
using Windows.Media.Ocr;
using Windows.Storage;
using Windows.Storage.Streams;

class Program
{
    [STAThread]
    static void Main(string[] args)
    {
        if (args.Length < 1)
        {
            Console.WriteLine("Usage: OcrHelper.exe <image_path>");
            return;
        }

        string imagePath = args[0];
        if (!File.Exists(imagePath))
        {
            Console.Error.WriteLine("Error: File not found: " + imagePath);
            Environment.Exit(1);
        }

        try
        {
            string text = RecognizeTextAsync(imagePath).GetAwaiter().GetResult();
            Console.Write(text);
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine("Error: " + ex.ToString());
            Environment.Exit(1);
        }
    }

    static async Task<string> RecognizeTextAsync(string imagePath)
    {
        string fullPath = Path.GetFullPath(imagePath);
        
        var getFileTask = WindowsRuntimeSystemExtensions.AsTask(StorageFile.GetFileFromPathAsync(fullPath));
        StorageFile file = await getFileTask;
        
        var openTask = WindowsRuntimeSystemExtensions.AsTask(file.OpenAsync(FileAccessMode.Read));
        using (IRandomAccessStream stream = await openTask)
        {
            var decodeTask = WindowsRuntimeSystemExtensions.AsTask(BitmapDecoder.CreateAsync(stream));
            BitmapDecoder decoder = await decodeTask;
            
            var bitmapTask = WindowsRuntimeSystemExtensions.AsTask(decoder.GetSoftwareBitmapAsync());
            using (SoftwareBitmap softwareBitmap = await bitmapTask)
            {
                OcrEngine engine = OcrEngine.TryCreateFromUserProfileLanguages();
                if (engine == null)
                {
                    throw new Exception("Could not create OCR engine from user profile languages.");
                }

                var recognizeTask = WindowsRuntimeSystemExtensions.AsTask(engine.RecognizeAsync(softwareBitmap));
                OcrResult result = await recognizeTask;
                return result.Text;
            }
        }
    }
}
