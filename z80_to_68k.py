from pathlib import Path
import re
import sys
from translator_ops import translate_instruction
from translator_tables import clean_val, sanitize_label


def try_eval_const(expr: str) -> int | None:
  c = clean_val(expr).strip()
  if re.fullmatch(r"[0-9a-fA-FxXbB\s\+\-\*\/\(\)\|\&\^\~\<\>]+", c):
    try:
      val = eval(c, {"__builtins__": None}, {})
      if isinstance(val, int):
        return val
    except Exception:
      pass
  return None


def sanitize_gas_line(line: str) -> str:
  line = re.sub(r"%([01]{2,16})\b", r"0b\1", line)

  m_imm = re.match(r"^(\s*[a-z]+\.[bwl]\s+)#([^,]+)(,\s*%.+)$", line)
  if m_imm:
    prefix, expr, suffix = m_imm.group(1), m_imm.group(2).strip(), m_imm.group(3)
    if re.fullmatch(r"akmw_[a-zA-Z0-9_]+", expr):
      return f"{prefix}#{expr}{suffix}"
    val = try_eval_const(expr)
    if val is not None:
      if prefix.strip().endswith(".b"):
        return f"{prefix}#{hex(val & 0xFF)}{suffix}"
      elif prefix.strip().endswith(".w"):
        return f"{prefix}#{hex(val & 0xFFFF)}{suffix}"
      return f"{prefix}#{hex(val & 0xFFFFFFFF)}{suffix}"
    return f"{prefix}#0x00{suffix}"

  if line.strip().startswith(".word "):
    parts = [p.strip() for p in line.strip()[6:].split(",")]
    safe_parts = []
    for p in parts:
      val = try_eval_const(p)
      safe_parts.append(hex(val & 0xFFFF) if val is not None else "0x0000")
    return "    .word " + ", ".join(safe_parts)

  if line.strip().startswith(".byte "):
    parts = [p.strip() for p in line.strip()[6:].split(",")]
    safe_parts = []
    for p in parts:
      if p.startswith('"') or p.startswith("'"):
        safe_parts.append(p)
      else:
        val = try_eval_const(p)
        safe_parts.append(hex(val & 0xFF) if val is not None else "0x00")
    return "    .byte " + ", ".join(safe_parts)

  if line.strip().startswith(".fill "):
    parts = [p.strip() for p in line.strip()[6:].split(",")]
    if len(parts) == 3:
      c_val = try_eval_const(parts[0])
      f_val = try_eval_const(parts[2])
      if c_val is not None and f_val is not None and c_val > 0:
        return f"    .fill {c_val}, 1, {hex(f_val & 0xFF)}"
    return "    nop"

  return line


def collect_files_in_order(akmw_src_dir: Path) -> list[Path]:
  root_dir = akmw_src_dir.parent
  all_files = sorted(
      list(akmw_src_dir.rglob("*.asm"))
      + list(akmw_src_dir.rglob("*.inc"))
      + list(root_dir.glob("*.asm"))
  )
  filtered = [f for f in all_files if "rev0" not in f.name.lower()]
  priority = ["akmw.asm", "sms.asm", "game.asm", "init.asm", "header.asm"]
  main_candidates = []
  for p_name in priority:
    main_candidates.extend([f for f in filtered if f.name.lower() == p_name])
  others = [f for f in filtered if f not in main_candidates]
  return main_candidates + others


