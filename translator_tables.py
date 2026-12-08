import re

# d0.b = A | d1.w = BC | d2.w = DE | d3.w = HL | d4.w = IX | d5.w = IY
# d6, d7 = scratch | a0 = ponteiro base da memória virtual de 64KB (sms_mem)

REG8_LOAD = {
    "a": "move.b %d0, %d6",
    "b": "move.w %d1, %d6\n    lsr.w #8, %d6",
    "c": "move.b %d1, %d6",
    "d": "move.w %d2, %d6\n    lsr.w #8, %d6",
    "e": "move.b %d2, %d6",
    "h": "move.w %d3, %d6\n    lsr.w #8, %d6",
    "l": "move.b %d3, %d6",
    "(hl)": "moveq #0, %d7\n    move.w %d3, %d7\n    move.b (%a0,%d7.l), %d6",
    "(bc)": "moveq #0, %d7\n    move.w %d1, %d7\n    move.b (%a0,%d7.l), %d6",
    "(de)": "moveq #0, %d7\n    move.w %d2, %d7\n    move.b (%a0,%d7.l), %d6",
}

REG8_STORE = {
    "a": "move.b %d6, %d0",
    "b": (
        "andi.w #0x00FF, %d1\n    andi.w #0x00FF, %d6\n    lsl.w #8, %d6\n   "
        " or.w %d6, %d1"
    ),
    "c": "move.b %d6, %d1",
    "d": (
        "andi.w #0x00FF, %d2\n    andi.w #0x00FF, %d6\n    lsl.w #8, %d6\n   "
        " or.w %d6, %d2"
    ),
    "e": "move.b %d6, %d2",
    "h": (
        "andi.w #0x00FF, %d3\n    andi.w #0x00FF, %d6\n    lsl.w #8, %d6\n   "
        " or.w %d6, %d3"
    ),
    "l": "move.b %d6, %d3",
    "(hl)": (
        "moveq #0, %d7\n    move.w %d3, %d7\n    jsr bridge_mem_write_d7_d6"
    ),
    "(bc)": (
        "moveq #0, %d7\n    move.w %d1, %d7\n    jsr bridge_mem_write_d7_d6"
    ),
    "(de)": (
        "moveq #0, %d7\n    move.w %d2, %d7\n    jsr bridge_mem_write_d7_d6"
    ),
}

REG16_MAP = {
    "bc": "%d1",
    "de": "%d2",
    "hl": "%d3",
    "ix": "%d4",
    "iy": "%d5",
    "sp": "%sp",
}


def clean_val(val: str) -> str:
  v = val.strip()
  v = re.sub(r"\$([0-9A-Fa-f]+)", r"0x\1", v)
  v = re.sub(r"\b([0-9][0-9A-Fa-f]*)[hH]\b", r"0x\1", v)
  v = re.sub(r"%([01]+)", lambda m: hex(int(m.group(1), 2)), v)
  return v


def sanitize_label(lbl: str) -> str:
  return "akmw_" + re.sub(r"[^a-zA-Z0-9_]", "_", lbl)
