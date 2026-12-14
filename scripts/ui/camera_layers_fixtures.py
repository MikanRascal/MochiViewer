#!/usr/bin/env python3
"""Camera mode's layer / avatars / options surface as RmlUi fixture documents (#1572 parity).

The documents are made from the ACTUAL camera document (kCameraRml in indra/newview/sscameraview.cpp):
its stylesheet and the markup of the bar and the popovers, with the data model replaced by sample
values. `data-for`, `data-if`, `data-class-*`, `data-attr-*`, `data-value` and `{{...}}` are expanded
here (RmlUi needs the viewer's data model for them); every other attribute is kept. The documents are
rendered by the standalone software renderer (scripts/ui/camera_layers_render.py), so a layout problem
shows up before the viewer is built. No viewer dependency, standard library only.

    python3 -I scripts/ui/camera_layers_fixtures.py --source-root <repo> --out <directory>
"""
import argparse
import re
from html.parser import HTMLParser
from pathlib import Path

VOID = {"input", "img", "br", "ic"}
# The parts of the camera document a fixture keeps (top-level ids under the data-model element).
PARTS = ("bar", "savepop", "sizepop", "layerpop", "avpop", "optpop", "diskpop")


class Node:
    def __init__(self, tag, attrs, parent=None):
        self.tag, self.attrs, self.children, self.parent = tag, attrs, [], parent


class Tree(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=False)
        self.root = Node("#root", [])
        self.cur = self.root

    def handle_starttag(self, tag, attrs):
        n = Node(tag, attrs, self.cur)
        self.cur.children.append(n)
        if tag not in VOID:
            self.cur = n

    def handle_startendtag(self, tag, attrs):
        self.cur.children.append(Node(tag, attrs, self.cur))

    def handle_endtag(self, tag):
        if tag in VOID:
            return
        n = self.cur
        while n is not None and n.tag != tag:
            n = n.parent
        if n is not None and n.parent is not None:
            self.cur = n.parent

    def handle_data(self, data):
        self.cur.children.append(data)

    def handle_entityref(self, name):
        self.cur.children.append("&%s;" % name)

    def handle_charref(self, name):
        self.cur.children.append("&#%s;" % name)


class Obj(dict):
    def __getattr__(self, k):
        return self.get(k, "")


class Scope(dict):
    def __missing__(self, key):
        return False   # a flag the fixture does not set (barAway, ...) is off


class Seq(list):
    @property
    def size(self):
        return len(self)


def wrap(v):
    if isinstance(v, dict):
        return Obj({k: wrap(x) for k, x in v.items()})
    if isinstance(v, (list, tuple)):
        return Seq(wrap(x) for x in v)
    return v


def py_expr(expr):
    e = expr.replace("&&", " and ").replace("||", " or ")
    e = re.sub(r"!(?!=)", " not ", e)
    return e


def ev(expr, scope):
    try:
        return eval(py_expr(expr), {"__builtins__": {}}, Scope(scope))
    except Exception as exc:  # a fixture bug: say which expression
        raise SystemExit("fixture: cannot evaluate %r: %s" % (expr, exc))


def interp(text, scope):
    return re.sub(r"\{\{(.*?)\}\}", lambda m: str(ev(m.group(1), scope)), text)


