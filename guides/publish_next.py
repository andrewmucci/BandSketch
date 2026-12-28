"""Puts the next waiting guide on the website.

Guides wait in guides/waiting, in a folder named after their place in the line and their web
address, such as "01-laptop-mic-sounds-muffled". This takes the first one and:
  - moves its page to docs/<address>/ (docs is the website)
  - adds it to the Guides on the home page, to sitemap.xml (for Google) and to llms.txt

.github/workflows/publish-guide.yml runs this every Monday. To change the order, change the numbers.
"""
import datetime
import html
import json
import os
import pathlib
import shutil
import sys

root = pathlib.Path(__file__).resolve().parent.parent
docs = root / "docs"
site = "https://andrewmucci.github.io/BandSketch/"


def insert_before(path, marker, new):
    """The new text goes right before the marker, which must be there exactly once."""
    text = path.read_text(encoding="utf-8")
    if text.count(marker) != 1:
        sys.exit(f"Can't find the right spot in {path.name}: looked for {marker!r}")
    return path, text.replace(marker, new + marker)


def tell_github(name, value):
    if "GITHUB_OUTPUT" in os.environ:
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as out:
            out.write(f"{name}={value}\n")


waiting = sorted(p for p in (root / "guides" / "waiting").glob("[0-9][0-9]-*") if p.is_dir())
if not waiting:
    print("No guides are waiting.")
    sys.exit()

guide = waiting[0]
slug = guide.name[3:]
page = docs / slug
card = json.loads((guide / "card.json").read_text(encoding="utf-8"))
if page.exists():
    sys.exit(f"docs/{slug} is already there.")

# Work out every change first, so a problem stops it before anything is written.
today = datetime.date.today().isoformat()
changes = [
    insert_before(docs / "index.html", '      <a href="faq/"><strong>',
                  f'      <a href="{slug}/"><strong>{html.escape(card["title"])}</strong>\n'
                  f'        <span>{html.escape(card["text"], quote=False)}</span></a>\n'),
    insert_before(docs / "sitemap.xml", f"  <url><loc>{site}faq/</loc>",
                  f"  <url><loc>{site}{slug}/</loc><lastmod>{today}</lastmod></url>\n"),
    insert_before(docs / "llms.txt", "- [Questions and answers](",
                  f'- [{card["title"]}]({site}{slug}/): {card["about"]}\n'),
]

page.mkdir()
shutil.copyfile(guide / "index.html", page / "index.html")
for path, text in changes:
    path.write_text(text, encoding="utf-8", newline="\n")
shutil.rmtree(guide)

print(f"Published {site}{slug}/ ({len(waiting) - 1} still waiting)")
tell_github("slug", slug)
tell_github("title", card["title"])