def build_68k_source(akmw_src_dir: Path, out_s_path: Path):
  asm_files = collect_files_in_order(akmw_src_dir)

  # Imprime akmw.asm se encontrado para diagnosticar o loop principal
  for f in asm_files:
    if f.name.lower() == "akmw.asm":
      print(f"=== {f} ===")
      for l in f.read_text(encoding="utf-8", errors="ignore").splitlines():
        s = l.split(";")[0].strip()
        if s and not s.startswith(".include"):
          print("  ", s)

  labels = set()
  defines = {}
  raw_lines = []
  emitted_list = []
  emitted_labels = {
      "akmw_init_native",
      "akmw_frame_native",
      "akmw_entry_point",
      "akmw_vblank_fallback",
  }

  for fpath in asm_files:
    for line in fpath.read_text(encoding="utf-8", errors="ignore").splitlines():
      clean = line.split(";")[0].strip()
      if not clean:
        continue
      m_equ = re.match(
          r"^(?:\.define\s+)?([a-zA-Z_][a-zA-Z0-9_]*)\s+(?:equ|=)\s*(.+)$",
          clean,
          re.I,
      )
      if m_equ:
        val = try_eval_const(m_equ.group(2))
        defines[m_equ.group(1)] = (
            hex(val) if val is not None else clean_val(m_equ.group(2))
        )
        continue
      m_lbl = re.match(r"^([a-zA-Z_][a-zA-Z0-9_]*):(.*)$", clean)
      if m_lbl:
        lbl_name = m_lbl.group(1)
        s_lbl = sanitize_label(lbl_name)
        if s_lbl not in emitted_labels:
          labels.add(s_lbl)
          labels.add(lbl_name)
          emitted_labels.add(s_lbl)
          emitted_list.append(s_lbl)
          raw_lines.append(f"__LABEL__:{s_lbl}")
        rest = m_lbl.group(2).strip()
        if rest:
          raw_lines.append(rest)
      else:
        raw_lines.append(clean)

  state_labels = [
      l for l in emitted_list if any(k in l.lower() for k in ("state", "title", "gameplay", "main"))
  ]
  print("Labels de estado encontradas:", state_labels[:25])

  boot_target = (
      "akmw_initGameplayState"
      if "akmw_initGameplayState" in emitted_labels
      else (emitted_list[0] if emitted_list else "akmw_entry_point")
  )
  vblank_target = (
      "akmw_handleInterruptEntrypoint"
      if "akmw_handleInterruptEntrypoint" in emitted_labels
      else "akmw_vblank_fallback"
  )
  logic_target = (
      "akmw_updateGameplayState"
      if "akmw_updateGameplayState" in emitted_labels
      else "akmw_vblank_fallback"
  )
  print(f"Boot: {boot_target} | Logic: {logic_target} | VBlank: {vblank_target}")

  output_asm = [
      "/* GERADO AUTOMATICAMENTE POR z80_to_68k.py A PARTIR DE AKMW */",
      ".section .bss",
      ".align 2",
      "z80_stack_area:",
      "    .skip 512",
      "z80_stack_top:",
      "",
      ".section .text",
      ".align 2",
      ".global akmw_init_native",
      ".global akmw_frame_native",
      "",
      "akmw_init_native:",
      "    movem.l %d2-%d7/%a2-%a6, -(%sp)",
      "    lea sms_mem, %a0",
      "    lea z80_stack_top, %a4",
      "    moveq #0, %d0",
      "    moveq #0, %d1",
      "    moveq #0, %d2",
      "    moveq #0, %d3",
      f"    jsr {boot_target}",
      "    movem.l (%sp)+, %d2-%d7/%a2-%a6",
      "    rts",
      "",
      "akmw_frame_native:",
      "    movem.l %d2-%d7/%a2-%a6, -(%sp)",
      "    lea sms_mem, %a0",
      "    lea z80_stack_top, %a4",
      f"    jsr {logic_target}",
      "    lea sms_mem, %a0",
      "    lea z80_stack_top, %a4",
      f"    jsr {vblank_target}",
      "    movem.l (%sp)+, %d2-%d7/%a2-%a6",
      "    rts",
      "",
      ".align 2",
      "akmw_entry_point:",
  ]

  translated_count = 0
  in_code = False
  for item in raw_lines:
    if item.startswith("__LABEL__:"):
      lbl = item.split(":", 1)[1]
      output_asm.append(".align 2")
      output_asm.append(f"{lbl}:")
    else:
      line_sub = item
      for k, v in defines.items():
        line_sub = re.sub(rf"\b{re.escape(k)}\b", v, line_sub)
      insts = translate_instruction(line_sub, labels)
      if insts:
        first_s = insts[0].strip()
        is_data = first_s.startswith((".byte", ".word", ".long", ".fill"))
        if is_data and in_code:
          output_asm.append("    rts")
          in_code = False
        elif not is_data:
          in_code = True
        for inst in insts:
          output_asm.append(sanitize_gas_line(inst))
        translated_count += 1

  output_asm.extend(["", ".align 2", "akmw_vblank_fallback:", "    rts"])

  final_asm = []
  for line in output_asm:
    if "TMR SEGA" in line:
      final_asm.append('    .ascii "TMR SEGA"')
      continue
    if ('"' in line or "'" in line) and not line.strip().startswith(".byte"):
      final_asm.append("    nop")
      continue
    refs = re.findall(r"\b(akmw_[a-zA-Z0-9_]+)\b", line)
    if refs and not line.endswith(":"):
      missing = [r for r in refs if r not in emitted_labels]
      if missing:
        if line.strip().startswith(".long"):
          final_asm.append("    .long 0x00000000")
        elif "#" in line:
          final_asm.append(re.sub(r"#akmw_[a-zA-Z0-9_]+", "#0x0000", line))
        else:
          final_asm.append("    nop")
        continue
    final_asm.append(line)

  out_s_path.parent.mkdir(parents=True, exist_ok=True)
  out_s_path.write_text("\n".join(final_asm) + "\n", encoding="utf-8")
  print(f"Tradução concluída: {translated_count} instruções 68k geradas!")


if __name__ == "__main__":
  src_dir = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("akmw_repo/src")
  out_file = Path(sys.argv[2]) if len(sys.argv) > 2 else Path("src/akmw_68k.s")
  build_68k_source(src_dir, out_file)
