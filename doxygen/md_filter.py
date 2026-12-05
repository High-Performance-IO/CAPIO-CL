#!/usr/bin/env python3
"""Doxygen input filter for the Markdown pages of the manual.

Doxygen drops the language of YAML and JSON code blocks. Each of those blocks is wrapped in a div
naming it, which snippets.js uses to highlight it and to group the two formats of an example into
tabs. The pages stay plain Markdown, and without JavaScript both blocks are shown.
"""
import re
import sys

FENCED_BLOCK = re.compile(r"(?ms)^```(yaml|json)\n(.*?)^```$")
SCRIPT = '\n\\htmlonly\n<script src="snippets.js"></script>\n\\endhtmlonly\n'


def wrap(match):
    language, body = match.groups()
    # the PDF has no tabs: name the format above the block there
    label = f"\\latexonly\n\\textbf{{{language.upper()}}}\n\\endlatexonly"
    return f'{label}\n<div class="snippet snippet-{language}">\n\n```{language}\n{body}```\n\n</div>'


with open(sys.argv[1], encoding="utf-8") as page:
    sys.stdout.write(FENCED_BLOCK.sub(wrap, page.read()) + SCRIPT)