def render(node, scope, out):
    if isinstance(node, str):
        out.append(interp(node, scope))
        return
    attrs = dict((k, v if v is not None else "") for k, v in node.attrs)
    if "data-for" in attrs:
        alias, lst = [p.strip() for p in attrs["data-for"].split(":", 1)]
        items = ev(lst, scope)
        for i, item in enumerate(items):
            inner = dict(scope)
            inner[alias] = item
            inner["it_index"] = i
            inner["it_count"] = len(items)
            clone = Node(node.tag, [(k, v) for k, v in node.attrs if k != "data-for"], node.parent)
            clone.children = node.children
            render(clone, inner, out)
        return
    if "data-if" in attrs and not ev(attrs["data-if"], scope):
        return
    classes = attrs.get("class", "").split()
    kept = []
    for k, v in node.attrs:
        v = v if v is not None else ""
        if k.startswith("data-class-"):
            if ev(v, scope):
                classes.append(k[len("data-class-"):])
        elif k.startswith("data-attr-"):
            kept.append((k[len("data-attr-"):], str(ev(v, scope))))
        elif k == "data-value":
            kept.append(("value", str(ev(v, scope))))
        elif k.startswith("data-"):
            continue
        elif k == "class":
            continue
        else:
            kept.append((k, interp(v, scope)))
    if classes:
        kept.insert(0, ("class", " ".join(dict.fromkeys(classes))))
    attr_text = "".join(' %s="%s"' % (k, v.replace('"', "&quot;")) for k, v in kept)
    if node.tag in VOID:
        out.append("<%s%s/>" % (node.tag, attr_text))
        return
    out.append("<%s%s>" % (node.tag, attr_text))
    for c in node.children:
        render(c, scope, out)
    out.append("</%s>" % node.tag)


def camera_document(root):
    source = (root / "indra/newview/sscameraview.cpp").read_text()
    raw = re.search(r'kCameraRml = R"rml\((.*?)\)rml"', source, re.S).group(1)
    css = raw[raw.index("<style>"):raw.index("</style>") + 8]
    tree = Tree()
    tree.feed(raw[raw.index("<body"):])

    def find_model(n):
        for c in n.children:
            if isinstance(c, Node):
                if any(k == "data-model" for k, _ in c.attrs):
                    return c
                r = find_model(c)
                if r:
                    return r
        return None

    model = find_model(tree.root)
    parts = {}
    for c in model.children:
        if isinstance(c, Node):
            ident = dict(c.attrs).get("id")
            if ident in PARTS:
                parts[ident] = c
    missing = [p for p in PARTS if p not in parts]
    if missing:
        raise SystemExit("fixture: the camera document lost %s" % ", ".join(missing))
    return css, parts


def labels():
    """The sample data model: the strings come from strings.xml, so a changed label shows up here."""
    xml = (Path(__file__).resolve().parents[2] / "indra/newview/skins/default/xui/en/strings.xml").read_text()
    table = dict(re.findall(r'<string name="(CameraMode\w+)">(.*?)</string>', xml))

    def s(name):
        return table[name].replace("&amp;", "&")
    return s


