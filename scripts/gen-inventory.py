#!/usr/bin/env python3
"""Render the firmware inventory (docs/research/inventory.json) into the human tables.

Updates, between generated markers:
  - README.md:                              the tested-models matrix
  - docs/research/10-patched-firmware-playbook.md:       the generation status table
  - docs/research/TESTED-MODELS.md:         the full matrix + the per-unit status detail

Capability values in the JSON are a single vocabulary token each; the prose that
explains *why* lives in the optional per-row "capability_detail" object and is
rendered into TESTED-MODELS.md. Single source of truth is the JSON — never
hand-edit the rendered tables.
Usage: scripts/gen-inventory.py [--check]  (--check fails if output would change)
"""
import html, json, pathlib, re, sys, os

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
INV = os.path.join(ROOT, "docs", "research", "inventory.json")
README = os.path.join(ROOT, "README.md")
PLAYBOOK = os.path.join(ROOT, "docs", "research", "10-patched-firmware-playbook.md")
TESTED = os.path.join(ROOT, "docs", "research", "TESTED-MODELS.md")

MARK = ("<!-- INVENTORY:START -->", "<!-- INVENTORY:END -->")
MARK_DETAIL = ("<!-- INVENTORY_DETAIL:START -->", "<!-- INVENTORY_DETAIL:END -->")
MARK_CONTRIB = ("<!-- CONTRIBUTORS:START -->", "<!-- CONTRIBUTORS:END -->")

def esc(s):
    return str(s).replace("|", "\\|")

def fw_label(f):
    return f.get("label", f["id"])

def parse_contributor(u):
    """Return (kind, handle) where kind is 'github', 'reddit', or None."""
    if isinstance(u, dict):
        if "github" in u:
            return ("github", str(u["github"]).strip())
        if "reddit" in u:
            return ("reddit", str(u["reddit"]).strip())
        return (None, "")
    s = str(u).strip()
    if s.startswith(("gh:", "github:")):
        return ("github", s.split(":", 1)[1].strip())
    if s.startswith(("reddit:", "u/")):
        return ("reddit", s.split(":", 1)[1].strip() if ":" in s else s[2:].strip())
    if s.startswith("@"):
        return ("github", s[1:].strip())
    return (None, "")

def format_contributor(u):
    if isinstance(u, dict):
        name = u.get("name", "")
        url = u.get("url")
        if not url:
            if "github" in u:
                url = f"https://github.com/{u['github']}"
                name = name or f"@{u['github']}"
            elif "reddit" in u:
                url = f"https://reddit.com/user/{u['reddit']}"
                name = name or f"u/{u['reddit']}"
        if url and name:
            return f"[{esc(name)}]({url})"
        return esc(name or url or "")

    s = str(u).strip()
    if s.startswith(("gh:", "github:")):
        h = s.split(":", 1)[1].strip()
        return f"[@{esc(h)}](https://github.com/{h})"
    if s.startswith(("reddit:", "u/")):
        h = s.split(":", 1)[1].strip() if ":" in s else s[2:].strip()
        return f"[u/{esc(h)}](https://reddit.com/user/{h})"
    if s.startswith("@"):
        h = s[1:].strip()
        return f"[@{esc(h)}](https://github.com/{h})"
    if s.startswith("http://") or s.startswith("https://"):
        return f"[{esc(s)}]({s})"
    return f"@{esc(s)}"

def attribution(f):
    names = f.get("tested_by", [])
    return ", ".join(format_contributor(u) for u in names) if names else "community report (name pending)"

