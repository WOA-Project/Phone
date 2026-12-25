"""Pages, pictures and texts of the original app.

    python -I Resources.py read  <makepri.exe> <Microsoft.Messaging appxbundle> <native folder>
    python -I Resources.py write <makepri.exe> <native folder> <package name> <work folder> <resources.pri>

read takes the compiled pages and the texts of all languages out of the .pri files of the bundle.
write makes one .pri from them, for a package of another name.
"""

import base64
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile
from xml.sax.saxutils import escape, quoteattr

DEFAULT_QUALIFIERS = {
    "Language": "en-US",
    "Contrast": "standard",
    "Scale": "200",
    "TargetSize": "256",
    "LayoutDirection": "LTR",
    "Theme": "dark",
}

# Styles for the controls of WinUI, which no page uses, and the texts of parts that are left out.
UNUSED_LIBRARIES = ("Microsoft.UI.Xaml", "Microsoft.Diagnostics.Tracing.Messages", "StoreRatingPromotion")

FOLDER_INDEXER = (
    '<indexer-config type="folder" foldernameAsQualifier="true"'
    ' filenameAsQualifier="true" qualifierDelimiter="."/>'
)
TEXT_INDEXER = '<indexer-config type="resw" convertDotsToSlashes="true" initialPath="{}"/>'

RESW_HEADER = (
    '<?xml version="1.0" encoding="utf-8"?>\n'
    '<root><resheader name="resmimetype"><value>text/microsoft-resx</value></resheader>'
    '<resheader name="version"><value>2.0</value></resheader>'
    '<resheader name="reader"><value>System.Resources.ResXResourceReader</value></resheader>'
    '<resheader name="writer"><value>System.Resources.ResXResourceWriter</value></resheader>\n'
)


def run_makepri(tool, *arguments):
    """Runs makepri.exe and ends the script with its messages if it fails."""
    result = subprocess.run([tool, *arguments], capture_output=True)
    if result.returncode:
        sys.exit((result.stdout + result.stderr).decode("utf-16-le", "replace")[-1500:])


class Originals:
    """The texts and files found in the .pri files of the bundle."""

    def __init__(self, tool):
        self.tool = tool
        self.texts = {}  # "<subtree>|<language>" -> {name: text}
        self.files = {}  # path -> contents

    def add_pri(self, pri, dump, texts_only=False, base=None):
        """Adds the contents of a .pri. A language file needs the main one as its base."""
        schema = ["/es", base] if base else []
        run_makepri(self.tool, "dump", "/if", pri, "/of", dump, "/o", "/dt", "detailed", *schema)
        self._walk(ET.parse(dump).getroot().find("ResourceMap"), [], texts_only)

    def _walk(self, node, path, texts_only):
        for child in node:
            here = path + [child.get("name")]
            if child.tag == "ResourceMapSubtree":
                self._walk(child, here, texts_only)
            elif child.tag == "NamedResource":
                for candidate in child.findall("Candidate"):
                    self._add_candidate(candidate, here, texts_only)

    def _add_candidate(self, candidate, path, texts_only):
        kind = candidate.get("type")
        if kind == "String":
            # The texts of a library are one level deeper, below its name.
            cut = 1 if path[0] == "Resources" else 2
            key = "/".join(path[:cut]) + "|" + language_of(candidate)
            text = candidate.find("Value").text or ""
            self.texts.setdefault(key, {})["/".join(path[cut:])] = text
        elif kind == "EmbeddedData" and not texts_only:
            value = candidate.find("Base64Value")
            if value is None:
                value = candidate.find("Value")
            self.files["/".join(path)] = base64.b64decode(value.text)


def language_of(candidate):
    for qualifier in candidate.iter("Qualifier"):
        if qualifier.get("name") == "Language":
            return qualifier.get("value")
    return ""


def open_package(bundle, name):
    return zipfile.ZipFile(io.BytesIO(bundle.read(name)))


def write_bytes(path, data):
    with open(path, "wb") as file:
        file.write(data)


