import re
from translator_tables import REG16_MAP, REG8_LOAD, REG8_STORE, clean_val, sanitize_label


def is_single_label(expr: str, labels: set) -> str | None:
  c = clean_val(expr).strip("() ")
  s = sanitize_label(c)
  if c in labels or s in labels:
    return s
  if re.fullmatch(r"akmw_[a-zA-Z0-9_]+", c):
    return c
  return None


def translate_instruction(line: str, labels: set) -> list[str]:
  code = line.split(";")[0].strip()
  if not code:
    return []

  m_db = re.match(r"^\.?(db|byte)\s+(.+)$", code, re.I)
  if m_db:
    items = [clean_val(x) for x in m_db.group(2).split(",")]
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
  elif op == "ex" and len(args) == 2:
    if args[0].lower() == "de" and args[1].lower() == "hl":
      out.extend(["    move.l %d2, %d6", "    move.l %d3, %d2", "    move.l %d6, %d3"])
  elif op == "ret":
    if not args:
      out.append("    rts")
    else:
      cc = args[0].lower()
      inv = {"z": "bne", "nz": "beq", "c": "bcc", "nc": "bcs", "m": "bpl", "p": "bmi"}.get(cc, "bne")
      out.extend([f"    {inv}.s 1f", "    rts", "1:"])
  elif op in ("jp", "jr"):
    if len(args) == 1:
      if args[0].lower() == "(hl)":
        out.extend([
            "    btst #0, %d3",
            "    bne.s 1f",
            "    cmpi.l #akmw_entry_point, %d3",
            "    bcs.s 1f",
            "    cmpi.l #akmw_code_end, %d3",
            "    bcc.s 1f",
            "    move.l %d3, %a1",
            "    jmp (%a1)",
            "1:  rts",
        ])
      else:
        lbl = is_single_label(args[0], labels)
        if lbl in ("akmw_mainLoop", "akmw_main_loop"):
          out.append("    rts")
        else:
          out.append(f"    jmp {lbl}" if lbl else "    rts")
    elif len(args) == 2:
      cc = args[0].lower()
      lbl = is_single_label(args[1], labels)
      if lbl:
        inv = {"z": "bne", "nz": "beq", "c": "bcc", "nc": "bcs", "m": "bpl", "p": "bmi"}.get(cc, "bne")
        if lbl in ("akmw_mainLoop", "akmw_main_loop"):
          out.extend([f"    {inv}.s 1f", "    rts", "1:"])
        else:
          out.extend([f"    {inv}.s 1f", f"    jmp {lbl}", "1:"])
  elif op == "call":
    if len(args) == 1:
      lbl = is_single_label(args[0], labels)
      if lbl:
        out.append(f"    jsr {lbl}")
    elif len(args) == 2:
      cc = args[0].lower()
      lbl = is_single_label(args[1], labels)
      if lbl:
        inv = {"z": "bne", "nz": "beq", "c": "bcc", "nc": "bcs"}.get(cc, "bne")
        out.extend([f"    {inv}.s 1f", f"    jsr {lbl}", "1:"])
  elif op == "djnz":
    lbl = is_single_label(args[0], labels)
    if lbl:
      out.extend([
          "    sub.w #0x0100, %d1",
          "    move.w %d1, %d6",
          "    andi.w #0xFF00, %d6",
          "    beq.s 1f",
          f"    jmp {lbl}",
          "1:",
      ])
  elif op == "push":
    out.append(f"    move.l {REG16_MAP.get(args[0].lower(), '%d0')}, -(%a4)")
  elif op == "pop":
    out.append(f"    move.l (%a4)+, {REG16_MAP.get(args[0].lower(), '%d0')}")
  elif op == "out":
    port = clean_val(args[0].strip("()"))
    out.extend(["    moveq #0, %d7", f"    move.b #{port}, %d7", "    jsr bridge_port_out_asm"])
  elif op == "in":
    port = clean_val(args[1].strip("()"))
    out.extend(["    moveq #0, %d7", f"    move.b #{port}, %d7", "    jsr bridge_port_in_asm"])
  elif op == "ld" and len(args) == 2:
    dst, src = args[0].lower(), args[1].lower()
    if dst in REG16_MAP:
      r_dst = REG16_MAP[dst]
      if src.startswith("(") and src.endswith(")"):
        inner = src[1:-1]
        lbl = is_single_label(inner, labels)
        addr_ref = lbl if lbl else clean_val(inner)
        out.extend([f"    move.l #{addr_ref}, %d7", "    jsr bridge_mem_read16_d7", f"    move.l %d6, {r_dst}"])
      elif r_dst != "%sp":
        lbl = is_single_label(args[1], labels)
        out.append(f"    move.l #{lbl}, {r_dst}" if lbl else f"    move.l #{clean_val(args[1])}, {r_dst}")
    elif dst in REG8_STORE:
      if src == "(hl)":
        out.extend(["    move.l %d3, %d7", "    jsr bridge_mem_read8_d7"] + REG8_STORE[dst].splitlines())
      elif src == "(de)":
        out.extend(["    move.l %d2, %d7", "    jsr bridge_mem_read8_d7"] + REG8_STORE[dst].splitlines())
      elif src == "(bc)":
        out.extend(["    move.l %d1, %d7", "    jsr bridge_mem_read8_d7"] + REG8_STORE[dst].splitlines())
      elif src in REG8_LOAD:
        out.extend(REG8_LOAD[src].splitlines() + REG8_STORE[dst].splitlines())
      elif src.startswith("(") and src.endswith(")"):
        inner = src[1:-1]
        lbl = is_single_label(inner, labels)
        addr_ref = lbl if lbl else clean_val(inner)
        out.extend([f"    move.l #{addr_ref}, %d7", "    jsr bridge_mem_read8_d7"] + REG8_STORE[dst].splitlines())
      else:
        out.extend([f"    move.b #{clean_val(args[1])}, %d6"] + REG8_STORE[dst].splitlines())
    elif dst.startswith("(") and dst.endswith(")"):
      inner = dst[1:-1]
      lbl = is_single_label(inner, labels)
      addr_ref = lbl if lbl else clean_val(inner)
      if src in REG8_LOAD:
        out.extend(REG8_LOAD[src].splitlines() + [f"    move.l #{addr_ref}, %d7", "    jsr bridge_mem_write_d7_d6"])
      elif src in REG16_MAP:
        out.extend([f"    move.l {REG16_MAP[src]}, %d6", f"    move.l #{addr_ref}, %d7", "    jsr bridge_mem_write16_d7_d6"])
  elif op in ("inc", "dec") and len(args) == 1:
    r = args[0].lower()
    m32 = "addq.l" if op == "inc" else "subq.l"
    m8 = "addq.b" if op == "inc" else "subq.b"
    if r in REG16_MAP:
      out.append(f"    {m32} #1, {REG16_MAP[r]}")
    elif r in REG8_LOAD:
      out.extend(REG8_LOAD[r].splitlines() + [f"    {m8} #1, %d6"] + REG8_STORE[r].splitlines())
  elif op in ("add", "sub", "cp", "and", "or", "xor"):
    src = args[-1].lower()
    if op == "add" and args[0].lower() == "hl" and src in REG16_MAP:
      out.append(f"    add.l {REG16_MAP[src]}, %d3")
    else:
      reg_ops = {"add": "add.b", "sub": "sub.b", "cp": "cmp.b", "and": "and.b", "or": "or.b", "xor": "eor.b"}
      imm_ops = {"add": "add.b", "sub": "sub.b", "cp": "cmp.b", "and": "andi.b", "or": "ori.b", "xor": "eori.b"}
      if src in REG8_LOAD:
        out.extend(REG8_LOAD[src].splitlines() + [f"    {reg_ops[op]} %d6, %d0"])
      else:
        out.append(f"    {imm_ops[op]} #{clean_val(args[-1])}, %d0")
  elif op in ("bit", "set", "res") and len(args) == 2:
    b_num = clean_val(args[0])
    target = args[1].lower()
    m_bit = {"bit": "btst", "set": "bset", "res": "bclr"}[op]
    if target in REG8_LOAD:
      out.extend(REG8_LOAD[target].splitlines() + [f"    {m_bit} #{b_num}, %d6"])
      if op != "bit":
        out.extend(REG8_STORE[target].splitlines())
  elif op in ("srl", "sla", "rrca", "rlca", "rra", "rla"):
    target = args[0].lower() if args else "a"
    m_sh = {"srl": "lsr.b", "sla": "lsl.b", "rrca": "ror.b", "rlca": "rol.b", "rra": "roxr.b", "rla": "roxl.b"}[op]
    if target in REG8_LOAD:
      out.extend(REG8_LOAD[target].splitlines() + [f"    {m_sh} #1, %d6"] + REG8_STORE[target].splitlines())
  elif op == "ldir":
    out.append("    jsr bridge_z80_ldir")
  elif op == "otir":
    out.append("    jsr bridge_z80_otir")

  return out
