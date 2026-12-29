#++
#
# Module Name:
#
#     XamlFormat.py
#
# Abstract:
#
#     Preserve scoped namespace declarations and control attributes while
#     formatting recovered XAML for Phone and Messaging.
#
# Environment:
#
#     Python 3, offline
#
#--

import io
import re
import xml.etree.ElementTree as ET


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def prefixes(text):
    return dict(item for _, item in ET.iterparse(io.StringIO(text), events=("start-ns",)))


def render(root, declarations):
    #
    # Keep every original namespace in scope, even those used only by type
    # values or by code compiled outside XAML. Glyphs remain numeric escapes.
    #
    names = {uri: name for name, uri in declarations.items()}
    lines = []

    def qualified(tag):
        if not tag.startswith("{"):
            return tag

        uri, name = tag[1:].split("}", 1)
        prefix = names[uri]
        return prefix + ":" + name if prefix else name

    def escape(value):
        value = value.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
        value = value.replace('"', "&quot;").replace("\n", "&#xA;").replace("\r", "&#xD;")
        value = value.replace("\t", "&#x9;")
        return re.sub("[\ue000-\uf8ff]", lambda m: f"&#x{ord(m[0]):X};", value)

    def write(element, depth):
        tag = qualified(element.tag)
        indent = "    " * depth
        attributes = []

        if element is root:
            for prefix, uri in declarations.items():
                key = "xmlns:" + prefix if prefix else "xmlns"
                attributes.append(f'{key}="{escape(uri)}"')

        for name, value in element.attrib.items():
            attributes.append(f'{qualified(name)}="{escape(value)}"')

        opening = indent + "<" + tag
        if attributes:
            inline = " ".join(attributes)
            if len(opening) + len(inline) + 4 <= 108 and len(attributes) <= 3:
                opening += " " + inline
            else:
                opening += "".join("\n" + indent + "    " + item for item in attributes)

        if len(element):
            require(not (element.text or "").strip(), f"Mixed content in {tag}")
            lines.append(opening + ">")
            for child in element:
                require(not (child.tail or "").strip(), f"Mixed tail in {tag}")
                write(child, depth + 1)
            lines.append(indent + "</" + tag + ">")
        elif element.text is not None:
            lines.append(opening + ">" + escape(element.text) + "</" + tag + ">")
        else:
            lines.append(opening + " />")

    write(root, 0)
    return "\n".join(lines) + "\n"