def read(tool, bundle_path, output):
    found = Originals(tool)

    with tempfile.TemporaryDirectory() as work, zipfile.ZipFile(bundle_path) as bundle:
        names = bundle.namelist()
        main_pri = os.path.join(work, "main.pri")
        part_pri = os.path.join(work, "part.pri")
        dump = os.path.join(work, "dump.xml")

        main = open_package(
            bundle,
            next(name for name in names if name.lower().endswith(("_x64.appx", "_arm.appx"))),
        )
        write_bytes(main_pri, main.read("resources.pri"))
        found.add_pri(main_pri, dump)

        for name in names:
            if "_language-" in name:
                write_bytes(part_pri, open_package(bundle, name).read("resources.pri"))
                found.add_pri(part_pri, dump, texts_only=True, base=main_pri)

        # The other scales are packages of their own.
        scales = [open_package(bundle, name) for name in names if "_scale-" in name]
        for package in [main] + scales:
            for name in package.namelist():
                if name.startswith("Assets/"):
                    found.files[name] = package.read(name)

    for name, data in found.files.items():
        name = name.removeprefix("Files/")
        if name.startswith(tuple(library + "/" for library in UNUSED_LIBRARIES)):
            continue
        path = os.path.join(output, "files", name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        write_bytes(path, data)

    texts = {key: value for key, value in found.texts.items() if not key.startswith(UNUSED_LIBRARIES)}
    with open(os.path.join(output, "texts.json"), "w", encoding="utf-8") as file:
        json.dump(texts, file, ensure_ascii=False, indent=1)

    languages = {key.split("|")[1] for key in found.texts}
    print(len(found.files), "files,", len(languages), "languages")


def write_config(path, indexers, more=""):
    """Writes a configuration file for makepri. more is a second index or nothing."""
    with open(path, "w") as file:
        file.write(
            '<?xml version="1.0"?><resources targetOsVersion="10.0.0" majorVersion="1">'
            f'<index root="\\" startIndexAt="\\">{default_qualifiers()}{indexers}</index>'
            f"{more}</resources>"
        )


def default_qualifiers():
    qualifiers = (
        f'<qualifier name="{name}" value="{value}"/>' for name, value in DEFAULT_QUALIFIERS.items()
    )
    return "<default>" + "".join(qualifiers) + "</default>"


def write_texts(texts, root, subtree):
    """Writes one .resw for each language of a subtree. The file has the name of the subtree."""
    file_name = subtree.split("/")[-1]
    for key, values in texts.items():
        where, language = key.split("|")
        if where != subtree or not language:
            continue
        folder = f"{root}/strings/{language.lower()}"
        os.makedirs(folder, exist_ok=True)
        with open(f"{folder}/{file_name}.resw", "w", encoding="utf-8", newline="\n") as file:
            file.write(RESW_HEADER)
            for name, value in values.items():
                name = quoteattr(name.replace("/", "."))
                text = escape(value)
                file.write(f'<data name={name} xml:space="preserve"><value>{text}</value></data>\n')
            file.write("</root>")


def write(tool, native, package, work, output):
    with open(os.path.join(native, "texts.json"), encoding="utf-8") as file:
        texts = json.load(file)

    shutil.rmtree(work, ignore_errors=True)
    main = os.path.join(work, "main")
    library_pris = os.path.join(work, "pri")
    os.makedirs(library_pris)
    shutil.copytree(os.path.join(native, "files"), main)

    # The texts of the libraries keep the name of their library.
    made = []
    for subtree in sorted({key.split("|")[0] for key in texts if "/" in key.split("|")[0]}):
        library = subtree.split("/")[0]
        root = os.path.join(work, library)
        write_texts(texts, root, subtree)
        if not os.path.isdir(root):
            continue
        config = os.path.join(work, library + ".xml")
        pri = os.path.join(library_pris, library + ".pri")
        write_config(config, FOLDER_INDEXER + TEXT_INDEXER.format(library))
        run_makepri(tool, "new", "/pr", root, "/cf", config, "/in", library, "/of", pri, "/o")
        made.append(pri)

    write_texts(texts, main, "Resources")
    pri_list = os.path.join(work, "pri.resfiles")
    with open(pri_list, "w") as file:
        file.writelines(name + "\n" for name in made)

    config = os.path.join(work, "main.xml")
    libraries = (
        f'<index root="\\" startIndexAt="{pri_list}">{default_qualifiers()}'
        '<indexer-config type="PRI"/>'
        '<indexer-config type="RESFILES" qualifierDelimiter="."/></index>'
    )
    write_config(config, FOLDER_INDEXER + TEXT_INDEXER.format(""), libraries)
    run_makepri(tool, "new", "/pr", main, "/cf", config, "/in", package, "/of", output, "/o")


def main():
    path = os.path.abspath
    if len(sys.argv) == 5 and sys.argv[1] == "read":
        tool, bundle, output = sys.argv[2:]
        read(path(tool), path(bundle), path(output))
    elif len(sys.argv) == 7 and sys.argv[1] == "write":
        tool, native, package, work, output = sys.argv[2:]
        write(path(tool), path(native), package, path(work), path(output))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
