# Messaging supplemental controls

Microsoft.Messaging 4.1811.3181.0 shipped two standalone XBFs in its app package.
The [active Messaging pages](../recovered/README.md) come from the original resource
index. These two files have their own entries in the original AppxBlockMap.xml.
They remain separate from the 45 pages and dictionaries in the ARM64 build.

| Original control | XBF bytes | Streams | Connections | Names |
| --- | ---: | ---: | ---: | ---: |
| [AnimatedSprite](MessagingManagedCore/Controls/AnimatedSprite.xaml) | 1,930 | 3 | 11 | 9 |
| [FeedbackBanner](Microsoft.Apps.Common.Utilities/Controls/FeedbackBanner.xaml) | 4,592 | 8 | 3 | 29 |

Both rebuilt XBFs match the corresponding original file byte for byte. The result
uses the readable XAML and [compiler layouts](compiler). The common compiler
obtained 64 of 68 strings and 388 of 500 instructions from fresh XAML compilation.
The layouts preserve the remaining original records, substream layout and stamps.

AnimatedSprite retains its animated image base class, storyboard, image and clip
transforms. Its placeholder and progress ring are deferred. FeedbackBanner retains
its original close and banner button styles, bindings and font reference. These
files do not add native implementations, fonts or activation paths to the ARM64 app.
The byte comparisons provide no device rendering results.

## Recheck

From the workspace root, rebuild only this pair in a temporary directory.

```powershell
python -B base/CellManager/research/tools/xbf/Check.py temp --supplement-only
```

With the extracted archive and saved comparison output available, the following
also checks the original package block map, typed model, readable markup and
the two rebuilt binaries in their original directories.

```powershell
python -B base/Phone/Components/Messaging/recovered-supplemental/Recover.py `
    --original temp/messaging `
    --model temp/phonecheck/xbf/supplement/model `
    --compare temp/phonecheck/xbf/Verified/MessagingSupplement
```

Use `--write` with `--model` to regenerate the two readable files. The check
expects only these original two XBF paths in the comparison directory.
