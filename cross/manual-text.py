#!/usr/bin/env python3
"""Turn the HTML manual into plain text, for computers with no web browser."""
import re, sys, textwrap
from html.parser import HTMLParser

BLOCK = {"h1", "h2", "h3", "p", "li", "dt", "dd", "tr"}

class Manual(HTMLParser):
    out, text, skip, item, tag = [], "", 0, 0, ""

    def handle_starttag(self, tag, attrs):
        if tag in ("head", "style"):
            self.skip += 1
        elif tag == "ol":
            self.item = 0
        elif tag == "br":
            self.text += ", "
        elif tag == "td":
            self.text += ": "
        elif tag in BLOCK:
            self.text = ""

    def handle_endtag(self, tag):
        if tag in ("head", "style"):
            self.skip -= 1
        if tag not in BLOCK or self.skip:
            return
        s = " ".join(self.text.split()).replace(" : ", ": ")
        self.text = ""
        if not s or " | " in s or s.startswith("These are example results"):
            return  # Links within the page, and the picture
        first = rest = ""
        if tag == "li":
            self.item += 1
            first, rest = f"{self.item}. ", "   "
        elif tag == "dd":
            first = rest = "  "
        lines = textwrap.wrap(s, 76, initial_indent=first, subsequent_indent=rest,
                              break_long_words=False, break_on_hyphens=False)
        if tag in ("h1", "h2", "h3"):
            lines.append(("=" if tag == "h1" else "-") * len(s))
        if tag != "dd":
            lines.insert(0, "")
        self.out += lines

    def handle_data(self, data):
        if not self.skip:
            self.text += data

manual = Manual()
with open(sys.argv[1], encoding="ascii") as f:
    manual.feed(f.read())
text = "\n".join(manual.out).strip() + "\n"
text = text.replace("CocoGnut website", "CocoGnut website: https://alpha-programming.co.uk/software/cocognut/")
sys.stdout.write(text)
