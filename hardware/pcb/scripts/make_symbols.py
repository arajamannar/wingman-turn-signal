"""Write the project symbol library hardware/pcb/lib/wingman.kicad_sym (XIAO module, AMC7135)."""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
LIB = os.path.normpath(os.path.join(HERE, "..", "lib", "wingman.kicad_sym"))


def pin(ptype, x, y, ang, name, num, length=2.54):
    return ('\t\t\t(pin %s line (at %s %s %d) (length %s) (name "%s" (effects (font (size 1.27 1.27)))) '
            '(number "%s" (effects (font (size 1.27 1.27)))))' % (ptype, x, y, ang, length, name, num))


def prop(name, val, x, y, hide=False):
    return ('\t\t(property "%s" "%s" (at %s %s 0) (effects (font (size 1.27 1.27))%s))'
            % (name, val, x, y, " (hide yes)" if hide else ""))


def symbol(name, ref, fp, desc, body, pins):
    s = ['\t(symbol "%s" (pin_names (offset 1.016)) (exclude_from_sim no) (in_bom yes) (on_board yes)' % name,
         prop("Reference", ref, 0, body[1] + 1.27),
         prop("Value", name, 0, body[3] - 1.27),
         prop("Footprint", fp, 0, 0, True),
         prop("Datasheet", "", 0, 0, True),
         prop("Description", desc, 0, 0, True),
         '\t\t(symbol "%s_0_1"' % name,
         '\t\t\t(rectangle (start %s %s) (end %s %s) (stroke (width 0.254) (type default)) (fill (type background)))'
         % body,
         '\t\t)',
         '\t\t(symbol "%s_1_1"' % name]
    s += pins
    s += ['\t\t)', '\t\t(embedded_fonts no)', '\t)']
    return "\n".join(s)


xiao_left = ["D0/A0", "D1", "D2", "D3", "D4/SDA", "D5/SCL", "D6/TX"]
xiao_right = ["D7/RX", "D8/SCK", "D9/MISO", "D10/MOSI", "3V3", "GND", "5V"]
pins = []
for i, n in enumerate(xiao_left):
    pins.append(pin("bidirectional", -12.7, 7.62 - i * 2.54, 0, n, i + 1))
for i, n in enumerate(xiao_right):     # pin 8 at the bottom right, pin 14 (5V) at the top right
    ptype = {"3V3": "power_out", "GND": "power_in", "5V": "power_in"}.get(n, "bidirectional")
    pins.append(pin(ptype, 12.7, -7.62 + i * 2.54, 180, n, i + 8))
xiao = symbol("XIAO_ESP32S3", "U", "wingman:Seeed_XIAO_THT_2x7_P2.54mm",
              "Seeed Studio XIAO ESP32S3 (Sense), mounted on 2 x 7 pin sockets. Battery goes to the BAT pads on its underside.",
              (-10.16, 10.16, 10.16, -10.16), pins)

amc = symbol("AMC7135", "U", "Package_TO_SOT_SMD:SOT-89-3",
             "350 mA constant-current LED sink, 2.7-6 V. Pinout per secondary sources (1 OUT, 2 GND/tab, 3 VDD): verify against the ADDtek datasheet before ordering.",
             (-5.08, 3.81, 5.08, -3.81),
             [pin("passive", 7.62, 0, 180, "OUT", 1), pin("power_in", 0, -6.35, 90, "GND", 2),
              pin("input", -7.62, 0, 0, "VDD", 3)])

with open(LIB, "w", encoding="utf-8", newline="\n") as fh:
    fh.write('(kicad_symbol_lib\n\t(version 20251024)\n\t(generator "wingman_gen")\n\t(generator_version "10.0")\n')
    fh.write(xiao + "\n" + amc + "\n)\n")
print("wrote", LIB)