def readme_contributors(fw, meta):
    """Render the README Contributors avatar wall + community credit line from inventory.json."""
    meta = meta or {}
    titles_raw = meta.get("titles", {})
    titles = {k.lower(): v for k, v in titles_raw.items()}
    omit_avatar = {h.lower() for h in meta.get("omit_avatar", [])}

    gh_entries = []      # [(handle, note)]
    gh_seen = {}         # lower -> index in gh_entries
    gh_omitted = []      # handles omitted from avatar wall, credited in text
    gh_omitted_seen = set()
    reddit_handles = []
    reddit_seen = set()

    for f in fw:
        label = f"{short_model(f['model'])} / {fw_label(f)}"
        for u in f.get("tested_by", []):
            kind, handle = parse_contributor(u)
            if not handle:
                continue
            key = handle.lower()
            if kind == "github":
                if key in omit_avatar:
                    if key not in gh_omitted_seen:
                        gh_omitted_seen.add(key)
                        gh_omitted.append(handle)
                    continue
                if key not in gh_seen:
                    note = titles.get(key, label)
                    gh_seen[key] = len(gh_entries)
                    gh_entries.append((handle, note))
            elif kind == "reddit":
                if key not in reddit_seen:
                    reddit_seen.add(key)
                    reddit_handles.append(handle)

    for extra in meta.get("extra_github", []):
        handle = str(extra.get("github", "")).strip()
        note = str(extra.get("note", "")).strip()
        if not handle:
            continue
        key = handle.lower()
        if key not in gh_seen and key not in omit_avatar:
            gh_seen[key] = len(gh_entries)
            gh_entries.append((handle, titles.get(key, note or "contributor")))

    for rh in meta.get("extra_reddit", []):
        handle = str(rh).strip()
        if handle and handle.lower() not in reddit_seen:
            reddit_seen.add(handle.lower())
            reddit_handles.append(handle)

    avatar_lines = ['<p class="contrib">']
    for handle, note in gh_entries:
        h_esc = html.escape(handle, quote=True)
        title_esc = html.escape(f"{handle} — {note}", quote=True)
        avatar_lines.append(
            f'<a href="https://github.com/{h_esc}" title="{title_esc}">'
            f'<img src="https://github.com/{h_esc}.png?size=96" width="48" height="48" alt="{h_esc}"></a>'
        )
    avatar_lines.append("</p>")

    community_parts = [f"[u/{esc(h)}](https://reddit.com/user/{h})" for h in reddit_handles]
    if gh_omitted:
        omitted_links = ", ".join(f"[@{esc(h)}](https://github.com/{h})" for h in gh_omitted)
        community_str = ", ".join(community_parts) + f", and anonymous contributor {omitted_links}"
    else:
        community_str = ", ".join(community_parts)

    credit_line = (
        "See the full live list on [GitHub Contributors](https://github.com/carteakey/alvidaa/graphs/contributors). "
        "Native Home architecture is thanks to **JacksonDCollins** and **Kingpandacc**; "
        f"community reports from {community_str}."
    )
    return "\n".join(avatar_lines) + "\n\n" + credit_line

def readme_table(fw):
    """Compact matrix for the README.

    The README column is narrow on GitHub, so the full ten-column table wraps
    into an unreadable mess there. This keeps the four things a reader
    actually scans for; the detailed table lives in TESTED-MODELS.md.
    """
    cols = "| Model | Firmware | Launcher | Root | Tested by |"
    sep = "| --- | --- | --- | --- | --- |"
    rows = [
        "| {model} | {id} | {launcher} | {root} | {by} |".format(
            model=esc(short_model(f["model"])), id=esc(fw_label(f)),
            launcher=short_cap(f["capabilities"].get("launcher", "untested")),
            root=short_cap(f["capabilities"].get("root", "untested")),
            by=attribution(f))
        for f in fw
    ]
    return "\n".join([cols, sep] + rows)


def tested_models_table(fw):
    """Full matrix for TESTED-MODELS.md, where there is room to read it."""
    cols = "| Model | Region | SoC | VIDAA OS | Firmware | `transport_protocol` | Browser | Launcher | Root chain | Tested by |"
    sep = "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |"
    rows = [
        "| {model} | {region} | {soc} | {vidaa_os} | {id} | {tp} | {browser} | "
        "{launcher} | {root} | {by} |".format(
            model=esc(f["model"]), region=esc(f.get("region", "?")),
            soc=esc(f["soc"]), vidaa_os=esc(f.get("vidaa_os", "?")),
            id=esc(fw_label(f)), tp=esc(f.get("transport_protocol", "?")),
            browser=esc(f.get("browser", "?")),
            launcher=f["capabilities"].get("launcher", "untested"),
            root=f["capabilities"].get("root", "untested"),
            by=attribution(f))
        for f in fw
    ]
    return "\n".join([cols, sep] + rows)


