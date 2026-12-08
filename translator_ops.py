import re
from translator_tables import REG16_MAP, REG8_LOAD, REG8_STORE, clean_val, sanitize_label


def is_single_label(expr: str, labels: set) -> str | None:
  c = clean_val(expr).strip("() ")
  if c in labels:
    return sanitize_label(c)
  if re.fullmatch(r"akmw_[a-zA-Z0-9_]+", c):
    return c
  return None


def translate_instruction(line: str, labels: set) -> list[str]:
  code = line.split(";")[0].strip()
  if not code:
    return []

  m_db = re.match(r"^\.?(db|byte)\s+(.+)$", code, re.I)
  if m_db:
    items = []
    for x in m_db.group(2).split(","):
      cx = clean_val(x)
      if cx.startswith('"') or cx.startswith("'"):
        items.append(cx)
      else:
        items.append(cx)
    return [f"    .byte {', '.join(items)}"]

  m_dw = re.match(r"^\.?(dw|word)\s+(.+)$", code, re.I)
  if m_dw:
    out_directives = []
    for x in m_dw.group(2).split(","):
      lbl = is_single_label(x, labels)
      if lbl:
        out_directives.append(f"    .long {lbl}")
      else:
        out_directives.append(f"    .word {clean_val(x)}")
    return out_directives

  m_ds = re.match(r"^\.?(ds|dsb)\s+([^,]+)(?:,\s*(.+))?$", code, re.I)
  if m_ds:
    cnt = clean_val(m_ds.group(2))
    fill = clean_val(m_ds.group(3)) if m_ds.group(3) else "0"
    return [f"    .fill {cnt}, 1, {fill}"]

  parts = code.split(None, 1)
  op = parts[0].lower()
  args = [a.strip() for a in parts[1].split(",")] if len(parts) > 1 else []
  out = [f"    /* Z80: {code} */"]

  if op == "nop":
    out.append("    nop")
  elif op == "di":
    out.append("    move.b #0, sms_iff1")
  elif op == "ei":
    out.append("    move.b #1, sms_iff1")
  elif op == "halt":
    out.append("    rts")
  elif op == "ret":
    if not args:
      out.append("    rts")
    else:
      cc = args[0].lower()
      branch = {
          "z": "bne",
          "nz": "beq",
          "c": "bcc",
          "nc": "bcs",
          "m": "bpl",
          "p": "bmi",
      }.get(cc, "bne")
      out.append(f"    {branch}.s 1f\n    rts\n1:")
  elif op in ("jp", "jr"):
    if len(args) == 1:
      lbl = is_single_label(args[0], labels)
      if lbl:
        out.append(f"    jmp {lbl}")
      else:
        out.append("    rts")
    elif len(args) == 2:
      cc = args[0].lower()
      lbl = is_single_label(args[1], labels)
      if lbl:
        branch = {
            "z": "beq",
            "nz": "bne",
            "c": "bcs",
            "nc": "bcc",
            "m": "bmi",
            "p": "bpl",
        }.get(cc, "beq")
        out.append(f"    {branch} {lbl}")
  elif op == "call":
    if len(args) == 1:
      lbl = is_single_label(args[0], labels)
      if lbl:
        out.append(f"    jsr {lbl}")
    elif len(args) == 2:
      cc = args[0].lower()
      lbl = is_single_label(args[1], labels)
      if lbl:
        branch = {"z": "bne", "nz": "beq", "c": "bcc", "nc": "bcs"}.get(
            cc, "bne"
        )
        out.append(f"    {branch}.s 1f\n    jsr {lbl}\n1:")
  elif op == "djnz":
    lbl = is_single_label(args[0], labels)
    if lbl:
      out.append(
          "    sub.w #0x0100, %d1\n    move.w %d1, %d6\n    andi.w #0xFF00,"
          f" %d6\n    bne {lbl}"
      )
  elif op == "push":
    out.append(f"    move.w {REG16_MAP.get(args[0].lower(), '%d0')}, -(%sp)")
  elif op == "pop":
    out.append(f"    move.w (%sp)+, {REG16_MAP.get(args[0].lower(), '%d0')}")
  elif op == "out":
    port = clean_val(args[0].strip("()"))
    out.append(
        f"    moveq #0, %d7\n    move.b #{port}, %d7\n    jsr"
        " bridge_port_out_asm"
    )
  elif op == "in":
    port = clean_val(args[1].strip("()"))
    out.append(
        f"    moveq #0, %d7\n    move.b #{port}, %d7\n    jsr"
        " bridge_port_in_asm"
    )
  elif op == "ld" and len(args) == 2:
    dst, src = args[0].lower(), args[1].lower()
    if dst in REG16_MAP:
      r_dst = REG16_MAP[dst]
      if src.startswith("(") and src.endswith(")"):
        inner = src[1:-1]
        lbl = is_single_label(inner, labels)
        addr_ref = lbl if lbl else clean_val(inner)
        out.append(
            f"    move.l #{addr_ref}, %d7\n    jsr bridge_mem_read16_d7\n   "
            f" move.w %d6, {r_dst}"
        )
      elif r_dst != "%sp":
        lbl = is_single_label(args[1], labels)
        if lbl:
          out.append(f"    move.l #{lbl}, %d6\n    move.w %d6, {r_dst}")
        else:
          out.append(f"    move.w #{clean_val(args[1])}, {r_dst}")
    elif dst in REG8_STORE:
      if src in REG8_LOAD:
        out.extend(["    " + REG8_LOAD[src], "    " + REG8_STORE[dst]])
      elif src.startswith("(") and src.endswith(")"):
        inner = src[1:-1]
        lbl = is_single_label(inner, labels)
        addr_ref = lbl if lbl else clean_val(inner)
        out.append(
            f"    move.l #{addr_ref}, %d7\n    jsr bridge_mem_read8_d7\n    "
            + REG8_STORE[dst]
        )
      else:
        out.append(f"    move.b #{clean_val(args[1])}, %d6\n    " + REG8_STORE[dst])
    elif dst.startswith("(") and dst.endswith(")"):
      inner = dst[1:-1]
      lbl = is_single_label(inner, labels)
      addr_ref = lbl if lbl else clean_val(inner)
      if src in REG8_LOAD:
        out.extend([
            "    " + REG8_LOAD[src],
            f"    move.l #{addr_ref}, %d7\n    jsr bridge_mem_write_d7_d6",
        ])
      elif src in REG16_MAP:
        out.append(
            f"    move.w {REG16_MAP[src]}, %d6\n    move.l #{addr_ref}, %d7\n"
            "    jsr bridge_mem_write16_d7_d6"
        )
  elif op in ("inc", "dec") and len(args) == 1:
    r = args[0].lower()
    m16 = "addq.w" if op == "inc" else "subq.w"
    m8 = "addq.b" if op == "inc" else "subq.b"
    if r in REG16_MAP:
      out.append(f"    {m16} #1, {REG16_MAP[r]}")
    elif r in REG8_LOAD:
      out.append(
          "    "
          + REG8_LOAD[r]
          + f"\n    {m8} #1, %d6\n    "
          + REG8_STORE[r]
      )
  elif op in ("add", "sub", "cp", "and", "or", "xor"):
    src = args[-1].lower()
    if op == "add" and args[0].lower() == "hl" and src in REG16_MAP:
      out.append(f"    add.w {REG16_MAP[src]}, %d3")
    else:
      reg_ops = {
          "add": "add.b",
          "sub": "sub.b",
          "cp": "cmp.b",
          "and": "and.b",
          "or": "or.b",
          "xor": "eor.b",
      }
      imm_ops = {
          "add": "add.b",
          "sub": "sub.b",
          "cp": "cmp.b",
          "and": "andi.b",
          "or": "ori.b",
          "xor": "eori.b",
      }
      if src in REG8_LOAD:
        out.append("    " + REG8_LOAD[src] + f"\n    {reg_ops[op]} %d6, %d0")
      else:
        out.append(f"    {imm_ops[op]} #{clean_val(args[-1])}, %d0")
  elif op == "ldir":
    out.append("    jsr bridge_z80_ldir")
  elif op == "otir":
    out.append("    jsr bridge_z80_otir")

  return out
