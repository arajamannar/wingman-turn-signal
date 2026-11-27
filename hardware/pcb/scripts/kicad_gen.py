"""Small helpers for generating KiCad 10 schematics and boards from Python.

Run the build scripts with KiCad's bundled Python so that `pcbnew` is importable, e.g.
    "%LOCALAPPDATA%/Programs/KiCad/10.0/bin/python.exe" hardware/pcb/scripts/build_chevron.py
"""
import os
import re
import subprocess
import uuid as _uuid

KICAD_BIN = os.environ.get(
    "KICAD_BIN", os.path.join(os.environ.get("LOCALAPPDATA", ""), "Programs", "KiCad", "10.0", "bin"))
KICAD_SHARE = os.path.normpath(os.path.join(KICAD_BIN, "..", "share", "kicad"))
SYM_DIR = os.path.join(KICAD_SHARE, "symbols")
FP_DIR = os.path.join(KICAD_SHARE, "footprints")
CLI = os.path.join(KICAD_BIN, "kicad-cli.exe" if os.name == "nt" else "kicad-cli")

SCH_VERSION = "20250610"


def uid(seed=None):
    """Deterministic UUIDs keep regenerated files diff-friendly."""
    if seed is None:
        return str(_uuid.uuid4())
    return str(_uuid.uuid5(_uuid.NAMESPACE_URL, "wingman/" + seed))


def q(s):
    return '"' + str(s).replace("\\", "\\\\").replace('"', '\\"') + '"'


def f(v):
    return ("%.4f" % v).rstrip("0").rstrip(".")


# ---------------------------------------------------------------- symbol library access

def _block(text, start):
    """Return text of the balanced s-expression starting at index `start` ('(')."""
    depth = 0
    i = start
    in_str = False
    while i < len(text):
        c = text[i]
        if in_str:
            if c == "\\":
                i += 1
            elif c == '"':
                in_str = False
        elif c == '"':
            in_str = True
        elif c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
        i += 1
    raise ValueError("unbalanced")


_lib_cache = {}


def lib_symbol(lib, name):
    """Return (embedded_block, pins) for lib:name. pins = {number: (x, y)} in symbol units (y up)."""
    key = (lib, name)
    if key in _lib_cache:
        return _lib_cache[key]
    if lib == "wingman":
        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "lib", "wingman.kicad_sym")
    else:
        path = os.path.join(SYM_DIR, lib + ".kicad_sym")
    text = open(path, encoding="utf-8").read()
    m = re.search(r'\n\t\(symbol ' + re.escape(q(name)) + r'\s', text)
    if not m:
        raise KeyError(lib + ":" + name)
    blk = _block(text, m.start() + 2)
    if "(extends " in blk:
        raise NotImplementedError("symbol uses extends: " + name)
    emb = blk.replace("(symbol " + q(name), "(symbol " + q(lib + ":" + name), 1)
    pins = {}
    for pm in re.finditer(r'\(pin \w+ \w+\s*\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\)', blk):
        pblk = _block(blk, pm.start())
        num = re.search(r'\(number "([^"]*)"', pblk).group(1)
        pins[num] = (float(pm.group(1)), float(pm.group(2)))
    _lib_cache[key] = (emb, pins)
    return emb, pins


# ---------------------------------------------------------------- schematic writer