def tested_models_detail(fw, legend):
    """Per-unit prose behind the matrix tokens, for TESTED-MODELS.md.

    Only capabilities that carry detail are listed, in legend order, so the
    matrix stays machine-readable (one vocabulary token per capability) and the
    measurement that produced the token stays next to it.
    """
    order = [k for k in legend if k != "notes"]
    blocks = []
    for f in fw:
        detail = f.get("capability_detail") or {}
        if not detail:
            continue
        caps = f["capabilities"]
        keys = [k for k in order if k in detail] + sorted(k for k in detail if k not in order)
        lines = [f"**{esc(f['model'])} — {esc(fw_label(f))}**"]
        for k in keys:
            status = caps.get(k, "untested")
            lines.append(f"- `{k}` **{status}** — {esc(detail[k])}")
        blocks.append("\n".join(lines))
    return "\n\n".join(blocks)


def short_model(model):
    """Drop the parenthetical aliases: the README needs the name, not the essay."""
    return model.split(" (")[0].strip()


def short_cap(value):
    """One word for the README: the first token, with the detail left behind."""
    v = str(value).strip()
    if not v:
        return "untested"
    head = v.split(" (")[0].split(",")[0].strip()
    return head if len(head) <= 28 else head[:27] + "\u2026"

def playbook_table(fw):
    cols = "| Generation | SoC | Traversal (`../`) | `fileWrite` | Identity gate | euladpp | Root | Source |"
    sep = "| --- | --- | --- | --- | --- | --- | --- | --- |"
    rows = []
    for f in fw:
        c = f["capabilities"]
        rows.append(
            "| {gen} ({model}, {region}) | {soc} | {trav} | {write} | {gate} | {eula} | {root} | {by} |".format(
                gen=esc(fw_label(f)), model=esc(f["model"]), region=esc(f.get("region", "?")),
                soc=esc(f["soc"]), trav=c.get("file_bridge_traversal", "untested"),
                write=c.get("file_bridge_write", "untested"),
                gate=c.get("identity_gate", "untested"),
                eula=c.get("euladpp_untar", "untested"),
                root=c.get("root", "untested"),
                by=attribution(f)))
    return "\n".join([cols, sep] + rows)

def replace_between(text, start, end, new):
    s = text.index(start)
    e = text.index(end)
    return text[:s + len(start)] + "\n" + new + "\n" + text[e:]


def sync_counts(text, builds, guides):
    text = re.sub(
        r"(<!-- COUNT:BUILDS -->).*?(<!-- /COUNT:BUILDS -->)",
        rf"\g<1>{builds}\g<2>",
        text,
    )
    text = re.sub(
        r"(<!-- COUNT:GUIDES -->).*?(<!-- /COUNT:GUIDES -->)",
        rf"\g<1>{guides}\g<2>",
        text,
    )
    return text


def main():
    check = "--check" in sys.argv
    inv = json.load(open(INV))
    fw = inv["firmwares"]
    guide_count = len(list((pathlib.Path(ROOT) / "docs" / "models").glob("*/*/README.md")))

    rd = open(README).read()
    rd_new = sync_counts(replace_between(rd, *MARK, readme_table(fw)), len(fw), guide_count)
    rd_new = replace_between(rd_new, *MARK_CONTRIB, readme_contributors(fw, inv.get("contributors")))
    pb = open(PLAYBOOK).read()
    pb_new = replace_between(pb, *MARK, playbook_table(fw))
    tm = open(TESTED).read()
    tm_new = replace_between(tm, *MARK, tested_models_table(fw))
    tm_new = replace_between(tm_new, *MARK_DETAIL, tested_models_detail(fw, inv.get("capabilities", {})))

    changed = []
    if rd_new != rd:
        changed.append("README.md")
    if pb_new != pb:
        changed.append("docs/research/10-patched-firmware-playbook.md")
    if tm_new != tm:
        changed.append("docs/research/TESTED-MODELS.md")

    if check:
        if changed:
            print("OUT OF DATE:", ", ".join(changed))
            sys.exit(1)
        print("inventory tables up to date")
        return

    if changed:
        open(README, "w").write(rd_new)
        open(PLAYBOOK, "w").write(pb_new)
        open(TESTED, "w").write(tm_new)
        print("regenerated:", ", ".join(changed))
    else:
        print("no changes")

if __name__ == "__main__":
    main()