def base_context(s):
    layer_opts = [("Colors", "CameraModeLayerColors"), ("Depth", "CameraModeLayerDepth"), ("a", "CameraModeLayerAvatars"),
                  ("b", "CameraModeLayerMatteBlack"), ("c", "CameraModeLayerMatteWhite")]
    return dict(
        popup="", dest=0, shutterDown=False, sendOpen=False, compactPair=False, layerDim=False, formatLocked=False,
        leaveLabel=s("CameraModeLeave"), saveLabel=s("CameraModeSaveToDisk"), sizeLabel="1920 × 1080 · PNG",
        controlsLabel=s("CameraModeControls"), controlsOpen=False,
        avatarsLabel=s("CameraModeAvatarsAllShort"), avatarsFilterHint=s("CameraModeAvatarsFilter"), layerLabel=s("CameraModeLayerColors"),
        layerTitle=s("CameraModeLayerTitle"), layerNote=s("CameraModeLayerNote"), formatNote=s("CameraModeLayerPngNote"),
        layers=[dict(label=s(k), on=(i == 0), id="layeropt-%d" % i) for i, (_, k) in enumerate(layer_opts)],
        avatarsTitle=s("CameraModeAvatarsAll"), avatarsPick=s("CameraModeAvatarsPick"), avatarsNobody=s("CameraModeAvatarsNobody"),
        avSelectAll=s("CameraModeAvatarsSelectAll"), avClear=s("CameraModeAvatarsClear"), avRefresh=s("CameraModeAvatarsRefresh"),
        scopes=[dict(label=s("CameraModeAvatars%sShort" % k), on=(k == "All"), id="scope-%d" % i) for i, k in enumerate(("All", "Selected", "Self"))],
        scopeNote=s("CameraModeAvatarsNoteAll"), scopeSelected=False, pickFilter="",
        pickRows=[],
        optTitle=s("CameraModeOptionsTitle"), antialiasLabel=s("CameraModeAntialias"), hudsLabel=s("CameraModeHuds"),
        aa=True, huds=False, filterTitle=s("CameraModeFilterTitle"), filterValue=s("CameraModeNoFilter"), filterOff=False,
        filterColorsOnly=s("CameraModeFilterColorsOnly"),
        diskTitle=s("CameraModeDiskTitle"), nameTitle=s("CameraModeFileName"), folderTitle=s("CameraModeFolderTitle"),
        patterns=[dict(label=s("CameraModeNameDateTime"), on=True), dict(label=s("CameraModeNameNumber"), on=False),
                  dict(label=s("CameraModeNameDate"), on=False), dict(label=s("CameraModeNameCustom"), on=False)],
        customPattern=False, namePattern="{name}_{date}_{time}{n:2}", patternExample="{name}_{date}_{time}{n:2}",
        folderPath="/home/sample/Pictures/Slipstream", browseLabel=s("CameraModeBrowse"), saveAsLabel=s("CameraModeSaveAs"),
        matteLabel=s("CameraModeMattes"), hdrLabel=s("CameraModeHdrCopy"), mattes=False, hdrShown=True, hdrOn=False,
        # the save-to and size popovers (the parts of them these fixtures show)
        destDisk=s("CameraModeSaveToDisk"), destInventory="Save to inventory", destProfile="Share to profile feed",
        destEmail="Send by e-mail", diskNote="Pictures › Slipstream", inventoryNote="L$10", profileNote="Public, with a caption",
        emailNote="A postcard", classicLabel=s("CameraModeOpenClassic"),
        aspectTitle=s("CameraModeAspectTitle"), sizeTitle=s("CameraModeSizeTitle"), typeTitle=s("CameraModeTypeTitle"),
        qualityTitle=s("CameraModeQualityTitle"), postTitle=s("CameraModePostEffects"),
        aspects=[dict(label=x, on=(i == 0)) for i, x in enumerate(("As resolution", "1:1", "4:3", "3:2", "16:9", "21:9"))],
        sizes=[dict(label="Window", note="1920 × 1080", on=True), dict(label="1920 × 1080", note="", on=False),
               dict(label="2560 × 1440", note="", on=False), dict(label="3840 × 2160", note="slower to save", on=False),
               dict(label="Custom…", note="", on=False)],
        customOn=False, customW=1920, customH=1080, keepProp=True,
        formats=[dict(label="PNG", on=True, off=False), dict(label="JPEG", on=False, off=False), dict(label="BMP", on=False, off=False)],
        jpeg=False, quality=75, post=True,
        rotateLabel=s("CameraModeRotate"), rotateNote="1920 × 1080 → 1080 × 1920", constrainLabel=s("CameraModeConstrain"),
    )