class Schematic:
    def __init__(self, project, title, rev="0.1", comment=""):
        self.project = project
        self.root = uid(project + "/root")
        self.title, self.rev, self.comment = title, rev, comment
        self.items = []
        self.used = {}
        self.pwr_n = 0
        self.symbols = []  # (ref, uuid)

    def _use(self, lib_id):
        lib, name = lib_id.split(":")
        if lib_id not in self.used:
            self.used[lib_id] = lib_symbol(lib, name)
        return self.used[lib_id]

    def pin_xy(self, lib_id, at, num):
        _, pins = self._use(lib_id)
        px, py = pins[num]
        return (round(at[0] + px, 4), round(at[1] - py, 4))

    def symbol(self, lib_id, ref, value, at, footprint="", hide_ref=False, fields=None):
        self._use(lib_id)
        u = uid(self.project + "/sym/" + ref)
        is_pwr = ref.startswith("#")
        _, pins = self.used[lib_id]
        props = [
            ("Reference", ref, (at[0] + 2.54, at[1] - 5.08), hide_ref or is_pwr),
            ("Value", value, (at[0] + 2.54, at[1] + 5.08 if not is_pwr else at[1] - 3.81), False),
            ("Footprint", footprint, at, True),
            ("Datasheet", "", at, True),
        ]
        for k, v in (fields or {}).items():
            props.append((k, v, at, True))
        s = ['\t(symbol (lib_id %s) (at %s %s 0) (unit 1) (exclude_from_sim no) (in_bom %s) (on_board %s) (dnp no) (uuid %s)'
             % (q(lib_id), f(at[0]), f(at[1]), "no" if (is_pwr or ref.startswith("H")) else "yes", "no" if is_pwr else "yes", q(u))]
        for name, val, pos, hide in props:
            s.append('\t\t(property %s %s (at %s %s 0) (effects (font (size 1.27 1.27))%s))'
                     % (q(name), q(val), f(pos[0]), f(pos[1]), " (hide yes)" if hide else ""))
        for num in pins:
            s.append('\t\t(pin %s (uuid %s))' % (q(num), q(uid(self.project + "/pin/" + ref + "/" + num))))
        s.append('\t\t(instances (project %s (path %s (reference %s) (unit 1))))'
                 % (q(self.project), q("/" + self.root), q(ref)))
        s.append('\t)')
        self.items.append("\n".join(s))
        if not is_pwr:
            self.symbols.append((ref, u))
        return u

    def power(self, lib_id, at):
        self.pwr_n += 1
        name = lib_id.split(":")[1]
        ref = ("#FLG%02d" if name == "PWR_FLAG" else "#PWR%02d") % self.pwr_n
        self.symbol(lib_id, ref, name, at)

    def wire(self, a, b):
        self.items.append('\t(wire (pts (xy %s %s) (xy %s %s)) (stroke (width 0) (type default)) (uuid %s))'
                          % (f(a[0]), f(a[1]), f(b[0]), f(b[1]), q(uid(self.project + "/w/%s/%s" % (a, b)))))

    def label(self, name, at, angle=0):
        self.items.append('\t(label %s (at %s %s %d) (effects (font (size 1.27 1.27)) (justify left bottom)) (uuid %s))'
                          % (q(name), f(at[0]), f(at[1]), angle, q(uid(self.project + "/l/%s/%s" % (name, at)))))

    def no_connect(self, at):
        self.items.append('\t(no_connect (at %s %s) (uuid %s))'
                          % (f(at[0]), f(at[1]), q(uid(self.project + "/nc/%s" % (at,)))))

    def text(self, txt, at, size=1.27):
        self.items.append('\t(text %s (exclude_from_sim no) (at %s %s 0) (effects (font (size %s %s)) (justify left bottom)) (uuid %s))'
                          % (q(txt), f(at[0]), f(at[1]), f(size), f(size), q(uid(self.project + "/t/" + txt[:20]))))

    def save(self, path):
        out = ['(kicad_sch', '\t(version %s)' % SCH_VERSION, '\t(generator "wingman_gen")', '\t(generator_version "10.0")',
               '\t(uuid %s)' % q(self.root), '\t(paper "A4")',
               '\t(title_block (title %s) (rev %s) (company "Wingman open hardware") (comment 1 %s))'
               % (q(self.title), q(self.rev), q(self.comment)),
               '\t(lib_symbols']
        for lib_id in sorted(self.used):
            out.append("\t\t" + self.used[lib_id][0].replace("\n", "\n\t"))
        out.append('\t)')
        out.extend(self.items)
        out.append('\t(sheet_instances (path "/" (page "1")))')
        out.append('\t(embedded_fonts no)')
        out.append(')')
        with open(path, "w", encoding="utf-8", newline="\n") as fh:
            fh.write("\n".join(out) + "\n")


