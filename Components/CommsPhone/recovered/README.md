# CommsPhone XAML

The 23 files here follow the paths in [native/files](../native/files). They contain
18 application or control classes and five resource dictionaries from CommsPhone
4.1807.2151.0. The package still reads the original XBFs. The separate
Microsoft.UI.Xaml framework payload is excluded by the app's
[resource extractor](../tools/Resources.py).

Start at [App.xaml](App.xaml), [MainPage.xaml](Views/MainPage.xaml) and
[CommonStyles.xaml](Views/CommonStyles.xaml). The page classes and properties use
the same namespaces as [XamlClasses.cpp](../src/XamlClasses.cpp). The original
class names stay intact, including CallsApp.App and CallsApp.Controls.Keypad.

## Reproduce the binaries

The [common compiler](../../../../CellManager/research/tools/xbf/Rebuild.py)
compiles the XAML, then applies the matching compiler records. Those records retain
the original table order, optimized instructions, deferred streams and compiler
stamp. A changed page must pass the source check before these records apply.

From the workspace root, choose a new output directory. Set the codec path to
the local .NET build if it differs.

    $codec = 'temp/phonecheck/xbf/artifacts/bin/XbfCodec/release/XbfCodec.dll'
    $source = 'base/Phone/Components/CommsPhone/recovered'
    $output = 'temp/phonecheck/xbf/phone-check'
    python -B base/CellManager/research/tools/xbf/Rebuild.py $codec $source $output --originals "$source/../native/files"
    python -B "$source/Recover.py" --compare $output

The first verified rebuild regenerated 1,484 of 1,566 strings and 6,710 of 8,941
instructions directly. All 23 files, totaling 126,122 bytes, matched the inputs
after applying the compiler records. XbfKit 0.4.0 accepted all 23 pages in WUX
2.1 mode. Compiling just the text reproduced zero files byte for byte. Ten
original lazy elements surfaced as x:Load=False on decoding that direct output.
Keep the original deferred records when checking fidelity.

A binary does not uniquely identify the source text or the private handlers behind
each connection. The recovered pages retain the original numeric connector IDs.
The deployed app supplies the implementations in [src](../src). Recompiling an
edited page for a new layout, validating those handlers and testing on ARM64 are
separate work.

## Check the decompilation

The common decoder emits both markup and typed instructions. With its output in
the model directory, these checks compare the readable documents, local types,
resources, and connector inventory. Use the original archive argument only where
that cache is available.

    $model = 'temp/phonecheck/xbf/model/CommsPhone'
    $archive = 'temp/Lumia-backup/Archive/Phone/CommsPhone/work'
    python -B "$source/Recover.py" --model $model --original $archive
    python -B "$source/Test.py" $model

[Recover.py](Recover.py) with the model argument regenerates the text in memory.
Adding the --write option refreshes the 23 files in this directory after validation.
The script restores class prefixes in type references, the app's scoped theme
dictionary, attached property names and markup extension syntax.

| Checked field | Count |
| --- | ---: |
| XBF streams | 204 |
| x:ConnectionId | 252 |
| x:Name | 336 |
| x:Uid | 117 |
| x:Key | 349 |
| x:DeferLoadStrategy | 10 |
| StaticResource | 444 |
| ThemeResource | 252 |

All 23 package inputs are identical to the x64 original. The corresponding ARM32
resources have identical metadata tables and node streams. The two builds differ
on 22 files only in the tail of the fixed compiler field, between byte offsets
101 and 131 inclusive. Exact comparison uses the full x64 input selected by the
app's existing extractor.

## Compare the two original architectures

The original Phone package includes another twelve [framework dictionaries](../../../../CellManager/research/drafts/CommonThemes/README.md).
Those files also occur in the Messaging ARM32 package. They are kept in a
single shared recovery tree. Their x64 Phone versions differ from their ARM32
counterparts in the compiler stamp.

[Variants.py](Variants.py) uses the 23 Phone documents plus those twelve
dictionaries. It compiles each document once, supplies the distinct source
stamps from [Stamps.json](Stamps.json) before XBF assembly, then compares the
results with the two original resource indexes. Its --record check derives the
resource names from the archived x64 MakePri dump and verifies the offsets on
both builds. All 35 files matched each target, 1,201,056 bytes per architecture.
The targets here are archived resource files. The app itself still builds for ARM64.

    python -B "$source/Variants.py" --cache temp --codec $codec

Add --output with an unused directory to retain the arm and x64 resource trees.
The --compare option checks those trees without running the compiler again.