def scenes(s):
    base = base_context(s)

    def make(**kw):
        c = dict(base)
        c.update(kw)
        return c
    pick = [dict(label="Sample Resident (you)", note="0.0 m", on=True, id="avrow-0"),
            dict(label="Alder Fenwick (alder.fenwick)", note="3.4 m", on=True, id="avrow-1"),
            dict(label="Marigold Quince (marigold.quince)", note="5.9 m", on=False, id="avrow-2"),
            dict(label="Tarn Holloway (tarn.holloway)", note="12.2 m", on=False, id="avrow-3"),
            dict(label="Iris Calloway (iris.calloway)", note="18.7 m", on=True, id="avrow-4")]
    layers_alpha = [dict(label=l["label"], on=(i == 2), id=l["id"]) for i, l in enumerate(base["layers"])]
    out = {}
    out["bar"] = (make(), None)
    out["bar-transparent"] = (make(layerLabel=s("CameraModeLayerAvatarsShort"), avatarsLabel=s("CameraModeAvatarsSelectedShort"), avatarsTitle=s("CameraModeAvatarsSelected"),
                                   layers=layers_alpha, formatLocked=True), None)
    out["bar-matte"] = (make(layerLabel=s("CameraModeLayerMatteBlackShort"), avatarsLabel=s("CameraModeAvatarsSelfShort"), avatarsTitle=s("CameraModeAvatarsSelf"),
                             layers=[dict(label=l["label"], on=(i == 3), id=l["id"]) for i, l in enumerate(base["layers"])]), None)
    out["bar-layer-dim"] = (make(dest=1, saveLabel="Save to inventory", layerDim=True), None)
    out["bar-compact"] = (make(compactPair=True), None)
    out["layer-open"] = (make(popup="layer", layerLabel=s("CameraModeLayerAvatarsShort"), layers=layers_alpha, formatLocked=True),
                         ["layerpop"])
    out["layer-open-colors"] = (make(popup="layer"), ["layerpop"])
    out["layer-open-dim"] = (make(popup="layer", dest=1, saveLabel="Save to inventory", layerDim=True), ["layerpop"])
    out["avatars-selected"] = (make(popup="avatars", avatarsLabel=s("CameraModeAvatarsSelectedShort"), avatarsTitle=s("CameraModeAvatarsSelected"), scopeSelected=True, pickRows=pick,
                                    scopeNote=s("CameraModeAvatarsNote"),
                                    scopes=[dict(label=x["label"], on=(i == 1), id=x["id"]) for i, x in enumerate(base["scopes"])]),
                               ["avpop"])
    out["avatars-all"] = (make(popup="avatars"), ["avpop"])
    out["avatars-compact"] = (make(popup="avatars", compactPair=True, avatarsLabel=s("CameraModeAvatarsSelectedShort"), avatarsTitle=s("CameraModeAvatarsSelected"), scopeSelected=True,
                                   pickRows=pick, scopeNote=s("CameraModeAvatarsNote"),
                                   scopes=[dict(label=x["label"], on=(i == 1), id=x["id"]) for i, x in enumerate(base["scopes"])]),
                             ["avpop"])
    out["size-open"] = (make(popup="size", layerLabel=s("CameraModeLayerAvatarsShort"), formatLocked=True, customOn=True,
                             sizes=[dict(r, on=(i == 4)) for i, r in enumerate(base["sizes"])],
                             formats=[dict(label="PNG", on=True, off=False), dict(label="JPEG", on=False, off=True),
                                      dict(label="BMP", on=False, off=True)]), ["sizepop"])
    out["options-open"] = (make(popup="opt", filterValue="Toycamera"), ["optpop"])
    out["options-open-layer"] = (make(popup="opt", filterOff=True, layerLabel=s("CameraModeLayerAvatarsShort")), ["optpop"])
    out["disk-open"] = (make(popup="disk"), ["diskpop"])
    out["disk-open-custom"] = (make(popup="disk", customPattern=True, namePattern="{region}_{date}_{n:3}",
                                    patterns=[dict(label=p["label"], on=(i == 3)) for i, p in enumerate(base["patterns"])],
                                    mattes=True, hdrOn=True), ["diskpop"])
    out["saveto-open"] = (make(popup="saveto"), ["savepop"])
    return out


def generate(root, out, themes=("dark", "light")):
    css, parts = camera_document(root)
    s = labels()
    out.mkdir(parents=True, exist_ok=True)
    for name, (ctx, _shown) in scenes(s).items():
        scope = wrap(ctx)
        for theme in themes:
            html = []
            for node in parts.values():
                render(node, scope, html)   # (a popover shows when `popup` names it)
            doc = "<rml><head>%s</head><body><div>%s</div></body></rml>" % (css, "".join(html))
            (out / ("camera-layers-%s-%s.rml" % (name, theme))).write_text(doc)
    return sorted(p.name for p in out.glob("*.rml"))


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--source-root", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()
    names = generate(a.source_root, a.out)
    print(len(names), "fixture documents in", a.out)