# ---------------------------------------------------------------- CLI helpers

def cli(*args):
    r = subprocess.run([CLI] + list(args), capture_output=True, text=True)
    return r.returncode, (r.stdout or "") + (r.stderr or "")


def netlist_nets(sch_path, out_path):
    """Export the schematic netlist and return {net_name: [(ref, pin), ...]}."""
    rc, out = cli("sch", "export", "netlist", "--format", "kicadsexpr", "-o", out_path, sch_path)
    if rc != 0:
        raise RuntimeError(out)
    text = open(out_path, encoding="utf-8").read()
    nets = {}
    for m in re.finditer(r'\(net\s+\(code\s+"?\d+"?\)\s+\(name\s+"([^"]*)"\)', text):
        blk = _block(text, m.start())
        nodes = re.findall(r'\(node\s+\(ref\s+"([^"]+)"\)\s+\(pin\s+"([^"]+)"\)', blk)
        nets[m.group(1)] = nodes
    return nets


def write_wire_pads_fp(lib_dir, name, n=3, pitch=1.7, pad=1.0, drill=0.5):
    """Plated wire-solder holes in a row (pin 1 square). Written as text: no pcbnew plugin needed."""
    lines = ['(footprint %s' % q(name), '\t(version 20241229)', '\t(generator "wingman_gen")', '\t(layer "F.Cu")',
             '\t(descr %s)' % q("%d plated holes for 30 AWG wire, %.2f mm pitch" % (n, pitch)),
             '\t(attr through_hole)',
             '\t(property "Reference" "REF**" (at 0 -1.5 0) (layer "F.SilkS") (hide yes) (uuid %s) (effects (font (size 0.6 0.6) (thickness 0.1))))' % q(uid(name + "/ref")),
             '\t(property "Value" %s (at 0 1.5 0) (layer "F.Fab") (hide yes) (uuid %s) (effects (font (size 0.6 0.6) (thickness 0.1))))' % (q(name), q(uid(name + "/val")))]
    x0 = -(n - 1) * pitch / 2
    for i in range(n):
        shape = "rect" if i == 0 else "circle"
        lines.append('\t(pad "%d" thru_hole %s (at %s 0) (size %s %s) (drill %s) (layers "*.Cu" "*.Mask") (uuid %s))'
                     % (i + 1, shape, f(x0 + i * pitch), f(pad), f(pad), f(drill), q(uid(name + "/pad%d" % i))))
    w = (n - 1) * pitch / 2 + pad / 2 + 0.15
    lines.append('\t(fp_rect (start %s -0.65) (end %s 0.65) (stroke (width 0.05) (type solid)) (fill no) (layer "F.CrtYd") (uuid %s))'
                 % (f(-w), f(w), q(uid(name + "/crt"))))
    lines.append(')')
    os.makedirs(lib_dir, exist_ok=True)
    with open(os.path.join(lib_dir, name + ".kicad_mod"), "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(lines) + "\n")


def write_fp_lib_table(proj_dir, rel_lib="../lib/wingman.pretty"):
    with open(os.path.join(proj_dir, "fp-lib-table"), "w", newline="\n") as fh:
        fh.write('(fp_lib_table\n\t(version 7)\n\t(lib (name "wingman")(type "KiCad")(uri "${KIPRJMOD}/%s")(options "")'
                 '(descr "Wingman project footprints"))\n)\n' % rel_lib)


def write_nosilk_variant(lib_dir, src_lib, src_name, new_name):
    """Copy a stock footprint into the project library without its front silkscreen lines."""
    text = open(os.path.join(FP_DIR, src_lib + ".pretty", src_name + ".kicad_mod"), encoding="utf-8").read()
    out, i = [], 0
    while True:
        j = text.find("(fp_", i)
        if j < 0:
            out.append(text[i:])
            break
        blk = _block(text, j)
        out.append(text[i:j])
        if '(layer "F.SilkS")' not in blk:
            out.append(blk)
        i = j + len(blk)
    text = "".join(out).replace('(footprint "%s"' % src_name, '(footprint "%s"' % new_name, 1)
    text = text.replace('(descr "', '(descr "No front silkscreen. ', 1)
    with open(os.path.join(lib_dir, new_name + ".kicad_mod"), "w", encoding="utf-8", newline="\n") as fh:
        fh.write(text)


def write_xiao_fp(lib_dir, name="Seeed_XIAO_THT_2x7_P2.54mm"):
    """Seeed XIAO on two 1x7 2.54 mm rows, 15.24 mm apart, USB toward -x.
    Pin 1 (D0) bottom-left ... pin 7 (D6) bottom-right; pin 8 (D7) top-right ... pin 14 (5V) top-left."""
    L = ['(footprint %s' % q(name), '\t(version 20241229)', '\t(generator "wingman_gen")', '\t(layer "F.Cu")',
         '\t(descr "Seeed Studio XIAO module on 2 x 7 pin sockets (2.54 mm pitch, 15.24 mm row spacing). Verify against the module before ordering.")',
         '\t(attr through_hole)',
         '\t(property "Reference" "REF**" (at 0 -10.2 0) (layer "F.SilkS") (hide yes) (uuid %s) (effects (font (size 1 1) (thickness 0.15))))' % q(uid(name + "/ref")),
         '\t(property "Value" %s (at 0 0 0) (layer "F.Fab") (uuid %s) (effects (font (size 1 1) (thickness 0.15))))' % (q(name), q(uid(name + "/val")))]
    for i in range(7):
        x = -7.62 + 2.54 * i
        for num, y in ((i + 1, 7.62), (14 - i, -7.62)):
            shape = "rect" if num == 1 else "circle"
            L.append('\t(pad "%d" thru_hole %s (at %s %s) (size 1.7 1.7) (drill 1.0) (layers "*.Cu" "*.Mask") (uuid %s))'
                     % (num, shape, f(x), f(y), q(uid(name + "/p%d" % num))))
    L.append('\t(fp_rect (start -10.5 -8.9) (end 10.5 8.9) (stroke (width 0.1) (type solid)) (fill no) (layer "F.Fab") (uuid %s))' % q(uid(name + "/fab")))
    L.append('\t(fp_rect (start -12.0 -9.15) (end 10.75 9.15) (stroke (width 0.05) (type solid)) (fill no) (layer "F.CrtYd") (uuid %s))' % q(uid(name + "/crt")))
    L.append('\t(fp_rect (start -10.4 -8.7) (end 10.4 8.7) (stroke (width 0.12) (type solid)) (fill no) (layer "F.SilkS") (uuid %s))' % q(uid(name + "/silk")))
    L.append('\t(fp_text user "USB" (at -9.2 0 90) (layer "F.SilkS") (uuid %s) (effects (font (size 0.8 0.8) (thickness 0.12))))' % q(uid(name + "/usb")))
    L.append(')')
    with open(os.path.join(lib_dir, name + ".kicad_mod"), "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(L) + "\n")


def write_sym_lib_table(proj_dir, rel_lib="../lib/wingman.kicad_sym"):
    with open(os.path.join(proj_dir, "sym-lib-table"), "w", newline="\n") as fh:
        fh.write('(sym_lib_table\n\t(version 7)\n\t(lib (name "wingman")(type "KiCad")(uri "${KIPRJMOD}/%s")(options "")'
                 '(descr "Wingman project symbols"))\n)\n' % rel_lib)
